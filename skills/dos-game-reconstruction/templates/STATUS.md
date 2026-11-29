# Status

## Matching (`<tools/statustable.py --write>`; keep it current)

<!-- A script writes this block from what the tools measure; never type the
     numbers. Keep the rows of your kind of program and delete the others. Each
     row counts functions; the shares are of the first row. Matching rows add up
     to the total. -->

| | Functions | Bytes | Share of functions | Share of bytes |
|---|---:|---:|---:|---:|
| Game functions in total (runtime libraries excluded) | **<n>** | <bytes> | 100.0% | 100.0% |
| Byte-matched (identical to the original) | **<n>** | <bytes> | <%> | <%> |
| Bytes agree, some references unchecked | **<n>** | <bytes> | <%> | <%> |
| Reconstructed, not matched | **<n>** | <bytes> | <%> | <%> |
| Not reconstructed yet | **<n>** | <bytes> | <%> | <%> |

<!-- A 16-bit transcription that is not being byte-matched uses these rows:

| Reachable routines in total | **<n>** | <bytes> | 100.0% | 100.0% |
| Verified against the original | **<n>** | <bytes> | <%> | <%> |
| Transcribed, not verified | **<n>** | <bytes> | <%> | <%> |
| Not transcribed yet | **<n>** | <bytes> | <%> | <%> |
-->

- <how a function's bytes are counted, and what the total leaves out>
- <what runs the reconstructed code, if anything does>
- <what a row does not show: a match shows bytes, not names or types>

<!-- end of the generated table -->

*Last updated <date>.* <The game, the variant ported, the compiler or world it
is in, and the commit of `dos_emulator` pinned.>

## Done - and what was checked

<Each claim as what was checked, not what was written.>

## Open

<Known wrong or unproven.>

## Next

## Deferred

<And the non-goals.>
