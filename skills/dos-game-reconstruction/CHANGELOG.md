# Changelog: dos-game-reconstruction skill

One line per change to the skill, oldest first. Traps go in `docs/traps.md` or
`docs/traps-32bit.md`, not here.

- 2026-08-25: created: the method moved in beside the emulator.
- 2026-08-25: traps from PC Lemmings: a faded capture, a fake allocator, a second reference, the noise floor, a capture judged by a proxy, a menu control that looked inert.
- 2026-08-25: SDL3 for the port's window; translation units, addresses on every routine, licences.
- 2026-08-25: the three-image comparison and its diff tool; `check_snippets.py` checks the published PNG writer.
- 2026-08-25: the provenance check; the game's file holds the game; composing from a spec loses the call graph.
- 2026-08-26: `main.c` and `devmain.c` as two binaries.
- 2026-08-29: the IO file and the harness file; traps from refactoring a display loop; sound from the audio device's callback.
- 2026-08-29: *Transcribe. Do not implement.* stated as the rule the method serves; visible behaviour, not hardware mechanism.
- 2026-08-30: the packed struct over the image and its named compile-time checks; hex for addresses, decimal for quantities; closing the window and SIGTERM both end the port.
- 2026-08-31: the subtree split is deterministic.
- 2026-09-10: two spellings of a far pointer; the memory-model tags; what no check sees (the run happened, the sanitizer).
- 2026-09-18: break on a field before naming it; pointers converted in two passes.
- 2026-11-29: the 32-bit procedure separated (hosting, the C runner, its traps); formatting configs; `hybrid/`; GPL-2.0-or-later and the game's assets.
- 2026-11-29: `SKILL.md` trimmed to instructions (2522 lines to 301); every section moved under `docs/`, each read when its step is reached; `docs/traps.md` and `docs/traps-32bit.md` headed by a read-this-first index; `templates/CLAUDE.md`, `CHANGELOG.md` and `CONTRIBUTING.md` added; `check_snippets.py` reads `docs/` too.
- 2026-11-29: `CLAUDE.md` is created once and not edited after; status goes in `STATUS.md`, findings, conventions (`docs/conventions.md`) and tools (`docs/tools.md`) in `docs/`.
- 2026-11-29: `STATUS.md` opens with a script-written table of functions and bytes by state; `templates/STATUS.md` added.
- 2026-11-30: byte matching with Watcom, from Worms: `docs/byte-matching.md` (tagged by compiler and flags, headed by a read-this-first index), *The byte-match loop* in `SKILL.md`, entry rules in `CONTRIBUTING.md`; `docs/hosting-32bit.md` says how far reconstruction has been run.
- 2026-12-01: byte matching brought up to Worms at 793 of 836: what Watcom 10.0a decides, read under a debugger (`docs/byte-matching.md` section 11); forcing compiler decisions, cut-down units, mechanical sweeps and what they found, traps in running searches and agents; the judge's jump-offset rule; levers not allowed by default, asked for one by one, with one project's approved exceptions and their gains; reversals recorded; *The byte-match loop* and `docs/hosting-32bit.md` updated.
- 2026-12-02: byte matching: the interim status SHAPE, register pins, fused and single-instruction macros, `volatile` for IO, products as shifts and adds, and the compiler decisions found since (section 12).
- 2026-12-02: byte matching: the riscifier's block-order rules and what made 0x1389af match (section 12).
- 2026-12-03: byte matching: sharing locals with a declaration order, named intermediates, the partition lens, flat tables, store order, `CountRegMoves` savings, induction starts (section 12).
