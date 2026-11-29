"""Check that every ```python block in the skill's Markdown files parses, and
that the PNG writer it publishes writes a PNG.

Reads SKILL.md, docs/*.md and templates/*.md. Finding no block at all is a
failure, not a pass.

  uv run python skills/dos-game-reconstruction/check_snippets.py
"""
import ast
import os
import pathlib
import re
import sys
import tempfile
import textwrap

HERE = pathlib.Path(__file__).parent


def main():
    files = [HERE / "SKILL.md", *sorted(HERE.glob("docs/*.md")),
             *sorted(HERE.glob("templates/*.md"))]
    blocks = []
    for path in files:
        found = re.findall(r"```python\n(.*?)```", path.read_text(), re.S)
        blocks += [(path.relative_to(HERE), i + 1, raw)
                   for i, raw in enumerate(found)]
    if not blocks:
        print("  no python blocks found - the pattern went stale, which is a"
              " failure, not a pass")
        return 2

    for name, i, raw in blocks:
        code = textwrap.dedent(raw)
        try:
            ast.parse(code)
        except SyntaxError as e:
            print(f"  {name} block {i} does not parse: {e}")
            return 1
        print(f"  {name} block {i}: parses ({len(code.splitlines())} lines)")

    # The PNG writer is published as something to copy, so run it.
    png = next((textwrap.dedent(b) for _, _, b in blocks if "write_png" in b),
               None)
    if png is None:
        print("  the write_png block is gone - if that is deliberate, drop"
              " this check with it")
        return 1
    ns = {}
    exec("import struct, zlib\n" + png, ns)          # noqa: S102 - the point
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "t.png")
        ns["write_png"](out, 4, 3, [bytearray(b"\xff\x00\x00" * 4)] * 3)
        blob = pathlib.Path(out).read_bytes()
    if blob[:8] != b"\x89PNG\r\n\x1a\n":
        print("  write_png produced something that is not a PNG")
        return 1
    print(f"  write_png: wrote a valid PNG ({len(blob)} bytes)")
    print("\n  all snippets check out")
    return 0


if __name__ == "__main__":
    sys.exit(main())
