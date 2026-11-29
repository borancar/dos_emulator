/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The native backend: the game's code run by the CPU itself. Linux on x86.
 *
 * The image is mapped where the loader put it, the program's registers are
 * set up and control jumps to its entry. What a DOS/4GW program does that a
 * Linux process cannot - `int`, `in`, `out`, `cli`, `sti`, `hlt`, an access
 * below 64 KB - faults, and the SIGSEGV handler serves it from the IO layer
 * and resumes after the instruction. Hardware interrupts are a signal on the
 * guest's thread: the handler pushes the frame the program's handler expects
 * and points the program at it; that handler's `iretd` lands on a trampoline
 * that traps and hands control back. Descriptors are LDT entries.
 *
 * The VGA's planes are views of one memory file, and the A000 window is
 * remapped onto the plane the map mask selects. When the mask selects
 * several planes or none, the window is inaccessible and each access is
 * decoded and given to the card: a copy compared afterwards cannot see a
 * store of the value already there.
 *
 * The interrupt flag is a model, `g_if`: ring 3 neither faults on `popfd`
 * and `iretd` nor lets them change IF. The first time a `cli` section runs
 * the CPU single-steps it; each trap looks at the next instruction, and one
 * that restores IF is patched to `int3` after it has run once, and emulated
 * from then on. Sites are found by running them, never from a static map.
 */
#define _GNU_SOURCE
#include <asm/ldt.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#include "guest.h"
#include "io.h"
#include "le.h"
#include "vga.h"
#include "hw.h"
#include "sb.h"
#include "backend.h"
#include "game.h"

#define STUB_TRAMP      (ROM_STUBS + 0xE0)     /* where a delivered interrupt returns */
#define LDT_FIRST_FREE  5
#define MAX_LDT         8192

static pthread_t guest_thread;
static uint8_t altstack[1 << 20];

/* Is this context the game's, and not one of the handlers' own? An interrupt
 * may only be delivered into the game's: a signal can interrupt a handler's
 * tail on the alternate stack. Guest memory is all below GUEST_CEILING and
 * this program's text above it; a code selector other than the process's can
 * only be the game's. */
#define GUEST_CEILING 0x08000000u
static int is_guest_ctx(const ucontext_t *c)
{
    uint32_t eip = c->uc_mcontext.gregs[REG_EIP], esp = c->uc_mcontext.gregs[REG_ESP];
    uint16_t cs = c->uc_mcontext.gregs[REG_CS];
    if (esp >= (uint32_t)(uintptr_t)altstack && esp < (uint32_t)(uintptr_t)altstack + sizeof altstack)
        return 0;
    return cs != g_sel_code || eip < GUEST_CEILING;
}
static pid_t guest_tid;
static volatile int guest_started;
static uint32_t entry_eip, entry_esp;
static ucontext_t *cur_ctx;                  /* the guest's context, inside a handler */
static volatile uint32_t last_eip;
static timer_t pit_timer;
static int g_if = 1;                         /* the interrupt flag the program believes in */
static int enable_after_step;                /* the instruction just stepped over restores IF */
static int fix_push_after_step;              /* it pushed EFLAGS: clear IF in the pushed value */
#define TF 0x100u
static volatile int tick_pending;
static int in_delivery;                      /* depth of delivered interrupts */
static volatile int in_fault;                /* inside the fault handler: an alarm must wait */
static uint32_t steps, step_run, step_run_max, step_run_max_at, step_run_start, step_run_max_from;
/* A census of every trap: by kind, and by site when <PREFIX>_SITES=file asks
 * for it, `eip kind count` per line. */
#define MAX_TRAP_SITES 4096
static struct { uint32_t eip; char kind[8]; uint32_t n; } sites[MAX_TRAP_SITES]; static int nsites;
static int want_sites = -1;

static void site(uint32_t eip, const char *kind)
{
    if (want_sites < 0) want_sites = game_switch("SITES") != NULL;
    if (!want_sites) return;
    for (int i = 0; i < nsites; i++)
        if (sites[i].eip == eip && strcmp(sites[i].kind, kind) == 0) { sites[i].n++; return; }
    if (nsites < MAX_TRAP_SITES) { sites[nsites].eip = eip; strncpy(sites[nsites].kind, kind, 7); sites[nsites].n = 1; nsites++; }
}
static uint32_t trap_int[256], trap_in[0x400], trap_out[0x400], trap_cli, trap_sti, trap_hlt, trap_ins, trap_outs,
                trap_lowpage, trap_vga, trap_tramp, trap_patched, trap_int3_own;

/* Sites learnt by stepping: `cli` addresses whose section has been walked
 * once, and the instructions that ended one, now patched to int3. */
#define MAX_SITES 256
static uint32_t known_cli[MAX_SITES]; static int n_known_cli;
static struct { uint32_t addr; uint8_t original; uint8_t opsize16; } patched[MAX_SITES]; static int n_patched;
static uint32_t cur_cli;                      /* the cli that started the section being stepped */

static int cli_known(uint32_t at)
{
    for (int i = 0; i < n_known_cli; i++) if (known_cli[i] == at) return 1;
    return 0;
}

static int patched_at(uint32_t at)
{
    for (int i = 0; i < n_patched; i++) if (patched[i].addr == at) return i;
    return -1;
}

static void patch(uint32_t at, uint8_t opsize16)
{
    if (patched_at(at) >= 0 || n_patched >= MAX_SITES) return;
    patched[n_patched].addr = at;
    patched[n_patched].original = G8(at);
    patched[n_patched].opsize16 = opsize16;
    n_patched++;
    G8(at) = 0xCC;
    if (game_switch("IFTRACE")) fop("[if] patched %02x at %#x (cli at %#x)", patched[n_patched - 1].original, at, cur_cli);
}
static uint32_t faults_since_alarm, tails_since_alarm, due_checks_since_alarm;
static uint32_t alarms_in_fault, tails_serviced, alarm_sig_gap_50;
static double alarm_sig_last;
static uint32_t saved_eip[16];               /* per delivery: where to resume */
static int saved_if[16];

/* ------------------------------------------------------------ the LDT */
static desc_t ldt_shadow[MAX_LDT];
static int ldt_used = LDT_FIRST_FREE;

static void ldt_write(int entry, const desc_t *d)
{
    struct user_desc u;
    memset(&u, 0, sizeof u);
    u.entry_number = entry;
    u.base_addr = d->base;
    if (d->limit > 0xFFFFF) { u.limit = d->limit >> 12; u.limit_in_pages = 1; }
    else { u.limit = d->limit; u.limit_in_pages = 0; }
    u.seg_32bit = (d->flags & 0x4) != 0;
    u.contents = (d->access & 0x08) ? 2 : 0;            /* code : data */
    u.read_exec_only = (d->access & 0x02) == 0;
    u.seg_not_present = (d->access & 0x80) == 0;
    u.useable = 1;
    if (syscall(SYS_modify_ldt, 1, &u, sizeof u) != 0)
        die("modify_ldt entry %d base %#x limit %#x: %s", entry, d->base, d->limit, strerror(errno));
    ldt_shadow[entry] = *d;
}

int cpu_desc_alloc(int count)
{
    if (ldt_used + count > MAX_LDT) return -1;
    int first = ldt_used;
    for (int i = 0; i < count; i++) {
        desc_t d = { 0, 0, 0x92, 0 };
        ldt_write(first + i, &d);
    }
    ldt_used += count;
    return (first << 3) | 7;
}

void cpu_desc_set(uint16_t sel, const desc_t *d)
{
    if (!(sel & 4)) return;                              /* the process's own */
    ldt_write(sel >> 3, d);
}

void cpu_desc_get(uint16_t sel, desc_t *d)
{
    if (!(sel & 4)) { desc_t flat = { 0, 0xFFFFFFFFu, (sel == g_sel_code) ? 0x9A : 0x92, 0x4 }; *d = flat; return; }
    *d = ldt_shadow[sel >> 3];
}

uint32_t cpu_desc_base(uint16_t sel)
{
    if (!(sel & 4)) return 0;
    return ldt_shadow[sel >> 3].base;
}

/* ------------------------------------------------------- the VGA window */
/* One memory file: four planes and the chained linear buffer. */
#define KIND_LINEAR     4
#define KIND_TRAPPED    5                    /* inaccessible: stores are decoded */
static int vfd;
static int window_kind = -1;                 /* -1 none, 0-3 plane, or the above */

static void window_map(int kind)
{
    if (kind == window_kind) return;
    void *p = kind == KIND_TRAPPED
        ? mmap(GP(VGA_A000), 0x10000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0)
        : mmap(GP(VGA_A000), 0x10000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, vfd, kind * 0x10000);
    if (p == MAP_FAILED) die("cannot map the VGA window: %s", strerror(errno));
    window_kind = kind;
}

static void window_sync(void)
{
    uint8_t m = vga.map_mask & 0x0F;
    if (vga.chain4) window_map(KIND_LINEAR);
    else if (__builtin_popcount(m) == 1) window_map(__builtin_ctz(m));
    else window_map(KIND_TRAPPED);
}

static void vga_native_init(void)
{
    vfd = memfd_create("vga", 0);
    if (vfd < 0 || ftruncate(vfd, 5 * 0x10000) != 0) die("memfd for the VGA");
    for (int p = 0; p < 4; p++)
        vga.planes[p] = mmap(NULL, 0x10000, PROT_READ | PROT_WRITE, MAP_SHARED, vfd, p * 0x10000);
    vga.linear = mmap(NULL, 0x10000, PROT_READ | PROT_WRITE, MAP_SHARED, vfd, KIND_LINEAR * 0x10000);
    window_sync();
}

/* The planes are the card's own memory: nothing to fold in. */
void backend_before_frame(void) {}

/* ------------------------------------------------------- registers */
static void ctx_to_R(const ucontext_t *c)
{
    const greg_t *g = c->uc_mcontext.gregs;
    R.eax = g[REG_EAX]; R.ebx = g[REG_EBX]; R.ecx = g[REG_ECX]; R.edx = g[REG_EDX];
    R.esi = g[REG_ESI]; R.edi = g[REG_EDI]; R.ebp = g[REG_EBP]; R.esp = g[REG_ESP];
    R.eip = g[REG_EIP]; R.eflags = (g[REG_EFL] & ~0x200u) | (g_if ? 0x200 : 0);
    R.cs = g[REG_CS]; R.ds = g[REG_DS]; R.es = g[REG_ES]; R.fs = g[REG_FS]; R.gs = g[REG_GS]; R.ss = g[REG_SS];
}

static void R_to_ctx(ucontext_t *c)
{
    greg_t *g = c->uc_mcontext.gregs;
    g[REG_EAX] = R.eax; g[REG_EBX] = R.ebx; g[REG_ECX] = R.ecx; g[REG_EDX] = R.edx;
    g[REG_ESI] = R.esi; g[REG_EDI] = R.edi; g[REG_EBP] = R.ebp; g[REG_ESP] = R.esp; g[REG_UESP] = R.esp;
    g[REG_EIP] = R.eip;
    g[REG_EFL] = (g[REG_EFL] & ~0x8D5u) | (R.eflags & 0x8D5u);     /* the arithmetic flags a service sets */
    g_if = (R.eflags & 0x200) != 0;
    g[REG_ES] = R.es; g[REG_DS] = R.ds;
}

int cpu_if(void) { return g_if; }
void cpu_stop(void) {}
void cpu_run_pm_handler(uint16_t sel, uint32_t eip) { (void)sel; (void)eip; }

/* ------------------------------------------------- interrupt delivery */
static void push32(ucontext_t *c, uint32_t v)
{
    uint32_t esp = c->uc_mcontext.gregs[REG_ESP] - 4;
    G32(cpu_desc_base(c->uc_mcontext.gregs[REG_SS]) + esp) = v;
    c->uc_mcontext.gregs[REG_ESP] = esp;
    c->uc_mcontext.gregs[REG_UESP] = esp;
}

static struct { uint8_t intno; uint32_t eip, esp; } dring[16];
static int dring_pos;

int cpu_deliver(uint8_t intno)
{
    if (!io_pm_vector_installed(intno))
        return 0;
    if (!cur_ctx || in_delivery >= 15 || in_fault > 1 || !is_guest_ctx(cur_ctx))
        return 0;
    vector_t v = io_pm_vector(intno);
    ucontext_t *c = cur_ctx;
    dring[dring_pos % 16].intno = intno; dring[dring_pos % 16].eip = c->uc_mcontext.gregs[REG_EIP];
    dring[dring_pos % 16].esp = c->uc_mcontext.gregs[REG_ESP]; dring_pos++;
    saved_eip[in_delivery] = c->uc_mcontext.gregs[REG_EIP];
    saved_if[in_delivery] = g_if;
    in_delivery++;
    push32(c, (c->uc_mcontext.gregs[REG_EFL] & ~0x200u) | (g_if ? 0x200 : 0));
    push32(c, c->uc_mcontext.gregs[REG_CS]);
    push32(c, STUB_TRAMP);
    c->uc_mcontext.gregs[REG_CS] = v.sel;
    c->uc_mcontext.gregs[REG_EIP] = v.eip;
    g_if = 0;
    /* No stepping: the handler comes back through the trampoline, and an
     * `sti` or a `cli` section inside it traps on its own. Its `iretd` is
     * patched the first time a stepped section ends on it; until then the
     * flag it pops is taken for granted by the trampoline. */
    return 1;
}

/* ------------------------------------------------------- the handlers */
static const uint8_t *decode_prefixes(const uint8_t *p, int *opsize16, int *rep)
{
    for (;;) {
        if (*p == 0x66) { *opsize16 = 1; p++; }
        else if (*p == 0xF3 || *p == 0xF2) { *rep = 1; p++; }
        else if (*p == 0x26 || *p == 0x2E || *p == 0x36 || *p == 0x3E || *p == 0x64 || *p == 0x65) p++;
        else return p;
    }
}

static volatile uint32_t alarms, alarms_deferred, alarm_gaps_50ms, ticks_from_traps, overruns;
static volatile double alarm_max_gap;
static double alarm_last;
static double tick_period = 65536 / 1193182.0, tick_next;

/* A tick that fell due while the thread was in its own fault handler is
 * taken from the wall clock at the next trap: a program polling a port or
 * `int 21h` in a loop keeps the timer signal waiting. */
static void tick_if_due(void)
{
    double t = now_seconds();
    due_checks_since_alarm++;
    if (tick_next == 0) tick_next = t + tick_period;
    if (t >= tick_next) {
        tick_next = t + tick_period;      /* never catch up: one per look */
        if (!tick_pending) ticks_from_traps++;
        tick_pending = 1;
    }
}

/* The gaps between the looks at what is due, for the report. */
static void note_gap(void)
{
    double t = now_seconds();
    if (alarm_last == 0) alarm_last = t;
    double dt = t - alarm_last;
    alarm_last = t;
    if (dt > alarm_max_gap) alarm_max_gap = dt;
    if (dt > 0.05) alarm_gaps_50ms++;
}

/* The card's interrupt, raised by whoever is clocking the card: a signal to
 * the guest thread, whose handler delivers it like the timer's. */
static void irq_notify(void)
{
    if (guest_started)
        pthread_kill(guest_thread, SIGUSR1);
}

static void deliver_pending(ucontext_t *c)
{
    cur_ctx = c;
    if (sb_irq_pending && pic_may_deliver(sb_irq) && g_if) {
        if (cpu_deliver(0x08 + sb_irq)) {
            sb_irq_pending = 0;
            pic_isr |= 1 << sb_irq;
            pic_irr &= ~(1 << sb_irq);
        }
    }
    if (g_if && tick_pending) {
        tick_pending = 0;
        hw_tick();
    }
    if (g_if)
        hw_keys();
}

/* The instructions that reach memory a process cannot give the program: the
 * first 64 KB, and the VGA window while it is trapped. MOV and MOVZX forms,
 * and for the window STOS and MOVS; anything else is a fault, reported. */
typedef struct {
    uint32_t addr, value;
    int width, store;
    int reg, high;                  /* a load's destination */
    uint32_t next;
} access_t;

static const int regmap[8] = { REG_EAX, REG_ECX, REG_EDX, REG_EBX, REG_ESP, REG_EBP, REG_ESI, REG_EDI };

static int decode_access(const ucontext_t *c, uint32_t eip, access_t *a)
{
    const greg_t *g = c->uc_mcontext.gregs;
    int opsize16 = 0, rep = 0, zx = 0;
    const uint8_t *p = decode_prefixes((const uint8_t *)(uintptr_t)eip, &opsize16, &rep);
    uint8_t op = *p++;
    if (op == 0x0F) {
        if (*p != 0xB6 && *p != 0xB7) return 0;
        zx = *p == 0xB6 ? 1 : 2;
        p++;
    } else if (op != 0x88 && op != 0x89 && op != 0x8A && op != 0x8B && op != 0xC6 && op != 0xC7) {
        return 0;
    }
    uint8_t modrm = *p++, mod = modrm >> 6, reg = (modrm >> 3) & 7, rm = modrm & 7;
    if (mod == 3) return 0;
    uint32_t addr;
    if (rm == 4) {                                   /* SIB */
        uint8_t sib = *p++;
        int scale = sib >> 6, idx = (sib >> 3) & 7, base = sib & 7;
        addr = (base == 5 && mod == 0) ? 0 : g[regmap[base]];
        if (idx != 4) addr += (uint32_t)g[regmap[idx]] << scale;
        if (base == 5 && mod == 0) { addr += *(const uint32_t *)p; p += 4; }
    } else if (rm == 5 && mod == 0) {
        addr = *(const uint32_t *)p;
        p += 4;
    } else {
        addr = g[regmap[rm]];
    }
    if (mod == 1) { addr += *(const int8_t *)p; p += 1; }
    else if (mod == 2) { addr += *(const uint32_t *)p; p += 4; }

    a->addr = addr;
    a->reg = reg;
    a->high = 0;
    if (zx) {
        a->width = zx;
        a->store = 0;
        a->reg = reg | 8;                            /* a zero-extending load */
    } else {
        int byte = op == 0x88 || op == 0x8A || op == 0xC6;
        a->width = byte ? 1 : opsize16 ? 2 : 4;
        a->store = op != 0x8A && op != 0x8B;
        if (byte && op != 0xC6) { a->high = reg >= 4; a->reg = reg & 3; }
        if (op == 0xC6 || op == 0xC7) {
            a->value = 0;
            memcpy(&a->value, p, a->width);
            p += a->width;
        } else if (a->store) {
            a->value = (uint32_t)g[regmap[a->reg]] >> (a->high ? 8 : 0);
        }
    }
    a->next = (uint32_t)(uintptr_t)p;
    return 1;
}

static void load_into(ucontext_t *c, const access_t *a, uint32_t v)
{
    greg_t *g = c->uc_mcontext.gregs;
    if (a->reg & 8) { g[regmap[a->reg & 7]] = v; return; }
    greg_t *r = &g[regmap[a->reg]];
    if (a->width == 4) *r = v;
    else if (a->width == 2) *r = (*r & 0xFFFF0000u) | (v & 0xFFFF);
    else if (a->high) *r = (*r & 0xFFFF00FFu) | (v & 0xFF) << 8;
    else *r = (*r & 0xFFFFFF00u) | (v & 0xFF);
}

/* An access below 64 KB - a store through a null pointer, which under
 * DOS/4GW lands in the vector table - goes to the buffer standing for it. */
static int emulate_low_access(ucontext_t *c, uint32_t eip)
{
    access_t a;
    if (!decode_access(c, eip, &a) || a.addr >= 0x10000 - 3)
        return 0;
    if (a.store) {
        memcpy(g_low64k + a.addr, &a.value, a.width);
    } else {
        uint32_t v = 0;
        memcpy(&v, g_low64k + a.addr, a.width);
        load_into(c, &a, v);
    }
    c->uc_mcontext.gregs[REG_EIP] = a.next;
    return 1;
}

static int emulate_vga_access(ucontext_t *c, uint32_t eip)
{
    greg_t *g = c->uc_mcontext.gregs;
    int opsize16 = 0, rep = 0;
    const uint8_t *p = decode_prefixes((const uint8_t *)(uintptr_t)eip, &opsize16, &rep);
    if (*p == 0xAA || *p == 0xAB) {                  /* stos */
        int width = *p == 0xAA ? 1 : opsize16 ? 2 : 4;
        int step = (g[REG_EFL] & 0x400) ? -width : width;
        uint32_t n = rep ? (uint32_t)g[REG_ECX] : 1;
        for (; n && (uint32_t)g[REG_EDI] >= VGA_A000 && (uint32_t)g[REG_EDI] < VGA_A000_END; n--) {
            vga_write(g[REG_EDI], width, g[REG_EAX]);
            g[REG_EDI] += step;
        }
        if (rep) g[REG_ECX] = n;
        if (!n) g[REG_EIP] = (greg_t)(uintptr_t)(p + 1);
        return 1;
    }
    if (*p == 0xA4 || *p == 0xA5) {                  /* movs, either end in the window */
        int width = *p == 0xA4 ? 1 : opsize16 ? 2 : 4;
        int step = (g[REG_EFL] & 0x400) ? -width : width;
        uint32_t n = rep ? (uint32_t)g[REG_ECX] : 1;
        for (; n; n--) {
            uint32_t from = g[REG_ESI], to = g[REG_EDI], v = 0;
            int from_vga = from >= VGA_A000 && from < VGA_A000_END, to_vga = to >= VGA_A000 && to < VGA_A000_END;
            if (!from_vga && !to_vga)
                break;
            if (from_vga) v = vga_read(from, width);
            else memcpy(&v, GP(from), (size_t)width);
            if (to_vga) vga_write(to, width, v);
            else memcpy(GP(to), &v, (size_t)width);
            g[REG_ESI] += step;
            g[REG_EDI] += step;
        }
        if (rep) g[REG_ECX] = n;
        if (!n) g[REG_EIP] = (greg_t)(uintptr_t)(p + 1);
        return 1;
    }
    access_t a;
    if (!decode_access(c, eip, &a) || a.addr < VGA_A000 || a.addr >= VGA_A000_END)
        return 0;
    if (a.store) vga_write(a.addr, a.width, a.value);
    else load_into(c, &a, vga_read(a.addr, a.width));
    g[REG_EIP] = a.next;
    return 1;
}

static void on_fault_inner(int sig, siginfo_t *si, ucontext_t *c);
static void look_ahead(ucontext_t *c);

static void on_fault(int sig, siginfo_t *si, void *vctx)
{
    ucontext_t *c = vctx;
    /* The alarm is not masked here, so that a long service does not hold the
     * timer off; one that arrives meanwhile must not deliver into this
     * handler's own context, and is taken at the end. */
    int outer = !in_fault;
    in_fault++;
    faults_since_alarm++;
    on_fault_inner(sig, si, c);
    /* The instruction after one emulated here has not been looked at. */
    if ((c->uc_mcontext.gregs[REG_EFL] & TF) && !g_if)
        look_ahead(c);
    in_fault--;
    if (outer && !g_finished) {
        tick_if_due();
        if (tick_pending || sb_irq_pending) {
            tails_serviced++;
            tails_since_alarm++;
            note_gap();
            deliver_pending(c);
        }
    }
}

/* What a fault leaves to read: the stack and the last interrupts delivered.
 * `_exit` drops what stdio holds. */
static void die_at(const ucontext_t *c)
{
    const uint32_t *sp = GP(c->uc_mcontext.gregs[REG_ESP]);
    printf("  [cpu] stack:");
    for (int i = 0; i < 24; i++) printf(" %08x", sp[i]);
    printf("\n  [cpu] deliveries:");
    for (int i = 0; i < 16; i++) {
        int k = (dring_pos + i) % 16;
        if (dring[k].eip) printf(" %02x@%#x/%#x", dring[k].intno, dring[k].eip, dring[k].esp);
    }
    printf("\n");
    fflush(stdout);
    _exit(3);
}

static void on_fault_inner(int sig, siginfo_t *si, ucontext_t *c)
{
    greg_t *g = c->uc_mcontext.gregs;
    uint32_t eip = g[REG_EIP];
    cur_ctx = c;
    last_eip = eip;
    long trapno = g[REG_TRAPNO];
    if (sig == SIGSEGV && trapno == 14) {
        uint32_t at = (uint32_t)(uintptr_t)si->si_addr;
        if (at < 0x10000 && emulate_low_access(c, eip)) { trap_lowpage++; site(eip, "null"); return; }
        if (at >= VGA_A000 && at < VGA_A000_END && emulate_vga_access(c, eip)) { trap_vga++; return; }
        fop("[cpu] fault: access to %#x at %#x EAX=%08x EBX=%08x ECX=%08x EDX=%08x ESI=%08x EDI=%08x ESP=%08x",
            at, eip, (uint32_t)g[REG_EAX], (uint32_t)g[REG_EBX], (uint32_t)g[REG_ECX], (uint32_t)g[REG_EDX],
            (uint32_t)g[REG_ESI], (uint32_t)g[REG_EDI], (uint32_t)g[REG_ESP]);
        die_at(c);
    }
    const uint8_t *p = (const uint8_t *)eip;
    int opsize16 = 0, rep = 0;
    const uint8_t *q = decode_prefixes(p, &opsize16, &rep);
    uint8_t op = q[0];
    switch (op) {
    case 0xCD:                                       /* int nn */
        trap_int[q[1]]++;
        { char k[8]; snprintf(k, sizeof k, "int%02x", q[1]); site(eip, k); }
        ctx_to_R(c);
        R.eip = (uint32_t)(uintptr_t)(q + 2);
        io_int(q[1]);
        if (g_finished)                          /* the program has ended: nothing follows */
            for (;;) pause();
        R_to_ctx(c);
        deliver_pending(c);
        return;
    case 0xFA:                                           /* cli */
        trap_cli++;
        site(eip, "cli");
        g_if = 0;
        g[REG_EIP] = (greg_t)(uintptr_t)(q + 1);
        if (!cli_known(eip)) { cur_cli = eip; g[REG_EFL] |= TF; }
        return;
    case 0xFB: trap_sti++; site(eip, "sti"); g_if = 1; step_run = 0; g[REG_EFL] &= ~TF; g[REG_EIP] = (greg_t)(uintptr_t)(q + 1); deliver_pending(c); return;   /* sti */
    case 0xF4: trap_hlt++; g[REG_EIP] = (greg_t)(uintptr_t)(q + 1); return;         /* hlt: as a nop */
    case 0xE4: case 0xE5: case 0xEC: case 0xED: {   /* in */
        int size = (op & 1) ? (opsize16 ? 2 : 4) : 1;
        uint16_t port = (op & 8) ? (uint16_t)g[REG_EDX] : q[1];
        if (port < 0x400) trap_in[port]++;
        { char k[8]; snprintf(k, sizeof k, "in%03x", port); site(eip, k); }
        uint32_t v = io_in(port, size);
        if (size == 1) g[REG_EAX] = (g[REG_EAX] & 0xFFFFFF00u) | (v & 0xFF);
        else if (size == 2) g[REG_EAX] = (g[REG_EAX] & 0xFFFF0000u) | (v & 0xFFFF);
        else g[REG_EAX] = v;
        g[REG_EIP] = (greg_t)(uintptr_t)(q + ((op & 8) ? 1 : 2));
        return;
    }
    case 0xE6: case 0xE7: case 0xEE: case 0xEF: {   /* out */
        int size = (op & 1) ? (opsize16 ? 2 : 4) : 1;
        uint16_t port = (op & 8) ? (uint16_t)g[REG_EDX] : q[1];
        if (port < 0x400) trap_out[port]++;
        { char k[8]; snprintf(k, sizeof k, "out%03x", port); site(eip, k); }
        uint32_t v = g[REG_EAX];
        io_out(port, size, size == 1 ? (v & 0xFF) : size == 2 ? (v & 0xFFFF) : v);
        window_sync();
        g[REG_EIP] = (greg_t)(uintptr_t)(q + ((op & 8) ? 1 : 2));
        return;
    }
    case 0x6C: case 0x6D: case 0x6E: case 0x6F: {   /* ins / outs */
        int size = (op & 1) ? (opsize16 ? 2 : 4) : 1;
        uint16_t port = (uint16_t)g[REG_EDX];
        if (op & 2) trap_outs++; else trap_ins++;
        { char k[8]; snprintf(k, sizeof k, "%s%03x", (op & 2) ? "os" : "is", port); site(eip, k); }
        int dir = (g[REG_EFL] & 0x400) ? -size : size;
        uint32_t n = rep ? (uint32_t)g[REG_ECX] : 1;
        while (n--) {
            if (op & 2) { uint32_t v = 0; memcpy(&v, GP(g[REG_ESI]), size); io_out(port, size, v); g[REG_ESI] += dir; }
            else { uint32_t v = io_in(port, size); memcpy(GP(g[REG_EDI]), &v, size); g[REG_EDI] += dir; }
        }
        if (rep) g[REG_ECX] = 0;
        window_sync();
        g[REG_EIP] = (greg_t)(uintptr_t)(q + 1);
        return;
    }
    }
    fop("[cpu] unexpected fault (sig %d trap %ld) at %#x bytes %02x %02x %02x %02x ESP=%08x SS=%04x in_delivery=%d g_if=%d in_fault=%d",
        sig, trapno, eip, p[0], p[1], p[2], p[3], (uint32_t)g[REG_ESP], (uint32_t)g[REG_SS], in_delivery, g_if, in_fault);
    die_at(c);
}

static void on_trap_inner(siginfo_t *si, ucontext_t *c);

static void on_trap(int sig, siginfo_t *si, void *vctx)
{
    (void)sig;
    ucontext_t *c = vctx;
    /* As for the fault handler: an alarm arriving in here must not act on
     * this handler's context. */
    int outer = !in_fault;
    in_fault++;
    on_trap_inner(si, c);
    in_fault--;
    if (outer && !g_finished && (tick_pending || sb_irq_pending)) {
        note_gap();
        deliver_pending(c);
    }
}

/* Stepping through a section with interrupts off: before an instruction
 * runs, see whether it is one that restores or stores the interrupt flag. A
 * site is patched only after the original instruction has run once, under
 * this step. */
static uint32_t patch_after_step;

static void learn_section(void)
{
    if (cur_cli && n_known_cli < MAX_SITES && !cli_known(cur_cli))
        known_cli[n_known_cli++] = cur_cli;
}

static void look_ahead(ucontext_t *c)
{
    greg_t *g = c->uc_mcontext.gregs;
    const uint8_t *p = (const uint8_t *)(uintptr_t)g[REG_EIP];
    int opsize16 = 0, rep = 0;
    const uint8_t *q = decode_prefixes(p, &opsize16, &rep);
    uint32_t esp = g[REG_ESP];
    int patchable = q == p && g[REG_CS] == g_sel_code;
    if (q[0] == 0x9D || q[0] == 0xCF) {              /* popfd, iretd */
        uint32_t fl = q[0] == 0x9D ? (opsize16 ? G16(esp) : G32(esp))
                                   : (opsize16 ? G16(esp + 4) : G32(esp + 8));
        if (fl & 0x200) {
            enable_after_step = 1;
            if (patchable) {
                patch_after_step = (uint32_t)(uintptr_t)q;
                learn_section();
            }
        }
    } else if (q[0] == 0x9C) {                       /* pushfd: IF in the pushed value is the model's */
        fix_push_after_step = 1;
        if (patchable) patch_after_step = (uint32_t)(uintptr_t)q;
    } else if (q[0] == 0xFB) {                       /* sti ends the section too, by trapping */
        learn_section();
    }
}

/* A patched instruction, emulated. */
static void run_patched(ucontext_t *c, uint32_t at, uint8_t op)
{
    greg_t *g = c->uc_mcontext.gregs;
    uint32_t esp = g[REG_ESP];
    if (op == 0x9C) {                                /* pushfd */
        g[REG_EIP] = at + 1;
        push32(c, (g[REG_EFL] & ~0x300u) | (g_if ? 0x200 : 0));
        return;
    }
    uint32_t fl;
    if (op == 0x9D) {                                /* popfd */
        fl = G32(esp);
        g[REG_ESP] = esp + 4;
        g[REG_EIP] = at + 1;
    } else {                                         /* iretd */
        fl = G32(esp + 8);
        g[REG_EIP] = G32(esp);
        g[REG_CS] = G32(esp + 4) & 0xFFFF;
        g[REG_ESP] = esp + 12;
    }
    g[REG_UESP] = g[REG_ESP];
    g[REG_EFL] = (g[REG_EFL] & ~0xCD5u) | (fl & 0xCD5u);
    g_if = (fl & 0x200) != 0;
}

static void on_trap_inner(siginfo_t *si, ucontext_t *c)
{
    greg_t *g = c->uc_mcontext.gregs;
    cur_ctx = c;
    uint32_t at = g[REG_EIP] - 1;                    /* int3 is one byte, EIP is past it */
    if (si->si_code != TRAP_TRACE) {
        if (at == STUB_TRAMP) {
            trap_tramp++;
            /* A delivered interrupt's handler has returned: the iretd
             * restored ESP and EFLAGS; put the program back where it was. */
            if (in_delivery > 0) {
                in_delivery--;
                g[REG_EIP] = saved_eip[in_delivery];
                g_if = saved_if[in_delivery];
            }
            g[REG_EFL] &= ~TF;
            deliver_pending(c);
            return;
        }
        int pi = patched_at(at);
        if (pi >= 0) {
            trap_patched++;
            int stepping = (g[REG_EFL] & TF) != 0;
            run_patched(c, at, patched[pi].original);
            if (g_if) {
                g[REG_EFL] &= ~TF;
                step_run = 0;
                /* An iretd to the trampoline: its trap does the rest. */
                if ((uint32_t)g[REG_EIP] != STUB_TRAMP)
                    deliver_pending(c);
            } else if (stepping) {
                g[REG_EFL] |= TF;
                look_ahead(c);
            }
            return;
        }
        trap_int3_own++;
        /* The program's own int3: nothing. */
        return;
    }
    /* A single step while interrupts are off. */
    steps++;
    if (step_run == 0) step_run_start = g[REG_EIP];
    if (++step_run > step_run_max) { step_run_max = step_run; step_run_max_at = g[REG_EIP]; step_run_max_from = step_run_start; }
    if (patch_after_step) {
        patch(patch_after_step, 0);
        patch_after_step = 0;
    }
    if (fix_push_after_step) {
        fix_push_after_step = 0;
        G32(g[REG_ESP]) &= ~0x300u;
    }
    if (enable_after_step) {
        enable_after_step = 0;
        g_if = 1;
        step_run = 0;
        g[REG_EFL] &= ~TF;
        deliver_pending(c);
        return;
    }
    look_ahead(c);
}

void backend_stats(void)
{
    fop("[native] alarms=%u deferred=%u g_if=%d tick_pending=%d in_delivery=%d ticks=%u max gap %.1f ms, %u gaps over 50 ms; "
        "single steps %u, longest run %u from %#x to %#x; %d cli sites learnt, %d sites patched",
        alarms, alarms_deferred, g_if, tick_pending, in_delivery, g_timer_ticks, alarm_max_gap * 1e3, alarm_gaps_50ms,
        steps, step_run_max, step_run_max_from, step_run_max_at, n_known_cli, n_patched);
    for (int i = 0; i < n_patched; i++) printf("  [native] patched %02x at %#x\n", patched[i].original, patched[i].addr);
    if (want_sites > 0) {
        FILE *f = fopen(game_switch("SITES"), "w");
        if (f) { for (int i = 0; i < nsites; i++) fprintf(f, "%#x %s %u\n", sites[i].eip, sites[i].kind, sites[i].n); fclose(f); }
    }
    printf("=== traps ===\n");
    for (int i = 0; i < 256; i++) if (trap_int[i]) printf("  int %02xh          x%u\n", i, trap_int[i]);
    printf("  cli              x%u\n  sti              x%u\n  hlt              x%u\n", trap_cli, trap_sti, trap_hlt);
    for (int i = 0; i < 0x400; i++) if (trap_in[i]) printf("  in  %#05x        x%u\n", i, trap_in[i]);
    for (int i = 0; i < 0x400; i++) if (trap_out[i]) printf("  out %#05x        x%u\n", i, trap_out[i]);
    printf("  ins/outs         x%u / x%u\n  null-page access x%u\n  trapped VGA      x%u\n  single steps     x%u\n  patched sites    x%u\n  trampoline       x%u\n  own int3         x%u\n",
           trap_ins, trap_outs, trap_lowpage, trap_vga, steps, trap_patched, trap_tramp, trap_int3_own);
    fop("[native] alarms in a handler %u, handler tails serviced %u, signal-to-signal gaps over 50 ms %u, ticks taken from traps %u, timer overruns %u",
        alarms_in_fault, tails_serviced, alarm_sig_gap_50, ticks_from_traps, overruns);

}

static void on_alarm(int sig, siginfo_t *si, void *vctx)
{
    (void)si;
    ucontext_t *c = vctx;
    if (sig == SIGUSR1) {
        if (in_fault || !is_guest_ctx(c))
            return;             /* the handler's tail delivers it */
        deliver_pending(c);
        return;
    }
    alarms++;
    overruns += timer_getoverrun(pit_timer);
    { double t = now_seconds(); if (alarm_sig_last && t - alarm_sig_last > 0.05) alarm_sig_gap_50++; alarm_sig_last = t;
      tick_next = t + tick_period; }
    if (!g_if) alarms_deferred++;
    tick_pending = 1;
    if (in_fault || !is_guest_ctx(c)) {
        alarms_in_fault++;
        return;                 /* a handler's tail takes it, with the guest's context */
    }
    note_gap();
    faults_since_alarm = tails_since_alarm = due_checks_since_alarm = 0;
    deliver_pending(c);
}

/* ------------------------------------------------------- the timer */
static void pit_changed(uint32_t divisor)
{
    struct itimerspec its;
    double period = divisor / 1193182.0;
    tick_period = period;
    its.it_interval.tv_sec = 0;
    its.it_interval.tv_nsec = (long)(period * 1e9);
    its.it_value = its.it_interval;
    timer_settime(pit_timer, 0, &its, NULL);
}

/* ------------------------------------------------------- the thread */
static void *guest_main(void *arg)
{
    (void)arg;
    guest_tid = (pid_t)syscall(SYS_gettid);
    /* The thread inherits the main thread's mask, which blocks these. */
    sigset_t want;
    sigemptyset(&want); sigaddset(&want, SIGALRM); sigaddset(&want, SIGUSR1);
    pthread_sigmask(SIG_UNBLOCK, &want, NULL);
    stack_t ss = { altstack, 0, sizeof altstack };
    sigaltstack(&ss, NULL);

    struct sigevent sev;
    memset(&sev, 0, sizeof sev);
    sev.sigev_notify = SIGEV_THREAD_ID;
    sev.sigev_signo = SIGALRM;
    sev._sigev_un._tid = guest_tid;
    if (timer_create(CLOCK_MONOTONIC, &sev, &pit_timer) != 0) die("timer_create");
    hw_pit_changed = pit_changed;
    pit_changed(0x10000);

    guest_started = 1;
    uint16_t es = g_sel_psp;
    __asm__ volatile(
        "mov %1, %%esp\n\t"
        "mov %2, %%es\n\t"
        "xor %%ebp, %%ebp\n\t"
        "jmp *%0\n\t"
        : : "r"(entry_eip), "r"(entry_esp), "r"((uint32_t)es) : "memory");
    return NULL;
}

void backend_init(const le_t *le)
{
    /* The process's own code and data selectors, and LDT entries for the
     * PSP and the environment. */
    uint16_t cs, ds;
    __asm__("mov %%cs, %0" : "=r"(cs));
    __asm__("mov %%ds, %0" : "=r"(ds));
    g_sel_code = cs; g_sel_data = ds;
    desc_t psp = { PSP_SEG * 16, 0xFF, 0x92, 0 }, env = { ENV_SEG * 16, 0xFFFF, 0x92, 0 };
    ldt_write(3, &psp); ldt_write(4, &env);
    g_sel_psp = (3 << 3) | 7; g_sel_env = (4 << 3) | 7;

    /* The default handlers, the trampolines, and the patches. */
    static const uint8_t int08[] = { 0x50, 0xB0, 0x20, 0xE6, 0x20, 0x58, 0xCF };
    memcpy(GP(STUB_INT08), int08, sizeof int08);
    G8(STUB_IRET) = 0xCF;
    G8(STUB_TRAMP) = 0xCC;
    vga_native_init();

    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_fault;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGILL, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
    sa.sa_sigaction = on_trap;
    sigaction(SIGTRAP, &sa, NULL);
    sa.sa_sigaction = on_alarm;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
    sigemptyset(&sa.sa_mask);
    sigaddset(&sa.sa_mask, SIGUSR1);
    sigaction(SIGALRM, &sa, NULL);
    sigaddset(&sa.sa_mask, SIGALRM);
    sigdelset(&sa.sa_mask, SIGUSR1);
    sigaction(SIGUSR1, &sa, NULL);
    /* The window thread must never see the guest's signals. */
    sigset_t block;
    sigemptyset(&block); sigaddset(&block, SIGALRM); sigaddset(&block, SIGUSR1);
    pthread_sigmask(SIG_BLOCK, &block, NULL);
    sb_irq_notify = irq_notify;

    if (le->image_end > GUEST_CEILING || game.ext_bytes > GUEST_CEILING - le->image_end)
        die("guest memory would end above %#x", GUEST_CEILING);
    entry_eip = le->entry;
    entry_esp = le->stack_top;
}

int backend_run(uint32_t micros)
{
    if (!guest_started) {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 1 << 20);
        if (pthread_create(&guest_thread, &attr, guest_main, NULL) != 0) die("pthread_create");
        while (!guest_started) usleep(1000);
    }
    usleep(micros);
    sb_clock();                 /* does nothing when the audio device clocks the card */
    return !g_finished;
}

void backend_mem_written(uint32_t addr, uint32_t size) { (void)addr; (void)size; }

uint32_t backend_pc(void) { return last_eip; }
