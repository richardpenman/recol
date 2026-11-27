# reCol

Goal: reconstruct the lost source of *Sid Meier's Colonization* (MicroProse, 1994; DOS version
3.0) as portable code that builds and runs natively on Linux, macOS and Windows, and in web
browsers (WebAssembly).

The repository holds no part of the game. You need your own copy (e.g. GOG's): its folder with
`VICEROY.EXE`, the pictures, sprites, fonts and texts. Everything the tools decode from it goes
into `build/`, which is not committed.

## Status

Early: the reverse-engineering foundation.

- **Graphics formats decoded** ([docs/FORMATS.md](docs/FORMATS.md)): MADSPACK containers with
  FAB compression, `.PIK` pictures, `.SS` sprite sets, `.FF` fonts, the palette. All 241 pictures
  and sprite sets decode.
- **The program unpacked**: `VICEROY.EXE` is a 16-bit Microsoft C program with .RTLink/Plus
  overlays. `tools/rtlink.py` reads its 31 overlays and 1,023 thunks and writes one flat
  executable with every overlay at a fixed address.
- **Decompiled**: Ghidra finds 2,686 functions in that executable (about 1,100 of them in the
  overlays, the game proper) and decompiles all but 10 (an address-space error still to look
  into), to `build/decomp`. DS is set to the data segment (DGROUP, `0x1B5A`) before analysis, so
  globals and strings appear as data references, not bare offsets.

- **The C code base started** (C11 + SDL2; Emscripten for the browser): the MADS engine's
  pictures, sprite sets, fonts and palette (`src/engine`) and the platform layer that stands in
  for the PC: the 320x200 VGA screen shown at 4:3, keyboard, mouse, timer, the game's files in any
  case (`src/platform`). For now it is an asset viewer: the title screen, then every picture and
  sprite set. `make test` checks the C decoders against the Python ones on all 246 files.

## Building and running

What to install first:

- **Linux:** a C compiler, make, Python 3, `libsdl2-dev` and `pkg-config`.
- **macOS:** `xcode-select --install` and `brew install sdl2 pkg-config`.
- **Windows:** in an [MSYS2](https://www.msys2.org) UCRT64 shell,
  `pacman -S make python mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-pkgconf`.

```sh
make                                        # build/recol
make run GAME=/path/to/MPS/COLONIZE         # or: build/recol /path/to/MPS/COLONIZE
make test GAME=/path/to/MPS/COLONIZE        # the C decoders agree with the Python ones
```

### Browser version

`make web` builds `build/web` (a page, `recol.js` and `recol.wasm`; no server-side code)
with Emscripten from `toolchain/emsdk` (install it there with
`git clone https://github.com/emscripten-core/emsdk toolchain/emsdk && toolchain/emsdk/emsdk install latest && toolchain/emsdk/emsdk activate latest`)
or from `PATH`. `make serve` serves it at http://localhost:8000. The page asks for the
Colonization folder and keeps the files in the browser (IndexedDB); nothing is uploaded.
`make test-web` runs it in headless Chromium (Playwright).

## Reverse-engineering tools

```sh
make venv                                   # Python tools: capstone, Pillow, numpy, Playwright
make flat GAME=/path/to/MPS/COLONIZE        # build/viceroy_flat.exe + build/viceroy_map.json
make assets GAME=/path/to/MPS/COLONIZE      # every picture and sprite set as PNG (build/assets)
make decomp                                 # Ghidra analysis + decompiled C (build/decomp)
```

`make decomp` needs Ghidra 11.4.3 in `toolchain/` (the last Ghidra that runs on JDK 21) and
takes about 15 minutes. `GHIDRA_MAXMEM` sets Ghidra's memory (default 1500M).

## Plan

Following the approach of [OpenCiv2](https://github.com/richardpenman/civ2):

1. **Inventory**: name the functions and globals of the decompilation, recover the game's data
   structures (colonies, units, nations, tribes, the map), starting from the MADS engine
   (graphics, sprites, fonts, menus, the mouse) and the save-file layout.
2. **Translation**: turn the decompiled code into portable C, one subject at a time.
3. **Platform layer**: what the game asks of DOS and the PC (VGA mode 13h, the mouse driver,
   keyboard, timer, files, sound drivers) implemented on SDL2; WebAssembly through Emscripten.
4. **Reference harness**: run the original deterministically (fixed random seed, virtual clock,
   scripted input) and record screenshots and random-number traces.
5. **Differential testing**: replay the same scripts on the reconstruction and require identical
   screens and traces.

## Layout

| Path | What |
| --- | --- |
| `src/engine/` | The MADS engine: resources and drawing |
| `src/platform/` | The PC the game ran on, over SDL2 |
| `src/main.c` | The program (for now the asset viewer) |
| `web/` | The browser page |
| `tests/` | Decoder cross-check, browser smoke test |
| `tools/` | Format decoders, the overlay unpacker |
| `re/ghidra_scripts/` | Ghidra scripts: seeding the overlay thunks, exporting the decompilation |
| `docs/` | Notes on the formats and the reconstruction |
