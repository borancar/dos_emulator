# Setting a project up: formatting, what goes where, STATUS.md, branches

Referenced from `SKILL.md`, *Project scaffolding*.

## Set up formatting when the project is created

**Both kinds. Do this without being asked, before the first C file is
written,** and add it to an existing reconstruction that lacks it. The user
edits these files by hand, and an editor that formats on save applies
`clang-format`'s own defaults to any tree that has no `.clang-format`: braces
moved, `{ 1, 2 }` closed up, includes sorted.

The two files are in the skill's directory, beside `SKILL.md`:

| copy | to | what it does |
| --- | --- | --- |
| `clang-format` | `.clang-format` at the repository's root | the house style for C that is ours |
| `clang-format-off` | `.clang-format` in `third_party/` | leaves vendored sources unmodified |

- **A directory of transcribed code gets `clang-format-off` too.** Where the
  layout mirrors the listing - routines laid out to be read beside the
  disassembly, tables shaped like the bytes, hand-aligned field comments - a
  reformat loses information and buries the real change in the diff. Put the
  file in that directory when it is created.
- **A directory published as a `git subtree` carries its own copy** of the file
  that applies to it: the root's is not in the subtree.
- **Never replace a `.clang-format` the project already has.** It is a decision
  somebody made; ask.
- **Adding the config is not a reason to reformat.** Run `clang-format` over
  existing files only when asked, as a commit of its own.

## What goes where

Split the writing in two, or one crowds out the other:

- **`docs/`** — what the program *is*: addresses, data formats, structures,
  cell values, file layouts. Reference material, argued back to bytes.
- **`docs/conventions.md`, `docs/tools.md`** — how to *work on* it: the
  conventions, the tools, and the traps that change what you do. Start them
  from `templates/` in the skill's directory.
- **`CLAUDE.md`** — the standing rules and where to look. Create it once from
  `templates/CLAUDE.md` if the project has none. It belongs to the user after
  that: **do not edit it unless asked.** It is loaded into every session, so
  what is appended to it as the work goes costs context for good and goes stale
  where nobody reviews it.
- **`STATUS.md`** — where the port has got to, what is **proven**, and what is
  next. See *STATUS.md, and keeping it honest* below; this one is not
  optional.

**Record the conventions in `docs/conventions.md` early, before they are
needed**, and have `CLAUDE.md` say to read it. At minimum:

- **`stdint` types only**, with the reason — the rule alone reads as fussiness
  and gets dropped; the reason is what makes it stick.
- **`SI` and `DI` are `uint16_t`, byte registers are `uint8_t`** — wherever a
  routine is transposing operations that the original does in a register, the
  C carries that register's width. A wider type compiles, runs, and passes
  every test until something overflows.
- **SDL3 for the window, input and sound — never a platform-specific library**,
  and never as an optional path beside a file writer. The port shows a screen
  by default.
- **one way out, in the IO layer** — closing the window and Ctrl+C both end the
  process immediately, through a single function called from every quit-event
  site and from a signal handler, using `_exit` so a registered teardown does
  not run twice. Transcribed loops leave on the keys the game gives them and
  must not be taught about windows
- addresses are image offsets unless written `seg:off`, and every transcribed
  routine **and every transcribed table** carries the one it came from, as a
  comment on the thing itself
- **hex for addresses, decimal for quantities** — a row, a column, a width, a
  pixel count, a scan line and a padding length are counts, and the
  disassembly's all-hex immediates will otherwise carry into the C and read as
  addresses
- **a cited address is not a transcribed routine** — carrying an address says
  where a function came from and nothing about how much of it came across, and
  a half-transcribed routine passes the provenance check exactly as a whole
  one does. Name the tool that measures depth beside the one that measures
  presence, and say what shipped broken because nothing did
- the port's `.c` files mirror the **original's translation units**, functions
  in address order; any boundary you added for porting says so in its header
- where a name or a type is a guess, say so
- **GPL-2.0-or-later**, stated in the README. Reconstructed files carry a
  provenance header naming the binary and no licence line; your own tools carry
  the SPDX line
- the port is structured C that reads as a game, checked against the emulator
  rather than assumed

These survive context loss; a decision made once in conversation does not. A
convention that has to be re-derived is a convention that will be re-derived
differently.

Deliberate non-goals belong in the port as **no-ops with a comment saying why**,
not as gaps waiting to be filled — and out of the verifier's dispatch, since
comparing a no-op against the original reports a decision as a difference.

## STATUS.md, and keeping it honest

A port of any size outlives its context many times over. `STATUS.md` is what
makes it possible to pick the work up cold, and it is the only place that
distinguishes *written* from *proven*. Create it at the start, not when the
project is big enough to need it.

Start it from `templates/STATUS.md` in the skill's directory.

**The first thing in it is the table**, so that where the port stands is read
before any prose:

| | Functions | Bytes | Share of functions | Share of bytes |
|---|---:|---:|---:|---:|
| Game functions in total (runtime libraries excluded) | **n** | bytes | 100.0% | 100.0% |
| each state a function can be in: matched, bytes agree but unchecked, reconstructed and not matched, not reconstructed | | | | |

For a 16-bit transcription that is not byte-matched, the states are verified,
transcribed and not verified, and not transcribed. Put under the table what the
rows do not show. A script writes the block and replaces only what lies between
its heading and an end marker: the text after the table need not be under a
heading of its own, and "up to the next heading" deletes it on the second run.

Below the table, three sections earn their place:

- **Done** — each claim stated as what was *checked*, not what was written.
  "Every reachable routine is transcribed" and "the transcription is checked
  against the original, not against the screen" are two different headings, and
  the second is the one that matters.
- **Open** — what is known to be wrong or unproven, including the coverage
  table *as last measured*, with the number of routines proven, shallow
  (agreed but every call was an early return), differing, and never reached.
- **Next** — and **Deferred**, for the things deliberately not being worked.

Rules that keep it worth reading:

- **Carry measured numbers, not remembered ones.** Have the sweep write the
  coverage table into the file rather than transcribing it by hand. A figure
  someone retyped is a figure nobody can reproduce.
- **Date it**, and update it in the same change that makes it untrue.
- **Record retractions.** When something claimed as proven turns out not to be
  — the check never reached the code, or the instrument was wrong — say so in
  the file. A status document that only ever gains claims is a marketing
  document.

## Repository layout: `develop`, and `master` as a subtree

The work and the deliverable want different audiences, and one repository can
serve both without mixing them.

- **`develop` is the default branch and holds everything**: the emulator, the
  disassembly tooling, the verification harness, `docs/`, `CLAUDE.md`,
  `STATUS.md`, and the reconstruction in a subdirectory (`reconstruct/`).
- **`master` holds only the reconstructed code**, published with
  `git subtree`. Someone who wants to build and play the port clones it and
  gets a small tree with no emulator, no Python, no research notes.

For a hosted 32-bit game the deliverable directory is `hybrid/`,
and it has a complication a transcription does not: it builds against
upstream's runner sources, which a subtree of that one directory does not
contain. Nobody has published one this way yet. Until a project settles it,
the honest choices are a pinned copy of upstream's `src/runner/` and
`third_party/lua` kept *unedited* under the project's `hybrid/`, with
the commit recorded beside it, or a subtree README that says which commit of
`dos_emulator` to check out next to it. Decide before the first push, since
the split cannot be changed afterwards.

```sh
git push origin develop
git subtree push --prefix=reconstruct origin master
```

Do this from the beginning. Retrofitting the split later means rewriting the
subdirectory's history or losing it.

**The split is deterministic, and everything depends on that.** The same
commits over the same prefix produce the same hashes every time, which is the
only reason each update *fast-forwards* what is already published instead of
replacing it. So it has to keep being done the same way: a different prefix, a
`filter-branch`, or a hand-assembled commit yields different hashes, the next
push needs `--force`, and every clone of the subtree breaks. If you ever need
to look before you leap, do the split as its own step and check it:

```sh
git subtree split --prefix=reconstruct -b master-split
git merge-base --is-ancestor origin/master master-split      # extends, not rewrites
test "$(git rev-parse master-split^{tree})" = "$(git rev-parse develop:reconstruct)"
git push origin master-split:master
```

The tree check is the one that matters. It says the split reproduces
`develop`'s subdirectory **byte for byte**, so the published branch cannot
quietly drift from the tree the harness verified. `master-split` is a
throwaway: it goes stale as soon as `develop` moves, and the next split
rebuilds it.

**Tags live on `develop` and have no counterpart on `master`**, because the
hashes differ - the two histories share messages and content but not identity,
and they never merge. Tag milestones on `develop` and say in the tag what state
the port was in, since a hash on the subtree cannot be pointed at.

**The reconstruction directory gets its own `README.md`**, and it is a
different document from the repository's. The top-level one explains the
project — the reversing, the emulator, the method. The subtree's is read by
someone who has *only* that tree, so it must stand alone:

- what it is and how to build and run it (`make && ./game`)
- what it needs — dependencies, and where it reads the original's data from
- **how it is known to be right**, briefly, with a link back to the `develop`
  repository for the harness and the disassembly notes
- **where it deviates from the original**, deliberately — the timing model, any
  screen not transcribed, any flag removed. A reader of the subtree has no
  `CLAUDE.md` to discover these in, so anything not written here is invisible.
- the licence position for both works, which are not the same work: the game's,
  and the reconstruction's (GPL-2.0-or-later by default). The subtree carries
  its own `LICENSE`: the root's is not in it

**A screenshot would help this README, and it shows the game's art.** Do not add
one unasked: warn the user first, as `licensing.md`, *Proprietary art and
assets stay out*, says. If they want it, it goes in a directory whose notice says it is not under
the GPL, with a `.gitignore` negation for those files only.
