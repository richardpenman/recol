# .RTLink/Plus in VICEROY.EXE

`VICEROY.EXE` is linked with Pocket Soft's .RTLink/Plus. RTLink puts 31 overlays in the same
file after the resident image and loads them on demand into one shared area. This document covers
the RTLink run-time code (segments `110D` and `175D`), the thunks, what that code does in the
original program, what runs of it in reCol, and what replacing it with C would take. The file
format is in [FORMATS.md](FORMATS.md) ("The program") and `tools/rtlink.py`.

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
mixes 12-, 14- and 10-byte entries. The comment in `tools/rtlink.py` and `src/dos/loader.c` that
"a thunk segment uses one entry size throughout" is wrong, but harmless: both programs find each
entry's size from the distance to the next thunk.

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

## 3. What runs in reCol today

reCol never runs RTLink start-up. The loader (`src/dos/loader.c`) and the recompiler
(`tools/recomp/image.py`) start at `0D1D:0150`, place every overlay at a fixed segment from
`B000`, and patch each overlay thunk's jmp. RTLink's variables keep their file-image values:
`[39DD..39F1]` are all 0, `[3952]` = 0, `[3954]` = `172D` + load segment, `[3956]` = 0,
`[3958]` = 0, `[3999]` = `16EB` + load segment, `[399B]` = 0, `[3975]` = 0.

**In practice no RTLink code runs** (sure). The recompiled build's call trace for a 3-turn game
has no entry in `121D` or `186D`. The program reaches RTLink in three ways, and none of them runs
its code:

- **Recompiled code.** `recomp.py` resolves an immediate `lcall`/`ljmp` to a thunk straight to the
  thunk's target (`resolve_far` through `img.thunks`), so a call through a thunk is a direct C call
  to the overlay or resident function. Calls through far pointers look up `recomp_table` first,
  then `recomp_thunks` (thunk address → target).
- **Interpreted code** (`src/dos/interp.c`). `call_native` turns a call to `121D:0DAB` or `0D91`
  into a plain return (`SP += 4`). Execution then goes on at the thunk's jmp, which the loader
  pointed at the overlay. The independent build has no `recomp_thunks` and interprets the thunks
  this way. Because `0DAB` never runs, the thunks are never self-patched (no fast entries, no
  stubs). Their only change is the loader's jmp segment.
- **The thunk functions themselves** (`res_181f_*`, `res_191f_*`, `res_1a1f_*`: 877, seeded from
  Ghidra's function list). Each one is `CALL(rtlink_load_overlay())`, then the target. Nothing
  calls them: no code in the program makes a far pointer to a thunk.

**If a thunk function were ever entered** (an indirect call to a thunk address: `cpu_call_far`
and `recomp_find` find the exact entry before the linear thunk entry), the file-image state does
*not* take any early exit: `[39E1]` = 0 and `[39DE] & 0Ch` = 0. It enters the full machinery with
`[399B]` = 0 and `[3956]` = 0 (fairly sure from the code; not run):

- If the caller is recognized, the path reaches `2982` with `[3958]` = 0. `2982` writes a stub
  entry at `[3952]` = `172D:0000`, which is harmless memory after the overlay table, and swaps the
  caller's return address with `121D:1554`. It then finds `di (0Ah) >= [3956] (0)` and stops with
  evm0004 through `175D:0660`: the message, then `int 21h` 4C01h.
- If the caller is not recognized, it reads the "overlay table" at segment 0 (the interrupt
  vectors), patches the thunk's jmp from that data and jumps to an arbitrary address, or tries to
  load from handle 0: a crash.

To remove this risk, drop the `CALL` from the thunk functions, or leave them out of
`recomp_table` so the linear thunk entry is used.

## 4. Replacing RTLink with plain C

What is already in place:

- Thunk calls are already direct C calls in the recompiled build.
- The loader already makes the overlay placement fixed.
- Nothing in the game or the C library reads RTLink's variables. A search of `build/recomp` finds
  no access to `cs:39xx` of `121D` outside RTLink's own code. The only calls into `110D`/`175D`
  from outside `recomp_res_110.c`/`recomp_res_175.c` and the thunk files are:
  - the thunks' calls to `rtlink_load_overlay`/`rtlink_resident_thunk`;
  - one call in game code: `program_chain` (`030D:000A`, at `030D:0143`) → `175D:06B3`, made
    before chaining to another program (EXEC, probably).
- The `0D1D:3F00+` aliases are called only from other aliases.

What a replacement would take:

1. **The thunks.** Emit each thunk function as a tail call to its target with no `CALL` to
   `rtlink_*`, or leave the thunk functions out of `recomp_table`. Keep the thunk bytes in memory
   unchanged except for the loader's jmp patch, which the independent build's interpreter
   follows.
2. **`175D:06B3`.** In reCol, `06DB` never ran, so `06B3` copies the zero words at
   `175D:065A`/`065C` into `0000:000A`/`000C` (bytes of the int 2 and int 3 vectors), and its
   callback list is empty. A C replacement that only does `retf`, keeping AX and ES, is more
   correct than the original code is in reCol.
3. **Everything else in `110D`/`175D`** is dead in reCol: start-up, call and return paths, loader,
   EMS/XMS, hooks, errors. It does not need to be replaced. It can be dropped from the recompiled
   build (`recomp_res_110.c`/`recomp_res_175.c` and the aliases) once item 1 is done. Its bytes
   must stay in the image: they are part of the C library's segment range, and the independent
   build interprets the original image.
4. **Return stubs.** None exist in reCol, because `2982` never runs, and the overlays never move.
   Nothing needs replacing.
5. **Saved games and verification.** RTLink state is in its code segment and is not part of the
   saved files. The game writes saves from its own data, and overlay code addresses reach other
   code only through thunks. Removing RTLink therefore cannot change saves. Comparing the
   recompiled build with the independent build is unaffected, because neither runs RTLink.

Pure helpers that could be written in C now (none is needed by the game):

| Function | Convention |
| --- | --- |
| `text_write_hex_word` `110D:45D3` (alias `0D1D:84D3`) | near; in AX; writes 4 upper-case hex digits at `ES:DI`, `DI += 4`; returns AH unchanged and AL = the last digit's character; flags clobbered |
| `text_write_hex_byte` `110D:45DA` (alias `0D1D:84DA`) | near; in AL; 2 digits at `ES:DI`, `DI += 2`; AL = the last character |
| nibble `110D:45E7` | near; low nibble of AL → 1 digit at `ES:DI`, `DI += 1` |
| `175D:08AD` getenv | far; AX = PSP segment; `[bp+6]` = name in DS; value copied to `[bp+2]:[bp+8]` (the caller's ES:DI); CF set if absent; all registers saved |
| `175D:0830`/`0834`/`0838` | far; `AX = FFFF` / `CX = FFFF` / `AX = DX = 0` |
| `175D:06B3` | far; replace with a `retf` keeping all registers (see item 2) |

Must stay as original bytes: everything else, but only as bytes. None of it has to run.
