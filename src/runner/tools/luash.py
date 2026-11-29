#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A client for the runner's Lua shell, with line editing and history.

    MYGAME_LUA=out/lua.sock ./mygamen           # the runner, serving the shell
    python3 luash.py out/lua.sock               # this, from the same directory

Lines may also be piped in. Ctrl+D leaves; Ctrl+C leaves and abandons the
chunk that is running. `nc -U out/lua.sock` works too.
"""
import readline  # noqa: F401 - input() edits lines once this is imported
import socket
import sys


def until_prompt(s, pending):
    """Print what arrives up to the next prompt, and return that prompt."""
    while True:
        for prompt in (">> ", "> "):
            if pending == prompt or pending.endswith("\n" + prompt):
                sys.stdout.write(pending[:-len(prompt)])
                sys.stdout.flush()
                return prompt
        # Whole lines go out as they come, while the chunk still runs.
        whole = pending.rfind("\n") + 1
        sys.stdout.write(pending[:whole])
        sys.stdout.flush()
        pending = pending[whole:]
        got = s.recv(65536)
        if not got:
            sys.stdout.write(pending)
            return None
        pending += got.decode(errors="replace")


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    s = socket.socket(socket.AF_UNIX)
    try:
        s.connect(sys.argv[1])
    except OSError as e:
        sys.exit(f"{sys.argv[1]}: {e.strerror}")
    interactive = sys.stdin.isatty()
    try:
        while (prompt := until_prompt(s, "")) is not None:
            try:
                line = input(prompt if interactive else "")
            except EOFError:
                break
            s.sendall((line + "\n").encode())
    except (KeyboardInterrupt, BrokenPipeError, ConnectionResetError):
        pass
    if interactive:
        print()


if __name__ == "__main__":
    main()
