# .RTLink/Plus in VICEROY.EXE

`VICEROY.EXE` is linked with Pocket Soft's .RTLink/Plus. RTLink puts 31 overlays in the same
file after the resident image and loads them on demand into one shared area. This document covers
the RTLink run-time code (segments `110D` and `175D`), the thunks, and what that code does in the
original program. reCol does without it: its bytes are still in memory, but none of it is
recompiled and none of it runs (sections 3 and 4). The file format is in
[FORMATS.md](FORMATS.md) ("The program") and `tools/rtlink.py`.

Addresses are image segments (as in `re/names.txt`). When loaded at `0x110`, `110D` is `121D`,
`175D` is `186D`, the C library `0D1D` is `0E2D`, and the thunk segments `181F/191F/1A1F` are
`192F/1A2F/1B2F`. RTLink's code lies inside the C library's code segment group: `0D1D:3F00` +n
is the same byte as `110D:0000` +n. This means `res_0d1d_xxxx` names at offsets of `3F00` or more
are aliases of `110D` code (for example `text_write_hex_word_alias` = `110D:45D3`).

"Unsure" marks a reading taken from a quick look at the code, not from a full trace.

## 1. Layout

| Image offset | What |
| --- | --- |
| `110D:0000`–`~5DD8` | RTLink run-time: start-up, call and return paths, loader, EMS/XMS, error text. Its variables are in its own code segment at `cs:3950`–`39F1`. |
| `175D:0000`–`~0B30` | RTLink support: memory configuration from `RTVMEXP`/`RTVMEXT`/`RTVMCONV`, event callbacks, PSP terminate hook, fatal-error printer, `getenv`, DOS path helpers. Called only from `110D`, except for one call from game code (see §4). |
| `16EB:0000` (image `0x16EB0`) | RTLink control block (`cs:[3999]`): `+0x10` = `0x0007`, `+0x26` options = `0x2010`, and so on. |
| `16EF:0000` (image `0x16EF0`) | Overlay table, 31 × 32 bytes (`cs:[399B]` = `[3999]` + 4, set at start-up). |
| `172D:0000` (image `0x172D0`) | Return stack (`cs:[3952]` far pointer, segment from `cs:[3954]`), right after the table. |
| `181F`, `191F`, `1A1F` | The thunks: 1,023 in all. |

### Thunks

| Kind | Bytes | Size |
| --- | --- | --- |
| to an overlay | `9A AB 0D 0D 11` call `110D:0DAB`; `EA oo oo 00 00` jmp `0000:oooo`; `ww ww` overlay number (low 14 bits, from 1; bits 14–15 are 0 everywhere here) | 12 |
| same, for an overlay whose table entry has flag `0x40` | as above, plus `pp pp`: the target's paragraph within the overlay; jmp segment = overlay segment + `pp` | 14 |
| to resident code | `9A 91 0D 0D 11` call `110D:0D91`; `EA oo oo ss ss` jmp to the real (relocated) target | 10 |

The entry size depends on the target overlay's table flag `0x40` (376 thunks to 14 flagged
overlays use 14-byte entries, and 282 use 12-byte entries), not on the thunk segment. Each segment
mixes 12-, 14- and 10-byte entries. `tools/rtlink.py` and `src/dos/loader.c` find each entry's
size from the distance to the next thunk.

| Segment | Thunks | To overlays | To resident code |
| --- | --- | --- | --- |
| `181F` (`:0000`–`:0FF0`) | 390 | 70 | 320 |
| `191F` (`:0000`–`:0FEC`) | 314 | 307 | 7 |
| `1A1F` (`:0000`–`:101E`) | 319 | 281 | 38 (3 of them at `1A1F:1000`–`101E`; no far call refers to these, so how they are reached is unsure) |
| total | 1,023 | 658 | 365 |

Who uses them:

- Overlay code calls resident code almost always through resident thunks: 5,052 overlay
  relocations are far calls to resident thunks. There are 2,691 far calls or jumps to overlay
  thunks. Overlays also call `0C0C`, `0C2E` and `0D1D` directly (707 relocations): RTLink leaves
  some segments, such as the C library, unwrapped.
- Resident code calls overlays through 75 far calls to overlay thunks.
- No relocation makes a far pointer to a thunk other than a `9A` call or an `EA` jump: no data
  table or `push seg`/`mov dx, seg` refers to a thunk.

## 2. How a call goes in the original program

### Start-up, `110D:071D`

`071D` is the EXE entry point: `call 110D:0727`, then `jmp 0D1D:0150` (the Microsoft C start-up).
`0727` does the following:

- Saves the PSP terminate vector (`175D:06DB`) and registers `110D:18C7` as an exit callback with
  `175D:0700`, which keeps a list of up to 12 far callbacks with event masks at `175D:0758`.
- Sizes the return stack: `[3956] = (0x1865 - [3954]) * 16`. Checks the DOS version.
- Detects EMS (`4C83`, the `EMMXXXX0` device, `int 67h` 42h/43h/45h) and XMS (`4CE3`, driver entry
  in `[4E84]`, functions 08h/09h/0Ah). The amounts are in `[39A3]`/`[39A7]`/`[39E8]`/`[39EA]`/`[39EC]`.
  `[39DD]` bit 1 means EMS and bit 2 means XMS.
- Shrinks the program's memory block (`int 21h` 4Ah). Sizes the overlay buffer, EMS cache and XMS
  cache with `175D:0000`, which reads the `RTVMEXP`, `RTVMEXT` and `RTVMCONV` environment variables
  through `175D:033A`/`08AD`. Allocates them and sets `[399B]` (table) and `[399F]`/`[39A1]`/`[39A5]`
  (buffer segments).
- Hooks `int 21h` with `110D:0574`, which watches EXEC (4Bh) and optionally 48h/49h, keeping the
  old vector in `[056C]`. Registers callbacks `110D:0701` (mask 3) and `110D:3419` (mask `78h`).
  Duplicates a handle into `[3975]` for the VM file. Sets `[39DE]` bit `20h` and `[39DF]` bit 1
  from the control block's option word `+0x26` (bits `40h` and `800h`). Neither option bit is set
  in this EXE, so bit `20h` is set and bit 1 is clear.
- Calls `110D:5DD0`, a stub that returns `BX = FFFF`, so `[39DE]` bit `10h` stays clear.

### The thunk path, `110D:0DAB` (`rtlink_load_overlay`)

1. `pushf; cli`. If `[39E1]` (busy) is set, or `[39DE] & 0Ch` (bit 4: a call that could not be
   vectored is in progress, bit 8: after `$$RTL_TERMINATE`), go to `0C7F`. Otherwise
   `[39F1] = 0` (overlay thunk) and `[39E1] = FF`.
2. Saves the thunk's return address (thunk+5) in `[397D]:[397F]` and the stack address of the
   caller's return address in `[3983]`. Pushes the registers and calls `2FD2`.
3. `2FD2` classifies the caller: it takes the caller's return address and looks at the bytes
   before it:
   - `302E`: a far call `9A` whose target is this thunk (compared by `3254`);
   - `3018`: a near call `E8` (`push cs; call near` inside the thunk's segment);
   - `3094`, `3367`, `3322`: other call forms (indirect calls; unsure);
   - `3046`/`3080`: an `int`, `int3` or `into` whose vector points at the thunk;
   - a return address of `110D:1554` (the return stub) is a special case.
4. If the call was recognized, the thunk's own call target (`word [thunk+1]`) is patched to
   `0E52` (overlay thunk) or `1341` (resident thunk), so the next call through this thunk skips
   the classification. If not recognized, it is patched to `1216`/`147C`. The "smart vectoring"
   flag `[39DD]` bit `40h` is then cleared, which means no return stub can be placed (evm0012,
   "Unvectored call ...").
5. Shared part (`0E9B`/`0EA1` onwards): it looks up the table entry,
   `es = [399B] + (number - 1) * 2`, and keeps the current overlay (`[3958]` number, `[395A]` entry
   segment). If a smart-vectored caller is itself in an evicted or replaceable overlay, it pushes a
   return stub (see below). Then:
   - entry flag bit 0 (in memory) clear: `1EBD` loads the overlay. It chooses a buffer, evicts
     another overlay if needed (`2D5A`), and copies it from the EMS cache (flag 2), the XMS cache
     (flag 4) or the EXE file (`[3975]`, offset at `+8`), then applies its relocations;
   - bit 0 set: it updates the use counter of the overlay's memory block (`es:[18h]-1`, `+6`),
     used for LRU eviction (unsure).
6. Patches the thunk's jmp segment: `[thunk+8] = entry+2` (current segment), plus `[thunk+12]`
   (the paragraph) if the entry has flag `40h`. Restores the registers, clears `[39E1]` and does
   `retf` to thunk+5, whose jmp now goes to the loaded overlay.

`0E52`, `1216`, `1341`, `147C` are the same entry with step 3 already settled. `17D9`/`18BC` are
for thunks with bit 14 set when option `800h` is on. Neither case occurs in this EXE.

### Return stubs, `110D:2982` and `110D:1554`

When the caller is an overlay that may not be in memory any more when the callee returns, `2982`
does the following:

- swaps the caller's return address on the program stack (`ss:[si]`) with `110D:1554`;
- pushes a 10-byte entry on the return stack at `[3952]`: the original offset and segment, the
  overlay number (with `8000h` marking the entry flag), the previous `[395C]` (a chain of
  stub-patched stack slots) and the overlay's segment at that time;
- stops with fatal error evm0004 ("VM Manager Internal Stack Overflow") when the stack reaches
  `[3956]`.

`2A0E` pushes a 4-byte marker entry. `2607`/`265A`/`2684`/`2590` walk the BP chain and the stub
chain to find which return addresses to patch (evm0022, "BP-chain destroyed"; unsure).

A return lands at `1554`. It sets the busy flag and `1563` pops the entry. The handler puts the
original return address back and makes the recorded overlay current again, reloading it (to
whatever segment it gets) if it was evicted. It then returns to the original return offset in
the overlay's current segment.

### The resident thunk, `110D:0D91` (`rtlink_resident_thunk`)

If the manager is busy or `[39DE] & 0Ch`, it does `popf; retf` to the thunk's jmp. Otherwise it
sets `[39F1] = 'R'` and joins step 2 above. It loads nothing. It exists so that a call from an
overlay into resident code goes through the caller classification, and gets a return stub when
the resident code may in turn call other overlays and evict the caller's overlay. This is why
5,052 overlay calls to resident code go through thunks.

### When the fast checks fail, `110D:0C7F`

If busy, or after terminate (`[39DE]` bit 8), it reports evm0015 ("interrupt handler calls a
Virtual Page") or evm0018 through `37D9` and `37AD`, and the program stops. If only bit 4 is set,
it goes to `1695` (the unvectored-call error, evm0012, which prints the addresses with
`text_write_hex_word`) when the caller's segment is in the overlay area. Otherwise it clears
bit 4 and jumps back to the thunk's call to retry.

### Routines

| Address | Group | Role |
| --- | --- | --- |
| `110D:071D` | start-up | entry: `call 0727`, `jmp 0D1D:0150` |
| `110D:0727` | start-up | initialization above |
| `110D:4C83`, `4CE3` | start-up | EMS, XMS detection |
| `110D:3D9B`, `4FE5`, `5247`, `52A6`, `535C`, `5365` | start-up | buffer and table set-up (unsure which does what) |
| `110D:5DD0` | start-up | stub, returns `BX = FFFF` |
| `175D:0000` | start-up | sizes conventional/EMS/XMS buffers from `RTVM*` variables |
| `175D:033A`, `0443` | start-up | read a numeric environment setting; clamp (unsure) |
| `175D:06DB` | start-up | save the PSP terminate vector (`PSP:0A`) |
| `175D:0700` | start-up | register an event callback (`DS:DX`, mask in `AL`) |
| `175D:08AD` | helper | `getenv`: AX = PSP, `[bp+6]` = name; copies the value; CF when absent |
| `175D:0909`, `0A11`, `0A4F` | helper | DOS version, current drive and directory, for the VM file's path |
| `110D:0DAB` | call path | thunk entry (overlay) |
| `110D:0D91` | call path | thunk entry (resident) |
| `110D:0E52`, `1216`, `1341`, `147C` | call path | patched fast entries (vectored or not × overlay or resident) |
| `110D:17D9`, `18BC` | call path | entries for option `800h` thunks (unused here) |
| `110D:2FD2` | call path | classify the caller |
| `110D:302E`, `3018`, `3046`, `3080`, `3094`, `3322`, `3367`, `3254` | call path | caller forms: far call, near call, int; target equals this thunk |
| `110D:0C7F` | call path | busy or terminated: error or retry |
| `110D:2982`, `2A0E` | return path | push a return stub or marker |
| `110D:2590`, `2607`, `265A`, `2684` | return path | walk the BP and stub chains (unsure) |
| `110D:1554`, `1563`, `2AA5`, `2B22` | return path | return stub: pop, reload, return |
| `110D:1EBD` | loading | load overlay AX (file, EMS or XMS), relocate |
| `110D:2D5A` | loading | evict or save an overlay to the EMS/XMS cache (unsure) |
| `110D:1AC4` | loading | re-initialize after EXEC (re-hooks `int 21h`; unsure) |
| `110D:4A4C` and neighbours | EMS/XMS | EMS mapping save and restore (evm0020), EMM/XMM calls (evm0009/0010) |
| `110D:0574` | hooks | `int 21h` hook: EXEC, optionally 48h/49h |
| `110D:18C7` | exit | exit callback: event dispatch, close the VM file handle |
| `175D:06B3` | exit | restore the PSP terminate vector, run event-1 callbacks |
| `175D:07E3`, `080F`, `0645` | exit | PSP terminate hook; dispatch callbacks; swap the error handler |
| `175D:0830`, `0834`, `0838` | helper | stubs: `AX=FFFF`; `CX=FFFF`; `AX=DX=0` |
| `110D:1695` | errors | unvectored-call report (evm0012) |
| `110D:37D9` | errors | format "Vectored call to Page xxxxH ..." |
| `110D:3791`, `37AD` | errors | fatal error: through `[37D5]` → `175D:0656` → `175D:0660` |
| `175D:0660` | errors | print "Fatal Error" and the message, wait for a key in graphics modes, `int 21h` 4C01h |
| `110D:45D3`, `45DA`, `45E7` | errors | `text_write_hex_word`, `_byte`, nibble |

## 3. How reCol runs without RTLink

reCol never runs RTLink: not its start-up, not its call and return paths, not its loader. The
program runs as if it had been linked without overlays:

- **Start-up.** The loader (`src/dos/loader.c`) and the recompiler's image (`tools/recomp/image.py`)
  start the program at the Microsoft C start-up, `0D1D:0150`, not at the EXE entry point
  `110D:071D`.
- **Overlays.** Both place every overlay at its own fixed segment from `B000` and apply its
  relocations, so the overlays are always in memory and never move. No overlay is ever loaded,
  evicted or reloaded, and no return stub is ever needed.
- **Thunks.** Both turn every thunk into a far jump to its target: the jmp segment of a thunk to an
  overlay is set to the overlay's segment (plus the target's paragraph in a 14-byte entry), and
  then the thunk's first five bytes, the `call 110D:0DAB` or `call 110D:0D91`, are overwritten
  with a copy of its jmp (`EA oo oo ss ss`). The other bytes of the entry are left as they were.
  A call through a thunk is therefore a call that jumps straight on to its target.
- **Recompiled code.** `recomp.py` resolves an immediate `lcall`/`ljmp` to a thunk straight to the
  thunk's target (`resolve_far` through `img.thunks`), so a call through a thunk is a direct C call
  to the overlay or resident function. A call through a far pointer that holds a thunk's address
  (none is known) finds the target in `recomp_thunks` (thunk address → target) through
  `cpu_call_far`'s search by linear address.
- **Interpreted code** (the independent build, and `RECOL_INTERPRET`). The interpreter runs the
  thunk's far jump like any other; a jump to a known function from a frame entered by a far call
  runs that function natively (`tail_call_native`).
- **Variables.** RTLink's variables in its code segment keep their file-image values. Nothing in
  the game or the C library reads them: a search of the generated code finds no access to
  `cs:39xx` of `121D` outside RTLink's own code.
- **Saved games.** RTLink state is in its code segment and is not part of the saved files, and
  overlay code addresses reach other code only through thunks. Running without RTLink cannot
  change saves. The verifier is unaffected: the original and the C side run in the same memory,
  and neither runs RTLink.

What is still there: RTLink's bytes. They are part of the image (`110D`/`175D`, and the C
library's code segment `0D1D` from `3F00` covers the same bytes), so they stay in memory as the
file has them. The overlay table and control block are read by the loader (`find_overlay_table`)
and by `tools/rtlink.py`, which also unpacks the overlays for `make flat`/`make decomp` and
describes the format.

## 4. What was removed

Before, the recompiled build carried RTLink as recompiled C that nothing used, and the interpreter
had a special case for it:

| What | Functions | Generated C |
| --- | --- | --- |
| `110D` (`recomp_res_110.c` keeps the `1100`/`1103` XMS functions) | 113 | 19,163 lines |
| `175D` (`recomp_res_175.c`) | 22 | 3,273 lines |
| `0D1D:3F00` and up: the same bytes as `110D`, reached through `0D1D` (`recomp_res_0d1.c`) | 77 | 12,699 lines |
| thunks `181F`/`191F`/`1A1F` (`recomp_res_181.c`, `_191.c`, `_1a1.c`) | 877 | 9,656 lines |
| total | 1,089 | 44,791 lines |

With the changes below, the generated C went from 565,067 to 520,408 lines and `recomp_table`
from 3,153 + 1,090 to 3,153 functions (`recomp_thunks` is unchanged).

- **The thunk functions.** Each was `CALL(rtlink_load_overlay())` (or `rtlink_resident_thunk`)
  and then a tail call to its target. Nothing called them: they were in `recomp_table` only. Had
  one been entered, it would have run RTLink with its file-image state, which ends in evm0004 or
  a crash. The recompiler now leaves out every function that starts at a thunk (a far pointer to a
  thunk still reaches its target through `recomp_thunks`), and the thunks themselves are far
  jumps in memory.
- **`110D`, `175D` and the `0D1D:3F00+` aliases.** The recompiler leaves out every function in
  RTLink's ranges (`RTLINK_RANGES` in `tools/recomp/image.py`), even when Ghidra's function list
  seeds it. A call into those ranges from code that is still recompiled stops the generator with
  an error unless a hook replaces the instruction (`HOOKS` in `recomp.py`). There is one hook:
  - `program_chain`'s call to `175D:06B3` (at `030D:0143`), made before chaining to another
    program, is generated as nothing. `06B3` puts back the PSP terminate vector that RTLink's
    start-up saved, and that start-up never ran. (In reCol, the original `06B3` copied the zero
    words at `175D:065A`/`065C` into `0000:000A`/`000C`.) The C `program_chain`
    (`src/game/game_loop.c`) leaves the call out too.
- **`crt_output`'s jump table.** The recompiler read the bound of `crt_output`'s state table
  (the `jmp cs:[bx+195Eh]` at `0D1D:19C0`) from `cmp al, 58h`, the bound of the character-class
  look-up before it, and took 89 entries instead of 8. The extra "targets" sent the decoder
  through most of `0D1D`, RTLink's bytes included, and they were the only code that called the
  aliases. A table that lies before its function now ends at the function's entry at the latest.
  `orig_crt_output` was a `cpu_unsupported` stub before (the garbage paths met an unsupported
  instruction) and is now the real recompiled function. One function, `0D1D:3CA4`, was reached
  only from those paths and is no longer generated (a call to it would be interpreted).
- **The far `call`/`jmp` through an unrelocated segment** (patched at run time, which only
  RTLink's own code does): the recompiler had a translation for it; it now reports it as
  unsupported.
- **The interpreter's special case** (`call_native` returned at once from `121D:0DAB` and
  `121D:0D91`): the thunks no longer call there.
- **Names** of RTLink routines in `re/names.txt` (`rtlink_load_overlay`, `rtlink_resident_thunk`,
  `text_write_hex_word`, `text_write_hex_byte` and the two `_alias` names). They made stand-ins in
  the independent build's `lift_table.c` too. The addresses are in the table in section 2.

None of RTLink needs a replacement in C: start-up, call and return paths, loader, EMS/XMS, hooks
and errors are all dead in reCol. The pure helpers (`text_write_hex_word` `110D:45D3`, `getenv`
`175D:08AD`, the stubs `175D:0830`/`0834`/`0838`) are not used by the game either.
