# reCol

A reverse engineered version of *Sid Meier's Colonization* that builds and runs natively on
Linux, macOS and Windows, and in web browsers.

**[▶ Play reCol in your browser](https://richardpenman.github.io/recol/)** or 
**[⬇ Download for Linux, macOS or Windows](https://github.com/richardpenman/recol/releases/tag/latest)**.

<p>
<img src="docs/screenshots/title.png" width="320" alt="The title screen">
<img src="docs/screenshots/map.png" width="320" alt="The map: a new colony on the coast">
<img src="docs/screenshots/natives.png" width="320" alt="Meeting the Apaches">
<img src="docs/screenshots/europe.png" width="320" alt="Europe: the docks and the market">
</p>

The repository holds no part of the game, apart from the four small screenshots above. The
standalone build (below) plays without it, on reCol's own free asset pack (`assets/`, CC0:
placeholder art and texts for now, real art on its way: [docs/ASSETS.md](docs/ASSETS.md),
[docs/ART_SPEC.md](docs/ART_SPEC.md)), with [FreeCol](https://github.com/FreeCol/freecol)'s music
and sounds when they are next to it (the downloads have them; `make freecol-assets` fetches them;
not part of reCol: Licence, below); give it your own copy of Colonization (e.g. GOG's) and it
uses the classic pictures, sprites, fonts, texts, map, music and sounds instead. The other builds
need your copy: its folder with `VICEROY.EXE`. Everything derived from it (including the
recompiled code) goes into `build/`, which is not committed.

## Status

**The game is playable** on Linux, Windows, macOS and in browsers, from the title through new
games, saving and loading, with the AdLib music and the digitized sound effects. It runs the
program's own code, recompiled to C:

- **Static recompiler** (`tools/recomp/`): every function of `VICEROY.EXE` (resident code and the
  31 .RTLink overlays, 1,333 functions and about 137,000 instructions) becomes a C function over
  an emulated 8086/286 state (registers, lazily evaluated flags, 1 MB of memory). Calls stay
  calls, jumps become gotos, jump tables switches. The translation of every instruction form in
  the program is checked against the Unicorn CPU emulator (`make insn-test`).
- **The PC around it** (`src/dos/`): DOS (files in the game folder, memory blocks, the PSP), the
  BIOS, VGA mode 13h and its palette, keyboard, mouse (with the program's event handler), the
  timer, EMS (where the sound drivers keep the effects), and the sound hardware the drivers
  expect: an OPL2 FM synthesizer for the AdLib music, a Sound Blaster 16 with DMA for the
  effects, an MPU-401. The drivers (`*SOUND.COL`) are
  loaded by the game as on DOS and run in a fallback 286 interpreter, which also catches any code
  the recompiler did not see.
- **Platform** (`src/platform/`): SDL2, the 320x200 screen shown at 4:3.
- **Reference harness** (`harness/`): the original in DOSBox-X, driven by the same scripts. With
  the same random seed (`RECOL_SEED`, `harness/patch_seed.py`) the recompiled game reaches the
  same states and screens.
- **Reconstructed formats** ([docs/FORMATS.md](docs/FORMATS.md)): the MADS engine's MADSPACK/FAB
  containers, `.PIK` pictures, `.SS` sprite sets, `.FF` fonts and the palette, in C
  (`src/engine`) and Python; `build/recol-viewer` shows every picture and sprite set.

**The opening and the ending** are the game's two other programs, `OPENING.EXE` (the
MicroProse logo, then the voyage to the New World with the credits, before the menu) and
`CLOSING.EXE` (the celebration after the war of independence is won). reCol plays them in C,
reverse-engineered from the programs (`src/game/opening.c`, `closing.c`, on the MADS library they
share with the game, `src/game/cinematics.c`), in every build: the opening at the start, as
`COLONIZE.BAT` runs it (`opening -g`, then the game with `-o`), the ending when the game runs
`closing -gok`, and the opening again after a demonstration (`src/dos/programs.c`: the game's
chaining through DOS's EXEC runs the next program in place of the last). A key or a click skips
them, as in the originals; `RECOL_OPENING=0` starts the game without the opening.
`tests/verify_opening.py GAME` compares them with the originals, interpreted, screen by screen.

Every function of the program has a descriptive name in `re/names.txt` (1,333, which the
generated C uses) and is replaced by hand-written C in `src/game`
([docs/FUNCTIONS_LEFT.md](docs/FUNCTIONS_LEFT.md): the last ones, and what the recompiler emitted
that was not a function), with the
game's data layout in `src/game/game.h` (the save file is read straight into the data segment:
units, colonies, nations, tribes, villages, the unit types and buildings from NAMES.TXT, enums
for unit types, goods, buildings, specialties and founding fathers). Each replacement is
checked against the recompiled original call by call: `tests/verify_lifted.py GAME` plays a
scripted game (to the coast, founding a colony, turns and reports) with `RECOL_VERIFY=all`.
The functions are getting typed C signatures and direct C calls in place of the original's
calling convention on the emulated machine, still checked call by call
([docs/NATIVE_SIGNATURES.md](docs/NATIVE_SIGNATURES.md); `tools/native_progress.py` counts what is
left). The drawing is moving onto a renderer interface, so that normal play can use the HD
renderer alone and the 8-bit one stay as the checks' reference
([docs/RENDERER.md](docs/RENDERER.md)).

## Building and running

There are three builds. The **independent build** needs no game files to build: it runs the
program's code from your `VICEROY.EXE`, loaded at start, in the interpreter (with the
hand-written C of `src/game` taking over the functions it replaces). The downloads have it (as
`recol-independent`) next to the standalone build (`recol`, below), with the free asset pack and
FreeCol's music and sounds; the browser version is the standalone build, the independent one in
its `independent/` folder; `.github/workflows/build.yml` makes them after every commit:

```sh
make build/recol-independent                # Linux or macOS; then: build/recol-independent GAME_DIR
make windows-independent                    # build/windows-independent-x86_64 (see Windows from Linux)
make macos-independent                      # build/macos-independent-aarch64/reCol.app
make web-independent                        # build/web-independent
make standalone freecol-assets              # build/recol-standalone, build/freecol (below)
make windows-standalone macos-standalone    # build/windows-standalone-x86_64, build/macos-standalone-aarch64
make web-standalone web-freecol             # build/web-standalone, with FreeCol's files as freecol.data
```

The **recompiled build** (`make build/recol GAME=...`, below) turns your `VICEROY.EXE` into C at
build time, so it needs the game to build, and its recompiler needs about 2 GB of memory. It is
optional: the tests (`tests/verify_*.py`) run on the independent build, which checks the
hand-written C against the original the same way (`RECOL_BINARY=build/recol` runs them on this one).

The **standalone build** (`make standalone`: `build/recol-standalone`; `make web-standalone`)
needs no `VICEROY.EXE` at all: no recompiled code, no interpreter, only the hand-written C of
`src/game`. It needs no Colonization either: started with no folder (or an empty one) it plays
on the free asset pack, `assets/` next to it or one folder up (`$RECOL_ASSETS`), keeping its saved
games in the player's data folder; given Colonization's folder, it reads the game's own pictures,
texts and other files from it, the pack filling in only what the folder lacks
([docs/ASSETS.md](docs/ASSETS.md)). In the browser, the standalone page starts at once and offers
the Colonization folder as an option. It plays the
music and the sound effects with the game's four sound drivers written in C (their music and
instruments read from the player's files): `ASOUND.COL` (AdLib, the default:
`src/game/adlib_driver.c`), `PSOUND.COL` (Sound Blaster 16 / Pro Audio Spectrum OPL3:
`src/game/pas_driver.c`), `RSOUND.COL` and `GSOUND.COL` (Roland MT-32 and General MIDI on an
MPU-401: `src/game/midi_driver.c`), all with the digitized effects on the configured Sound
Blaster (`src/game/sound_digitized.c`). reCol has no MIDI synthesizer yet: with the MIDI drivers
the MIDI bytes reach the emulated MPU-401 and go no further, in every build. Without
Colonization's drivers, a fifth driver in C (`src/game/files_driver.c`) plays music and sound
effect files instead: FreeCol's (`make freecol-assets` downloads them into `build/freecol`, which
the program finds next to it or one folder up, `$RECOL_FREECOL`), or the player's own in the
custom folder ([docs/ASSETS.md](docs/ASSETS.md)). See [docs/STANDALONE.md](docs/STANDALONE.md).

What to install first:

- **Linux:** a C compiler, make, Python 3, `libsdl2-dev` and `pkg-config`.
- **macOS:** `xcode-select --install` and `brew install sdl2 pkg-config python`.
- **Windows:** in an [MSYS2](https://www.msys2.org) UCRT64 shell,
  `pacman -S make python mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-pkgconf`.

Then (the recompiler needs Python with capstone, which `make venv` installs in `.venv`):

```sh
make venv
make                                        # build/recol-independent (and build/recol-viewer)
build/recol-independent /path/to/MPS/COLONIZE   # or: make run GAME=...
make build/recol GAME=/path/to/MPS/COLONIZE # optional: the recompiled build
```

Without an argument the game looks for a folder named `game` next to the program (next to
`reCol.app` on macOS), then in the program's own folder: the program (or `reCol.app`) can
also go into the Colonization folder itself. The game writes its saves and settings in that folder, as the original
does. Keys and mouse are the original's; F11 or Alt+Enter toggles fullscreen. The first build
of the recompiled one takes several minutes (the generated code is large); later ones compile only what changed.

Options (environment variables): `RECOL_OPENING=0` (no opening animation), `RECOL_MUSIC=adlib|sb16|roland|gm|midi|files|none` (default AdLib:
the music through the emulated OPL2; `sb16` the Sound Blaster 16's OPL3 driver, `PSOUND.COL`,
whose second half the emulated OPL2 does not play; `roland`, `gm` the MIDI drivers and `midi`
CONFIG.COL's own card, silent for now: no MIDI synthesizer; `files` the music and effects files
even with Colonization's drivers there), `RECOL_FREECOL=DIR|none` (FreeCol's files' folder),
`RECOL_SEED=N` (a fixed random seed), `RECOL_HD=0|2|3|4|6|8` (the HD renderer, 4 by default: a full-colour picture at that many times the game's resolution, with full-colour art where there is some, `hd/` in the custom folder or the pack; 0 shows the 8-bit picture as before (the 8-bit renderer alone in the builds that run the original's code, the HD renderer at the game's resolution in the standalone build); `RECOL_HD_SMOOTH=1` smooths the 8-bit art instead of enlarging it: [docs/HD.md](docs/HD.md)), `RECOL_SIDES=colour|blur|edges|black` (what fills a wider window beside the 320x200 screens: the screen's dominant colour, the same on both sides, the default; the screen blurred; its edges carried outwards; or black. Art of your own for a screen's sides goes in `custom/sidebar/NAME.png`, NAME the screen's picture as `RECOL_SCREEN_NAMES=1` prints it; `make build/sides_preview` shows every picture with the sides), `RECOL_FIXES=none|all|name,...` (fixes for the original's bugs, on by default: [docs/FIXES.md](docs/FIXES.md)), `RECOL_SCRIPT=file` with `RECOL_SHOTS=dir`
(scripted input and screenshots, the harness's commands), `RECOL_WAV=file` (record the sound).

### macOS from Linux

`make macos GAME=...` cross-compiles `build/macos-aarch64/reCol.app` (Apple Silicon;
`MACARCH=x86_64` for Intel Macs) with Zig and SDL2's macOS framework in `toolchain/sdl2-macos`
(from SDL2's release .dmg). The app is not signed by a developer: the first time, open it with
right-click, Open (or `xattr -dr com.apple.quarantine reCol.app`). On a Mac, `make` builds
natively as on Linux.

### Windows from Linux

`make windows GAME=...` cross-compiles `build/windows-x86_64/recol.exe` (with `SDL2.dll`) using
[Zig](https://ziglang.org) 0.13 in `toolchain/zig` and SDL2's MinGW development release in
`toolchain/sdl2-mingw`; `WINARCH=x86` makes a 32-bit build (which 32-bit Wine runs). The 32-bit
build under Wine gives the same screens as the Linux build.

### Browser version

`make web GAME=...` builds `build/web` (a page, `recol.js` and `recol.wasm`, and `recol-jspi.js`
and `recol-jspi.wasm`, the faster build the page loads in the browsers that have JSPI; no server-side
code) with Emscripten from `toolchain/emsdk` (install it there with
`git clone https://github.com/emscripten-core/emsdk toolchain/emsdk && toolchain/emsdk/emsdk install latest && toolchain/emsdk/emsdk activate latest`)
or from `PATH`. `make serve` serves it at http://localhost:8000. The page asks for the
Colonization folder and keeps the files, and the saved games, in the browser (IndexedDB);
nothing is uploaded. `make test-web` runs it in headless Chromium (Playwright).

## Custom files

Any of the game's files can be replaced by your own, one at a time, without changing the game's
folder: put them in a folder named `custom` inside it (or the folder `RECOL_CUSTOM` names). The
browser version takes the `custom` folder along with the game's when you choose the folder.

- `NAME.EXT`: any file as it is (`GAME.TXT`, a map, a sound, a picture in the game's format)
- `NAME.png`: the picture `NAME.PIK`, or the font `NAME.FF` as a font sheet
- `NAME/000.png`, `NAME/001.png` ...: sprites of the sprite set `NAME.SS` (the others stay the
  game's own: you can replace a single unit's sprite)
- `NAME.gpl`: the palette `NAME.PAL` (a GIMP palette); `NAME.EXT.hex`: any file as hexadecimal
  text (the forms are in [docs/ASSETS.md](docs/ASSETS.md))

`make custom-template GAME=...` exports every picture and sprite in that layout to
`build/custom`, as PNGs with the game's palette: edit them keeping the palette and the colours
stay exact; other PNGs are matched to the nearest of the game's 256 colours (and their
transparent pixels are transparent in sprites). The conversion is in `src/platform/custom.c`
(PNG decoding by [LodePNG](https://github.com/lvandeve/lodepng), in `src/third_party`, under
the zlib licence).

## Tools

```sh
make insn-test GAME=...                     # the recompiler and interpreter against Unicorn
make test GAME=...                          # the C asset decoders against the Python ones
make test-pointer                           # the mouse pointer over the window's side bars (no game files)
make ref-game GAME=...; python harness/refrun.py SCRIPT OUT   # the original, scripted
make flat GAME=...                          # build/viceroy_flat.exe: overlays in place
make decomp                                 # Ghidra analysis + decompiled C (build/decomp)
make assets GAME=...                        # every picture and sprite set as PNG
```

The free asset pack ([docs/ASSETS.md](docs/ASSETS.md), [docs/ART_SPEC.md](docs/ART_SPEC.md)):
`tools/make_placeholders.py` (the placeholders), `tools/art_spec.py` (the art spec),
`tools/generate_art.py` (optional: the spec's images and videos with the Gemini API, from
`$GEMINI_API_KEY`), `tools/import_art.py` (generated images into the pack), `tools/art_preview.py`
(contact sheets, a test map); `python3 tests/pack_run.py` plays a new game, saves and loads with no
Colonization at all.

Strategies for the computer players and all-AI trials ([docs/AI_STRATEGIES.md](docs/AI_STRATEGIES.md)):
`tools/ai_trials.py --games 4 --rotate baseline,trader,militarist,expansionist` plays headless games in
which the computer plays all four nations (the original AI, its knobs, strategies in C) and reports
each (results.json, a timeline, the territory's picture) in `build/ai_trials`.

Development aids: `tools/recomp/disasm.py EXE SEG:OFF` disassembles the recompiler's memory
image; `RECOL_TRACE_DOS`, `RECOL_TRACE_CALLS` (or `RECOL_TRACE_AFTER=ms`),
`RECOL_TRACE_INTERP`, `RECOL_TRACE_EXIT` trace the program; `tools/recomp/learn.sh` runs
the game and adds entry points the interpreter had to run to `re/entry_points.txt`.

`make decomp` needs Ghidra 11.4.3 in `toolchain/` (the last Ghidra that runs on JDK 21) and
takes about 15 minutes. The recompiler also uses its function list when present.

## Layout

| Path | What |
| --- | --- |
| `tools/recomp/` | The recompiler, its instruction tests, disassembler |
| `src/dos/` | The emulated PC: CPU helpers, interpreter, DOS, BIOS, ports, sound |
| `src/game_main.c` | The game |
| `src/game/` | The C replacing the program's functions (the LIFTED macros); the helpers they share are in `helpers.h`, once each (`tools/find_duplicates.py` lists any function written twice) |
| `src/engine/` | The MADS engine's resources and drawing, reconstructed |
| `src/viewer.c` | The asset viewer |
| `src/platform/` | SDL2: screen, input, audio, files |
| `re/` | Entry points for the recompiler, Ghidra scripts |
| `harness/` | The original in DOSBox-X, scripted |
| `web/` | The browser page |
| `assets/` | The free asset pack (CC0): pictures, sprites, fonts, palette, texts in editable forms |
| `tests/` | Decoder cross-check, browser smoke test |
| `tools/` | Format decoders, the overlay unpacker |
| `docs/` | Notes on the formats and the reconstruction |

## Licence

reCol's code is under the [MIT licence](LICENSE). The free asset pack in `assets/` is CC0
([assets/LICENSE.md](assets/LICENSE.md)), but for the free fonts it is made from, kept unmodified
with their licences in `assets/fonts/source/` ([CREDITS.txt](assets/fonts/source/CREDITS.txt)):
Pixel Operator by Jayvee Enaguas (CC0; the messages, menus and name plates), Tom Thumb by Robey
Pointer and Brian Swetland (CC0, also offered as MIT and CC-BY 3.0; the small text and the
King's) and Pinyon Script by Nicole Fally and Eben Sorkin (SIL Open Font License 1.1; the
Declaration's handwriting). The pack's font sheets and handwriting sprites drawn from them are
CC0 like the rest of the pack. LodePNG, in `src/third_party`, is under the zlib licence, stb_vorbis (`src/third_party/stb_vorbis.c`) public domain or MIT
(`src/third_party/LICENSE.stb_vorbis`), PL_MPEG (`src/third_party/pl_mpeg.h`, the opening's and
the ending's videos) MIT (`src/third_party/LICENSE.pl_mpeg`). *Sid Meier's Colonization* itself, its program and its assets are not part of reCol and
are not covered by these licences: the player provides their own copy.

**FreeCol's music and sounds** are not part of reCol either, and never in its repository. They
are FreeCol's ([github.com/FreeCol/freecol](https://github.com/FreeCol/freecol)), under FreeCol's
licences: the GPL v2 (FreeCol's licence for most of its content: the menu music, the anthems,
the sound effects) and CC BY 4.0 (Alexander Zhelanov's and Stian Grenborgen's music). The build
downloads them (`make freecol-assets`, `tools/fetch_freecol.py`) from FreeCol's repository at the
commit `tools/freecol_assets.txt` pins, each checked against its SHA-256, into `build/freecol/`
with the GPL v2's text, FreeCol's notices and `CREDITS.txt` (each file's author, licence and
source); the downloads ship that folder as it is, as `freecol/`, next to the program, and the
browser version as a data file of its own (`freecol.data`). The program only reads them, as it
reads the player's Colonization: they are separate works, kept separate, under their own terms.
