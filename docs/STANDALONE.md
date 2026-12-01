# The standalone build

`build/recol-standalone` (`make standalone`; `make web-standalone` for the browser) is the third
build of reCol, next to the recompiled one (`build/recol`) and the independent one
(`build/recol-independent`). It needs no `VICEROY.EXE`, at build time or at run time, and it has:

- no recompiled code (nothing from `build/recomp`, nothing made from the player's program);
- no x86 interpreter (`src/dos/interp.c` is left out);
- no verifier (`lift_verify_call` and the memory snapshots are left out of `src/game/lift.c`).

The program runs entirely from the hand-written C of `src/game`. It still reads the game's other
files from the player's folder (or the custom folder) as the other builds do: pictures, sprites,
fonts, the palette, the texts, the map. The folder is recognised by `VICEROY.PAL` instead of
`VICEROY.EXE`.

The other two builds are unchanged: they remain the way to check the C against the original
(`RECOL_VERIFY`, `tests/verify_*.py`).

## How it works

### Memory

The emulated PC stays: the 1 MB address space (`mem[]`), DOS (`src/dos/dos.c`), the BIOS, the
VGA, the timer, the mouse and keyboard, EMS. The program's data lives in it at the same
addresses as in the other builds, because the C of `src/game` addresses it as the original does
(near pointers into the data segment, far pointers, the stack).

`machine_load` (`src/dos/standalone.c`, in place of `src/dos/loader.c`) reads no file. The data
segment (DGROUP, segment `1C6A`) gets its initial contents from `src/game/data_segment.c`, its
far pointers to code relocated to the load segment `0110` as DOS would. Every other byte starts
as zero: the program's code is not in memory at all. The data the program keeps outside its data
segment (the trade routes' segment, a few words in code segments) starts as zeros in
`VICEROY.EXE` too (`src/game/data_segment.h`).

The overlays keep their segments (from `B000`, one after another, as `src/dos/loader.c` places
them), since the C of `src/game` and the data the program keeps hold addresses in them. Their
sizes are the one fact about the program's layout the standalone build needs from outside
`src/game`; with the .RTLink thunks' addresses and targets (below), they are committed in
`src/dos/standalone_layout.h`, made by `tools/standalone_layout.py` from the map that
`tools/rtlink.py` makes of the player's `VICEROY.EXE` (`make flat`). Addresses and sizes only.

### Calls

Every function of the program has a C version in `src/game`, defined with the `LIFTED_*` macros
of `src/game/lift.h`. In the standalone build (`-DRECOL_STANDALONE`) those macros make each
entry run its C body and return as the original did; nothing else (no check against an
original, no `RECOL_ORIGINAL`, no `RECOL_VERIFY`).

Calls by name (`call_far_function(name, ...)`, `CALLF`, a plain `name()`) are direct C calls, as
in the other builds. The names come from `re/names.txt`; `tools/lift_table.py --standalone`
generates `build/standalone/recomp.h` (their declarations) and `build/standalone/lift_table.c`
from `re/names.txt` and `src/game` only (no game file is read):

- `standalone_functions`: every function with C, and its original address (overlay, segment,
  offset);
- for each named function without C of its own, a stand-in that calls the C function at its
  address: these are the `*_alias` names, the same code as a replacement reached through another
  segment (overlay 08's code reached from its segment 0000, and so on);
- for each `orig_NAME` (the original of a replacement, which the macros and a few checks name), a
  stand-in that ends the program with the name.

Calls by address are the program's far and near pointers to code: procedure tables and
callbacks kept in its data (the mouse pointer's procedures at `DS:07DA`, the timer's callback,
the C library's start and exit tables, the hooks), the procedures madspack and its FAB coder are
given, the sound driver's entries, the interrupt vectors the program installs (the timer at int
8, the mouse driver's handler). They go through `cpu_call_far`, `cpu_call_near` and `cpu_int`
(`src/dos/cpu.c`), as in the other builds. At start-up `standalone_resolve`
(`src/dos/standalone.c`) puts every entry of `standalone_functions` at its real segment in
`recomp_table`, sorted, and `cpu_call_far` looks a call's address up there:

1. the address itself (segment and offset);
2. a vector the program kept and chains to (`F000:n`): the machine's own handler, as before;
3. the same linear address under another segment:offset spelling (the aliases);
4. an .RTLink thunk: its code is not in memory, so `recomp_thunks` maps each thunk's address to
   the C function at its target (the C keeps a few thunk addresses as far pointers, for example
   madspack's read and write procedures at `1B2F:0EF2`–`0F10`);
5. otherwise the program ends with the address and where it is (`standalone_missing`): "a call
   to SSSS:OOOO (overlay N, offset X | image SSSS:OOOO), which has no C function". Nothing is
   interpreted.

The machine layer calls the program's interrupt handlers and the mouse driver's handler the same
way (`cpu_int`, the mouse's `cpu_call_far`), so they reach the C directly.

### The C library's start and end

The original start-up of Microsoft C (`_astart` at `0D1D:0150`, `_setenvp`, `_setargv`,
`_cinit`) is still the original code in the other builds. `src/game/standalone.c` does what it
does, on the emulated machine, then calls `program_main` (overlay 25) with `argc`, `argv` and
`environ`, and `exit` with its result:

- the stack in the data segment (`SS` = DGROUP, its top `0xE944`), at most 64 KB of data
  segment (`_asizds`), the near heap's descriptor at `DS:2778` with its first block just above
  the stack's top, the program's memory block cut to the data segment's end (DOS function 4Ah),
  `_psp`, the data segment's zeros from `2CC6` to `A8B0`;
- `environ`: the environment's strings copied to the heap with their pointers (`_C_FILE_INFO`
  copied without one);
- `argc` and `argv` below the stack's top: `argv[0]` the program's path from the environment
  (`C:\VICEROY.EXE`), then the command line split as the original splits it (`RECOL_COMMAND_LINE`
  gives one for tests);
- `_cinit`: the divide error's vector kept, `_C_FILE_INFO`'s handle flags taken, the first five
  handles' device flags.

Three functions of the C library that the other builds leave to the original have C here
(`STANDALONE_FAR`, at their addresses in `re/names.txt`):

- `crt_exit` (`exit`): the atexit and exit tables run as the original runs them (the streams
  flushed), then the program ends with the status;
- `crt_execv` (`execv`, which `program_chain` uses to run `OPENING.EXE` or `CLOSING.EXE`): the
  program ends instead (the other builds refuse the exec, print "Chain failed." and exit);
- `crt_fatal_error` (`_amsg_exit`): the run-time error's message (R6000 ...) and the end.

## What it does not do

- **No music and no sound effects.** The sound drivers (`ASOUND.COL` and the others) are x86 code
  the game loads at run time; the standalone build runs none, so DOS refuses to load them and
  the game goes on without a driver, as with `RECOL_NO_SOUND_DRIVER` in the other builds. The
  emulated sound hardware (OPL2, Sound Blaster) is there, waiting for a driver in C.
- **No other program.** `execv` ends the program (above). The original's own exits from the game
  (the opening and closing programs) are not run, in any build.
- **The divide error** ends the program with the machine's "divide error" instead of the C
  library's R6003 message: the original start-up points interrupt 0 at a handler inside its code
  (`0D1D:0213`) that has no C version, so the standalone start-up leaves the vector alone.
- **DOS's critical error handler** (int 24h, installed by `game_file_test_open` at `0C32:000C`)
  has no C version; the emulated DOS never raises int 24h, so it is never called.
- **The C library's exit checks** (`crt_null_check`'s test of the data segment's start for null
  pointer writes, `crt_restore_vectors`) are not done: DOS ends with the program.
- **Code bytes.** Any read of the program's code as data finds zeros. None is known.
- **Untested addresses.** A call by address to anything without C (a mid-function entry the
  original reaches by a computed jump, a procedure only some path stores) ends the program with
  its address. The scripted games run so far (`tests/verify_lifted.py` with `RECOL_BINARY`, 3 turns;
  `tests/standalone_compare.py`) found none, but they do not reach every path (Europe, combat,
  diplomacy, independence, loading a saved game and the web build are not yet tried).
- `RECOL_VERIFY`, `RECOL_ORIGINAL`, `RECOL_INTERPRET`, `RECOL_LEARN` and `RECOL_BUILTIN_DATA` have no
  effect (there is no original); `RUN_ORIGINAL` and `orig_NAME` end the program with the name.

## Checking it

```sh
make standalone build/recol-independent
python3 tests/standalone_compare.py GAME_DIR [CYCLES]
```

plays the scripted game of `tests/verify_lifted.py` in the standalone build (its copy of the game
folder without `VICEROY.EXE`) and in the independent build (without its sound driver, with the
built-in data segment), and compares their screenshots.
