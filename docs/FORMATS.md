# Colonization file formats

What has been worked out about the files of *Sid Meier's Colonization* (DOS, version 3.0, as
sold by GOG). Colonization is built on MicroProse's **MADS** engine (the engine of *Rex
Nebular*, *Return of the Phantom* and *Dragonsphere*): its module names (`<Room>`, `<Kernel>`,
`<Matte>`, `<SpriteLoader>` …) are in `VICEROY.EXE`, and its graphics use MADS containers.

The decoders are in `tools/`; `tools/render_assets.py GAME_DIR OUT_DIR` renders every
picture and sprite set to PNG.

## MADSPACK containers (`.PIK`, `.SS`, `.FF`)

`tools/madspack.py`

| Offset | Size | |
| --- | --- | --- |
| 0 | 12 | `MADSPACK 2.0` |
| 12 | 2 | `1A 00` |
| 14 | 2 | item count (≤ 16) |
| 16 | 16 × 10 | item records: compression `u8` (0 stored, 1 FAB), flags `u8`, size `u32`, stored size `u32` |
| 176 | | the items' data, one after the other |

Unused records hold leftover memory and are ignored. An item whose stored size differs from its
size is FAB-compressed: `FAB`, a shift byte (10–13), then an LZ77 bit stream (literal bytes,
and copies with 8-bit or `16 - shift`-bit offsets), as in ScummVM's MADS engine.

## Palette (`VICEROY.PAL`)

256 × RGB, 6 bits per component (VGA DAC values, 0–63), then 256 bytes of per-colour flags.

## Pictures (`.PIK`)

`colassets.Pik`

- item 0 (8 bytes): height `u16`, width `u16`, then two words (unknown)
- item 1: width × height bytes of 8-bit pixels
- item 2 (optional): a 768-byte palette (6-bit RGB)

## Sprite sets (`.SS`)

`colassets.SpriteSet`

- item 0 (152 bytes): header: the frame count at +38 (`u16`; also the size of item 1 / 16), the
  size of item 3 at +148 (`u32`)
- item 1: per frame 16 bytes: data offset `u32`, data size `u32`, x `u16`, y `u16` (position
  in the artist's sheet), width `u16`, height `u16`
- item 2: 768-byte palette
- item 3: pixel data, a row at a time. Each row starts with a mode byte and ends with `FF`
  (the rest of the row transparent):
  - `FE`: literal pixels; `FE n c` inside the row is a run of `n` pixels of colour `c`
  - `FD`: pairs `n c` (a run of `n` pixels of colour `c`)
  - `FF` as the mode byte: an empty row; `FC`: end of the sprite (every sprite ends with it)
- colour `FD` is transparent

## Fonts (`.FF`)

`colassets.Font`

| Offset | Size | |
| --- | --- | --- |
| 0 | 1 | height |
| 1 | 1 | maximum width |
| 2 | 128 | widths: entry *i* is the width of character *i + 1* |
| 130 | 128 × 2 | offsets of the glyphs in the data (absolute), entry *i* for character *i + 1* |
| 386 | | glyphs: `height` rows of `ceil(width / 4)` bytes, 2 bits per pixel, high bits first (0 = background, 1–3 = the three text colours) |

## Sound (`.COL`, `COLDIG.BIN`, `COLONIZE.GOG`)

- `ASOUND.COL`, `GSOUND.COL`, `PSOUND.COL`, `RSOUND.COL`: MZ executables loaded by the game:
  the AdLib, General MIDI, Sound Blaster 16 / Pro Audio Spectrum (OPL3) and Roland drivers, with their music data (not yet decoded).
- `COLDIG.BIN`: digitised sound effects (not yet decoded).
- `COLONIZE.GOG` + `COLONIZE.DAT`: GOG's addition, the music as CD audio tracks (a BIN image and
  its cue sheet).

## The program (`VICEROY.EXE`)

`tools/rtlink.py`

A 16-bit real-mode DOS program built with Microsoft C 6/7 (its run-time library says 1990) and
linked with Pocket Soft's **.RTLink/Plus**: a resident image of 123,493 bytes (2,260
relocations, entry `110D:071D`) and 31 overlay segments (326,896 bytes of code, 8,471
relocations) stored after it in the same file and loaded on demand.

- **Overlay table**, at image offset `0x16EF0`: 32-byte entries; `+0` flags (`0x40` on some),
  `+4` code paragraphs, `+8` file offset (`u32`) of the overlay's header, `+14` entry number
  (overlay index + 1).
- **Overlay header**: `+0` total paragraphs, `+2` header paragraphs, `+4` `0x2BC`, `+6` first
  relocation, `+8` relocation count; relocations (offset, segment) relative to the code from
  `+16`; the code at header paragraphs × 16. The relocations point only at resident code
  (segments `0x0Cxx`–`0x0Dxx`) and at the thunks.
- **Thunks**: 1,023, in segments `0x181F`–`0x1B20`. A thunk to an overlay (658 of them) is
  `call far 110D:0DAB` (the loader), `jmp far 0000:offset` (the segment patched once loaded),
  then the overlay index (low 14 bits, from 1). A thunk to resident code (365) is
  `call far 110D:0D91`, then `jmp far` to its real target; it only keeps the overlay return
  chain intact.
- The loader (segment `0x110D`) finds the overlay's table entry at
  `cs:[0x399B] + (index - 1) × 2` paragraphs.

`tools/rtlink.py VICEROY.EXE -o build/viceroy_flat.exe -m build/viceroy_map.json` writes one
flat MZ executable: the resident image, its BSS and stack, then each overlay at a fixed segment
from `0x2A00`, with all relocations in the MZ table and each overlay thunk pointing at its
overlay; and a map of the overlays and thunks.

## Other files

| File | |
| --- | --- |
| `OPENING.EXE`, `CLOSING.EXE` | the opening animation and the ending (separate programs) |
| `MAPEDIT.EXE` | the map editor |
| `*.TXT` | the game's texts and rules (`GAME.TXT`, `PEDIA.TXT`, `NAMES.TXT`, `MENU.TXT` …) |
| `*.MP` | maps (`AMER2.MP`: America; width, height, then the tiles) |
| `CONFIG.COL` | the sound set-up |
