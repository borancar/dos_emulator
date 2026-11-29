# Licensing, the game's assets, redistribution

Referenced from `SKILL.md`, *Project scaffolding*.

## Licensing: GPL-2.0-or-later by default, and say what it does not cover

**License a reconstruction project GPL-2.0-or-later, tools and reconstructed
code alike, without being asked.** A project that already states another
licence keeps it: changing one is its authors' decision, so ask.

Set it up with the project:

- **`LICENSE`** at the repository's root, the GPL version 2 text
  (`dos_emulator`'s is a copy of it).
- **A licence section in the README** that says "version 2 or (at your option)
  any later version" in those words, with the SPDX identifier
  `GPL-2.0-or-later`. The `LICENSE` text alone does not say "or later".
- **Your own tools carry that SPDX line.** The same section of `CLAUDE.md`
  records the choice.

The README also says what the licence does not cover:

- **The original game.** It belongs to its authors or whoever holds their
  rights, and the project's licence grants no rights to it. Reconstructed code
  is derived from their binary: the licence can only cover what the project has
  the right to license. Say so, and do not present the licence as settling it.
- **The original's licence is usually unknown**, and "abandonware" is not a
  licence. Say so plainly rather than picking one for it.
- **`third_party/` keeps its own terms.** Read what each copy states. A
  `GPL-2.0-only` component built into a program leaves that build
  distributable under version 2 only: say that too.

**Reconstructed sources carry a provenance header, not a licence line.** Name
the binary they came from, its authors and year if known, and what the file
corresponds to in it - the segment, the address range. That header says what
the file *is*; the licence is stated once, in the README. An SPDX line at the
top of a transcribed file travels with a copy of it and leaves the paragraph
above behind.

**Copied code keeps the licence it came with.** Check what the source states
before writing a header on the copy: a project's `LICENSE` file is the same
text for "only" and "or later", so look at its README and file headers.

### Proprietary art and assets stay out, and cannot be GPL

**The game's content is not yours, and the project's licence cannot make it
yours. Nothing of it can be released under the GPL.** Putting it in a GPL
repository does not relicense it; it publishes someone else's work beside a
file that tells readers they may copy it. **Keep it out of the repository by
default, and warn the user before anything of it goes in.**

It is more than the game's directory. Look for it in every form:

- **the files themselves** - executables, data and archive files, disc images,
  CD tracks, the installer, manuals and box art
- **anything extracted or converted** - sprites as PNG, music and effects as
  WAV or MIDI, films, fonts, levels, scripts and text. A new format is the same
  work
- **pictures and recordings of it** - screenshots, contact sheets, frame
  captures, video, audio captures. Your port drew the frame; what is in it is
  still the game's art
- **test data** - golden frames, memory and video snapshots, DAC dumps, save
  states, replays, which hold the program or its art in memory
- **data pasted into source** - palettes, font bitmaps, sprite and tile arrays,
  maps, tables of text, byte arrays lifted from the executable. **This is the
  one that slips through:** it is in a `.c` file, it looks like code, and it
  gets committed as reconstruction. A string needed to name or test something
  is a quotation; a table of content is the content
- **replacements traced from the originals** - redrawn or upscaled art, and
  re-recorded or transcribed music. Do not assume they are free of the
  original's rights

How to work instead:

- **Read it at run time from the player's own copy.** A routine that needs a
  table reads it from the loaded executable or data file, at its address.
- **Commit the extractor, not what it extracts.** It writes to a directory
  `.gitignore` already names. Set the ignores up before the first extraction.
- **Check what is about to be committed**, every time: `git status` and the
  staged list, looking for images, audio, binaries, archives, dumps and large
  literal arrays. A `!*.png` negation or `git add -f` is a decision to explain,
  not a way past the ignore rule. Do the same before a first push and before a
  `git subtree` is published, over **history** as well as the tree: deleting a
  file in a later commit leaves it in every clone.
- **Publishing is wider than committing.** An artifact page, a paste, an issue
  attachment or a release binary with assets inside distributes them too.

**When something of the game's would go in - because the user asks, or a README
or a test seems to want it - stop and say so first:** what it is, that it is
proprietary, and that the GPL cannot cover it. The decision is the user's. If
they include it, keep it in a directory of its own, and have the README and a
notice beside the files say that it is **not** under the project's licence,
whose it is, and on what basis it is there. Do not call that basis permission
or fair use unless you have established it. If you find such content already
committed, report it and ask: do not rewrite history on your own.

## Redistribution

Decide it knowingly. If the authors placed the work in the public domain, carry
**their exact words and any condition attached** ("not for commercial use
without prior agreement") alongside the files. A declaration in a readme is the
authors' word about their own distribution — it is not automatically a licence
grant you can re-publish under, and serving a binary from a web page is broader
distribution than a git repo. When in doubt, ship the port and let it read the
player's own copy at run time.
