# The free asset pack

reCol's standalone build (`make standalone`, docs/STANDALONE.md) plays without any copy of
Colonization: every file the game opens that the player does not supply comes from the **free
asset pack** in `assets/`, which is part of the repository and dedicated to the public domain
(CC0, `assets/LICENSE.md`). The pack holds its files in editable source forms (PNG pictures,
sprite folders, font sheets, a GIMP palette, plain texts); reCol turns them into the game's own
formats when the game opens them (`pack_open` in `src/platform/custom.c`).

Today the pack's pictures, sprites and fonts are **placeholders** (flat shapes, labels, colours by
category: `tools/make_placeholders.py`), its texts are placeholders that keep only what the
program needs (`tools/placeholder_text.py`), and its palette is a placeholder. The art is to be
replaced by new art following docs/ART_SPEC.md; texts, fonts, palette, map, music and sounds by
new versions in the forms below.

## Two ways to play

- **Without Colonization** (the standalone build only): start `recol-standalone` with no folder,
  or with an empty one. The game's folder is then only where the saved games and settings go:
  the folder given, else (no Colonization next to the program) the player's data folder (SDL's
  preference path: `~/.local/share/reCol/reCol` on Linux, `%APPDATA%\reCol\reCol` on Windows,
  `~/Library/Application Support/reCol/reCol` on macOS). Everything else comes from the pack.
- **With your Colonization** (every build; the independent and recompiled builds always need it
  for `VICEROY.EXE`): give its folder as before. Its files come first, so the game looks and
  sounds as the original everywhere (pictures, sprites, fonts, palette, texts, the map, the music
  and the sound effects through the original drivers' data); the pack only supplies a file the
  folder lacks. Saved games and settings are written into that folder, as the original does.

In the browser (`make web-standalone`), the page starts at once with the pack (built into the
page's files); "Use my Colonization folder (optional)" copies the player's files into the
browser (IndexedDB) to play with the classic assets, and "Use the free art instead" forgets them
again (the saved games stay). The other browser builds still ask for the folder first.

Saved games are the game's own format in both modes (the same rules and data; the names in a
save made with the pack's placeholder texts are the placeholders').

## Which file wins

For each file the game opens to read:

1. the **custom folder** (`custom` in the game's folder, or `$RECOL_CUSTOM`): the player's own
   replacements, in the game's format or in a source form (below);
2. the **game's folder**: the player's Colonization if given (and the saved games);
3. the **pack** (`assets/` next to the program, one folder up from it, in a macOS app's
   `Resources`, or in the current folder; `$RECOL_ASSETS` names another, `RECOL_ASSETS=none`
   turns it off).

A file is converted against the palette in effect (the custom folder's, else the game folder's,
else the pack's `VICEROY.PAL`), so the pack's PNGs also fit under the original palette and
custom sprites fit over the pack.

## The pack's folders and source forms

| Game file | Pack source | Form |
| --- | --- | --- |
| `NAME.PIK` (pictures) | `pictures/NAME.png` | PNG at the picture's size (`layout.txt`). An indexed PNG gives the colour numbers as they are and, for the pictures with a palette of their own (all but `COLONY`), its palette becomes the picture's; any other PNG is matched to the game's palette. |
| `NAME.SS` (sprite sets) | `sprites/NAME/000.png` ... | one PNG per sprite, numbered from 000; a missing one is an empty sprite. Count, header fields and each sprite's position from `layout.txt`. Transparent: colour 253 in an indexed PNG (`tRNS`), or alpha below 50%. |
| `NAME.FF` (fonts) | `fonts/NAME.png` | a **font sheet**: 16 x 8 cells, cell *n* = character *n* (cell 0 = character 128), each cell `width / 16` wide and the font's height + 1 tall: the glyph's rows, then a **width row** of marker pixels as long as the character's advance. Values: indexed colour 0 background, 1-3 the text's three colours (1 the main ink; 2 and 3 shading the game may colour), 4+ the width marker; or full colour: black, white, red, blue, green (marker). |
| `VICEROY.PAL` (palette) | `palette/VICEROY.gpl` | a GIMP palette: 256 lines `R G B FLAGS` (8-bit components, stored as 6-bit VGA values; FLAGS, the game's per-colour byte, in the name column: 5 for the colours every screen shares, 0 for those a picture may set). |
| `*.TXT` (texts, rules) | `text/NAME.TXT` | the game's own text format, as it is (sections `@NAME`, directives, `%STRING0` substitutions, `{ }` highlights, `~X` keys). Lines must not be longer than the program's room for them: keep within the original's lengths where a text sits in a fixed buffer. |
| any file | `data/NAME.EXT` or `data/NAME.EXT.hex` | as it is, or as hexadecimal text (pairs of hex digits, white space, `#` comments). |
| `AMER2.MP` (the map of America) | `map/AMER2.MP` or `map/AMER2.MP.hex` | the game's map: width, height and a layer count (16-bit words), then the terrain layer and its other layers, a byte per tile, row by row (docs/FORMATS.md). Not in the pack yet: "Start a Game in AMERICA" needs it, new worlds do not. |
| `CYCLE.DAT` (colour cycling) | `palette/CYCLE.DAT.hex` | the colour ranges rotated for water (34 bytes). Optional: without it nothing cycles. |
| `CONFIG.COL` (sound card) | `data/CONFIG.COL` or `.hex` | optional; without it, and without a sound driver, the game is silent. |
| music, sound effects | `sound/` | see below: not loaded yet |
| the opening and the ending | `video/OPENING.MPG`, `video/CLOSING.MPG` | see below: not played yet |

The custom folder takes the same source forms, flat: `NAME.png` for a picture or a font,
`NAME/nnn.png` for sprites, `NAME.gpl` for the palette, `NAME.EXT.hex` for any file.

Also in the pack: `layout.txt` (the sizes, counts and header fields: facts read from an install by
`tools/pack_layout.py`, no content), `placeholders.txt` (the files that are still placeholders:
`tools/make_placeholders.py` rewrites only these, `tools/import_art.py` removes what it
replaces), `art_spec.json` and `art_spec.csv` (docs/ART_SPEC.md), `LICENSE.md`.

### HD art (the HD layer, docs/HD.md)

The HD layer draws a full-colour picture at N times the game's resolution (`RECOL_HD`, 4 by
default) alongside the 8-bit one. Its art is optional, image by image, and never replaces the
256-colour files above (the classic renderer and the tests keep using those):

| Art | File | Size |
| --- | --- | --- |
| a picture `NAME.PIK` | `hd/pictures/NAME.png` | any size of at least N times the picture's (e.g. 1280 x 800 or more for 320 x 200 at 4x; Gemini's ~1K images suit 4x), same shape |
| sprite `nnn` of `NAME.SS` | `hd/sprites/NAME/nnn.png` | at least N times the sprite's size (layout.txt), same shape, RGBA: alpha is the transparency (soft edges welcome) |

Each image is scaled to exactly N times the original's size when first drawn (area-averaged;
bilinear when it is smaller). The folders are looked in in this order: the custom folder's
`hd/`, `$RECOL_HD_ART` (a folder laid out as `hd/` is), the pack's `assets/hd/`. Anything without
HD art is the 8-bit art enlarged (or smoothed, `RECOL_HD_SMOOTH=1`), so a player's install with no
HD art at all looks as it always did, at the window's resolution.

`tools/import_art.py` writes both: the 256-colour sprite or picture into the pack as before, and
the image it was made from, shaped the same way (keyed, trimmed, fitted or cropped), in full
colour at up to 8 times the size into `assets/hd/` (`--hd-scale K`; never larger than the image
given), the derived sprites (darkened buildings, partial loads, joined relief) too. So generated
art is imported once and serves both renderers. `tools/make_hd_demo.py` makes demonstration HD
art (a terrain set, a ship, figures, two pictures: gradients and vector shapes) into
`build/hd-demo`; `tools/art_preview.py map --hd 4 --hd-art build/hd-demo` shows art in place
without playing.

### Colours

The pack keeps the game's rules: 256 colours; **colour 0** is the map's see-through colour (where
the map draws a neighbour's terrain or the water behind a tile: only the edge and coast masks of
`PHYS0` use it), **colour 253** is the sprites' transparent colour. The colours 0-151 and
252-255 are shared by every screen; 152-251 are the ones a picture with its own palette may set.
`tools/import_art.py` therefore draws sprites with the shared colours only, and lets a picture
take up to 100 colours of its own (`--own-colours`).

### Music and sound effects (design; not loaded yet)

The original's music and effects live in its four sound drivers' data and `COLDIG.BIN`, which
reCol plays with the drivers written in C (src/game/*_driver.c) when the player's folder has
them. Without them the game is silent. The pack's forms, for the work still to do:

- **Music**: `sound/music/NN.ogg` (Ogg Vorbis, 44.1 kHz stereo, looping where the game loops), one
  per piece of the game's score, `NN` the music number the game asks its driver for;
  `sound/music.txt` lists `NN FILE LOOP` with what each piece is for. Ogg because a decoder is a
  single public-domain file (stb_vorbis) and every tool writes it; MIDI was set aside since reCol
  has no synthesizer.
- **Effects**: `sound/effects/NN.wav` (PCM, 16-bit mono, 22,050 Hz), `NN` the effect number;
  `sound/effects.txt` the same kind of list.
- **Playing them**: a fifth sound driver in C, chosen when the folder has no `*SOUND.COL`, taking
  the game's driver commands (src/game/sound_c_driver.h's five entries) and mixing the files into
  the platform's audio.

### The opening and the ending: video

In the pack, the opening (`OPENING.EXE`) and the ending (`CLOSING.EXE`) are videos rather than
sprite animations (the classic animations stay, in C, for the player who gives the install):

- `video/OPENING.MPG` and `video/CLOSING.MPG`: MPEG-1 video with an MP2 audio track (silent: the
  game's own music plays over them), 320 x 200 at 24 frames a second, its frames already mapped
  to the game's colours; for the wide window optionally `video/OPENING-L.MPG` and
  `video/CLOSING-L.MPG` at 640 x 400.
- Played (once wired in, after the C rewrite of the two programs) with pl_mpeg (MIT, a single
  header), each decoded frame mapped to the nearest colour of the palette.
- Made by `tools/import_art.py video opening CLIP ...` from the shots of docs/ART_SPEC.md (ffmpeg).

`make_placeholders.py --video-frames` also writes placeholder frames for the original animations'
sprite sets, should the C programs need them in the pack before the videos are played.

## Tools

| Tool | What |
| --- | --- |
| `tools/pack_layout.py GAME_DIR` | `assets/layout.txt` from an install (sizes, counts, header fields) |
| `tools/make_placeholders.py` | the placeholders (palette, pictures, sprites, fonts); keeps imported art |
| `tools/placeholder_text.py GAME_DIR` | the placeholder texts (`assets/text/`) |
| `tools/art_catalog.py` | what each picture and sprite is for (used by the others) |
| `tools/art_spec.py` | `assets/art_spec.json` and `.csv` (docs/ART_SPEC.md) |
| `tools/generate_art.py` | optional: the spec's images and videos with the Gemini API |
| `tools/import_art.py` | generated images and clips into the pack |
| `tools/art_preview.py` | contact sheets, the map and the colony screen put together from the pack (`--hd N`: with the HD art) |
| `tools/make_hd_demo.py` | demonstration HD art (docs/HD.md) |
| `tests/pack_run.py` | the standalone build with no Colonization: menus, a new game, screenshots |
| `tests/pack_formats_test.py`, `tests/import_art_test.py` | the conversions and the importer |

## What is still missing

- Real art (docs/ART_SPEC.md), texts (the placeholders show `GAME KEY n`), fonts (the
  placeholders are plain 3x5 and 5x7 pixel fonts), a designed palette (the placeholder's colours
  are arbitrary, so some screens' text colours are odd), colour cycling.
- `AMER2.MP` ("Start a Game in AMERICA" fails without it), `PATH.DAT`, `ERRORS.DB` and
  `MODULES.DB` (only read on errors), `COLONY.TXT`'s real colony names.
- Music and effects (silent), the opening and ending videos and their playback.
