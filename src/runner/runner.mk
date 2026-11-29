# SPDX-License-Identifier: GPL-2.0-or-later
#
# A game project's hybrid/Makefile sets these and includes this file:
#
#   NAME       := mygame            # builds $(NAME) (Unicorn) and $(NAME)n (native)
#   GAME_SRC   := game.c            # defines `game` (game.h), and the project's hooks
#   DOS_RUNNER := ../dos_emulator/src/runner
#   WITH_CD    := 1                 # optional: MSCDEX and CD audio; needs libvorbisfile
#   include $(DOS_RUNNER)/runner.mk
#
# Objects go to obj/ beside that Makefile. 32-bit throughout: the guest's
# pointers are this process's. Needs, as 32-bit libraries: SDL3; Unicorn for
# $(NAME); libvorbisfile, libvorbis and libogg with WITH_CD=1.

NAME       ?= game
GAME_SRC   ?= game.c
WITH_CD    ?= 0
GAME_CFLAGS ?=
LUA_DIR    ?= $(DOS_RUNNER)/../../third_party/lua

# The system's compiler and linker where they exist: another toolchain first
# in PATH links a C library that cannot load the system's 32-bit libraries.
# `make CC=...` overrides.
CC      := $(firstword $(wildcard /usr/bin/gcc) gcc)
CFLAGS  := -m32 -O2 -g -std=gnu11 -Wall -Wextra -Wshadow -Wno-unused-parameter
LDFLAGS := -m32 -no-pie $(if $(wildcard /usr/bin/ld),-B/usr/bin)
# Named directly: a 32-bit sdl3.pc wants the .pc of everything SDL links, and
# the vorbis libraries often have no 32-bit development symlink.
LDLIBS  := -lSDL3 -lpthread -lm

RUNNER_COMMON := main le io dos dpmi bios vga hw sb rm sdl script
ifeq ($(WITH_CD),1)
RUNNER_COMMON += cd
LDLIBS += -l:libvorbisfile.so.3 -l:libvorbis.so.0 -l:libogg.so.0
else
RUNNER_COMMON += cd_none
endif

RUNNER_HEADERS := $(wildcard $(DOS_RUNNER)/*.h)
GAME_OBJ := $(patsubst %.c,obj/game/%.o,$(notdir $(GAME_SRC)))
LUA_OBJ  := $(patsubst $(LUA_DIR)/%.c,obj/lua/%.o,\
            $(filter-out %/lua.c %/luac.c,$(wildcard $(LUA_DIR)/*.c)))
COMMON_OBJ := $(RUNNER_COMMON:%=obj/%.o) $(GAME_OBJ) $(LUA_OBJ)

vpath %.c $(sort $(dir $(GAME_SRC)))

all: $(NAME) $(NAME)n

# The debuggable build: Unicorn executes the game, and its real-mode code on
# a 16-bit core.
$(NAME): $(COMMON_OBJ) obj/backend_uc.o obj/rm_core.o
	$(CC) $(LDFLAGS) -o $@ $^ -lunicorn $(LDLIBS)

# The native build: the host CPU executes the game; no emulator is linked.
$(NAME)n: $(COMMON_OBJ) obj/backend_native.o obj/rm_none.o
	$(CC) $(LDFLAGS) -o $@ $^ -lrt $(LDLIBS)

# Its signal handlers run on a stack the compiler's canary does not describe.
obj/backend_native.o: CFLAGS += -fno-stack-protector

obj/script.o: CFLAGS += -I$(LUA_DIR)

obj/%.o: $(DOS_RUNNER)/%.c $(RUNNER_HEADERS) | obj
	$(CC) $(CFLAGS) -c -o $@ $<

obj/game/%.o: %.c $(RUNNER_HEADERS) $(wildcard $(addsuffix *.h,$(sort $(dir $(GAME_SRC))))) | obj/game
	$(CC) $(CFLAGS) $(GAME_CFLAGS) -I$(DOS_RUNNER) -c -o $@ $<

obj/lua/%.o: $(LUA_DIR)/%.c $(wildcard $(LUA_DIR)/*.h) | obj/lua
	$(CC) -m32 -O2 -g -std=gnu99 -DLUA_USE_POSIX -c -o $@ $<

obj obj/game obj/lua:
	mkdir -p $@

clean:
	rm -rf obj $(NAME) $(NAME)n

.PHONY: all clean
