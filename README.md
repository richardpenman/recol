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

## Setting up

```sh
make venv                                   # Python tools: capstone, Pillow, numpy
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
| `tools/` | Format decoders, the overlay unpacker |
| `re/ghidra_scripts/` | Ghidra scripts: seeding the overlay thunks, exporting the decompilation |
| `docs/` | Notes on the formats and the reconstruction |
