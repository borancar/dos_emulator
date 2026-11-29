# Conventions

Add each convention here when it is adopted, with its reason. Delete the block
for the other kind of program.

## Conventions, 16-bit transcription (delete for a hosted 32-bit game)

- **`stdint` types only.** Every value has a width the original depended on:
  `int16_t` says "this truncation is the `imul`'s" and `short` does not.
  `char` only for strings.
- **`SI` and `DI` are `uint16_t`, byte registers are `uint8_t`.** Where a
  routine transposes what the original does in a register, the C carries that
  register's width. A wider type passes every test until something overflows.
- **SDL3 for the window, input and sound**, never a platform-specific library
  and never as an optional path beside a file writer. The port shows a screen
  by default.
- **One way out, in the IO layer.** Closing the window and Ctrl+C both end the
  process immediately, through a single function called from every quit-event
  site and from a signal handler, using `_exit` so a registered teardown does
  not run twice. Transcribed loops leave on the keys the game gives them and
  are not taught about windows.
- **Addresses are image offsets unless written `seg:off`**, and every
  transcribed routine and every transcribed table carries the one it came
  from, as a comment directly above the thing itself.
- **Hex for addresses, decimal for quantities.** A row, a column, a width, a
  pixel count, a scan line and a padding length are counts.
- **A cited address is not a transcribed routine.** `<depth tool>` measures
  how much of a routine came across; `<provenance tool>` measures presence.
  <What shipped broken because nothing measured depth.>
- **The `.c` files mirror the original's translation units**, functions in
  address order. A boundary added for porting (the IO file, the harness file)
  says so in its header.
- **Pointers.** Convert in two passes: every pair a `struct far_ptr` first,
  then lift parameters, returns and locals to host pointers. Stored types
  (`dg_near_t`, `struct far_ptr`) stay only where memory is compared with the
  original's. File with `dg_near(base, p)`, `dg_far(base, p)`, `far_of(p)`,
  `far_stepped(from, p)`; read back with `dg_near_ptr(off)`, `dg_far_ptr(fp)`.
- **When unsure what a field holds, break on it** in the port and in the
  original before naming or typing it.
- **A record read by offset is a struct**, its size and field offsets
  asserted.

## Conventions, hosted 32-bit game (delete for a 16-bit transcription)

- **Nothing in `hybrid/` is a transcription of a routine in the binary.** A
  replaced piece (a 16-bit sound driver) is IO, written from its observable
  surface and checked against the real one per call.
- **The runner is upstream's, unedited**, at the pinned commit. A missing
  capability is a hook or a service added upstream.
- **Answer what the game asked, and nothing else.** An unanswered service
  stays loud; each entry left in the report is a written-down decision.
- **Addresses are linear addresses after loading**, everywhere.
- **Both builds.** A change is taken through the scripted runs in the Unicorn
  build and the native one.
- Lua scripts live here, with their coordinates explained. The names file is
  our reading of the binary; a guess says it is a guess.
