# The standalone build

`build/recol-standalone` (`make standalone`; `make web-standalone` for the browser) is the third
build of reCol, next to the recompiled one (`build/recol`) and the independent one
(`build/recol-independent`). It needs no `VICEROY.EXE`, at build time or at run time, and it has:

- no recompiled code (nothing from `build/recomp`, nothing made from the player's program);
- no x86 interpreter (`src/dos/interp.c` is left out);
- no verifier (`lift_verify_call` and the memory snapshots are left out of `src/game/lift.c`).

The program runs entirely from the hand-written C of `src/game`. It reads the game's other files
(pictures, sprites, fonts, the palette, the texts, the map) from the custom folder and the
player's folder as the other builds do, and what neither has from the free asset pack
(`assets/`, docs/ASSETS.md): with no Colonization at all, everything comes from the pack, and the
saved games go to the folder given or the player's data folder. A Colonization folder is
recognised by `VICEROY.PAL` instead of `VICEROY.EXE`.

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

- `standalone_functions`: every function, all with C (lift_table.py refuses a named function
  without C), and its original address (overlay, segment, offset);
- for each copy of a function (`re/names.txt`'s `copy` lines: the same bytes at another
  address), an entry of `standalone_functions` at the copy's address with the function's C;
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

The start-up of Microsoft C (`crt_start`, `_astart` at `0D1D:0150`, the program's entry, with
`crt_setenvp`, `crt_setargv` and `crt_cinit`) is in C in every build (`src/game/crt_start.c`):
it does what the original does, on the emulated machine, then calls `program_main` (overlay
25) with `argc`, `argv` and `environ`, and `exit` with its result:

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

The end is the original's too: `crt_exit` (`exit`: the atexit and exit tables, the check for null
pointer writes, the vectors put back, DOS's exit), `crt_fatal_error` (`_amsg_exit`: the run-time
error's message, R6000 ..., and `_exit(255)`), and `crt_execv` (`execv`, which `program_chain`
uses to run `OPENING.EXE` or `CLOSING.EXE`), which goes as far as DOS's exec (`src/game/crt_spawn.c`).
There DOS's exec (4Bh, function 3) runs the game's own programs, in C, in its place
(`src/dos/programs.c`, below), as in the other builds; any other program DOS refuses, and the
program prints the library's "not enough memory on exec" message and ends with 255.

### The opening and the ending

`OPENING.EXE` and `CLOSING.EXE` are C in every build: `src/game/opening.c` and `closing.c`, each
reconstructed from its program's module (`opening.obj`, `closing.obj`: Microsoft C, whose
debugging information, CodeView's, the programs keep, names their routines and variables), and
`src/game/cinematics.c`, the part of the MADS library they use (pictures, sprite series, the
buffers' rectangles, the font, the palette and its fades, the dissolve onto the screen, the timer's
interrupt, the keys and the mouse, the text files, the sound driver's loading and commands: the
same library as `VICEROY.EXE`'s, so the drawing follows `src/game/draw.c`). They run on the
emulated PC between two runs of `VICEROY.EXE` (`src/dos/programs.c`): the machine reset as DOS
leaves it for a new program (its memory, the interrupt vectors), the screen and the palette kept;
their pictures and sprites in the host's memory, the screen in the VGA's, the clock the PC's (the
timer's interrupt counted from its time: the music ticks 61 times a second as with the original),
the sound driver the configured `*SOUND.COL` loaded into the emulated memory and called through its
entries as the game calls it (its C, `src/game/sound_drivers.c`). `play_opening` and `play_ending`
(`src/game/programs.h`) are their only entries. In the standalone build a video takes the
animation's place when the custom folder has one, or the pack has one and the game's folder lacks
the animation (`src/game/video.c`: docs/ASSETS.md, "The opening and the ending: video").

The sequence: `opening -g` at the start (the logo, the voyage; a key or a click skips each) chains
to `viceroy -o` (the game keeps the opening's last screen under its menu); the game won,
`closing -gok` (after `COLONY10.SAV` is saved) chains to `viceroy -ow` (the game reloaded, the
score shown); a demonstration's end, `opening -od`, to `viceroy -od`. `tests/verify_opening.py`
compares them with the originals interpreted from the player's files (`RECOL_DOS_PROGRAM`), screen by
screen at each tick of their clocks, and their calls of the sound driver.

### Sound

The game loads its sound driver at run time (`*SOUND.COL`, DOS's exec with function 3, "load
overlay") and calls it through the five entries of its header (`src/game/sound_driver.c`). All
four drivers have their code in C, written from their disassembly (`src/game/sound_c_driver.h`):

| file | music card (CONFIG.COL; `RECOL_MUSIC`) | C | music |
|---|---|---|---|
| `ASOUND.COL` | 0x10 AdLib (`adlib`, the default) and the Sound Blasters' FM | `adlib_driver.c` | OPL2: six music voices, three effects' |
| `PSOUND.COL` | 0x20 Sound Blaster 16 (`sb16`), 0x21, 0x22 Pro Audio Spectrum | `pas_driver.c` | OPL3: six four-operator voices, three effects' |
| `RSOUND.COL` | 0x30, 0x31 Roland MT-32 (`roland`) | `midi_driver.c` | MIDI on the MPU-401 |
| `GSOUND.COL` | 0x38 General MIDI (`gm`) | `midi_driver.c` | MIDI on the MPU-401 |

The four share a module for the digitized sounds (`COLDIG.BIN`, read into EMS at init, played on
the Sound Blaster CONFIG.COL names, by DMA, a block at a time from its interrupt), linked at
another place in each (`GSOUND.COL`'s an older version): `src/game/sound_digitized.c`, with each
driver's addresses (`DigitizedLayout`). `RSOUND.COL` and `GSOUND.COL` are two versions of one
program: one engine with each one's addresses (`MidiLayout`) and branches where they differ.
`src/game/sound_drivers.c` holds the rest they share (which driver is loaded, the calls to it, the
PAS mixer driver's lookup).

DOS loads the player's file as in the other builds (its image in memory: the music's scores, the
instruments, the variables, which the C reads and writes where the original does; its code bytes
are there but not run), and a call to an address in it (its entries, the interrupt handlers it
installs) goes to the C (`machine_foreign_call`, then `sound_c_driver_call`). The C knows a
driver by a checksum of its code: another version is refused (the standalone build then goes on
silent, as with `RECOL_NO_SOUND_DRIVER`).

Without Colonization there is no driver to load: DOS then loads a fifth driver in its place,
`src/game/files_driver.c`, if the layers have music or effects files (or with `RECOL_MUSIC=files`
in place of any): the same five entries, a header in the driver's memory as the drivers' files
have, the game's commands (the AdLib driver's numbers) played from Ogg Vorbis or WAV files
(`src/platform/sound_files.c`, stb_vorbis) mixed into the same output as the emulated cards.
FreeCol's music and sounds (`make freecol-assets`, `freecol/` next to the program) give it a
piece for every piece of the game's music and some of the effects; the player's own files in the
custom folder come first (docs/ASSETS.md, "Music and sound effects"). With Colonization's drivers
in the folder it is never loaded: the game sounds as before, in every build.

All the builds use the C (`RECOL_ORIGINAL=adlib_driver`, `pas_driver`, `roland_driver` or
`gm_driver` interprets the original in the other two); `tests/verify_sound_driver.py` checks each
against its original:

- a scripted game played with the original and with the C writes the same values to the sound
  ports (OPL, MPU-401, Sound Blaster, DMA controllers, interrupt masks) at the same (virtual)
  times, and records the same sound (`RECOL_WAV`), sample for sample: the C does what the x86
  does, the interrupts polled where the interpreter polls them;
- every call to the driver (its commands, ticks, services and interrupts: `<name>_command` ...)
  run twice from the same state with `RECOL_VERIFY`, the original's and the C's registers, memory,
  sound port writes and interrupt polls (`RECOL_VERIFY_POLLS`) compared;
- the standalone build plays the same game with the music and the sound effects. Its recording is
  not the same as the independent build's sample for sample: the two builds' clocks differ from
  the start-up on (which the independent build interprets, as `tests/standalone_compare.py` says
  of the screenshots), so the music starts and the effects come at other times; the sound ports'
  writes are the same ones until then.

## What it does not do

- **Without Colonization: FreeCol's music, synthesized effects, no opening or ending** (but for
  videos in the pack or the custom folder: docs/ASSETS.md; the pack has none yet). The pack
  has no music of its own but for two short pieces (a mission, a colonist trained): the files'
  driver plays FreeCol's when they are next to the program (the downloads have them), and
  without them the game has no music (docs/ASSETS.md). The effects are the pack's own,
  synthesized by `tools/make_sounds.py` (shots, cannon, hooves, cries, hammers, bells, ...);
  FreeCol's replace the few it has (combat, ships sunk, wagon trains, colonies). The pack's
  art is placeholders; its texts are written afresh, its fonts made from free fonts, its
  palette and its water's colour cycle its own (`tools/pack_palette.py`). "Start a Game in
  AMERICA" plays on FreeCol's map of America, converted (`make freecol-assets`: `map/AMER2.MP` in
  FreeCol's files); the pack has no map of its own, so without FreeCol's files it cannot start
  such a game (docs/ASSETS.md).

- **No MIDI synthesizer.** With `RSOUND.COL` and `GSOUND.COL` the music leaves the emulated
  MPU-401 as MIDI bytes, which go nowhere (`src/dos/midi.c`), in every build; and the emulated
  OPL is an OPL2, so `PSOUND.COL`'s OPL3 music plays only its first half's voices.
- **Untried paths.** The drivers' paths for the hardware the emulated PC does not have are in the
  C but not tried by the tests: the music cards other than the AdLib, the Sound Blaster 16 and the
  MPU-401 (the Sound Blaster Pro's and the PAS's mixers, card 0x22, the MT-32 on card 0x31), the
  digitized cards other than the Sound Blaster 16 (0x20), the MPU-401's time-outs and
  `GSOUND.COL`'s MPU-401 interrupt; and the score instructions and commands the scripted game does
  not reach. A few procedures nothing calls are not in C.
- **No other program** than the game's three: `OPENING.EXE` and `CLOSING.EXE` are C (below);
  `MAPEDIT.EXE` and the installer are not run.
- **The divide error's and DOS's critical error's handlers** have C (`crt_divide_error_handler`,
  the C library's at `0D1D:0213`, which `_cinit` installs in the standalone start-up too: the
  run-time error R6003 and the end; `critical_error_handler`, `game_file_test_open`'s at
  `0C32:000C`), but no test reaches them: the game divides by zero only on bad data, and the
  emulated DOS never raises int 24h.
- **The C library's exit checks** (`crt_null_check`'s test of the data segment's start for null
  pointer writes, `crt_restore_vectors`) are not done: DOS ends with the program.
- **Code bytes.** Any read of the program's code as data finds zeros. None is known.
- **Untested addresses.** A call by address to anything without C (a mid-function entry the
  original reaches by a computed jump, a procedure only some path stores) ends the program with
  its address. The scripted games run so far (`tests/verify_lifted.py` with `RECOL_BINARY`, 3 turns;
  `tests/standalone_compare.py`; with the pack alone `tests/pack_run.py`, `tests/pack_paths.py` and
  `tests/pack_combat.py`: a new game, Europe, saving and loading, independence and the war,
  diplomacy, the player's own saved games, combat: a village burned for its treasure, a native raid
  on a colony, a foreign unit, colony and artillery attacked, a fortress attacked, a dragoon
  attacking and defending, a unit fortified in the open attacked, ships damaged and sent to be
  repaired, a ship sunk with a soldier aboard) found none, but they do not reach every path (the
  web build is not yet tried without Colonization).
- `RECOL_VERIFY`, `RECOL_ORIGINAL`, `RECOL_INTERPRET`, `RECOL_LEARN` and `RECOL_BUILTIN_DATA` have no
  effect (there is no original); `RUN_ORIGINAL` and `orig_NAME` end the program with the name.

## Checking it

```sh
make standalone build/recol-independent
make freecol-assets                         # FreeCol's music and sounds in build/freecol
python3 tests/pack_run.py [CYCLES]          # no Colonization: the pack (and FreeCol's files; RECOL_FREECOL=none: without)
python3 tests/pack_paths.py [--saves GAME_DIR]  # the same: independence, loading a saved game, diplomacy
python3 tests/pack_combat.py [--compare GAME_DIR [--verify]]  # the same: combat (and the classic files, both builds)
python3 tests/standalone_compare.py GAME_DIR [CYCLES]
python3 tests/verify_sound_driver.py GAME_DIR [CYCLES] [adlib|pas|roland|gm ...]
```

The first plays the scripted game of `tests/verify_lifted.py` in the standalone build (its copy
of the game folder without `VICEROY.EXE`) and in the independent build (with the built-in data
segment), and compares their screenshots. The second checks the sound drivers in C against the
originals (above, Sound; `verify_sound_driver.py GAME_DIR 2 pas` one of them) and that the
standalone build plays them.
