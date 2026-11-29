/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Lua control of a running game: developer tooling.
 *
 * <PREFIX>_SCRIPT=file.lua runs a script; <PREFIX>_LUA=path serves a shell
 * on a Unix socket at that path. Both share one Lua state, and both run on
 * the main loop: a chunk is a coroutine, `game.wait` yields it, and the loop
 * resumes it when its time comes. The game stands still while Lua runs under
 * Unicorn and runs on beside it in the native build.
 *
 * Lua can run anything its user can: the socket is mode 0600 and never a
 * network port.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/un.h>
#include <unistd.h>

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#include "guest.h"
#include "io.h"
#include "vga.h"
#include "hw.h"
#include "backend.h"
#include "script.h"
#include "game.h"

/* Seconds a chunk may run without yielding: the main loop waits for it. */
#define RUN_LIMIT 2.0

typedef struct {
    lua_State *co;              /* NULL when idle */
    int ref;
    double wake;
} task_t;

static lua_State *L;
static task_t file_task, shell_task;
static double epoch, resumed_at;
static int quitting, quit_status, failed;

static int listener = -1, client = -1, client_eof, prompted;
static int to_client;           /* where print goes just now */
static char socket_name[108];

static char input[65536];
static size_t input_len;
static char *chunk;             /* lines of an unfinished statement */
static size_t chunk_len;

static double since_start(void) { return now_seconds() - epoch; }

/* ---------------------------------------------------------------- output */
static void client_drop(void)
{
    if (client >= 0)
        close(client);
    client = -1;
    input_len = 0;
    free(chunk);
    chunk = NULL;
    chunk_len = 0;
    if (shell_task.co) {
        luaL_unref(L, LUA_REGISTRYINDEX, shell_task.ref);
        shell_task.co = NULL;
    }
}

static void emit(const char *s, size_t n)
{
    if (!to_client) {
        fwrite(s, 1, n, stdout);
        fflush(stdout);
        return;
    }
    while (n && client >= 0) {
        ssize_t sent = send(client, s, n, MSG_NOSIGNAL);
        if (sent < 0) {
            if (errno == EINTR)
                continue;
            /* The shell's task is dropped by the poll that sees the hangup. */
            return;
        }
        s += sent;
        n -= (size_t)sent;
    }
}

static void emit_values(lua_State *s, int first, int count)
{
    for (int i = 0; i < count; i++) {
        size_t n;
        const char *text = luaL_tolstring(s, first + i, &n);
        if (i)
            emit("\t", 1);
        emit(text, n);
        lua_pop(s, 1);
    }
    emit("\n", 1);
}

static int l_print(lua_State *s)
{
    emit_values(s, 1, lua_gettop(s));
    return 0;
}

/* ------------------------------------------------------------ primitives */
static int l_time(lua_State *s) { lua_pushnumber(s, since_start()); return 1; }

static int l_pos(lua_State *s)
{
    mouse_warp((int)luaL_checkinteger(s, 1), (int)luaL_checkinteger(s, 2));
    return 0;
}

static int l_move(lua_State *s)
{
    mouse_motion((int)luaL_checkinteger(s, 1), (int)luaL_checkinteger(s, 2));
    return 0;
}

static int l_button(lua_State *s)
{
    mouse_button((int)luaL_checkinteger(s, 1), lua_toboolean(s, 2));
    return 0;
}

static int l_mouse(lua_State *s)
{
    int x, y, buttons;
    mouse_state(&x, &y, &buttons);
    lua_pushinteger(s, x);
    lua_pushinteger(s, y);
    lua_pushinteger(s, buttons);
    return 3;
}

static int l_scan(lua_State *s)
{
    kbd_press((uint8_t)luaL_checkinteger(s, 1), lua_toboolean(s, 2));
    return 0;
}

static uint8_t frame[320 * 400];

static void compose(int *w, int *h)
{
    backend_before_frame();
    vga_frame(frame, w, h);
}

static int l_shot(lua_State *s)
{
    const char *path = luaL_checkstring(s, 1);
    uint8_t rgb[256][3];
    int w, h;
    compose(&w, &h);
    vga_palette_rgb(rgb);
    FILE *f = fopen(path, "wb");
    if (!f)
        return luaL_error(s, "cannot write %s: %s", path, strerror(errno));
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++)
        fwrite(rgb[frame[i]], 1, 3, f);
    if (fclose(f))
        return luaL_error(s, "cannot write %s: %s", path, strerror(errno));
    return 0;
}

/* pixel(x, y) -> palette index, r, g, b */
static int l_pixel(lua_State *s)
{
    lua_Integer x = luaL_checkinteger(s, 1), y = luaL_checkinteger(s, 2);
    uint8_t rgb[256][3];
    int w, h;
    compose(&w, &h);
    if (x < 0 || y < 0 || x >= w || y >= h)
        return luaL_error(s, "the screen is %dx%d", w, h);
    vga_palette_rgb(rgb);
    int index = frame[y * w + x];
    lua_pushinteger(s, index);
    for (int i = 0; i < 3; i++)
        lua_pushinteger(s, rgb[index][i]);
    return 4;
}

/* Guest memory is this process's, below 64 KB excepted. The kernel does the
 * copy, so an address with nothing behind it is an error and not a fault. */
static int guest_copy(uint32_t addr, void *ours, size_t n, int writing)
{
    if (addr < sizeof g_low64k) {
        if (n > sizeof g_low64k - addr)
            return 0;
        if (writing) memcpy(g_low64k + addr, ours, n);
        else memcpy(ours, g_low64k + addr, n);
        return 1;
    }
    struct iovec local = { ours, n }, remote = { GP(addr), n };
    ssize_t done = writing ? process_vm_writev(getpid(), &local, 1, &remote, 1, 0)
                           : process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
    return done == (ssize_t)n;
}

static int l_read(lua_State *s)
{
    uint32_t addr = (uint32_t)luaL_checkinteger(s, 1);
    lua_Integer n = luaL_checkinteger(s, 2);
    luaL_argcheck(s, n >= 0 && n <= 1 << 24, 2, "0 to 16 MB");
    luaL_Buffer b;
    char *into = luaL_buffinitsize(s, &b, (size_t)n);
    if (n && !guest_copy(addr, into, (size_t)n, 0))
        return luaL_error(s, "cannot read %d bytes at %p", (int)n, GP(addr));
    luaL_pushresultsize(&b, (size_t)n);
    return 1;
}

static int l_write(lua_State *s)
{
    uint32_t addr = (uint32_t)luaL_checkinteger(s, 1);
    size_t n;
    const char *bytes = luaL_checklstring(s, 2, &n);
    if (n && !guest_copy(addr, (void *)bytes, n, 1))
        return luaL_error(s, "cannot write %d bytes at %p", (int)n, GP(addr));
    backend_mem_written(addr, (uint32_t)n);
    return 0;
}

static int l_open_count(lua_State *s) { lua_pushinteger(s, dos_open_count()); return 1; }

static int l_open_name(lua_State *s)
{
    const char *name = dos_open_name((uint32_t)luaL_checkinteger(s, 1));
    if (name) lua_pushstring(s, name);
    else lua_pushnil(s);
    return 1;
}

static int l_pc(lua_State *s) { lua_pushinteger(s, backend_pc()); return 1; }

static int l_quit(lua_State *s)
{
    quitting = 1;
    quit_status = (int)luaL_optinteger(s, 1, 0);
    return 0;
}

static const luaL_Reg primitives[] = {
    { "time", l_time }, { "pos", l_pos }, { "move", l_move }, { "button", l_button },
    { "mouse", l_mouse }, { "scan", l_scan }, { "shot", l_shot }, { "pixel", l_pixel },
    { "read", l_read }, { "write", l_write }, { "open_count", l_open_count },
    { "open_name", l_open_name }, { "pc", l_pc }, { "request_quit", l_quit }, { NULL, NULL },
};

/* What can be said in Lua. */
static const char prelude[] =
    "local w, yield = game, coroutine.yield\n"
    "function w.wait(seconds) yield(seconds or 0) end\n"
    "function w.wait_until(fn, timeout)\n"
    "  local deadline = timeout and w.time() + timeout\n"
    "  while true do\n"
    "    local value = fn()\n"
    "    if value then return value end\n"
    "    if deadline and w.time() >= deadline then return nil end\n"
    "    yield(0.01)\n"
    "  end\n"
    "end\n"
    "function w.wait_open(text, timeout, mark)\n"
    "  local seen = mark or w.open_count()\n"
    "  text = text:lower()\n"
    "  return w.wait_until(function()\n"
    "    while seen < w.open_count() do\n"
    "      seen = seen + 1\n"
    "      local name = w.open_name(seen)\n"
    "      if name and name:lower():find(text, 1, true) then return name end\n"
    "    end\n"
    "  end, timeout)\n"
    "end\n"
    "function w.down(button) w.button(button or 0, true) end\n"
    "function w.up(button) w.button(button or 0, false) end\n"
    "function w.click(hold, button)\n"
    "  w.down(button) w.wait(hold or 0.6) w.up(button)\n"
    "end\n"
    "function w.keydown(code) w.scan(code, true) end\n"
    "function w.keyup(code) w.scan(code, false) end\n"
    "function w.key(code, hold)\n"
    "  w.keydown(code) w.wait(hold or 0.15) w.keyup(code)\n"
    "end\n"
    "local function peek(format, size)\n"
    "  return function(at) return (string.unpack(format, w.read(at, size))) end\n"
    "end\n"
    "local function poke(format, mask)\n"
    "  return function(at, v) w.write(at, string.pack(format, v & mask)) end\n"
    "end\n"
    "w.peek8, w.peek16, w.peek32 = peek('<I1', 1), peek('<I2', 2), peek('<I4', 4)\n"
    "w.poke8, w.poke16 = poke('<I1', 0xff), poke('<I2', 0xffff)\n"
    "w.poke32 = poke('<I4', 0xffffffff)\n"
    "function w.quit(status) w.request_quit(status) yield(math.huge) end\n"
    "function w.help()\n"
    "  print([==[\n"
    "game.time()                       seconds since the start\n"
    "game.wait(s)                      let the game run for s seconds\n"
    "game.wait_until(fn [,timeout])    until fn() is true; nil on timeout\n"
    "game.wait_open(text [,timeout [,mark]])\n"
    "                                  until the game opens a file named like text;\n"
    "                                  mark = game.open_count() taken before\n"
    "game.pos(x,y)  game.move(dx,dy)   set or move the mouse driver's position\n"
    "game.mouse()                      x, y, buttons\n"
    "game.down([b]) game.up([b]) game.click([hold [,b]])   b: 0 left, 1 right\n"
    "game.keydown(c) game.keyup(c) game.key(c [,hold])     c: XT scan code\n"
    "game.shot(path)                   the screen as a PPM; a relative path is\n"
    "                                  from the runner's working directory\n"
    "game.pixel(x,y)                   palette index, r, g, b\n"
    "game.read(a,n) game.write(a,bytes)   (native build: int3 at the instructions\n"
    "                                  it patched for the interrupt flag)\n"
    "game.peek8/16/32(a) game.poke8/16/32(a,v)\n"
    "game.open_count() game.open_name(n)   files opened, the last 64 by number\n"
    "game.pc()                         where the game last was\n"
    "game.quit([status])               end the run]==])\n"
    "end\n";

/* ----------------------------------------------------------------- tasks */
static void on_count(lua_State *s, lua_Debug *ar)
{
    (void)ar;
    if (now_seconds() - resumed_at > RUN_LIMIT)
        luaL_error(s, "ran %d seconds without waiting", (int)RUN_LIMIT);
}

/* The function on top of L becomes the task. */
static void task_start(task_t *t)
{
    t->co = lua_newthread(L);
    t->ref = luaL_ref(L, LUA_REGISTRYINDEX);
    lua_xmove(L, t->co, 1);
    lua_sethook(t->co, on_count, LUA_MASKCOUNT, 100000);
    t->wake = 0;
}

static void task_run(task_t *t, int is_shell)
{
    if (!t->co || since_start() < t->wake)
        return;
    int results = 0;
    to_client = is_shell;
    resumed_at = now_seconds();
    int status = lua_resume(t->co, L, 0, &results);
    if (status == LUA_YIELD) {
        double s = results ? lua_tonumber(t->co, -results) : 0;
        t->wake = since_start() + (isnan(s) ? 0 : s);
        lua_pop(t->co, results);
        to_client = 0;
        return;
    }
    if (status == LUA_OK) {
        if (is_shell && results)
            emit_values(t->co, lua_gettop(t->co) - results + 1, results);
    } else {
        luaL_traceback(L, t->co, lua_tostring(t->co, -1), 0);
        size_t n;
        const char *trace = lua_tolstring(L, -1, &n);
        if (!is_shell) {
            emit("[lua] ", 6);
            failed = 1;
        }
        emit(trace, n);
        emit("\n", 1);
        lua_pop(L, 1);
    }
    to_client = 0;
    luaL_unref(L, LUA_REGISTRYINDEX, t->ref);
    t->co = NULL;
}

/* ----------------------------------------------------------------- shell */
static void shell_say(const char *s)
{
    to_client = 1;
    emit(s, strlen(s));
    to_client = 0;
}

/* One line of input: starts a task, or waits for the rest of the statement.
 * As in the standalone interpreter, an expression is also a statement. */
static void shell_line(const char *line, size_t n)
{
    chunk = realloc(chunk, chunk_len + n + 2);
    if (!chunk)
        die("out of memory");
    if (chunk_len)
        chunk[chunk_len++] = '\n';
    memcpy(chunk + chunk_len, line, n);
    chunk_len += n;
    chunk[chunk_len] = 0;

    const char *as_expression = lua_pushfstring(L, "return %s", chunk);
    int status = luaL_loadbuffer(L, as_expression, strlen(as_expression), "=shell");
    if (status == LUA_OK) {
        lua_remove(L, -2);
    } else {
        lua_pop(L, 2);
        status = luaL_loadbuffer(L, chunk, chunk_len, "=shell");
    }
    if (status == LUA_OK) {
        task_start(&shell_task);
    } else {
        size_t len;
        const char *why = lua_tolstring(L, -1, &len);
        if (len >= 5 && !strcmp(why + len - 5, "<eof>")) {
            lua_pop(L, 1);
            return;                     /* keep the chunk, ask for more */
        }
        shell_say(why);
        shell_say("\n");
        lua_pop(L, 1);
    }
    free(chunk);
    chunk = NULL;
    chunk_len = 0;
}

static void shell_poll(void)
{
    if (listener < 0)
        return;
    if (client < 0) {
        client = accept4(listener, NULL, NULL, SOCK_CLOEXEC);
        if (client < 0)
            return;
        struct timeval patience = { 1, 0 };
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof patience);
        client_eof = 0;
        prompted = 0;
        shell_say(game.name);
        shell_say(". game.help() lists the calls.\n");
    }
    struct pollfd p = { client, POLLIN, 0 };
    if (poll(&p, 1, 0) > 0) {
        /* A client that has only finished sending still gets its answers; one
         * that has gone takes its running chunk with it. */
        if (p.revents & (POLLHUP | POLLERR)) {
            if (client_eof) {
                client_drop();
                return;
            }
        }
        if ((p.revents & (POLLIN | POLLHUP)) && !client_eof && input_len < sizeof input) {
            ssize_t got = recv(client, input + input_len, sizeof input - input_len, MSG_DONTWAIT);
            if (got > 0)
                input_len += (size_t)got;
            else if (got == 0)
                client_eof = 1;
            else if (errno != EAGAIN && errno != EINTR) {
                client_drop();
                return;
            }
        }
    }
    while (!shell_task.co) {
        char *end = memchr(input, '\n', input_len);
        if (!end) {
            if (input_len == sizeof input) {
                shell_say("line too long\n");
                input_len = 0;
            }
            break;
        }
        size_t n = (size_t)(end - input);
        shell_line(input, n);
        input_len -= n + 1;
        memmove(input, end + 1, input_len);
        prompted = 0;
        task_run(&shell_task, 1);
        if (quitting)
            return;
    }
    if (!shell_task.co && !prompted) {
        shell_say(chunk ? ">> " : "> ");
        prompted = 1;
    }
    if (client_eof && !shell_task.co && !memchr(input, '\n', input_len))
        client_drop();
}

static void listen_at(const char *path)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    if (strlen(path) >= sizeof a.sun_path)
        die("%s_LUA: a socket path holds %d bytes; use a shorter one", game.env_prefix, (int)sizeof a.sun_path - 1);
    strcpy(a.sun_path, path);

    /* Only a socket nothing answers on may be replaced. */
    struct stat st;
    if (lstat(path, &st) == 0) {
        if (!S_ISSOCK(st.st_mode))
            die("%s_LUA: %s exists and is not a socket", game.env_prefix, path);
        int probe = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        int alive = connect(probe, (struct sockaddr *)&a, sizeof a) == 0;
        close(probe);
        if (alive)
            die("%s_LUA: another program is listening on %s", game.env_prefix, path);
        unlink(path);
    }
    listener = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    mode_t before = umask(0177);
    int bound = listener >= 0 && bind(listener, (struct sockaddr *)&a, sizeof a) == 0;
    umask(before);
    if (!bound || listen(listener, 4) != 0)
        die("%s_LUA: cannot listen on %s: %s", game.env_prefix, path, strerror(errno));
    strcpy(socket_name, path);
    fop("[lua] shell on %s", path);
}

/* ------------------------------------------------------------------- run */
void script_open(const char *file, const char *socket_path)
{
    epoch = now_seconds();
    if (!file && !socket_path)
        return;
    L = luaL_newstate();
    if (!L)
        die("out of memory");
    luaL_openlibs(L);
    lua_register(L, "print", l_print);
    luaL_newlib(L, primitives);
    if (game.lua_name) {
        lua_pushvalue(L, -1);
        lua_setglobal(L, game.lua_name);
    }
    lua_setglobal(L, "game");
    if (luaL_loadbuffer(L, prelude, sizeof prelude - 1, "=game") != LUA_OK ||
        lua_pcall(L, 0, 0, 0) != LUA_OK)
        die("lua prelude: %s", lua_tostring(L, -1));
    if (file) {
        if (luaL_loadfile(L, file) != LUA_OK)
            die("%s_SCRIPT: %s", game.env_prefix, lua_tostring(L, -1));
        task_start(&file_task);
    }
    if (socket_path)
        listen_at(socket_path);
}

int script_poll(void)
{
    if (!L)
        return 1;
    task_run(&file_task, 0);
    if (!quitting) {
        task_run(&shell_task, 1);
        shell_poll();
    }
    return !quitting;
}

void script_unlink(void)
{
    if (socket_name[0])
        unlink(socket_name);
}

int script_close(void)
{
    if (!L)
        return 0;
    if (file_task.co && !quitting) {
        fop("[lua] the run ended before the script did");
        failed = 1;
    }
    client_drop();
    if (listener >= 0)
        close(listener);
    script_unlink();
    lua_close(L);
    L = NULL;
    return quitting && quit_status ? quit_status : failed;
}
