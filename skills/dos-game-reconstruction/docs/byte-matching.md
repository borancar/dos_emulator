# Watcom byte-matching ideas, with what survived

Source shapes and methods that brought a reconstruction of a hosted 32-bit game
closer to the bytes the original compiler emitted. Each entry carries the flags
it was measured under and whether it lasted. All evidence so far is one game:
Worms (Team17, 1995), a Watcom C/C++32 program under DOS/4GW. Addresses are its
linear addresses after loading.

## Read this first

This header is the part to read every time. Do not read the file whole.

**Tags.** Every entry names the compiler build and flags it was measured on:

| tag | compiler and flags |
|---|---|
| `[watcom10.0a -oax]` | Watcom C/C++32 10.0a `wcc386`, `-zq -oax -s -5r` (Worms' judge's default; in the end one Worms unit) |
| `[watcom10.0a -ox]` | the same, `-zq -ox -s -5r` (one Worms unit at first, in the end 11 of 13); `-ox` is `-omilr` here (section 11) |
| `[watcom10.0a -oax -bt=dos]` | the first set plus `-bt=dos` (one Worms file, later moved to `-ox -bt=dos`) |
| `[watcom10.0a -ox -bt=dos]` | `-ox` plus `-bt=dos` (two Worms files) |
| `[watcom10.0a wpp386 -ox]` | 10.0a's C++ compiler `WPP386.EXE`, `-zq -ox -s -5r` (one Worms unit) |
| `[watcom10.0a -oax, -ox]` | measured under each, same behaviour |

*Measured:* of the `-bt=dos` file only 0x116cd4 needs `-bt=dos`, so its other
functions are tagged without it except where DOS headers are the subject.

Read *Tags, statuses and figures* before trusting `-oax`: in the end no Worms
function matched with `-oa` and not without it (section 8).

**How to look something up**

1. Find your symptom in *Where to look*, or grep for the instruction pattern
   (`grep -n -i 'rep movsd\|__STOSB\|jle' byte-matching.md`).
2. Read the entries tagged with your flags first.
3. If none fits, read the other tags' entries as hypotheses. **An idea measured
   under one flag set is a hypothesis under another**: one form here matched
   under `-oax`, differed by 40 bytes under `-ox`, and was the wrong source.
4. When another tag's idea matches on yours, add your flags to its bracket.
   When it fails or inverts, add one line under the entry. For a new compiler
   build, add a row to the table above.

**The rules** (most are reversals recorded in section 1):

1. Only the judge's `MATCH` on the committed files is evidence. A matcher's
   report, a lower byte count, or a `MATCH` that appears only in a scratch join
   or cut copy is not: such a form is **kept, not matched**.
2. Fix the compiler identity first: release, CPU switch, calling convention,
   optimisation letters, per translation unit. Re-run the other candidates over
   everything reconstructed each time the set grows.
3. Type the structs and shared globals before tuning anything.
4. A form that is nearer in bytes and behaves differently is wrong. A match
   shows bytes, not names, types or prototypes.
5. No subscript past its declared bounds. If one would match, the declared type
   is wrong: change it and rematch every unit.
6. `volatile` only where you have shown both sides' accesses while the handler
   is installed.
7. A rewrite tried for its bytes that does not reach `MATCH` is undone, however
   many bytes it gained. Re-read the function before handing it back.
8. Before respelling a miss of 1 to 8 bytes, find which bytes differ. A jump
   displacement into another function is not fixed in this function.
9. Join the files that shared tails tie together before parking anything, and
   compare every function's status before and after.
10. When a join loses a match, look for a function that saves a register its
    original does not.
11. A claim made from a join or a cut copy holds for exactly that text: name
    the files and where they are cut.
12. Record every idea here, including the ones that failed. Before recording a
    win, check that nothing later undid it.
13. A jump into another function may count by the offset it lands at only
    while the function it lands in is `MATCH`. Matches that depend on that, on
    a placeholder or on any lever the user approved are listed apart from
    plain matches (section 2, *The judge*; section 9).
14. When a function newly matches, also because another one changed, recheck
    every comment that says what differs, in it and in every function that
    jumps into it.
15. When no spelling moves a register, a slot or an order, read the compiler's
    decision instead of guessing (section 2, *Reading the compiler's
    decisions*; section 11).
16. No lever without the user's answer for that form, applied only where the
    answer says (section 9).
17. Searches run under a memory cap and a worker limit; agents sharing a tree
    never restore each other's files (section 2, *Traps in running the
    work*).

**Where to look**

| symptom | section |
|---|---|
| unsure whether a score, a `MATCH` or a `DIFF` can be believed | 1, then 2 |
| `LENGTH`, `UNVERIFIED`, one or two bytes differ, call or jump distances, `relies_on` | 2 (*The judge*) |
| a register, a constant's register, a stack slot or an instruction order that no spelling moves | 11, then 2 (*Reading the compiler's decisions*) |
| planning a search or a sweep, or wanting to know what one already found | 2 (*Mechanical sweeps*) |
| a wait that never ends, the machine swapping, files changed under you, figures that do not reproduce | 2 (*Traps in running the work*), 1 |
| a form that matches but the rules forbid; a lever a user might approve | 9 |
| branch order, `jle`/`jl`, loop entry jump, loop rotation, induction variables, `switch` | 3 |
| load or store order, a reload, a missing local, `idiv`, `sar`, `add` on memory | 4 |
| `rep movs`, field or pointer width, record stride, 2D addressing, `* 22` | 5 |
| `__STOSB`, `repne scasb`, `in`/`out`, interrupt frame, variadic calls, `__CHP`, EAX passed through | 6 |
| registers only, stack slot order, an extra saved register | 7 |
| `jmp` into another function, tail merging, jump tables, data at the start of the code, `-ox` against `-oax` | 8 |
| about to add `volatile`, a `goto`, a dead statement, assembly or an odd subscript | 9 |
| about to call something unsolvable, or to re-grind a known miss | 10 |
| how 10.0a orders operands and arguments, allocates registers and slots, riscifies, schedules, merges tails, folds indexes, treats loops; what had no effect | 11 |

**Reading an entry.** The tag names the flags; the status says what became of
the idea; *(match)* and *(record)* say how far it was checked.

## Tags, statuses and figures

The builds: `[watcom10.0a ...]` is `WCC386.EXE` of Watcom C/C++32 10.0a, run
from its Windows binary. The runtime library linked into the game is nearest to
the same release's `CLIB3R.LIB` (98.1 % of the runtime block with library fixup
fields masked, against 46.6 % for 10.5 and 45.5 % for 10.6).

**Status** says what happened to the idea:

- **held**: the cited function is `MATCH`, and the spelling was read in the
  source.
- **held (match)**: the cited function is `MATCH`; the spelling was not read.
- **kept, not matched**: the form is in the source because it reads as the
  program and is the closest such form, but the function is `DIFF`. This
  includes a form that matches only in a cut or joined scratch copy.
- **reverted** / **superseded**: gave a better number and was taken out, or was
  never kept, because it was wrong, because a better shape replaced it, or
  because the rules forbid it.
- **no effect**: tried and moved nothing. Recorded so it is not re-ground.
- **number win**: lowers the distance, is still in the tree, and is not source
  the original author would have written. None is recorded: Worms forbids
  them. A form a project's user approved for a function that then reaches
  `MATCH` is not a number win either: it is a lever, recorded in section 9
  with what it gained, and its matches are counted apart.

*(record)* after any status means the entry, or that part of it, is taken from
the project's log, comments or history and was not rechecked.

**What was checked.** Statuses were taken from a run of the judge over every
unit of a copy of Worms' committed tree (`472fb2a`, 2026-11-30): 431
functions, 274 `MATCH`, 157 `DIFF`. **held** checks the winning spelling only.
Figures for rejected spellings ("the other form differs by N") are *(record)*
unless the entry says *measured*. *Measured* means run again for this file, on
that copy unless an earlier tree is named. *Cut copy* is the unit's largest
file, 0x120417-0x125ff1, cut off after 0x12460d (section 2). Byte counts are
"bytes differing in this function".

**Added on 2026-12-01.** Section 11, and every entry or part of an entry that
cites a function matched or measured after `472fb2a`, is *(record)*: taken from
Worms' findings (`docs/bytematching.md`), `STATUS.md` and judge
(`tools/bytematch.py`) at `435f777` (2026-12-01), where 793 of 836 game
functions are `MATCH`, 29 are reconstructed and `DIFF`, and 14 are not
reconstructed. No judge was run for this file then. Of the 793, 12 count by a
jump's offset, 11 by assembly macros, 5 by allowed forms, 6 by one approved
conditional, 4 by approved `volatile`, 1 by an approved `volatile` pointer,
and one file is compiled with a placeholder for its object's leading data,
without which 1 of its matches is lost and 22 would count only by their jumps'
offsets (sections 2 and 9). Figures given as "differing instructions" come from an aligned
instruction diff with addresses masked, judged in a cut-down unit unless the
entry says otherwise (section 2); other figures are bytes.

**Added on 2026-12-02.** Section 12 is taken from Worms' findings at `4655a17`
(2026-12-02), where 805 of 836 game functions are `MATCH` and 2 are `SHAPE`,
all *(record)*: it adds an interim status, `SHAPE`, and the levers the user
approved late (register pins, short and fused instruction macros, `volatile`
in general, products as shifts and adds), each counted apart.

**Statuses written at `472fb2a` are of that tree.** At `435f777` every
function the older entries cite as **kept, not matched** or **open** is
`MATCH` *(record)*, except those listed open in section 10; most of them
matched once their unit was whole, their shared tail was right, or a function
they jump into matched. The forms those entries give are the ones that
stayed.

**Flags and releases, measured over the whole reconstruction** (each row
recompiles every unit of the copy, changing only what it names):

| change | `MATCH` of 431 | gained | lost |
|---|---:|---:|---:|
| as committed | 274 | | |
| every `-oax` unit as `-ox` | 277 | 3 | 0 |
| `-5r` as `-3r` | 68 | 0 | 206 |
| release 10.5, or 10.6, same flags | 264 | 5 | 15 |
| release 10.5, or 10.6, with `-ox` for `-oax` | 266 | 7 | 15 |

The five gains of 10.5 and 10.6 (0x122b0e, 0x122cf0, 0x122ebd, 0x122f06,
0x1231b4) each differ in one byte under 10.0a, in the family of jumps to a
shared tail (section 8). `-4r` for `-5r`, unit by unit, loses 5 (0x1125a1,
0x119661, 0x1197ab, 0x11aa26, 0x11d67a) and gains none. The sources were tuned
on 10.0a `-5r`, so a loss under another switch shows the same source does worse
there, not that no source would match. The bias runs against `-ox` in the
second row, which makes its zero losses the stronger result.

Every function that is `MATCH` in an `-oax` unit is therefore also `MATCH`
under `-ox`. The *rejected* spellings in `[watcom10.0a -oax]` entries were
measured only under `-oax`.

*(record)* At `435f777`, measured unit by unit over every function: every unit
but one is `-ox` (`-omilr`); no function of any unit is `MATCH` with `-oa` and
not without it; 201 match only without it (9, 2, 10, 68, 4, 53, 19, 12, 10 and
14 in ten units). The one `-oax` unit keeps every status under `-ox`, and with
two others gives no evidence either way. `-om` is shown by two functions
alone, `-oi`, `-ol` and `-or` by losses in nearly every unit.

## 1. Local optima: wins that did not last

Read this first. Each item looked like progress when it landed.

- **A default flag set fixed from the first functions.** `[watcom10.0a -oax,
  -ox]` **open: the default has not been changed.** `-oax` was chosen over
  `-oaxt -4r` on the first batches and everything was tuned under it. Later one
  translation unit was shown to need `-ox` (no `-oa`). *Measured:* the other
  `-oax` units lose nothing under `-ox` either, and three functions reach
  `MATCH` unchanged: 0x112ce8 (was 21 bytes), 0x118bed (was 59), 0x1200d1 (was
  5). 0x112ce8's symptom is the one `-oa` makes: ours kept a global counter in a
  register over a loop and stored it after, the original incremented memory each
  time. *Rule: when a function caches in a register what the original reloads or
  updates in memory, try the file without `-oa` before the source, and re-run
  the flag sweep as the reconstruction grows. Retest older `-oax` findings.*
  **superseded** *(record)*: in the end every unit but one took `-ox`, and no
  function matches with `-oa` and not without it (*Tags, statuses and
  figures*). The judge's default stayed `-oax`, overridden per file.
- **A unit's flag that its statuses did not decide.** `[watcom10.0a -oax,
  -ox -bt=dos]` **superseded** *(record)*. When first measured, `-ox` changed
  no status in the file from 0x1160a9, so it kept `-oax`. Once 0x116c1f and
  0x116c8f had each field built in a local, they matched only under `-ox` (the
  scheduler's alias rule, section 11), and every other function of the file
  kept its status. *Rule: a flag that changes no status today may decide a
  function once its form improves. Re-run the per-unit survey over every
  function of every unit, comparing differing instructions as well as
  statuses.*
- **`-ox` read as `-omeilr`.** `[watcom10.0a -ox]` **superseded**
  *(record)*. One flag survey over the `DIFF` functions recorded `-ox` as
  `-omeilr` "in all 46". A later survey that judged every function of every
  unit found `-ox` to be `-omilr`: `-omeilr` inlines a small static function
  that `-ox` calls, and loses matches (section 11). *Rule: call two flag sets
  equal only after judging every function of every unit under both; a sample
  without the construct that tells them apart proves nothing.*
- **Operand order on a tie, stated the wrong way round.** `[watcom10.0a -ox]`
  **superseded** *(record)*. A finding from toy functions said 10.0a's
  `TNBinary` generates the right operand first when both sides count the same
  nodes, and called several `SOLID` (a cell-test macro) calls ties. Read in the
  compiler under a debugger, a tie takes the **left** (an unsigned compare of
  the counts), as Open Watcom does, and the counts had been wrong:
  `SOLID(x + dx / 2, y - 4)` is 9 against 10, not a tie. *Rule: a rule inferred
  from toys is a hypothesis until the compiler's own decision has been read
  (section 2).*
- **A form that matched only under the wrong flags.** `[watcom10.0a -oax]`
  **superseded.** 0x120842 matched under `-oax` with `sheet = global * (20 *
  320);` before the loop. Under `-ox`, which its translation unit needs, that
  form differs by 40 bytes in every order and grouping of the terms tried
  *(record)*, and it was written up as "matches only without `-ox`". The real
  source holds the factor in the local and writes the product inside the loop's
  expression; `-ox` hoists the product into the same stack slot and the function
  matches. *Rule: a stack slot set before a loop may be the compiler's, not a
  statement of the source. A function that wants other flags from its neighbours
  in one translation unit has the wrong source.*
- **`volatile` accepted without both sides.** `[watcom10.0a -oax]`
  **reverted.** `volatile` was accepted on a run of key buffer position and
  timer variables on the claim that an interrupt handler shared them. Nobody had
  listed both sides' accesses. Some were shared with no handler at all; others
  are only set up before the handler is installed. It was removed, and two
  committed matches were lost: 0x11628d (installs the timer interrupt; now 57
  bytes) and 0x11634e (takes a key from a buffer; now 22). 0x116379 would also
  match with `volatile` positions *(record)*, and its callers show no interrupt
  touching them, so it stays `DIFF` at 32 bytes. The counter the timer handler
  does advance and the main loop waits on keeps `volatile`, and 0x115da3
  matches. *Rule: `volatile` only for what a handler shares with other code,
  shown by both sides' accesses while it is installed. Set-up before
  installation is not sharing.*
  Later *(record)*: Worms' user approved `volatile` for exactly those seven
  variables, on the original's own accesses (a load that nothing uses ahead of
  an `inc` in memory, updates in memory and reloads); 0x11628d, 0x11634e,
  0x116379 and 0x116485 match under it and are counted apart. That is a lever
  (section 9), not this rule overturned. `volatile` within the rule did gain:
  the keys held, which the keyboard handler writes (0x120d73), and a network
  driver's buffers, which it writes while the game polls (0x13da2b, 0x13daf9;
  section 5).
- **A match through an out-of-bounds subscript.** `[watcom10.0a -oax]`
  **superseded.** 0x119661 and 0x1197ab matched by indexing past the first row
  of a `[4][22]` array (`a[0][team * 22 + item]`), because the 2D access scales
  the row first and the original adds the column first. The declared type was
  wrong. As one flat `[4 * 22]` array indexed `team * 22 + item`, both still
  match, in bounds, and 0x118bed, 0x118e53 and 0x11994a came much closer
  (*measured*, 0x118bed is `MATCH` under `-ox`); a few other `DIFF`s moved a byte or so
  away (0x114847 by 18 *(record)*) and no match was lost. *Rule: a match that
  needs undefined behaviour points at a wrong declaration.*
- **A `goto` that would have matched.** `[watcom10.0a -oax]` **reverted.**
  0x11f765 enters its loop by a jump to the test. A `goto` into a `do` loop,
  past the body to the test, gives exactly that without moving the increment and
  reaches `MATCH` *(record)*. It was rejected: it is there for the bytes. `for`,
  `while`, `break`, `continue` and `!=` forms did not do it under four flag sets
  *(record)*. **superseded** *(record)*: `i = 0;` ahead of `for (; i < 16;
  i++)` keeps the entry jump, and 0x11f765 matches without the `goto`
  (section 3, *Loops*). *Rule: a refused form points at a plain one nobody
  tried yet.*
- **Left-overs of an interrupted run.** `[watcom10.0a -ox]` **reverted.** A
  matcher that hit its usage limit mid-job left an `if` with two identical arms
  in 0x12261c. It was removed before commit. The original does compute a value
  behind a compare whose result nothing uses, which suggests two arms that came
  out alike, but that is a guess and the function is `DIFF` at 53 bytes.
  *Rule: diff an unfinished job's whole unit for experiments before taking any
  of it.*
  Later *(record)*: the guess was right in kind. Arms that compile alike are
  merged and leave their compare (section 11, *Common code*);
  `(i == 6 ? 6 : i)` reproduces it, and 0x12261c and five functions that share
  its end match under a lever the user approved for that one expression
  (section 9).
- **A flag line removed by a matcher that did not know why it was there.**
  `[watcom10.0a -ox]` **superseded** *(record)*. A matcher removed a
  `/* wcc-flags: ... -ox ... */` line from a file. Whether that file needed it
  was entangled with 0x120842 above, which was settled only later. Two other
  flag lines that no match depended on were dropped on purpose. *Rule: every
  flag line states which functions match only with it, and whoever removes one
  runs the judge on the file both ways.*
- **A claim from a join that did not hold in that join.** `[watcom10.0a -ox]`
  **reverted** *(record)*. A matcher reported that 0x1236c3 differed only in its
  jumps in a scratch join running through a later file. In that join its size
  differed too. *Measured* on an earlier tree, it was 100 bytes against 102 in
  joins of one to four files; at the committed tree it is 102 of 102 with 5
  differing.
- **Loop rewrites taken without `MATCH`.** `[watcom10.0a -ox]` **kept, not
  matched.** 0x123099, 0x1238e2, 0x12460d and 0x121df5 were changed from `for`
  to `while` because only jump distances then differed, their targets lying in
  functions that do not match. All four are still `DIFF` (5, 2, 1 and 4
  bytes). *Measured* in the cut copy, 0x12460d and 0x121df5 are `MATCH`;
  0x123099 and 0x1238e2 still differ in 1 and 2 bytes. The forms may be right;
  the committed tree does not say so. *Rule: "only the distances differ" is a
  reading of a diff, not a match. A form that matches only in a cut copy is
  kept, not matched: count these apart and revisit them when the tail's owner
  matches.* *(record)*: all four are `MATCH` at `435f777`, 0x1238e2 through
  0x12261c's lever (section 9); they were counted only once the judge said so.
- **A match lost by joining files.** `[watcom10.0a -ox]` **open.** 0x1257b7
  was `MATCH` while its unit was in pieces and is `DIFF` by 2 bytes in the one
  file, with every instruction equal: the padding ahead of the next function's
  jump table follows the lengths of everything before it (section 2). *Rule: a
  match can depend on how the unit is cut. Merge anyway, and record which
  matches the merge lost and why.* *(record)*: `MATCH` at `435f777`, with the
  object's leading data supplied by a placeholder (section 2); which change
  settled it was not recorded.
- **A body fix that cost a match elsewhere.** `[watcom10.0a -ox]`
  **reverted** *(record)*. A second code segment for 0x121069 and 0x121194, with
  one local for a subtraction operand and one for a swap, matched both and lost
  the previously matching 0x1213e0. All three rewrites were undone.
  **superseded:** with no second segment, a `while` in 0x121069 and the swap
  form of section 4 in 0x121194 make both `MATCH` in the cut copy
  (*measured*); in the committed file they are `DIFF`.
- **Matched with a wrong prototype.** `[watcom10.0a -oax]` **superseded.**
  0x112a53 matched while its C did not show that it passes its first argument on
  to its tail call: under the register convention the value is already in EAX.
  The byte comparison cannot see it. *Rule: after a match, check every call's
  and the function's own parameters against what callers load.*
- **A decompiler's reading that was wrong behaviour.** `[watcom10.0a -oax]`
  **superseded.** 0x113d25 was committed as a string length. It counts up to its
  argument and reads no memory. The corrected loop (`for (n = 0; n < limit;
  n++) ;`) matches.
- **A one-byte jump difference that was a behaviour error.** `[watcom10.0a
  -ox]` **held** *(record)*. Once the rest of 0x12ec91 agreed, the judge showed
  1 byte, in a jump. It was not a distance: the test for a worm just beyond the
  radius stood inside the test for one within it. *Rule: read a small
  difference against the original's behaviour before calling it a distance.*
- **A better score that was no match.** `[watcom10.0a -ox]` **reverted**
  *(record)*. A search over loop forms, declaration orders and swaps of
  adjacent assignments scored 0x114847 nearer by reordering stores whose source
  order the original's bytes already showed. Later, 60 of 128 operand forms
  stopped its tail merge and gave 87 matches across its unit, but each changed
  the function's own loads; none was kept. *Rule: a search's score is a lead;
  a form that changes what the original shows is wrong however many matches it
  buys elsewhere.*
- **Figures from a rewriter that broke the program.** **reverted**
  *(record)*. A mechanical rewrite that turned `g += 2;` into two statements
  through a local put both under an `if` without braces, so the store became
  unconditional. Its figure for 0x134f12 (72 differing instructions) and a
  joint search from it (55, 53) were wrong: braced, the form is 436. The same
  fault had moved figures of 0x133007 and 0x133f4e (149 and 45, braced 147 and
  46). *Rule: a rewriter that turns one statement into several adds braces;
  recompute every figure that came from one that did not.*
- **A normaliser that masked only long displacements.** **superseded**
  *(record)*. An instruction diff masked displacements of four hex digits or
  more, so fields of the game state below 0x1000 counted as differing: 0x11994a
  read 125 differing instructions where 82 differ with every non-stack
  displacement masked. *Rule: mask every displacement that layout or the
  linker sets before ranking functions by their gap.*
- **A dependency measured once.** `[watcom10.0a -ox]` **superseded**
  *(record)*. 0x114847 and 0x12a0c2 were compiled apart (declared only in
  their files, a lever the user approved) because that gained 14 matches and
  1. After later matches both went back into their files, and no match was lost
  either way. *Rule: re-measure a dependency after matches near it, and undo a
  lever once nothing needs it.*

## 2. Method

### The judge

The judge compiles one unit with its flags and compares each function with the
image at its address. It masks the linker's fields and then checks that each one
names what the original's names. Its verdicts: `MATCH` (bytes, length and
references all agree); `UNVERIFIED` (a reference could not be checked: a field
that is not 4 bytes, a symbol with no known address, or a routine the code map
lacks); `LENGTH` (equal as far as ours goes, but not the original's length);
`DIFF`; `ERROR` (did not compile, or inline assembly or `#pragma aux` code bytes
in the source). Worms' judge is `tools/bytematch.py` in its repository.

- **Compare per function, trim padding, compare lengths.** `[watcom10.0a -oax,
  -ox]` **held.** The original puts no padding between some small functions
  where every flag set tried that gives their bytes aligns the next one
  (0x11041d to 0x110456; **open** *(record)*). Compare each function alone and
  accept only recognised filler (`lea eax,[eax+0]` of several widths, `mov
  eax,eax`, `nop`, zeros) after it.
- **A jump into another function counted by where it lands.** `[watcom10.0a
  -ox, -oax]` **held** *(record)*. A jump into another function's middle (not
  its start, not an identical epilogue) has the original's distance only when
  every function in between has the original's length, so it waits on all of
  them. Worms' judge (`shared_jumps`) accepts such a jump whose distance
  differs when it lands at the original's offset inside the same function as
  the original's, under two conditions: **the function it lands in must be
  `MATCH`**, and the match is **listed apart**. Each result names those
  functions in `relies_on`; `require_targets` then demotes to `DIFF`, repeating
  until nothing changes, every `MATCH` that relies on a function that is not
  `MATCH`. A call must reach a function's start. Measured in a scratch copy of
  the judge first: 14 more `MATCH`, every jump so passed landing in a `MATCH`
  function but one. The change to the judge was the user's decision; at
  `435f777` 12 matches rely on it.
- **Every cross-function jump must reach the same code.** **held**
  *(record)*. A distance compared byte for byte can agree while the jump
  reaches other code: the lengths in between can cancel, as 0x12261c's +20 and
  0x122aa6's -20 did. A check (`wrong_reach`) that each jump into another
  function reaches the same function at the same offset, or the same tail
  (equal bytes to its end, at most 32, its last jump reaching the same code in
  turn), changed no status when added, and needs the tail rule: 0x12334b's jump
  reaches a tail 16 bytes earlier in ours because the function holding it is
  16 bytes short.
- **Jump tables entry by entry, inside the function.** **held** *(record)*.
  Each entry is compared as a target in the using function. An entry that
  jumps into another function is refused, so 0x138ecc, whose entry 0 reaches
  another function's end at the original's offset, cannot be `MATCH`. A judge
  that took such an entry as `shared_jumps` takes jumps read it `UNVERIFIED`
  (its 30-word value table unchecked); not applied, a change to the judge being
  the user's decision.
- **A constant the compiler made, checked by value.** `[watcom10.0a -ox]`
  **held** *(record)*. A floating constant read by an x87 instruction has a
  fixup to a compiler-made symbol with no address in the names file; compare
  the bytes it points at instead (0x12dc2b, 712 bytes, matches so).
- **An object's leading data, supplied without its content.** `[watcom10.0a
  -ox]` **held** *(record)*, a lever the user approved (section 9). Where an
  object begins with the initial values of automatic arrays (game text, not to
  be put in the source), the layout of every later function and jump table is
  off by their length modulo 4. Worms' judge (`LEADS`) compiles such a unit a
  second time with an appended function whose automatic `char[N]` is
  initialised to `{ 1 }`, N the data's length, and compares that object. It
  refuses the unit unless the placeholder function is the segment's last, the
  first N bytes of code are the placeholder's values, nothing of the unit
  refers to it or is reached by it, and every function and jump table is,
  instruction by instruction with each target as function and offset, what it
  is without the placeholder. Over every unit it changed only the 23 functions
  of the one file it applies to (655 to 678 `MATCH`).

### Comparer traps: differences that are not the source

- **A routine the code map does not list.** **held.** Nothing calls it by
  address (it is run into, reached by one jump, or dead), so its bytes count
  into the routine before it, which then shows the wrong length. The sign is a
  prologue after a `ret` or `jmp` inside one span (`push ebx; push ecx`, `push
  esi`). List such starts in the judge (0x110e85, 0x111ea0, 0x11eae5, 0x120417,
  0x12043c, 0x1222e1 among them). It also fakes ties between translation units
  (section 8).
- **A jump table counted into the function before it.** **held.** Tables lie
  before the function that uses them. Cut each from the preceding span and
  compare its entries from the using function.
- **A jump table the code map misses.** **held.** One indexed through a scaled
  register is not followed by recursive descent. Name its address and entry
  count to the judge (0x123755 and 0x124011 matched once their tables, at
  0x123fe9 and 0x123ffd, were named).
- **Two jump tables end to end.** **held.** Ours then looks "longer than N
  entries". Accept it only where the same function also uses the second table at
  the original's following address.
- **Data in the code object.** **held.** Initial values of automatic arrays sit
  among the code (section 8). Tell the judge their extent, or they count into
  the routine before them.
- **A call of a function in the same file.** **held.** The compiler may resolve
  it itself, leaving no linker field, so the distance is compared as raw bytes
  and differs whenever anything in between has another length. Mask it only when
  both calls reach the start of the same function by address.
- **A jump into another function's tail.** **held.** Its distance is right only
  when everything in between has the original's length. Mask it only when both
  jumps reach the same function and what runs from the target to the `ret` is
  identical (`pop`, `add`, `mov`, `lea`, `leave`, `xor`, `ret`).
- **A shared tail that contains a call, or ends in a jump.** **open.** The mask
  above does not accept it: the function matches only if the layout reproduces
  the original's distance byte for byte (0x11a5bc does, and was also checked by
  hand). 0x124cac reaches a tail that ends in its own jump: it was `DIFF` by 1
  byte in a file of its own and is `MATCH` in its unit's one file.
  *(record)*: such a jump now counts when it lands at the original's offset in
  a function that is `MATCH` (*The judge*), with the match listed apart.
- **Padding ahead of the next function's jump table.** `[watcom10.0a -ox]`
  **open.** A table is aligned from the start of the object's code, so the
  padding before it depends on every earlier length. 0x1257b7 has all its
  instructions equal and is `DIFF`: ours pads 3 bytes where the original pads
  2, and the judge's filler trim keeps 2 of the 3 as the function's. *Measured*,
  it is `MATCH` in a copy of the file with eight later functions reduced to
  declarations. The source of 0x1257b7 is not what is wrong.
- **A large `DIFF` that is only jumps.** `[watcom10.0a -ox]` **held.** When
  another copy of a tail is kept, jumps change between short and long forms and
  every later byte shifts: 0x121194 shows 122 differing bytes and 0x126423 29,
  and both are `MATCH` where the right copy is kept (*measured*, below). Compare
  instructions before ranking misses by byte count.
- **A one or two byte `DIFF`.** *Measured:* 36 of Worms' 157 `DIFF`s differ in
  1 or 2 bytes. The source comments put these down to a final or shared jump
  into a function that does not match yet, or to another copy of the shared
  tail. Check with `--diff` before touching the source. A small difference can
  also be a behaviour error (section 1).
- **Comparing each jump's (function, offset).** `[watcom10.0a -ox]` **held**
  *(record)*. For every jump that leaves its function, compare the function and
  offset it reaches in ours and in the original: that tells a distance-only
  difference from a wrong owner of shared code, which a byte diff does not
  (in one file it showed that one function kept a last call the original keeps
  in another, and that one function's five jumps reached the wrong epilogue).
- **Length chains.** `[watcom10.0a -ox]` **held** *(record)*. List, for each
  `DIFF` that differs only in jumps into other functions, the wrong lengths in
  between, from each function's start in ours against the original's. It
  shows which few functions hold many (one function's frame held two others;
  one function 16 bytes short held another).

### Experiments

- **Join a unit's files in a scratch copy.** `[watcom10.0a -ox]` **held.** Where
  one translation unit is still split over files, concatenate them (flags from
  the first) so their jumps can meet. *Measured* on an earlier tree, where one
  unit was in four files: adding the third turned 18 functions into `MATCH`,
  most of them 1-byte jump misses, and adding the fourth gained one more and
  lost 0x125edd. The files are now one, which also holds a little more of the
  unit: there 4 of the 18 are `MATCH` and 14 are `DIFF` again, and 0x125edd
  matches, which it does only with 0x125fa7, the function that jumps to its
  tail, in the file. A result holds for exactly the text compiled.
- **Judge in a cut copy.** `[watcom10.0a -ox]` **held.** To see whether a
  function is right but for which copy of a shared tail the file keeps, cut the
  scratch file where it still keeps the original's copy, or reduce the later
  functions that move it to declarations. *Measured:* cut after 0x12460d,
  0x1205b1, 0x120bd1, 0x121069, 0x121194, 0x12145d, 0x121df5, 0x121fb1,
  0x122366, 0x12460d and 0x124499 are `MATCH` and no match is lost. Adding
  0x124711 alone after the cut moves the copy and the first eight go back to
  `DIFF`. The whole file with 0x124711, 0x12494c, 0x124986, 0x124cac,
  0x12503f, 0x125572, 0x12577d and 0x125f35 reduced to declarations matches
  those too, with 0x124808, 0x124aec, 0x124bba, 0x124dea and 0x1257b7, and
  loses 0x125fa7. **None of this counts**: in the committed tree they are kept,
  not matched.
- **Append a later unit's function to the cut.** `[watcom10.0a -ox]` **held.**
  A function in a file not yet joined can be checked the same way: append its
  file's text to the cut copy, **ending at that function**. *Measured:* 0x126423
  (864 bytes) and 0x1263bd are `MATCH` with their file appended only as far as
  0x126423; with the whole file appended, 0x126423 differs in 29 bytes and
  0x1263bd in 2. 0x126cee, 0x126d38 and 0x126def are `MATCH` with their whole
  file appended to the cut, which loses 0x126bac.
- **Compare status sets, not totals.** **held.** Run the judge over every unit
  before and after any change to a unit, a shared header or a flag, and list the
  addresses gained, lost and changed. A header or a later function can change
  an earlier function's bytes (section 7).
- **Experiment on a copy.** Sweeps and joins go in a scratch copy of the
  sources and tools, never in a tree another agent is editing.
- **A cut-down unit.** `[watcom10.0a -ox, -oax]` **held** *(record)*. The
  unit's text with every function body removed but the one being matched
  compiles in milliseconds, and a function that shares no tail judges the same
  there as in the whole file; shared tails then show as an own epilogue, so
  compare instructions up to it. Every later search here ran in cut-down units
  and judged its best forms in the whole file.
- **One `DIFF` function compiled apart.** `[watcom10.0a -ox]` **held**
  *(record)*. Each `DIFF` function in turn reduced to a declaration in a
  scratch copy shows which matches it holds: in one file 0x12a0c2 gained one
  and lost nothing; in another 0x12261c gained four but lost the 23 whose jumps
  cross it. Keeping a function apart in the committed tree is a lever
  (section 9).
- **A stand-in for an unmatched function.** `[watcom10.0a -ox]` **held**
  *(record)*. Where a function differs only in keeping an epilogue that belongs
  to an unmatched earlier one, a scratch stand-in for that one ending in the
  same epilogue shows whether the rest is right: 0x131677 read `MATCH` so, and
  matched when 0x12f62b did. A placeholder for a routine with no C did the same
  for 13 functions jumping into its exit; the routine later got C and all 13
  still match.
- **Every function, structurally.** `[watcom10.0a -ox]` **held** *(record)*.
  With fixups resolved to the original's addresses, compare call targets in
  order, globals read and written with widths, field offsets, immediates,
  comparisons by kind, constant stores and arguments, and backward branches.
  Calibrated on the 733 `MATCH` functions (one report, a jump the judge
  checks), it found no behaviour error in 89 `DIFF`s. Planted errors showed its
  reach: a removed call 61 of 61, a number raised by one 81 of 89, `<` for
  `<=` 35 of 52. A value-flow comparison (symbolic evaluation over blocks,
  values canonicalised) caught a local read in place of another 168 of 181 and
  exchanged arguments 122 of 128, and found one form (0x1140ee, section 4). A
  clean report is not proof of correct behaviour.

### Reading the compiler's decisions

`[watcom10.0a -ox, -oax]` **held** *(record)*. Worms runs 10.0a's Windows
compiler natively through its own PE loader, so `gdb` can stop the code
generator. Open Watcom's code generator descends from it and names the
functions; 10.0a differs in places (section 11). The method:

1. Find the decision in Open Watcom's source, then its address in the
   compiler's binary. **Addresses below are of the 10.0a `WCC386.EXE` Worms
   used, as loaded there**; another build has others.
2. Break there in a cut-down unit, read the inputs (the list being sorted, the
   candidates, the rover), force one result, let it compile, judge.
3. Search the forced decisions greedily: each round every single alternative,
   keep the best, stop when nothing improves; then remove forced results one by
   one while the code stays the same, to get the smallest set.
4. Read each forced decision as a property of the source (one riscified
   instruction more before a point; which of two equal values sorts first; an
   operand side with more nodes), then search the source forms that have it.
   A forced set is a diagnosis, never a form: nothing forced is committed.

Decisions forced so far, with the build's addresses where they were recorded:

- `TNBinary` (which operand of a binary node is generated first).
- The conflict list's order after `SortList`, and `GiveBestReg`'s choice among
  candidates of equal savings (a tie).
- `FindRegister` (0xc062a95; it stores the rover at 0xc062b1b, the rovers for
  32, 8 and 16 bits at 0xc08077c, 0xc080780 and 0xc080784). Forced in two
  modes: **restored**, the rover put back after the forced result so that
  later results keep theirs (one instruction's register alone); **follow**, the
  rover left at the forced register so that every later result follows it
  (one riscified instruction more, fewer, or moved, in the walk).
- `ScheduleIns`'s pick from the ready list.
- `ComTail` (0xc067a3a), `ComCode` (0xc067b6d), `TraceCommon` (0xc067c73);
  `FoldIntoIndex` (0xc06c61e, `SIBPossibleIndex` returning at 0xc06c6c4);
  `CompressIns` (0xc062e82; the riscified flag is bit 0x40 of the byte at
  offset 0x40 of an instruction); `DoesSomething` (0xc04aaf1) and `DoNothing`
  (0xc04aadc); `Score`, called between 0xc043a02 and 0xc043a07.
- **Joint search**: a `FindRegister` result in follow mode, a `GiveBestReg`
  tie and a `TNBinary` order, all three kinds each round.

What it gave: matches found by reading a forced set back into source include
0x11870d, 0x11862a, 0x111c5c, 0x13a207, 0x13c6e0, 0x1140ee, 0x11994a
(restored mode read as a store order), 0x116c1f and 0x116c8f (scheduler),
0x139997, 0x13a594, 0x12261c and 0x133793 (sections 4 and 11). Forced sets
that equal the original but have no natural source found: 0x133b27 (one
`TNBinary` order), 0x128258 (one order and one tie), 0x13d8f9 (a base on two
stores; matched later through an approved `volatile`, section 9), 0x115e1e,
0x126256, 0x13ea65 and 0x11dddb (rover steps; matched later through approved
forms, section 9). Over every `DIFF` function, single `TNBinary` decisions
reached `MATCH` only for 0x133b27, restored rover results reached the
instruction floor only for 0x11994a, and ties alone reached none.
0x114847's remaining difference, an index scaled once, is none of the three
kinds (section 11, *Index folding*).

### Mechanical sweeps

`[watcom10.0a -ox]` (the `-oax` unit's functions in their flags), *(record)*.
Each generator rewrites every `DIFF` function in its cut-down unit, singly,
then pairs or a beam, and the best forms are judged in the whole file. Every
generated form must keep the program's meaning; a gain that needs a form the
rules forbid is recorded and not kept.

| sweep | found |
|---|---|
| each `for` initialiser hoisted ahead of its loop (`i = 0; for (; ...)`), alone and combined, `while` as a third choice | 0x118413, 0x118a3e, 0x11f765, 0x118ac6 (with a declaration order); later sweeps of every loop-form combination found nothing more |
| `for`/`while` choices, declaration orders and adjacent swaps of assignments, scored by instructions then bytes, compiles in parallel | nine matches or matching bodies in one file, three outright in another; one false lead (section 1) |
| every order of each run of simple assignments (up to 600 a run), repeated on the best | 0x11dbf1 |
| two constant stores, each at every place in its run (n² orders) | 0x113635's body (it matched once its shared epilogue was back) |
| each local renamed to an earlier local or parameter of its type (1384 variants) | 0x1121b2 (a parameter reused); in pairs, nothing |
| original's code scanned for a parameter copied into a register overwritten before any read | 0x116122, 0x11614b, 0x116b3b (section 4) |
| single edits and pairs: initialisers hoisted, `int` as `long`, a line `unsigned`, adjacent names swapped (about 9800 forms) | 0x13daf9 |
| spellings: commutative swaps, chains reordered, mirrored comparisons, `!= 0` forms, compound against full assignments, splits, merged assignments, arms swapped with the test negated, shifts for powers of two, constants moved by one, ternary against `if` (about 2900 alone, chains, pairs in 45 functions) | 0x11e490 |
| expression operands swapped and comparisons mirrored (989 sites; 916 change nothing) | nothing |
| every order of the first declaration line; locals one a line, climbed | nothing |
| each call's integer arguments read into `int` locals ahead of the call, then declaration orders | 0x11e77f |
| reads of globals and arguments into `int` locals, single-use locals inlined, repeated subexpressions named, loop forms | 0x11099e, 0x11f2dd |
| one local per live range | nothing (one function 256 to 47 instructions) |
| compound assignments split or merged | nothing (0x133793 by a later targeted search) |
| tails pushed into arms and hoisted out (387) | nothing; the nearer ones duplicate statements |
| declarations moved into inner blocks | nothing |
| block order: arms exchanged under inverted tests, `else` added or removed, early returns nested, loops as `for (;;)` with `break` (beam three deep) | nothing |
| hoists and inlines of repeated side-effect-free subexpressions (beam three deep; calibrated: it re-found most of a known match) | nothing: a new local read once adds a temporary, which moves the rover (section 11) |
| a local read on a path that does not set it, listed with clang's `-Wsometimes-uninitialized` (Watcom has no such warning); each assignment of a local deleted (501) | nothing; every listed read was what the original reads |
| 89 flag sets, one change each (section 11) | nothing |
| 29 headers, extra declarations, orders of the extern declarations | nothing, not one byte (section 11) |
| negated comparisons and switch cases split, once the user allowed them | nothing beyond the functions already found |
| a repeated identical store, once allowed | nothing beyond 0x115e1e |
| each `g op= e;` of a global through a fresh local | nothing |
| `SOLID` (the cell-test macro): 432 definitions for all callers; 56 spellings per call | nothing; five outcomes for the 432, 120 identical to the committed bytes |

The sweeps that found nothing still ranked what was left: the nearest forms
of the unsolved functions are in section 10. Gains came from generators built
after reading what the original does at the difference; blind generators over
everything found almost nothing once the first rounds were done.

### Traps in running the work

- **A wait loop that waits on itself.** **held** *(record: from the project's
  sessions, not its documents)*. `until ! pgrep -f NAME; do sleep 10; done`
  run through a shell never ends: the shell's own command line contains NAME,
  so `pgrep -f` finds it. Wait on a PID (`while kill -0 PID`), or use a
  pattern that the waiting command line does not contain (`pgrep -f '[N]AME'`).
- **A search that took the machine.** **held** *(record)*. One matcher's
  search took about 22 GB of RAM and 26 GB of swap on a 31 GB, 12-core machine
  its user was working on; the brief limited workers and time but not memory.
  Run every search under a memory cap
  (`systemd-run --user --scope -q -p MemoryMax=6G -p MemorySwapMax=0 CMD` on
  systemd), cap the candidates before building them, run one search at a time,
  and set a worker limit for all agents together (Worms used 6). Put this in
  every brief that allows a search.
- **Agents in one working tree.** **held** *(record: from the project's
  sessions)*. Two matchers ran side by side on disjoint units in one tree. A
  `git checkout`, `restore` or `stash` of a file there throws away the other
  agent's uncommitted work. Matchers run no git at all; the shared files
  (types header, names file, findings) are edited only by small exact
  replacements; experiments go in copies.
- **A rewriter's braces and a normaliser's mask.** Section 1: a statement
  split under an unbraced `if` changed behaviour and its figures; masking only
  long displacements overstated every gap.
- **Stale comments.** **held** *(record)*. Matches arrive without their
  function being edited: 0x12feca and 0x130989 matched when 0x12a0c2 did,
  0x138bee when 0x1383eb did, 0x131677 when 0x12f62b did, through the jump
  rule or a moved tail. Their comments then still say what differs. When the
  judge's status set changes, list every function that newly matches and
  recheck its comments and those of the functions that jump into it; project
  documents that name a dependency go stale the same way (one named a jump's
  target as the wrong function).

## 3. Control flow and block layout

### Conditions and arms

- **The arms of an `if` are laid out in order.** `[watcom10.0a -oax]`
  **held.** The arm the original falls into is the first one; invert the
  condition to swap them (0x1152d1: `== 0` as the condition).
- **Sign and zero branches reversed together.** `[watcom10.0a -oax]` **held.**
  Writing `if (d == 0) v = 0; else v = a / d;` then `if (v <= 0) {...} else
  {...}` reproduced the layout, jumps to a shared epilogue included (0x1125a1;
  0x111dc5 and 0x1123b8 match in the same layout).
- **Operand order of a comparison sets load and compare order.** `[watcom10.0a
  -oax]` **held.** `a != b` with the original's first load first (0x113b27).
- **`>= N+1` and `> N` compile differently.** `[watcom10.0a -oax]` **held.**
  `cmp eax,0x801; jl` is `>= 0x801`; `cmp eax,0x800; jle` is `> 0x800`
  (0x11941c).
  `[watcom10.0a -ox]` **kept, not matched**: same for `>= 69` (`cmp 0x45; jl`)
  against `> 68` (0x122701, 5 bytes, jumps).
- **Two branches on one `cmp` with a store between them.** `[watcom10.0a -ox]`
  **held.** `jle ...; mov [mem],reg; jle ...` is the same test twice in the
  source, around a store that changes nothing it reads: `elapsed = now - last;
  if (elapsed > 35) last = now; if (elapsed > 35) {...}` (0x122b48). One `if`
  gives one branch.
- **A `cmp edx,edx` left over.** `[watcom10.0a -oax]` **held.** `if (a != b ||
  (a == b && c))`: the redundant second test is in the source; without it the
  compare is not there (0x11ef72).
- **"Do nothing" written as one negated `or`.** `[watcom10.0a -ox]` **held.**
  `if (!(a || b || c)) f();` with compound cases, or `if`/`else if` with empty
  arms. `!a && !b && !c` of the same cases computes each into a value and tests
  it again: 454 bytes against the original's 411 (0x126a11).
- **A call in both arms is not one call after the `if`.** `[watcom10.0a -oax]`
  **held (match).** The compiler merges them itself: one arm builds the argument
  in its register and jumps to the shared call (0x110b94).
- **A value computed ahead of a test only one arm needs.** `[watcom10.0a -ox]`
  **held.** Set a local before the `if` and write the call in each arm. A
  conditional expression, a reassigned local and two calls without the local did
  not do it (0x122519).
- **Sparse `switch`.** `[watcom10.0a -oax]` **kept, not matched** *(record)*.
  The cases lie in source order, so the order of the code gives it (0x11994a:
  2253 bytes against 2257). `[watcom10.0a -ox]` **held** *(record)*: 0x11994a
  matches, with two cases' last stores made to differ by reading a value once
  into a local (section 4) and its constant stores in the rover's order
  (section 11).

The rest of this subsection is `[watcom10.0a -ox]` *(record)* unless tagged.

- **Two early returns are two `if`s.** **held.** `if (x < 8) return 0; if (x >
  952) return 0;` gives a return block of its own where one `if` with `||`
  puts the block elsewhere (0x135d42); a chain whose later tests jump back to
  the first's `return 1` is separate `if (...) return 1;`s (0x137585,
  0x137600, 0x13770f); the second of two `if (...) return 0;` can jump straight
  to the epilogue, EAX being 0 already (0x12789e). `if (y != 0) return 0;
  return 1;` keeps its order where `return y == 0;` does not (0x135ce5).
- **A `return 0;` written in the arm.** **held.** A second `return 0` block
  (`xor eax,eax` after a store) is a `return 0;` in that arm; falling through
  to the last one gives a block fewer (0x1370f4, 0x137c20). In 0x1383eb a
  `return 0;` ahead of the walk keeps the branch's own store from merging into
  the walk's (`ComCode`, section 11).
- **`if`/`else` against `?:`.** **held.** The same call in both arms with an
  argument 1 or 0 is not the call with `flag ? 1 : 0`, which gives `setne`
  (0x13a728, 0x13a813). `step = a > b ? -8 : 8;` keeps the result in a register
  the function must save; the `if`/`else` does not (0x110010). A remainder by
  one of two constants is two `%` in the arms, not `%` by a ternary (0x1103a0).
  A pointer chosen by a test and then offset is two stores in an `if`/`else`
  (0x11fd16).
- **`&` of two comparisons.** **held.** `setl bl; ...; setne bl; test ecx,ebx`
  for a loop's two tests is a source `&`; `&&` branches (0x13a1c7, 0x13a2a0).
- **`if`/`else if` against `switch`.** **held.** Over one global, `if (v == 2)
  ... else if (v == 3)` gives `cmp; jne` twice, a `switch` `jb`/`jbe`/`je`
  (0x129e1b, 0x129e61). A tree with `jb`/`jbe` on a signed `int` is an ordinary
  `switch`, bodies in case order (0x135aa3, 0x137437).
- **A sparse `switch` with a scan.** **kept, not matched.** 30 cases up to 960
  compile from a plain `switch` to `dec`, `repne scasw` over the values less 1
  (words ahead of the function) and a jump through 31 dwords: the original's
  length (0x138ecc; the judge refuses one of its entries, section 2).
- **`case 8:` beside `default:`.** **kept, not matched.** A `switch` over 5 to 8
  whose 8 does what `default` does is a jump table only with `case 8:`
  written; without it, a tree. Multi-character constants (`'ODD'`) give the
  original's tree (0x13cd7d).
- **A value every case stores and the function returns.** **held.** The store
  in each case before its `break` and one `return v;` after the `switch` (no
  `default`): the compiler merges the identical tails, and `v = 0` stays one
  variable with the cases' values (0x11da8d). With `default: return v;` and one
  store after the `switch`, other registers.
- **An `else` between a test and the rest.** **held.** `if (t) { if (t > now)
  return; } else { set; return; } rest` (0x13d4d3); nested `&&` and two early
  returns do not.
- **The stop of a loop in an `else`.** **held.** `if (more && a != b) { ...;
  n--; } else { break; }` puts the block after the loop ahead of the loop's last
  block in the compiler's list, which is what gives 0x13c6e0's registers
  (section 11, *The riscifier*). `{ ...; continue; } break;` is the same.
- **A tail call by a conditional jump.** **held.** A `jne` to another function
  as the last act is a tail call that needs the callee in the same file
  (0x13b093).
- **A comparison used as a value.** `cmp; setg al; and eax,0xff; je` where
  plain C jumps on the compare came, in 0x12b335, only from a negated
  comparison (`!(x <= k)`): a lever (section 9).

### Loops

Try `while`, `for`, `do` and a `for` with an empty step; they are laid out and
allocated differently. Per shape:

- **`while` stays top-tested where `for` rotates.** `[watcom10.0a -oax]`
  **held.** A separate `while` condition keeps top-tested exits and hoists a
  division constant; the equivalent `for` rotates the loop. `for (;;)` with a
  `break` at the top fixes the layout but not the constant's place (0x113f98).
  `[watcom10.0a -ox]` **held**: 0x121c51 matches with three `while`s; with the
  second or third as a `for`, it differs.
- **`while` with the increment in the body allocates differently from `for`.**
  `[watcom10.0a -ox]` **kept, not matched.** 0x123099 (`for` puts the loop's
  constant in EDI, the original in ECX), 0x1238e2, 0x12460d (second loop); see
  section 1 before counting these.
- **Try the loops in every combination.** `[watcom10.0a -ox]` **kept, not
  matched.** Keeping an index apart from its derived pointers can need `while`
  in several loops at once, with declaration order choosing registers on top.
  0x121069's body agrees with only its outer loop a `while` (`MATCH` in the cut
  copy, *measured*). 0x12334b went from 300 differing bytes to 1, its final
  jump, with the team loop and the second section's four loops as `while` and
  the locals declared `team, i, j, worm, n`.
  **superseded:** the earlier finding that two `while`s left two calls'
  argument registers wrong, so the `for`s should stay.
- **Inner `while` or `for` decides which counter survives.** `[watcom10.0a
  -ox]` **kept, not matched.** In an outer `for`, an inner `while` keeps the
  outer counter and reduces the inner one to an offset and an end; an inner
  `for` or `do` removes the outer counter instead (0x121df5, 4 bytes).
- **A loop around a call with a conditional body.** `[watcom10.0a -ox]`
  **held.** An outer `while` keeps the mask test in EDX and the counter in ECX;
  a `for` brought EBX in, in every local order and mask form tried
  (0x1252b5).
- **Search loop that steps before testing the result.** `[watcom10.0a -ox]`
  **held.** `while (i < N && result) { result = f(i); i++; if (!result) found =
  i - 1; }` (0x124456). The `for` with `found = i` lays out another way.
- **Increment on either side of a call.** `[watcom10.0a -ox]` **held.**
  `f(a[i++]);` and `f(a[i]); i++;` put the increment on opposite sides of the
  call; a `while` keeps the test at the top (0x1220a0).
- **Postincrement fill with an empty step.** `[watcom10.0a -oax]` **held.**
  `for (i = 0; i < n;) a[i++] = ' ';` (0x113137, 0x11319f). See section 6 for
  `__STOSB`: where the form fixes the loop and not the function, the plain loop
  stays.
- **Fill over a cursor and an end pointer.** `[watcom10.0a -oax -bt=dos]`
  **held.** `p = a; end = p + sizeof(a); do *p++ = ' '; while (p != end);`
  (0x116cd4). The counted loop did not match.
- **A signed indexed loop loses its index.** `[watcom10.0a -oax]` **held.**
  `end = x * 4 + 4;` in a local, then `i < end`. Repeating the expression in the
  condition keeps both the index and a pointer (0x118897).
- **Two outer induction variables.** `[watcom10.0a -ox]` **held.** `for (i = 0,
  rec = table; i < 16; rec++, i++)`, the pointer first in the increment.
  Indexing `table[i]` computes the offset in each round (0x12194a).
- **One register stepped by the stride, loop ends on `!= N*stride`.**
  `[watcom10.0a -ox]` **held.** Spell the product `i * 12 + 48` at each use,
  after the loop too: the compiler steps one register by 12, ends on `!= 144`
  and passes it on. A second variable stepped beside `i` keeps both (0x122c34).
- **Base plus offset kept apart before a loop.** `[watcom10.0a -ox]` **held.**
  `src = a; dst = b; src += K; dst += K;` then index from 0: the end is computed
  from the source pointer. `a + K` as the initialiser folds them (0x121c0d).
- **Source pointer set just before the loop that uses it.** `[watcom10.0a
  -oax]` **held.** With two inner loops, assign each derived pointer immediately
  before its loop; assigning both before the first leaves an extra pointer copy
  (0x11250a).
- **Order of the two pointer steps.** `[watcom10.0a -oax]` **held.** In a row
  copy, `dst += 320; src += 320;` and the reverse differ by 3 bytes (0x112872,
  0x1128c0: `dst` first).

The rest of this subsection is `[watcom10.0a -ox]` *(record)* unless tagged.

- **A loop entered by a jump to its test.** **held.** Where the original jumps
  to the test and ours falls into the body, write the initialiser outside the
  `for`: `i = 0; for (; i < N; i++)`. With `for (i = 0; ...)` and a constant
  bound the front end knows the first test passes and drops it; a `while`
  keeps the test at the top instead (0x12d608, 0x118413, 0x118a3e, 0x11f765,
  0x13020c, 0x1357f1, 0x135887, 0x128517, 0x128598, 0x12862b; `-oax` left 4
  bytes in two of them). It also gives frame slots (0x121a9b, 0x119182) and
  lets a hoisting pass run (section 11, *Loops*). A sweep of it over every
  `for` found four matches at once (section 2).
- **...with a `long` counter.** **held.** A loop of 10 entered at its test with
  signed `jl`: the counter is `long`; with `int` ours fell into the body,
  `unsigned` gives the shape with `jb` (0x13d603, 0x13d640; with `k = 0;`
  hoisted besides, 0x13daf9).
- **A top-tested loop with two exits.** **held.** `for (;;)` with a `break` at
  the top (0x128055); both tests in the `for` test at the bottom.
  `while (v > 255) { v >>= 1; e++; }` matches where `for (e = 0; v > 255; e++)`
  jumps into the loop at its test (0x139abc).
- **A call repeated ahead of the loop.** **held.** `x = f(); while (bad(x)) x =
  f();` loads the call's arguments twice; `do` does not (0x128cbe, 781 bytes).
  Likewise `entry = readdir(dir); while (entry) { ...; entry = readdir(dir); }`
  (0x13b326), not `while ((entry = readdir(dir)) != 0)`.
- **A loop entered at its body with the test at the end.** **held.** A
  `do`/`while` (0x116b3b); the `for` gave a jump to the test.
  `while (i != 0) { i--; ... }` keeps the test at the top (0x12a5b3).
- **A byte offset stepped by 4, ending `jl`.** **held.** `for (i = 0; i <
  0x100; i += 4) *(uint32_t *)(keys + i) = 0;`; a dword index scaled by the
  compiler ends `jne` (0x13d17a, 0x127cb1, 0x13f3e3).
- **Plain indexes before pointer locals.** **held.** Pointers and second
  counters that a loop seems to step are often the compiler's: with `dst[i]`,
  `src[i]` and the whole address in a call's argument (`base + n / 3 * 3840 + n
  % 3 * 100 + i * 5`), its induction variables, slots and frame come out
  (0x128183, 0x12808b, 0x11129c, 0x11147f, 0x11158f). Where the original does
  step a pointer of its own, a stepped local gives it (0x139997, 0x131aa2).
- **A counter replaced by a coordinate.** **held.** A loop that multiplies the
  row every round (`imul reg, y, 0x3c0`) is a counter loop with the coordinates
  set from it in the body, `py = y + i; px = x + i; found = SOLID(px, py);`:
  the optimiser replaces the counter by `py` and does not reduce the product.
  Which coordinate replaces it follows the order of the two statements
  (0x13262c, 0x11ba43, 0x1197ed; section 11, *Loops*). A loop on `y` itself
  steps `y * 960` instead.
- **Which loops share an index.** **held.** Registers in loops far apart
  follow which loops reuse one counter: try every assignment of loops to the
  `int` locals (0x13f3e3, 4096 assignments; 0x13efe5; 0x11158f and 0x11147f
  with one counter for all their inner loops).
- **A finding arm that leaves.** **held.** Where the original's arm jumps past
  the test after the loop, the arm returns (`f(); restore; return;`) instead of
  `break` (0x114662).
- **A loop tested on a screen column.** **held.** `n = page * 12; x = 16; while
  (x < 304) { ...; n++; x += 24; }` gives the index beside the column and `jl`
  on the column (0x114a32).
- **A pointer advanced in its arm.** **held.** `glyph += -y * 320;` then the
  call computes the offset before the call's other arguments; in the argument
  it comes after (0x1276dd).

### Calls in tail position

- **A tail call to the next function runs on into it.** `[watcom10.0a -oax]`
  **held.** Write it as a call; no `jmp` is emitted (0x11632f).
- **A backward `jmp short` after a call.** `[watcom10.0a -oax]` **held.** Where
  Watcom folds a tail call into fall-through it moves the callee behind the
  caller, so what else the file holds decides the result: define the callee
  earlier in the file. No flag is needed (0x120435; with another caller of the
  same callee earlier in the file, the callee was placed after 0x120435 and only
  the `call` remained).
  **superseded** *(record)*: an earlier note offered `-oc` or a second code
  segment; neither gives the original's `call; jmp short`.
- **A function lying in two pieces.** `[watcom10.0a -ox]` **held.** The run-on
  moves the callee's code from its entry to its first unconditional jump behind
  the caller; the rest stays where the source has the function. So place the
  function in the source where the *remaining* piece lies (0x1222e1: its entry
  follows 0x122299, its other arm and end are far earlier).

## 4. Variables, loads and stores

### Locals

- **A global kept live across a call.** `[watcom10.0a -oax]` **kept, not
  matched.** A local caching a global for two tests with a call between brought
  0x112e3c from 187 bytes to a handful (7 at the committed tree).
  **reverted** elsewhere: caching removed 12 bytes of 0x1140ee but chose EDX
  where the original has ESI, and in 0x113896 changed the final value's register
  without fixing the loop (about 50 to 28 bytes); both direct forms stay
  *(record)*.
- **A temporary that survives an intervening store.** `[watcom10.0a -ox]`
  **held.** `t = a; b = x; c = t;` keeps `t` in EDX, saved and restored. Storing
  `b` first loses the temporary and the copy goes through EAX (0x1204e4).
- **One temporary reused for global-to-global copies.** `[watcom10.0a -oax]`
  **held.** `value = g1; h1 = value; value = g2; h2 = value; ...` selects EAX
  and its short absolute forms; direct assignments used EDX and added 16 bytes
  (0x11686a).
- **A result local apart from the parameter.** `[watcom10.0a -oax]` **held.**
  Separate `column` and `result` locals preserve the input register and the
  division and subtraction order; reusing the parameter keeps its quotient in
  EBX (0x1183b9).
- **A returned value set before the stores that follow it.** `[watcom10.0a
  -oax]` **held.** Compute it into a local first. Which of two constant stores
  gets the zero register shows their order (0x11d980).
- **An index loaded early is the later return value.** `[watcom10.0a -oax]`
  **held.** `n = rec.field; x = table[n].y; ... return n;` puts `n` in ESI
  (0x11d67a).
- **A limit held in a register all through.** `[watcom10.0a -ox]` **kept, not
  matched.** One local set once and used in both tests, with the key as
  `uint8_t`: 4 bytes of jumps. A literal and an `int` key differ by 109
  *(record)* (0x124499).
- **A remainder in its own `int`.** `[watcom10.0a -ox]` **held.** `digit = v %
  10; dst[w--] = digit + '0';` gives `idiv; add dl,0x30`; `v % 10 + '0'` in the
  store adds in EDX and takes other registers (0x121013).
- **A quotient fed to a second quotient and remainder is three variables.**
  `[watcom10.0a -ox]` **held.** `total = x / 50; minutes = total / 60; seconds
  = total % 60;`. Reusing `seconds` for the total changes the registers
  (0x124cac; its twin 0x124bba differs only in its end, 2 bytes).
- **An index known to be 0, still computed.** `[watcom10.0a -ox]` **held.**
  `dec eax; jne` then `a[eax*4]` is `line = n - 1; if (line == 0 &&
  f(a[line]))`. With `n == 1` and `a[0]`, ours saves other registers
  (0x126141).
- **`%=` against `x = x % n`.** `[watcom10.0a -ox]` **kept, not matched.** On
  a global reached through a pointer, the two differ in the registers that
  follow. With `*p %= 8`, 0x126423 differs in 29 bytes, all jumps, against 330
  *(record)*; it is *measured* `MATCH` appended to the cut copy (section 2).
- **The two forms of a swap.** `[watcom10.0a -ox]` **kept, not matched.** The
  original's loads show which element the temporary takes; `swap = a[i];`
  first makes all of 0x121194's instructions agree (`MATCH` in the cut copy,
  *measured*; 122 bytes in the committed file, from its jumps).
- **A short-lived local that makes the compiler spill an offset.**
  `[watcom10.0a -oax]` **reverted** *(record)*. In 0x11e77f a local for one
  record field gave the original's frame size, EDI/EBP roles and a saved record
  offset (492 to 140 bytes), but not the expression schedules; the direct form
  stays. **superseded** *(record)*: 0x11e77f matches with the first call's two
  computed arguments in locals set in order ahead of it, and a declaration
  order (69 differing instructions to 25, then 0).

The rest of this subsection is `[watcom10.0a -ox]` *(record)* unless tagged.

- **Arguments in locals set ahead of the call.** **held.** Where the original
  computes a call's arguments in an order of its own, or ahead of a load that
  stands between, they were locals: 0x11e77f, 0x11f2dd (`x`, `y`,
  `direction`), 0x131533 (`sx / 4`, `sy / 4`, pushed the other way),
  0x13fe80. A sweep of it found 0x11e77f; elsewhere it added a temporary and
  moved registers further off.
- **Split a computation into compound steps.** **held.** `v = a; v op= b;`
  where one expression puts the operand in another register: `a = field; a -=
  x / 50;` (0x1401ba), `v = a / 512; v -= 6;` (0x1339da),
  `distance = dx * dx; distance += dy * dy;` (0x12f20d, 0x119182; the original
  adds into the register it compares), `dx *= dx; dx += dy * dy;` (0x13131b),
  `dy <<= 9; dy /= abs(dx);` (0x133793, found among 2560 combinations; the
  extra temporaries also set its frame slots, section 11), `y -= 6; ... y +=
  21;` (0x11162c), `x = (x + 112) << 9;` in each arm for an operation after both
  (0x12b62c).
- **A parameter or a dead variable reused.** **held.** `rate = full * (rate *
  2) / 100;` where a `step` local keeps other registers (0x1121b2, found by
  renaming each local to every earlier one of its type); a clamped copy that is
  dead afterwards is the value itself clamped (0x12e78f, 0x12ec91); a local set
  only on some paths is the one already in the original's register there
  (0x119182: the chosen worm is the search's `member`, section 11).
- **A value the path fixes is a constant.** **held.** 0x1140ee stores a
  register known 0 on the path; the source stores `0` (the C had stored a field
  the enclosing test had shown to be 0). The riscified constant store is the
  rover step the original has (section 11). Found by the value-flow comparison
  (section 2).
- **A comparison stored as a flag.** **held.** `if (c) g = 1; else g = 0;`
  where a later test of `g` reads memory; `g = (c);` is forwarded into the
  test (section 11, *Forwarding*): 0x13a207, 0x121a9b (`if (f(...) == 0)
  named[i] = 1; else named[i] = 0;`), 0x1157b1.
- **A global incremented in a register.** **held.** `mov [g],edx; inc edx; mov
  [g],edx` after a remainder is `n = g % 16; g = n; g = ++n;` (0x111c5c): the
  increment of a temporary is no rover step, the increment of the global in
  memory is. No other `DIFF` original has the shape.
- **A byte of a count.** **held.** `low = --count;` keeps `low` a byte of its
  own (`mov bl, al`); `count--; low = count;` is a copy that the compiler folds
  into the count (0x13a594).
- **A value read into an `int` before its use.** **held.** `value = from[i];
  outp(port, value);` gives the original's register for a later shift
  (0x139997); `r = a[i + 1]; g = ...; b = ...;` before the stores (0x11099e);
  `ch = names[n][i];` ahead of the call with the whole address in the argument
  (0x11147f, 0x11158f; a `uint8_t` local or the read in the call do not).
- **Each field built in a local.** `[watcom10.0a -ox -bt=dos]` **held.** `w =
  b[0]; w |= b[1] << 8; field = w;`, with the file without `-oa` (0x116c1f,
  0x116c8f; the scheduler, section 11).
- **A value read once for two stores.** **held.** `anim = w.f08; w.f04 =
  anim; w.f00 = t[anim].f00 * 16 + 16;` reuses the value where `t[w.f04]`
  reloads (0x11994a). A call's argument that is the value just stored into a
  field is read from the field (0x114c65).
- **Read twice in place, held once by the compiler.** **held.** Two tests of
  one table cell, each written `t[row + k]`, are one common subexpression held
  across both; a local set ahead takes another register (0x11a21b, with
  `*text++` stores in each arm).
- **A local read unset.** **held.** A `push ebx` in a function that takes
  nothing in EBX, with EBX added to and never set, is a local declared
  without a value and read (0x135d42; Watcom gives only `W200`). A sweep with
  clang's uninitialised-use warnings found every such read to be what the
  original reads (section 2).
- **Set twice in the source.** **held.** An accumulator zeroed at the start and
  again after a call that takes its register: `crc = 0;` once more ahead of the
  loop (0x13e1ca). A mask complemented once ahead of a loop is `changed =
  ~changed;`, not `&= ~changed` in the body (0x13efe5).
- **Constants and parameters set before the first call.** **held.** A local set
  ahead of a function's first call frees registers for constants across it
  (0x13e372: `last_seconds = last_players = -1;`).

### Statement order

- **Order of independent stores picks registers, constants and divisions.**
  `[watcom10.0a -oax]` **held.** Where flags, zeros and computed values are
  stored together, permute the statements: usually the flag that matched went
  first (0x11a638, 0x11a8b2; 0x11be4d with six stores).
  `[watcom10.0a -ox]` **held** *(record)*, now with a cause: the riscifier
  gives each constant store the next register of a rover in source order, and
  the scheduler then puts the stores back in the original's order (section 11).
  So **the original's store order says little; its constant registers give the
  source order.** The source may hold a store last that the code has first
  (0x1270df, 0x110ea5), or interleave constant and zero stores (0x11a431, from
  720 placements). Count rover steps to place them: 0x11870d (`weapon` read
  ahead of seven stores, the 1s two places earlier), 0x11862a (one riscified
  `imul` more before the 1), 0x11994a, 0x129753, 0x1250c5, 0x12d136 (from 711
  differing bytes, by store order alone), 0x13b968 (a hill climb over moves,
  under 200 compiles). The stores so moved were independent: distinct objects,
  no call or read between.
- **Copy, product, then constants.** `[watcom10.0a -oax]` **kept, not
  matched.** Storing the product of a field just copied before two constant
  stores loads the field once and keeps each constant in its own register; only
  the final jump differs (0x11b1ae, 1 byte).
- **A zero store that also feeds a call argument.** `[watcom10.0a -ox]`
  **kept, not matched.** `global = 0;` written before a call whose argument is 0
  lets one zero serve both; after the call, 52 bytes differ, before it only a
  jump byte (0x12356b).
- **`+=` right after the call that clears the field.** `[watcom10.0a -ox]`
  **held.** `t = f; clear(); f += t;` with the sum ahead of the stores that
  follow gives the original's register; lower down the sum takes EBP and the
  function saves it (0x124e5a).
- **Independent stores and tail merging.** `[watcom10.0a -oax]` **reverted**
  *(record)*. Swapping two independent stores stopped a backward tail merge and
  took 0x113216's body to agreement (11 bytes left), but the function could not
  match for its missing epilogue, so the order stayed as read from the image.
  The same lever did fix lost matches when it removed a saved register
  (section 8).
- **A value before intervening flag stores.** `[watcom10.0a -oax]`
  **reverted** *(record)*. A local computed first fixed every body instruction
  of 0x11862a but not the shared jump; the direct form stays.
- **A repeated constant before the zeros, a call result stored in its branch.**
  `[watcom10.0a -oax]` **reverted** *(record)*. Together they left one `xor
  ebp,ebp` against `xor edx,edx` in 0x118e53; declaration order, scope,
  `register` and `-ox` did not change it, and the direct form stays.

### Arithmetic and expressions

- **`add [mem],imm` against load, add, store.** `[watcom10.0a -oax]` **held.**
  `x += n` is one `add` on memory; `x = x + n` loads, adds and stores
  (0x11b8a1).
- **`idiv` against `test byte,0xf`.** `[watcom10.0a -oax]` **kept, not
  matched.** Of a signed value, `x % 16 == 0` gives `idiv`; `test byte,0xf` is
  `(x & 15) == 0` (0x11eb40).
- **`test eax,0xfffffe00` against `sar; test`.** `[watcom10.0a -oax]` **kept,
  not matched.** `(abs(x) & ~0x1ff) != 0` gives the first, `abs(x) >> 9` the
  second (0x1157b1).
- **Masked loads ORed together.** `[watcom10.0a -oax]` **held.** Four loads each
  ANDed with one global and ORed in one expression matched through a row pointer
  and a column local; a mask local, or the AND factored out, did not
  (0x11c78b).
- **A bit test reduced by a cleared mask.** `[watcom10.0a -oax]` **held.** With
  a global mask set to 0 just before, an inlined predicate loses that half and
  leaves `setne al; and eax,0xff; test eax,eax` (0x11f4d7).
- **A byte compared, then copied, is read twice in the source.** `[watcom10.0a
  -oax]` **held.** `if (*s != 128) *d = *s;`. Through an `int` local it spills
  (0x1181f6).
- **`*(*pp)++` against two statements.** `[watcom10.0a -oax]` **held.** `v =
  **pp; (*pp)++;` loads the pointer once; `*(*pp)++` gives a `lea` and a second
  register (0x1160ed).

The rest of this subsection is `[watcom10.0a -ox]` *(record)*.

- **A constant added to an index.** **held.** `a[9 + n]` adds 9 to `n` first;
  a base of its own with the bare index is a separate array (0x12c9dc,
  0x12ba66: 106 and 349 bytes otherwise). A constant added by `lea` before the
  scale is a variable of its own, `entry = q + 0x800; t[entry]`; in the
  subscript it folds into the displacement (0x13738c, 0x1327ba).
- **A mask that changes nothing still shows.** **held.** `(seed >> 16) &
  0xffff` (0x128003). A rotate by one is `(s >> 1) | ((s & 1) << 31)`
  (0x127ddc). The order of a sum's terms decides when a memory operand is
  loaded (`state * 0x6255 + 0x3619 + field`, 0x128021). A negation before the
  multiply, `-f * 60 / 100` (0x11ca4c).
- **A macro with a side effect.** **held.** `SOLID(x, y--)`: the test steps
  `y` three times in a round, once where the first operand fails (0x128cbe).
- **`value + c - '0'` against `+=`.** **held.** `value = value + c - '0'` adds
  then subtracts; `value += c - '0'` subtracts first (0x13976f-0x1398f7).
- **`unsigned` shows as `div`.** **held.** A parameter divided with `div` is
  unsigned (0x13b13f).
- **`float` under `-5r`.** **held.** `(int)(dx * dx + dy * dy)` gives `call
  __CHP; fistp`; a float tested against 0 an integer `test` of its bits; the
  declaration order of float locals places their slots (0x12dc2b, from 120
  orders of five and of four more).

## 5. Structures, types and parameters

- **Globals that are members of one object compile unlike loose globals.**
  `[watcom10.0a -oax]` **held.** With a game state typed as one packed struct,
  the compiler recomputes `index * stride` at each access and keeps redundant
  stores and reloads; 0x110fe9 and 0x11103b matched only then. As loose globals
  no option and no release from 10.0a to 10.6 stopped the reuse *(record)*. A
  stride, a block copied whole, or a base with constant offsets is a struct or
  an array of them: declare it once, assert size and offsets.
- **A queue's globals as one record.** `[watcom10.0a -oax]` **held.** Five
  adjacent globals typed as one 20-byte struct, with `q.head++` as a
  postincrement in the subscript of the *last* field stored, gives the
  old-index store, the increment and the reload (0x111989). The pattern alone
  did not carry 0x1119dd.
- **A file header as one record.** `[watcom10.0a -oax]` **held.** Three
  contiguous header globals typed as one packed struct keep the row-width
  reload and give the decoder's frame and body; `data += sizeof(header)`
  (0x116bbf).
  **reverted** *(record)*: a typed packed-header pointer kept the source live in
  0x11614b but did not give its early pointer copy; the direct form stays.
- **Top entry read through the global count.** `[watcom10.0a -oax]` **held.**
  `a[count].f` in every subscript gives displacement addressing; a pointer to
  the entry adds the base (0x1180c2).
- **Base through a local pointer in each branch.** `[watcom10.0a -oax]`
  **held.** `p = array[0]; f(p + K);` keeps base-plus-offset addressing; a
  constant subscript folds to one immediate (0x113c99).
- **2D or flat: read which index is scaled first.** `[watcom10.0a -oax]`
  **held.** A table of fixed-width lines is one 2D array (`lines[10] + 28`, no
  symbol per line; 0x11a52e, 0x11a70b, 0x11a768, 0x11a7b0). A `[4][22]` access
  scales the row before adding the column; where the original adds first, the
  array is flat (section 1). A cell map as `uint16_t map[][480]` gives `y / 2 *
  960` addressing (0x1116ed, **kept, not matched**: masks and registers differ).
- **`rep movsd` with nothing or `movsw` after it is a struct assignment.**
  `[watcom10.0a -oax]` **held.** `mov ecx,N; rep movsd; movsw` (`F3` prefix) is
  `a = b;` of a struct (0x11041d). An intrinsic `memcpy` is `repne` (`F2`) with
  `shr ecx,2`.
  `[watcom10.0a -ox]` **held**: 0x123037 and 0x12307c, `0x4b6` dwords.
- **A flag or count's width.** `[watcom10.0a -oax]` **held.** A shift count set
  by four separate `if`s is an `int`; as a `char` the stores are 8-bit
  (0x117e20). Take width and signedness from every instruction that reads or
  writes the address, not the first.
- **Unprototyped callee reading no argument.** `[watcom10.0a -ox]` **held.** A
  caller passes a value in EAX to a function whose body reads none and
  overwrites it; the calling unit's declaration must take the parameter
  (0x122b48). That is a fact about the caller's source, not about the callee.
- **A parameter's type changes neighbours.** See section 7.

The rest of this section is `[watcom10.0a -ox]` *(record)* unless tagged.

- **Parameters from the registers a function clobbers.** **held.** A function
  that overwrites ECX without saving it takes it as a fourth parameter, read or
  not (0x139997); one that changes EDX takes at least two (0x13d4d3). Its
  callers show what is passed.
- **A 16-bit parameter.** `[watcom10.0a wpp386 -ox]` **held.** A parameter the
  callee keeps in 16 bits and callers sign-extend (`movsx eax,dx`) is
  `int16_t`; with `int` the caller is 13 bytes short (0x13c2a4, 0x13bd68).
- **A struct by value.** **held.** After an argument in EAX it goes on the
  stack rounded up to dwords and popped by the callee (`ret 0x10` for 13 bytes,
  0x13d74d's caller).
- **A byte array read as dwords.** `[watcom10.0a -ox -bt=dos]` **held.** A copy
  the original indexes in bytes with the base as displacement (`mov ecx,
  [eax+base]; add eax,4; cmp eax,0x40`) is `uint8_t[0x400]` read `*(uint32_t
  *)&a[i]` (0x116b3b). A table read at `(set * 4 + n) * 4` is a flat
  `int32_t[8 * 4]`, not `[8][4]` or a struct (0x12f9ca).
- **Symbols inside another object folded into it.** **held.** Globals that lie
  inside a larger block (rows of a sheet, fields of a record array, lines of a
  text table) were made elements of it, sized from the code; no status and no
  byte changed. Separate variables that only sit together stayed apart. Where
  separate symbols inside a sheet hid common subexpressions, writing the sums
  from its base gave them (0x111fc8).
- **`volatile` for a driver outside the binary.** **held.** A network
  driver's buffer fields that it writes while the game polls in an empty loop,
  with the original reading a field again after testing it and no store
  between: `volatile` on those fields gives the reads (0x13da2b, 0x13daf9 with
  `long k`). Within the rule (section 1): the driver is the second side. The
  keys held, written by the keyboard handler, likewise (0x120d73).
- **C or C++.** `[watcom10.0a wpp386 -ox]` **held.** One unit is C++
  (inferred): built by `WPP386` from the same text inside `extern "C"`, a
  chained assignment through a pointer, `a->x = a->y = a->z = 0;`, reads each
  field back from the one before (an assignment's value is the object, read
  again), which no option or type gave under `wcc386`; and a plain `char`
  compared with `'a'` as bytes. The unit gained five and lost nothing. Every
  other unit tried as C++ gained nothing and several lost (one 28 of 40, one
  three functions; WPP386 lays a `for` out with the increment ahead of the
  test). *Try WPP386 on a unit with a miss of that kind, and keep a unit's
  language as evidence-based as its flags.*

## 6. Calls, runtime, intrinsics, interrupts and port IO

- **No stack-check calls: `-s`.** `[watcom10.0a -oax, -ox]` **held
  (record).** None of the 781 game routines counted begins `push imm; call`.
- **Runtime library identity.** **held (record).** Match the runtime block
  against each release's libraries with fixup fields masked (see *Tags*), then
  name runtime routines only where their bytes equal a library public.
- **Inline `strcat`.** `[watcom10.0a -oax]` **held.** `repne scasb` and a
  pairwise copy is `#pragma intrinsic(strcat)` (0x1131b2).
- **Variadic runtime calls.** `[watcom10.0a -oax]` **held.** Arguments pushed
  and popped by the caller under the register convention: declare `int f(char
  *, const char *, ...)` (0x112d10, 0x112d8f, 0x1131b2).
- **`__STOSB` where the original has a byte loop.** `[watcom10.0a -oax]`
  **open.** A plain byte fill compiles to a call of `__STOSB` (also
  `__STOSD`). `a[i++]` with an empty step keeps the loop, but where the function
  still differs or other registers swap, the plain form stays (0x11147f,
  0x11158f, 0x113934, 0x114080, 0x113daa). Where it does reach `MATCH`, see
  section 3. `[watcom10.0a -ox]` **held** *(record)*: the byte loop is the
  original's wherever the rest of the function was found. 0x11147f and
  0x11158f match with `for (i = 0; i < 7200; ) a[i++] = 0x80;` (or `i = 0;
  while (i < 1920) a[i++] = 0x80;`), and 0x127338 with a four-element fill so,
  where the plain `for` calls `__STOSD`.
- **`sqrt`.** `[watcom10.0a -oax]` **kept, not matched** *(record)*.
  `(int)sqrt(x)` with `<math.h>` gives `fild; fsqrt; call __CHP; fistp`
  (0x115ab4). `[watcom10.0a -ox]` **held** *(record)*: 0x115ab4 matches; its
  registers, and with them which function keeps the unit's shared epilogue,
  came from `n = 0x80; step = 0x80;` written ahead of `value = abs(value);`.
- **Port IO.** `[watcom10.0a -oax]` **held.** `<conio.h>` with `#pragma
  intrinsic(inp, outp)` gives `sub eax,eax; in al,dx` and the `out`s of VGA
  routines that look hand-written (0x120417, 0x120426, 0x12043c, 0x120453).
  `palette[i]`, not `*palette++`, gave their registers (match).
  **open**: `out 0x20,al` (immediate port) where the intrinsic emits `out
  dx,al` (0x116210). *(record)*: no C gives it; 0x116210 matches with a
  one-port assembly macro, a lever the user approved (section 9).
  `[watcom10.0a -ox -bt=dos]` **held** *(record)*: `inp`, `inpw`, `outp`,
  `outpw` and `<i86.h>`'s `int386` over a `union REGS` matched at once
  (0x13976f-0x1398f7). `outp(port, value)` loads a value read from memory
  ahead of the port; where the original loads the port first, no C intrinsic
  gives it (register parameters are loaded from the last, section 11).
- **Interrupt handlers.** `[watcom10.0a -oax -bt=dos]` **held (record)** for
  the frame: `void __interrupt __far f(void)` gives Watcom's handler frame, and
  `_dos_getvect`, `_dos_setvect` and `_chain_intr` of `<dos.h>` the far-pointer
  calls. **reverted** for the `volatile` counters that once went with it
  (section 1): 0x11628d is `DIFF` without them. Handlers using `pushf` and
  `cli` by hand are assembly; leave them out and say so.
- **DOS-only types.** `[watcom10.0a -oax -bt=dos]` **held.** `<dos.h>`'s
  `struct find_t` has its DOS layout only with `-bt=dos`; the frame size shows
  it. *Measured:* of that file only 0x116cd4 depends on the switch.
- **Installing a handler.** `[watcom10.0a -oax -bt=dos]` **open.** Ours loads
  the handler's address before two stores of 0, the original after the call
  (0x116485, 6 bytes). *(record)*: `MATCH` under the approved `volatile`
  (section 9), counted apart.
- **Code that is assembly in the original.** `[watcom10.0a -ox -bt=dos]`
  *(record)*. Handlers and drivers with `pushfd; cli ... popfd`, ports as
  constants in `in`/`out`, the port loaded before the value, `mov al,ah`
  between two `out`s, or a byte rotate, come from no C and no intrinsic of
  10.0a's headers (checked first). Worms' user approved narrow `#pragma aux`
  macros for them (section 9); without that they stay `DIFF` with a comment.
- **Passing the tested parameter, not the equal global.** `[watcom10.0a -oax]`
  **held.** Inside `if (worm == global)`, call `f(result, worm)`: rereading the
  global moves the result to another register (0x11b566).
- **An alias's declaration position.** `[watcom10.0a -oax -bt=dos]` **held.**
  `int size;` declared before `FILE *file`, and `size = length;` before
  `fopen`, controls which arguments are preserved and where the mode string is
  loaded (0x1167a4).

## 7. Register allocation

Section 11 has what was later read out of 10.0a itself: the order of
candidates, the conflict sort and its tie rule, the riscifier's rover for
constants, frame slots. It explains why most entries below work and why many
"equivalent" forms do nothing. What moves the allocation in practice, from
most to least often useful:

1. the flags (`-oa` above all; section 8)
2. the type and shape of the data (section 5)
3. loop spelling (section 3)
4. an extra or removed local, and its scope (section 4)
5. statement order (section 4)
6. declaration order

- **Declaration order can pick registers or stack slots.** `[watcom10.0a
  -oax]` **held.** `int y, x;` matched a row-copy loop pair; `int x, y;`
  swapped the second loop's pointers (0x111dc5).
  **kept, not matched**: `step_y, step_x, slope` in that order places three
  locals in the original's slots (0x11eb40, 7 bytes left).
- **...including a copy loop's two cursors.** `[watcom10.0a -ox]` **kept, not
  matched.** In 0x120bd1, declaring `x` first (`int x, row, skew, width`) swaps
  the two cursor registers into place; 2 bytes remain, and it is `MATCH` in the
  cut copy (*measured*). In 0x1263bd, `const uint8_t *src;` declared ahead of
  `uint8_t *dst;` does the same: 8 bytes in its own file, and *measured*
  `MATCH` appended to the cut copy.
- **...and often does nothing.** `[watcom10.0a -oax]` **no effect** *(record)*.
  All 120 orders of 0x114080's five locals give the same bytes. *(record)*:
  0x114080 later matched by its loop forms (a top-tested scan and a rotated
  copy), not by declarations.
- **...and where it works, it reorders only among equal savings.**
  `[watcom10.0a -ox]` **held** *(record)*. Declaration order changes the
  order of conflicts that tie, and with it which gets a register that both
  could take (section 11). It decided 0x11cfe9 and 0x11eb40 (one a line),
  0x111ea0, 0x13b51e, 0x132ba8, 0x11ca4c, 0x12871f, 0x1157b1 (one of
  24 orders), 0x11b2bb (108 of 720 orders); in 0x136c28 only once each local
  had a line of its own, so that two could swap. Sampling 300 to 25000 orders
  is cheap in a cut-down unit; where none moves a pair, the pair is not a tie.
- **Initialisation order.** `[watcom10.0a -oax]` **open** *(record)*. The 24
  orders of four initialisations give 0x11129c between 37 and 212 differing
  bytes at that time (31 now); none matches. **superseded** *(record)*:
  0x11129c matches with the whole address in the call's argument, the pointer
  the original steps being the compiler's (section 3, *Loops*).
- **One variable reused for the next count.** `[watcom10.0a -ox]` **held.** `n
  = 8 - n;` selects the original registers where a second variable does not
  (0x121c51).
- **A later function changes an earlier one's bytes.** `[watcom10.0a -oax]`
  **held (record).** Changing a parameter type in 0x11138d changed 0x11118a,
  which precedes it (32 differing bytes became 90 at that time). Rejudge the
  whole file after any change.
- **An extra saved register.** Beyond its own diff, it can change which shared
  epilogue the function and others use (section 8). **open** *(record)*:
  0x114847 saves ESI and EDI, which merges its tail into a neighbour's and loses
  its own final call and returns; local order did not remove them.
  `[watcom10.0a -ox]` *(record)*: still `DIFF`. Its stores' registers turned
  on the parity of how many of three cost checks were kept (a diagnostic); a
  joint search of forced decisions left only an index the original scales once
  and ours in both addresses, which is the index fold (section 11), not a
  register decision.
- **Equivalent forms that selected nothing.** `[watcom10.0a -oax]` **no
  effect** *(record)*. Declaration types, temporaries, pointer forms,
  optimisation subsets and releases 10.0a to 10.6 did not resolve the register
  allocation of 0x110477 or 0x11099e. **superseded** for 0x11099e *(record)*:
  it matches with its three bytes read into `int` locals before the four
  stores. 0x110477 stays `DIFF`: `Score` reads every zero from one register
  where the original keeps three (section 11).

## 8. Translation units, shared tails, jump tables, data and flags

### Finding translation units

- **A jump into another function's body is a tie.** **held (record).** Watcom shares a
  tail, usually an epilogue, by jumping into another function, which it can do
  only inside one object file. So a jump from A into the middle of B puts A, B
  and everything between in one unit. Take every `jmp` and `jcc` whose target is
  inside another routine and is not its start, and join the overlapping spans.
  The ranges are lower bounds: no tie does not separate two ranges. A routine
  missing from the code map makes a false tie.
- **Merge files as ties appear.** `[watcom10.0a -oax, -ox]` **held (match).** Merging
  gives matches the parts could not, among them functions whose only difference
  was a jump (0x11561e, 0x11666b, 0x116a7f, 0x116bbf, 0x1180c2, 0x11849f,
  0x11941c, and many more later). It also moves the byte counts of functions
  that stay `DIFF`, either way.
- **Initial values at the start of the object's code.** `[watcom10.0a -oax,
  -ox]` **held (record)**, shown by a two-function test file. The initial values
  of automatic arrays and structs lie at the start of the object's CODE
  segment, ahead of every function, and are copied in with `rep movs`. Pointers
  to such a block from several functions put them all in one object that
  *begins* there. In the source, an initialisation from an `extern const`
  struct gives the same copy (0x1252b5, **held**).
- **Jump table alignment dates the object's start.** **held (record).** Watcom
  aligns a jump table to 4 from the start of the object's code, whose segment is
  byte aligned. So the tables' addresses modulo 4 give the object's start modulo
  4. Two units here are at 0 and at 1.
- **A tail jump to a function that does not follow puts them in two
  objects.** `[watcom10.0a -ox, -oax]` **held** *(record)*, shown by test
  files. Functions are emitted in source order except that a callee reached by
  a tail `jmp` from another function's last block is moved behind it
  (section 11, *Placement*). So a tail jump to the start of a function that
  does not follow the caller means another object, unless the target is the
  first function of its object. In Worms only one such jump lies inside an
  object, to that object's first function.
- **Two kept exits alike put a boundary between them.** `[watcom10.0a -ox]`
  **held** *(record)*. One file keeps one copy of an exit that another exit
  shares more than 5 bytes of, or that a jump-entered exit equals (section 11,
  *Common code*). In the original no file holds two such; where two lie in
  the code, an object starts between them. This confirmed most of Worms'
  boundaries, and joining across one loses matches (36 in one case).
- **Data segments date an object.** `[watcom10.0a -ox]` **held** *(record)*,
  test files. Each object's `CONST`, `CONST2`, `_DATA` and `_BSS` start at a
  dword, `_TEXT` at a byte; string literals are packed, an initialiser's
  first; a `const` global goes into `_TEXT` ahead of the functions. Zero
  padding before a text at a dword starts another object's `CONST`.
- **Undecided boundaries.** Where the evidence gives a range, put the boundary
  where the data favours and say so; a cut at any candidate that changes no
  status is as good as another (*Weak* entries in Worms' `docs/units.md`).

### Shared tails

- **One copy of a shared tail is kept, and the file's contents choose it.**
  `[watcom10.0a -oax]` **open.** With different prefixes of one file, the kept
  copy of the unit's epilogue moved between four functions. A function whose
  body agrees stays `DIFF` while ours keeps the copy elsewhere (0x112904 and
  0x113b8e; the large `-ox` unit's epilogue lies in 0x121069 in the original,
  and ours keeps it at the end of 0x122366). What chooses the copy is only
  partly known (next entry). The same holds for a shared last call: ours keeps
  one in 0x12261c that the original has in 0x122aa6. `[watcom10.0a -ox]`
  *(record)*: the rule was later read out of the compiler (section 11, *Common
  code*); every function named here matches at `435f777`.
- **Later functions jumping into a longer tail move the copy.** `[watcom10.0a
  -ox]` **open.** Which of two equal epilogues a file keeps depends also on
  later functions that jump into a longer tail ahead of one. In the cut copy
  the original's copy is kept; adding 0x124711 alone moves it to 0x122366.
  Conversely 0x125edd keeps its own last call and epilogue only with 0x125fa7,
  which jumps to them, in the file. Judge in a cut copy to separate this from
  the source (section 2).
- **An extra saved register moves the copy and loses matches far away.**
  `[watcom10.0a -oax]` **held (match)**, the cause and the reordering
  *(record)*. A merge lost 0x11849f and 0x11941c because
  0x11bafe and 0x11bd19 saved EDI where the originals do not, so ours wanted
  another epilogue. Reordering their independent stores removed EDI, the copy
  stayed put, and the merge lost nothing. *Rule: where a merge loses a match,
  look for a function that saves a register its original does not.*
- **Unwanted cross-function merging.** `[watcom10.0a -oax]` **open**
  *(record)*. Extra saved registers can let a function merge its tail into a
  neighbour (0x114847 into 0x114817). The reverse also happens in the original:
  0x11383f jumps back into 0x1137fb for four final stores. A four-element loop
  stayed a loop, so the plain stores stay.
- **Explicit condition labels.** `[watcom10.0a -ox]` **reverted** *(record)*.
  They reproduce loop-entry jumps, but suffix sharing still picked another owner
  (0x118413, 0x118a3e, 0x118ac6: bodies agreed under `-ox`).
- **A second code segment moves tail ownership.** It also blocks older suffix
  sharing; see section 1.

### Jump tables

- **Where they lie and how to compare them** is in section 2.

### Flags and compiler identity

- **`-ot` is off.** `[watcom10.0a -oax]` **held.** `-oax` or `-ox` give the
  original's bytes and `-oaxt` does not. *Measured:* adding `-t` loses 24 of 62
  matches in one unit, 36 of 63 in another, and 8, 5 and 2 in the other three
  `-oax` units.
- **`-or` (reordering) is on.** `[watcom10.0a -oax]` **held (record).** Without
  it (`-oa`, `-ol` alone) 0x110b94 does not match.
- **`-oa` may be off.** `[watcom10.0a -ox]` **held.** `-ox` (the same here as
  `-oilmr`) gives forms that read as the program where `-oax` does not.
  *Measured:* compiling Worms' largest `-ox` file with `-oax` loses 8 of 101
  matches (0x120a30, 0x120aa3, 0x120b1c, 0x120c75, 0x121ca1, 0x124456,
  0x124b89, 0x124cac); with `-oilmr` all 101 stay. In the next file of the unit
  it loses 0x12605b. A symptom: `-oax` keeps a global in a
  register where the original reloads it between two arms (0x1205b1, 211 against
  43 bytes at the time *(record)*), or reads it again in a loop (0x121a2b, 107
  against 8). See section 1 for the other units. *(record)*: in the end no
  function of Worms needs `-oa` (*Tags, statuses and figures*); the scheduler
  shows why a store can sit elsewhere under it (section 11).
- **`-ox` is not `-oxe`.** `[watcom10.0a -ox]` **held** *(record)*. `-ox`
  here inlines no function; `-oe`, `-oxe` or `-omeilr` inline a small static
  one and lost matches in every unit tried (section 11).
- **Small files do not tell flag sets apart.** `[watcom10.0a -oax, -ox]`
  **held.** Several functions match under both `-oax` and `-ox` (0x1110f9,
  0x11115c, 0x111245; the last not under `-oaxt`). *Measured:* two later
  `-ox` files judge the same under `-ox`, `-oax`, `-oilmr` and `-4r`. Only
  functions that change decide.
- **CPU switch and release.** `[watcom10.0a -oax, -ox]` **held.** See the table
  in *Tags, statuses and figures*. The first matches did not tell `-4r` from
  `-3r` or `-5r`; the larger set does.
- **Per-file flags.** A file overrides the default with a `/* wcc-flags: ... */`
  line that Worms' judge reads. One translation unit has one flag set.

## 9. Levers that are not source

These can move bytes. **None is allowed by default**, because a match obtained
with one proves nothing about how the original was written. A function that
does not match stays as readable, correct C, with the closest form that still
reads as the program and a comment saying what differs.

A project's user may approve a lever. Then:

1. An agent does not use one on its own judgement, however near it is. It
   asks the user, for that one form: the functions it would match, what else
   would depend on it, and that no such form shows how the original was
   written.
2. It applies the form only where the answer says: the named variables or
   expression, and only in functions that reach `MATCH` whole with it.
3. Every match that uses the form, or depends on one that does (a shared tail,
   a jump counted by its offset), is counted apart from plain matches, with the
   form named, in the project's status.
4. The project's rules file states the exact scope; this file records what it
   gained. When later work makes it unneeded, it comes out.

### Forbidden unless the user approves

| lever | why not | what it did here |
|---|---|---|
| inline assembly, `#pragma aux` with code bytes | dictates the instructions; the judge answers `ERROR` | not tried; narrow hardware macros approved in one project (below) |
| `volatile` with no handler sharing shown | invents a fact about the program | two matches, reverted (section 1); four matches back once the user approved a named group (below) |
| a subscript past its bounds | undefined behaviour hiding a wrong type | two matches, replaced by the right type (section 1) |
| `goto` into a loop | not the author's loop | one match refused (0x11f765, which later matched without it) |
| a dead statement, a cast with no meaning, an added operator (`!= 0` on a truth value, a mirrored test) | exists only to move a byte | none kept; one immediately repeated store approved (below) |
| a multiplication split in two, a symbol invented inside a buffer, a parameter reused as a byte offset, swapped loop indices, sources written as offsets from another buffer, a doubling written as an addition | rewrites for bytes that reached no `MATCH` | undone *(record)* |
| an `if` with identical arms, identical `switch` case bodies | an experiment, not source | removed (section 1); identical case bodies approved (below) |
| a second code segment to place a tail | moves ownership and loses matches | undone (section 1) |
| a struct field or a cast added to change an operand count | changes the tree for the bytes | 0x133b27 matched so and lost 0x13131b; not kept *(record)* |
| game data pasted into the source to fix an address | redistributes the game | declare it `extern`; a content-free placeholder only if approved (below) |
| changing an address in the names file so a reference passes | blinds the judge | forbidden |
| a change to the judge that accepts more | changes what `MATCH` means | one approved with conditions (below); others measured in scratch copies only |

### Exceptions one project's user approved

Worms' user approved these, for that project only, each after being asked,
between 2026-11-30 and 2026-12-01. They do not carry over to another project,
or to another form in this one, without the same question. **None of them
shows how the original was written**; the matches are counted apart.
*(record)*, at `435f777`.

| form | scope | what it gained |
|---|---|---|
| a comparison written negated, `!(a == b)` or `!(x <= k)`, meaning what the plain one means (not `!!x`) | functions that reach `MATCH` whole with it | 3: 0x126256, 0x13ea65 (each puts an arm where the riscifier's walk needs it, section 11), 0x12b335 (a comparison as a value) |
| `switch` cases written each with a body of its own though the bodies are the same | the same | 1: 0x11dddb (the riscifier walks cases by label, section 11) |
| a store repeated at once, same value to the same object, neither `volatile` nor a device's | the same | 1: 0x115e1e (the repeat is one rover step and is removed after) |
| one conditional that does nothing, `(i == 6 ? 6 : i)` | that expression only | 6: 0x12261c and five that share its end |
| `volatile` on seven named variables (timer counters, a key buffer's positions) on the original's own accesses, no interrupt shown sharing them | those seven | 4: 0x11628d, 0x11634e, 0x116379, 0x116485; 0x116210 with a macro |
| one more `volatile`: a pointer to a buffer the driver reads but does not write | that pointer, one function | 1: 0x13d8f9 (its constant stores stay in source order where nothing riscifies them, section 11) |
| narrow `#pragma aux` macros in one header for hardware steps that no C or intrinsic of 10.0a gives: `pushfd; cli`, `popfd`, a DSP wait or wait-and-write, one port write, a byte rotate; a port macro may load the port from the game's variable; each documented with the test that shows C cannot; no byte strings, no computation, the order of statements kept in C | as written in the project's rules | 11 matches; 2 of the 12 routines with macros still differ |
| content-free placeholders: an appended array of placeholder values for an object's leading data (game text); a routine with no C stood in by code of its length and exit | checked by the judge each run (section 2) | the leading data: 1 match, and 22 that count by distance rather than offset; the routine: 13 matches, kept when it later got C and the placeholder went |
| an unmatched function declared in its file and its C compiled apart | functions that do not match, still counted unmatched | 14 and 1 at the time; both put back later without loss (section 1) |
| a judge that counts a jump into another function by its landing offset | only while that function is `MATCH`; listed apart (section 2) | 12 |

Found and not applied, because they are such forms and no answer was sought
or given *(record)*: a jump-table entry into another function taken by offset
(0x138ecc); `volatile` on two more variables (0x13aa0a); a dead copy that joins
two live webs into one frame slot (0x116d51 to 15 differing instructions,
0x117290 nearer); groupings of a sum whose only job is the operand count
(0x128258); the struct field or cast above (0x133b27).

## 10. Open, and tried without success

Read before re-grinding. "Tried" lists are *(record)*. The first version of
this section was written at `472fb2a` (157 `DIFF`s; *measured*: 36 differed in
1 or 2 bytes, 24 in 3 to 10, 20 in 11 to 50, 77 in more). A byte count alone
does not say how far a function is (section 2).

**Since resolved** *(record)*, all `MATCH` at `435f777`: the layout family
0x1257b7, 0x123099, 0x1238e2, 0x12356b, 0x121a2b, 0x12334b, 0x122701 and
0x1223c2; the loops entered at their test, 0x116122, 0x11f765, 0x118413,
0x118a3e, 0x118ac6, 0x119182 and 0x114662 (section 3); `__STOSB` against byte
loops (0x11147f, 0x11158f, 0x127338); 0x11969a, 0x1197ed, 0x1157b1 and
0x11ba43 (strength reduction: a counter loop, section 3); 0x116c1f (a local per
field, no `-oa`); the frames of 0x11cfe9, 0x11e77f, 0x12174c, 0x117a77 and
0x118117; the registers of 0x11099e, 0x11129c, 0x114080, 0x118e53, 0x111c5c,
0x11a431 and 0x11bfa1. Through a lever (section 9): `out 0x20,al` (0x116210),
the key buffer's positions (0x116379), the unused compare (0x12261c).

**Open at `435f777`** *(record)*: 29 functions `DIFF`. Figures are differing
instructions in the cut-down unit at best, not kept.

- **`Score`'s zero merges.** 0x110477 keeps three zero registers where ours
  reads every zero from one; forcing the riscifier's registers does not change
  it, and what stops the merge in the original is not found. 0x114737's zeros
  come from a register known 0 by `Score`'s seed after a test (section 11);
  the original uses three others.
- **The index fold.** 0x114847: the original scales a record index once into a
  register used by two loads; ours folds the scale into both (section 11). It
  also holds the unit's shared epilogue copy (section 8).
- **Operand orders with no natural spelling.** 0x133b27 (the row first at its
  fourth cell test), 0x133f4e (the column first at two tests, five more nodes
  needed on that side), 0x133007 (one `|`), 0x128258 (one order and one tie:
  8 differing instructions). One macro definition cannot serve all callers
  (section 2, *Mechanical sweeps*).
- **Ties lost.** 0x12bc9f (the cell's `&` takes the mask's register; swapping
  two conflicts gives the original), 0x13cc00 (two nibbles' conflicts
  exchanged gives the original; one instruction), 0x1388df (`lea ecx,[ebx-2]`
  against `mov`/`sub`: `CountRegMoves` scores, section 11), 0x13cd7d, 0x131c49,
  0x1389af.
- **Riscification.** 0x13aa0a (a constant store riscified and its load raised
  to the top; only `volatile` stores it directly), 0x13d74d (constant stores
  through a pointer have no base, so nothing riscifies them; its sibling
  0x13d8f9 matched with an approved `volatile`), 0x13a900 and 0x13adca (a port
  and a shift count; macros measured, not kept).
- **Frames and loop shapes.** 0x116d51 and 0x117290 (one slot too many: two
  live webs that the original keeps in one slot), 0x1126f3 (two tail pointers
  and a spilled pointer), 0x1365b1 (slots set by the number of temporaries,
  section 11), 0x134f12, 0x137d29, 0x125821, 0x12b02a, 0x1119dd.
- **The judge.** 0x138ecc: its first table entry jumps into another function.
- **C++.** 0x13ba27, 7 bytes: the registers of one product and one `add`.
- **Assembly in the original.** 0x116420, a keyboard handler: 18 bytes with
  scratch port macros, the scan code read into another register.
- **Padding**: no flag set found that gives 0x11041d to 0x110456 without
  aligning the next function; the judge compares per function, so it costs no
  match.

When adding to this section, name the address, what differs, what was tried and
under which flags.

## 11. Inside Watcom 10.0a

What 10.0a's code generator decides, measured on toy functions and on Worms'
functions, much of it read in the compiler under a debugger (section 2,
*Reading the compiler's decisions*). `[watcom10.0a -ox]` unless an entry says
otherwise; all *(record)*. Names are Open Watcom's, whose code generator
descends from this one; where 10.0a differs, the entry says so. One build: for
another release, re-read each before trusting it.

### Evaluation order

- **Call arguments, last to first.** `f3(160, f7(), tx[i])` loads `tx[i]`
  before calling `f7`. Register parameters of a `#pragma aux` routine are
  loaded from the last too: `outp(port, value)` loads the value first, a macro
  with `parm [eax] [edx]` called `m(value, port)` the port first.
- **Binary operands by node count (`TNBinary`).** The operand with more nodes
  below it is generated first; on a tie, the **left** (section 1 records the
  reversal). A variable counts 1, a constant or a symbol's address 0. So
  exchanging the operands of sides that count alike changes nothing (916 of 989
  swaps in one sweep), and an order a function needs may have no spelling: a
  `SOLID`-style macro adds its arguments to both sides, so one definition
  cannot give two callers opposite orders.

### Register allocation

- **Candidates in the order EAX, EDX, EBX, ECX, ESI, EDI, EBP** for a 4-byte
  value; values live across a call skip EAX. Open Watcom's table has ECX ahead
  of EBX; 10.0a does not (toys: seven locals take EAX, EDX, EBX, ECX, ESI, EDI,
  EBP).
- **Savings.** Each use or definition counts once, and ten times for each loop
  it stands in; one more use in a loop moves a value ahead of every value with
  fewer, a use in an inner loop outweighs two in the outer one.
- **The conflict sort.** `AssignConflicts` sorts the list of conflicts by
  savings with a Shell sort (gap halved, plus an alternating 1). Before the
  sort the list is in reverse order of creation, and conflicts are created
  scanning the instructions from the last to the first, each result, then its
  operands in order. So among equal savings the order depends on the whole
  function: an unrelated copy elsewhere turned three locals' EAX, EBX, EDX into
  EDX, EBX, EAX (toy). Simulating the sort on the list read from the compiler
  gives its sorted list exactly; simulating it on guessed lists did not (108
  allocations).
- **`GiveBestReg`.** Each conflict in sorted order takes a candidate not used
  by a conflict live with it, scored by `CountRegMoves` (2 for each instruction
  that the register would turn into `op R, x` into R or a move to itself, on
  either operand of a commutative operation). The highest score wins; on equal
  scores the first candidate already given in the function wins, else the
  first. A register once given stays given. Example: 0x12261c's `y` took EDX
  because EDX had gone to a zero earlier; with the loop's `i = 0;` as a
  statement of its own the temporary scored 8 for EAX, and the function
  matched.
- **Copies are folded.** A copy of a value not changed after it has no
  conflict of its own: `count--; low = count;` puts `low` in the count's
  register; `low = --count;` keeps a byte of its own (0x13a594).
- **A local set on some paths is live from the entry**, conflicting with
  everything before its assignment, and gets a frame slot if only a register
  the function does not yet save is free (0x119182).
- **Separate live webs of one variable get separate slots** (`SplitVars`):
  0x116d51 and 0x117290 have one slot more than the original for that reason.

### Frame slots

- Slots are given from the top of the frame down, the first highest; `char`
  and `short` slots above the 4-byte ones; address-taken locals in declaration
  order, inner blocks' above the function's (toys, `-oax`).
- Spilled values: `AssignOtherLocals` gives slots in the order of the list of
  temporaries after a Shell sort by size, then id (`TempAllocBefore`). That
  list holds, in order, the names created after a rough sort, the values live
  across blocks by savings, those used within one block by id, then constant
  temporaries. The size sort moves a 4-byte name only towards the end, so two
  4-byte slots the wrong way round are set by **how many temporaries the whole
  function has**, not by the two values: 0x133793 matched with compound
  assignments that add temporaries; 0x1365b1's slots would need one fewer.

### The riscifier and `Score`

- **Order in 10.0a.** `PostOptimize` runs `MergeIndex`, `LdStAlloc`, `Score`,
  the loop invariants, the scheduler, and then `LdStCompress`. Open Watcom
  compresses before scheduling; 10.0a after.
- **`LdStAlloc`** splits each `mov` of a constant into memory, a frame
  temporary or a based index, and each other instruction with a memory operand
  or result (not `lea`, conversions or calls), into a load or store through a
  register from `FindRegister`. That takes the register after a **rover**
  (one per size, reset per function) in the order EAX, EDX, EBX, ECX, ESI, EDI,
  EBP, skipping registers live there or changed, and leaves the rover there;
  so the first is EDX. A move of memory to memory is not split, and an
  instruction made a no-op is refused; any real store of a constant is a
  candidate.
- **It walks the compiler's list of blocks, not the final layout.** An `if`
  arm that ends in `return` comes after the code that follows the `if`; `if (a
  == b) X else Y` with `Y` ending in `return` puts `Y` first; a `switch`'s
  cases come by label, highest first, a body of several labels at its lowest
  label. So the arm a function needs walked first may be one the layout puts
  second, which is where 0x126256 and 0x13ea65 needed a negated comparison and
  0x11dddb identical case bodies (section 9).
- **Consequence:** a constant's register is the rover's position at its first
  store, the count of riscified instructions of its size before it in the walk
  plus the registers skipped. Moving an independent constant store moves every
  later constant's register, while the scheduler puts the stores back in the
  original's order (section 4, *Statement order*). One more riscified
  instruction anywhere (a new local read once, a test of memory) moves them
  too: that is why most hoists and inlines in the sweeps went further off.
- **`Enregister` riscifies a constant into an indexed operand only when the
  operand has a base**, which a store through a pointer never has in C (a
  pointer read from an array, a cast from an integer: no base). 0x13d8f9 and
  0x13d74d's constant stores are therefore not riscified, and the scheduler
  moves them up.
- **`Score`** reads later loads of a constant from the first register known to
  hold it, and replaces an operand of a riscified `xor r, r` with a register
  known equal to `r` (the `mov eax, esi; xor eax, esi` and `mov ecx, edx; xor
  ecx, edx` in some originals). **Its seed:** a block that ends in one `==` or
  `!=` gives its successor on the equal side, if that has no other input, the
  knowledge that the operands are equal, so a register tested against 0 is
  known 0 there and every riscified zero after it reads from it (0x114737:
  `if (x < 1)` takes the seed away).
- **`LdStCompress`** folds back each load or store still next to its
  instruction; what the scheduler moved apart stays (a riscified constant's
  load always rises to the top, so a direct constant store in an original means
  it was not riscified, 0x13aa0a), and a `push` of memory is never folded back
  for the 486 and up.

### Forwarding a stored value into a later test

- `g = (a == b);` is a move from the one temporary the front end uses for
  every comparison's value, and copy propagation puts that temporary into a
  later `if (g)`, which then loads nothing. Another comparison's value computed
  in between stops it.
- `g = e + 4;`, `g -= 256;`: a value of arithmetic stored to memory is never
  forwarded; the test stays a memory operand, riscified, and `Score` makes it
  `test reg, reg`.
- `if (a == b) g = 1; else g = 0;` stores constants in two arms, turned into
  one `sete` only after propagation, so a later test of `g` reads memory
  (0x13a207, 0x121a9b, 0x1157b1). Struct members, array elements, `unsigned`,
  `static` or defined globals change neither rule.

### The scheduler

- `ScheduleIns` builds each block from its end, taking among the ready
  instructions the one of least stall cost, then the greatest height (the
  longest chain that depends on it), then stallability, then the latest in
  source order.
- **`-oa`**: under relaxed aliasing a store to a global is taken not to
  redefine a load through a pointer, so the store's cost is 0 and it sinks
  below the load; without `-oa` the costs tie and stallability puts the store
  first, as in 0x116c1f's and 0x116c8f's originals.
- The argument moves of a call written in both arms of an `if` are merged into
  the join only after scheduling, so writing the call twice changes which
  increments share a block (0x12128d).

### Common code

- **Within a function (`ComTail`).** An unconditional jump, as it is queued,
  is matched against the jumps already queued to the same label, the most
  recent first; the longest common suffix wins, a tie going to the most
  recent, and the new jump's copy becomes a jump into the kept one. So the
  first exit in code order keeps a shared tail. When the jump that replaced a
  copy then shares a longer suffix with another such jump, `TransformJumps`
  moves the kept code behind the earlier of the two. A tail lies in a later
  case exactly when two later cases share more than the tail (0x11994a).
- **`ComCode`**: a jump's preceding instructions equal to those falling into
  its target are deleted (0x1383eb's stores merged until a `return 0;`
  separated them).
- **Identical arms** are merged and the jump that then reaches the next
  instruction dropped, but not the compare: an `if` or `?:` whose arms compile
  alike leaves `cmp` with nothing reading it (0x12261c).
- **Across functions in a file**: one copy of an exit is kept, in the first
  function among those whose exits share the longest suffix; another exit is
  redirected to it only if it is entered by jumps alone (then to an earlier
  copy, whatever its length) or if the common suffix is longer than 5 bytes.
  Calls before a `ret`, moves or zeroings of the result and stores are not
  part of a shared suffix (section 8 for what this tells about boundaries).

### Index folding

- `BuildIndex` (in 10.0a `FoldIntoIndex`), after allocation, folds a `shl r,
  n` (n up to 3) into every following memory operand with `r` as index, up to
  where `r` dies; it stays when `r` is used otherwise first, modified, or live
  after the block. So an original that scales once and uses the register twice
  had it live after (0x114847, open).

### Loops

- With `for (i = 0; i < N; ...)` and a constant first test the front end emits
  no entry jump; `i = 0; for (; ...)`, or a test it cannot fold, gives the jump
  to the test (section 3).
- Very-busy-expression hoisting (`ProcessExpr`, CSE) runs before the loop
  optimisations and needs the loop's test block to be the common parent of the
  body and the code after: with the entry jump it happens, without it not
  (0x116d51's first loop).
- A product of the counter is not strength-reduced when its operand is a copy
  read before the increment (`BasicNotRedefined`); a value through a
  conditional is no induction variable.
- `FindReplacement` replaces a counter by an induction variable derived from
  it: the smaller added constant first, then the one reduced last among
  equals, so the order of `py = y + i; px = x + i;` decides which one the loop
  tests (0x13262c, 0x1388df).
- Constants propagate before the loop optimiser: a local holding 960 is 960.
  `-ox` does not unroll.

### Inlining and `-ox`

- `-ox` is `-omilr` here: a `static int f(int a) { return a + 1; }` is called
  under `-ox` and inlined under `-omeilr`, `-oe` or `-oxe`. Units under `-oxe`
  kept 112 of 188, 100 of 111 and 44 of 50 matches, gaining none. A macro
  written as a static function is called even under `-oe=200`.

### Placement

- Functions are emitted in source order, except that a callee reached by a
  tail `jmp` from another function's last block has its code from its entry to
  its first unconditional jump placed behind that caller, and the jump goes.
  With several such callers it follows the first when defined after them, the
  last when defined before them, and stays when the function ahead of it is one
  of them. The first function of a file is never moved. The rest of a moved
  callee stays at its place in the source, with any shared exit it holds
  (test files under `-ox` and `-oax`; 0x1222e1, section 3).

### Measured to make no difference

- **Headers and declarations**: each of 29 headers of 10.0a included ahead of
  the unit's includes or right before the function, all at once in either
  place; 1, 7, 50 or 300 more `extern` or prototype declarations; the
  declarations of everything a function uses moved right ahead of it,
  reversed, by address either way, by first use either way and in 12 random
  orders. No byte of any `DIFF` function changed: the symbol table's order
  decides no tie.
- **`#pragma intrinsic`** changes code only through `memset` here, and
  `#pragma function` of an intrinsic in use was further wherever it changed
  anything.
- **Switches**, one at a time over the `DIFF` functions: no byte change under
  `-d1`, `-ei`, `-j`, `-zp1/2/4/8`, `-ri`, `-zc`, `-zm`, `-oc`, `-ou`, `-on`,
  `-ol+`, `-oe=N` (none of those functions calls a small function),
  `-fpi87`, `-fp3`, `-fpr`. `-oo`, `-of` and `-zu` give an EBP frame, which the
  original has nowhere; `-fp5` loses matches in every unit; without `-ol` or
  `-or` single functions came nearer and whole units lost most matches.
  `-onatx` and `-oneatx` lost matches (0x138ecc 2052 bytes for 1505).
- **Spellings the front end folds**: casts with no effect, operand order of
  sides that count alike, `<<` for `*`, `y - 2 - 2` for `y - 4`, `int` against
  `int32_t` or `long` for a parameter. A `long` loop counter did change a
  loop's shape (section 3).
- **A global's declared type** (`int`, `unsigned`, `long`, a pointer) does not
  stop `Score` reading a zero from a register.

## 12. Interim status SHAPE and the late levers

All *(record)* from Worms at `4655a17` (2026-12-02), `[watcom10.0a -ox]`.

### The interim status

- **`SHAPE`** is a judge status, never counted as `MATCH`: every linker field
  checks, and after dropping *spare* instructions in both codes (`mov` between
  registers, `push`/`pop` of a register, `mov` between a register and a frame
  slot) the rest agree one for one, in order: mnemonic, operand kinds and
  widths, immediates, memory form and jump targets by kept-instruction index.
  Registers and frame-slot displacements are ignored; no instruction may be
  reordered; the frame's size (`sub esp, n`) must still agree. It was asked
  for as a stage on the way to `MATCH`. Calibration: no single planted error
  (a changed constant, a swapped operand, a dropped instruction) survives as
  `SHAPE`.
- It is also a way to read a gap: the judge's "not SHAPE" reason names the
  first kept instruction that differs, and an aligned count of kept
  instructions (apply the spare-instruction drop to both codes, align with
  `difflib`) ranks candidate spellings far better than the byte count, which
  counts every shifted register.

### Levers that reached `MATCH` or `SHAPE` late, counted apart

- **Register pins.** An instruction-free `#pragma aux` routine
  (`parm [edx] value [edx] modify exact []`, named `asm_pass_edx` and so on)
  fixes the register a value is computed into where it stands. Used on a
  statement of its own (`v = asm_pass_edx(v);`) or a load, it moves which
  register 10.0a gives a variable and what it folds: `count = asm_pass_ecx(a | b)`
  in its own statement makes `or ecx, [mem]` fold; as a call's argument it
  does not. Pin loads and constants; a pin on a comparison result forces a
  byte copy; 10.0a refuses EBP in a pragma (`Illegal register modified`). 0x13cd7d
  matched with six pins (the three parameters at entry, two locals, one
  inside an expression), 0x13ba27 with four, 0x13a900 with six; dropping one
  turned each back into `DIFF`. A grid search over pin sites (a pin at each
  assignment, each load; registers EAX..EDI; singles, pairs, then a beam of
  width 50 ranked by the first differing kept instruction) found what
  hand-picked pins missed; the whole unit compiles in 0.2 s, so about 230,000
  variants were judged under a 6-core cap.
- **A macro that is an operand's one instruction** can flip which register
  holds which operand: `and eax, 0Fh` on one half of
  `(first & 0xf) == (check & 0xf) ^ ...` gave the original's `cmp edx, eax`
  (0x13cc00). A macro used as part of an expression changes the order
  operands are evaluated in (10.0a evaluates a call's arguments after the
  other half of the expression): put value and count in statements of their
  own.
- **Single instructions C does not give:** `lea ecx,[ebx-2]` for `x - 2`
  (C gives a copy and `sub`), `xor ah,1` on a byte held in AH, `shl eax,cl`
  with the count in its own statement, a word written to one port as
  `out dx,al; mov al,ah; out dx,al`, an `in al,dx` whose result is unused,
  `xor eax,eax` placed ahead of a copy the next statement makes. Each is a
  few instructions standing for one statement.
- **A fused macro** may be the original's own inline function: 0x116420's
  whole keyboard port read (`xor edx,edx; in al,61h; or al,80h; out 61h,al;
  in al,60h; mov bl,al; in al,61h; and al,7fh; out 61h,al; mov dl,bl`) matched
  only as one macro, because the scan code is read between the
  acknowledge's two halves. In DOS code the ports in an interrupt handler are
  immediate (`in al,61h`), where 10.0a's `inp` goes through DX.
- **The `ax`/`ah`/`al` hint.** Watcom's inline functions fix operands to
  EAX/AX/AL/AH. A sudden spill beside a use of ax, ah or al in the original,
  where ours uses a full register, may be an inline function in the
  original's source: `inp`, `outp`, `abs`, a rotate, a string helper, or the
  author's own `#pragma aux`. Checked in 18 functions; it applied to
  0x13a900's toggle of a byte in AH and to 0x13adca's two-byte port writes.
- **`volatile`**: DOS code needed it for everything an interrupt handler or a
  driver shares (it was the only way to receive IO), so a counter a handler
  advances is `volatile` in the original: `volatile` gives `inc dword ptr [x]`
  in memory and a fresh load for each use. Pointers to `volatile` (0x13d8f9,
  0x13d74d) are the form for a driver-facing buffer the game reads.
  `volatile` on a variable shared across units can change other matches:
  judge every unit.
- **Products by constants as shifts and adds.** 10.0a decomposes `x * 4500`
  itself; writing the chain out (`(m << 5) - m`, `(t << 2) + m`, `t <<= 2`,
  `t *= 9`, with the steps in the order the original's listing shows)
  reproduces the original's registers, because an expression already written
  as shifts and adds is not decomposed again; `(t << 2) * 9` folds the shift
  into the multiply and must be split into two statements (0x13ba27, with
  pins). The original does use `imul` for some constants (0x3c0, 0xac, 0x948,
  0x1e6), so compare the original's chain per site before rewriting any.

### Compiler decisions found since section 11

- **A bottom-tested loop is entered by a jump to its test, but only when
  something stands between the `if` and the loop.** A `for` directly after an
  `if` with no `else`, or after an `if`/`else` whose arms assign the loop
  variable, is laid out as a top test with a `jmp` back. A statement between
  them (`x = 0;`, copying the arm's variable into the loop's own, a local
  set up there) gives the original's rotated layout (0x1126f3 matched).
- **`for` against `while` with a post-loop use.** In `for (j = 0; j < 6; j++)`
  the test block heads a partition holding the body and the exit, so a
  subexpression the loop hoists (`buffer * 4`) is not shared with code after
  the loop; `j = 0; while (j < 6) { ...; j++; }` shares it (0x13d74d).
- **Node counts decide `TNBinary`.** A variable counts 1, a constant 0, a
  binary node its operands' sum plus 2; the heavier operand is generated
  first. `a + b + quarter * 3` is 8 against 3, so no spelling of the product
  alone turns it; holding the lighter operand in a local set in a statement
  just ahead (`three = quarter * 3;`) flips the generation order without
  changing which register the sum ends in (0x128258 matched, with four other
  forms, none of them enough alone).
- **A later zero keeps its own register exactly when an instruction writing
  the older zero's register lies between the two stores** in IR order (a
  `cdq`, a divide, a call). The riscifier makes one `xor` per constant store;
  `Score` (`TryRegOp`) then reads each store's register from an older
  register still known equal. No source statement without a purpose
  separates them, so the original's separate zeros are not always reachable.
- **Equal-savings conflicts sort in creation order.** The register chosen for
  two values of equal savings follows the reverse creation order and the
  later last use, not the source order; a local that ties with another
  (`lcr` at 7 references against `fifo` at 7) moves a whole function's
  registers (0x13cd7d: splitting `control` into `stop_field` and `lcr` was
  the step to `SHAPE`). `CalcSavings` weighs each reference by the cost of
  its instruction's operand, so counting references alone does not predict
  it.
- **Folding a global into the ALU instruction** (`sub ebx,[g]`) happens when
  the other operand is a parameter, a local, a global or a field and the macro
  parameter is in EAX, EBX or ECX; it does not for `int16_t` or `uint16_t`
  globals, and not where a loop's register assignment gives the operand a
  register of its own.
- **A temporary is split into instances** (`SplitVars`); instances live into
  or out of no block take separate frame slots, which is why a function's
  `sub esp, n` can be a slot larger (0x116d51); only a dead read joins them.

### Block list order, and what the riscifier does with it

Read from WCC386 10.0a under a debugger (whole unit, not a cut-down copy: the
cut-down copy compiles to other code), from Worms' 0x1389af and 0x137d29.

- **The riscifier walks the blocks in list order and the instructions
  forward.** Three rovers by operand size (1, 2, 4 bytes), cleared per
  function; other type classes get no register; a `mov` is split only for
  constant to memory, otherwise the last memory operand; the register is the
  first non-live one after the rover in EAX, EDX, EBX, ECX, ESI, EDI, EBP; a
  load folds back into its use only if the two stay adjacent after
  scheduling. So a loop's form (the order of its blocks) and the order of
  independent stores decide registers further on.
- **What changed the block list order and made 0x1389af match** (all five
  needed; every subset of the five was `DIFF`, 32 combinations judged):
  1. two early `return 0`s as two statements, not `a || b`: the second block
     has one predecessor, so `Score` seeds ECX = 0 from `test ecx,ecx; je`,
     drops its `xor ecx,ecx`, and the riscified load stays (`mov ecx,[..];
     test ecx,ecx`, `je` straight to `mov eax,ecx`); with `||` the load is
     folded back;
  2. the mask without a cast: `(1 << n) ^ 0xffff` already gives the 16-bit
     `xor si,0xffff`, so no macro was needed;
  3. a row pointer, `q = base + x + 48 * 960;` stepped `q += 960`, and
     `q = base + x + y * 960;` for the second read;
  4. `x = 64;` ahead of `for (; x < 896; x += 4)`: a statement between the
     preceding code and the loop changes the block list order, so the
     `x + 2` step gets ECX and `idiv` gets ESI;
  5. the first of six independent stores moved to the front (six different
     globals, no call or read between): the constant takes EBP and is
     scheduled to the block's end, the next constant takes EAX, which the
     division needs, so it is folded back to an immediate store.
- **Stack slots** are handed out lowest-first in the order of the
  multi-block temporaries at the end of the unsorted conflict list; no
  reordering of the sorted list changes them. In 0x137d29 the original needs
  `dir << 4` before `dir * 486` and `vx` before `top_y`; exactly one single
  change of the unsorted list gives `SHAPE` at the right size (the temporary
  of `top_y - y` one place behind the second loop's `y / 2` temporary).
- **Two equal-savings conflicts cannot be reordered by a pin**; forcing two
  exchanges in the sorted list (first loop's `&` result ahead of its pixel
  load, `colour` ahead of `sy`) gives every register the original's, so the
  source form that gives it is a block-order one, not a register one.
- **Method note:** instrument one phase at a time with `GSEC` (the n-th
  conflict list of the unit) and `GORDER` (exchanges `a/b`), force a change
  only to learn the order, and take the result back to source.

### Source levers that closed functions late (rounds 119-126)

All *(record)* from Worms, `[watcom10.0a -ox]`; each found by reading the
compiler under a debugger on the whole unit, then looking for ordinary source
that changes what it read. Of the last 19 functions closed, 17 are plain C.

- **Sharing a local between roles, with a declaration order.** The shell
  sort of the temporaries' list ahead of the allocator ends with the locals in
  declaration order; it fixes the tail of the conflict list and the order
  frame slots are handed out. A local used in several blocks has one conflict
  for all its uses, so two locals whose live ranges do not overlap, merged
  into one (`t` = the height before a fall, then the plot's column; `u` = the
  slope, then the plot's row), remove a name and a conflict: that turned both
  loops and the colour register of one function, and many different sharings
  match, so keep the one whose names read best. Declaration order alone never
  did it (20,000 simulated orders). Search: a template with every role as its
  own name, a climb over partition x declaration order x per-statement
  options, a cut-down unit (every other function reduced to a declaration:
  0.05 s a variant against 0.5 s) as the evaluator, the whole unit as judge.
- **Named intermediate locals** for a product, a limit, a step, a quarter of
  a length (`lim = u; if (u > 8) lim = 8;`, `dy = sine * k; v = base + dy;`):
  they decide which register the value is built in.
- **The partition lens.** Subexpressions are shared only inside a tree of
  blocks with one way in (`FindPartition`). After `if (a && b) return;` the
  next statement is a join and starts a new tree; nested,
  `if (a) { if (b) return; if (a) return; }` shares the entry's address and
  the field across the blocks (0x114847). The repeated test is the original's
  own instruction.
- **Pointer against subscript.** `*(p + a + b)` steps a pointer and adds the
  variable part last; `p[a + b]` sums the index first and keeps `p` in a
  register. A table whose row offset is computed apart from its base
  (`shl edi,4` ahead of a loop, `[ebx + base]` in the load) is a flat table
  in the source: declaring it `uint8_t t[16 * 16]` and indexing
  `t[row + i]` matched where `t[n][i]` could not (0x1119dd).
- **The order of independent constant stores in the source is not the order
  in the output.** The scheduler orders the output; registers come from the
  riscifier's rover walking the SOURCE order, plus what `Score` still knows
  at each store. Putting 17 stores of one arm in the order the rovers imply,
  and 200 stores to one record in offset order (a 16-bit store takes DX from
  the 16-bit rover and so ends the first EDX zero), closed two functions. A
  search over store orders with the cut-down unit as the oracle finishes
  such a function in minutes.
- **A register lost on savings, not on a tie.** `CountRegMoves` counts a
  move into the register inside a conflict's block-list range; for a
  non-move instruction whose result is the register, a shift, subtraction or
  division counts half for every conflict whose range covers it. The first
  block of a `for` body sits just ahead of the loop's header in the block
  list, so it lies inside a variable's range. 0x131c49's `count` took EBP
  (savings 2 from an unrelated `lea ebp,[eax+eax]`) over ESI (0); a
  redundant `found = 0;` there is a move into ESI that makes ESI win, and
  compiles to nothing (the owner allowed it for that function only).
- **Counted things the compiler dropped.** Constants stored after hoisted
  code in a loop preheader are the starting values of strength-reduced
  induction variables: look for a counter the source lost (`for (k = 0, n = 0;
  ..)` with `24 + n * 24 + n * 6` gave 0x125821's starts).
- **A tie among temporaries can be decided before the allocator:** the rough
  sort of the temporaries' list ties loop temporaries at equal rough savings
  and orders them by position; the list follows structure, not spelling
  (45 of 45 respellings that leave the instructions alone leave the 144
  temporaries alone), and `y--` against `--y` changes it because one is an
  add of -1 with a sixth constant temporary.

### What did not work

- About 230,000 pin variants over the last functions; single-statement pins
  either did nothing or shifted the whole function.
- A zero macro on a store (`gap = asm_zero_esi()`) where the macro's fixed
  register disturbs another allocation (0x125821, 0x131c49, 0x114737).
- Macros as whole expressions (`asm_and_edx_eax` over a `&`): the cell and
  mask are evaluated after the pixel compare, and the frame changes.
- Pointer locals that carry the array base add instructions where the
  original keeps the bare product.

