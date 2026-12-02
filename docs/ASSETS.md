# The free asset pack

reCol's standalone build (`make standalone`, docs/STANDALONE.md) plays without any copy of
Colonization: every file the game opens that the player does not supply comes from the **free
asset pack** in `assets/`, which is part of the repository and dedicated to the public domain
(CC0, `assets/LICENSE.md`). The pack holds its files in editable source forms (PNG pictures,
sprite folders, font sheets, a GIMP palette, plain texts); reCol turns them into the game's own
formats when the game opens them (`pack_open` in `src/platform/custom.c`).

Today the pack's pictures and most sprites are **placeholders** (flat shapes, labels, colours by
category: `tools/make_placeholders.py`), its texts other than the messages are placeholders that
keep only what the program needs (`tools/placeholder_text.py`), and its palette is a placeholder.
The messages (`GAME.TXT`) are written afresh and built into the program (below: The messages). Its
**fonts** and the Declaration's **handwriting** are real: made from free fonts by
`tools/make_font.py` (Fonts, below). The art is to be replaced by new art following
docs/ART_SPEC.md; texts, palette, map,
music and sounds by new versions in the forms below.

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
   turns it off); `GAME.TXT`, the messages, is built in instead (it needs no pack folder).

A file is converted against the palette in effect (the custom folder's, else the game folder's,
else the pack's `VICEROY.PAL`), so the pack's PNGs also fit under the original palette and
custom sprites fit over the pack.

## The pack's folders and source forms

| Game file | Pack source | Form |
| --- | --- | --- |
| `NAME.PIK` (pictures) | `pictures/NAME.png` | PNG at the picture's size (`layout.txt`). An indexed PNG gives the colour numbers as they are and, for the pictures with a palette of their own (all but `COLONY`), its palette becomes the picture's; any other PNG is matched to the game's palette. |
| `NAME.SS` (sprite sets) | `sprites/NAME/000.png` ... | one PNG per sprite, numbered from 000; a missing one is an empty sprite. Count, header fields and each sprite's position from `layout.txt`. Transparent: colour 253 in an indexed PNG (`tRNS`), or alpha below 50%. |
| `NAME.FF` (fonts) | `fonts/NAME.png` (made from `fonts/NAME.txt`: Fonts below) | a **font sheet**: 16 x 8 cells, cell *n* = character *n* (cell 0 = character 128), each cell `width / 16` wide and the font's height + 1 tall: the glyph's rows, then a **width row** of marker pixels as long as the character's advance. Values: indexed colour 0 background, 1-3 the text's three colours (1 the main ink; 2 and 3 shading the game may colour), 4+ the width marker; or full colour: black, white, red, blue, green (marker). |
| `VICEROY.PAL` (palette) | `palette/VICEROY.gpl` | a GIMP palette: 256 lines `R G B FLAGS` (8-bit components, stored as 6-bit VGA values; FLAGS, the game's per-colour byte, in the name column: 5 for the colours every screen shares, 0 for those a picture may set). |
| `*.TXT` (texts, rules) | `text/NAME.TXT` | the game's own text format, as it is (sections `@NAME`, directives, `%STRING0` substitutions, `{ }` highlights, `~X` keys). Lines must not be longer than the program's room for them: keep within the original's lengths where a text sits in a fixed buffer. |
| `GAME.TXT` (messages) | built in: `src/platform/game_text.c` | see The messages below. |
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

### Colours

The pack keeps the game's rules: 256 colours; **colour 0** is the map's see-through colour (where
the map draws a neighbour's terrain or the water behind a tile: only the edge and coast masks of
`PHYS0` use it), **colour 253** is the sprites' transparent colour. The colours 0-151 and
252-255 are shared by every screen; 152-251 are the ones a picture with its own palette may set.
`tools/import_art.py` therefore draws sprites with the shared colours only, and lets a picture
take up to 100 colours of its own (`--own-colours`).

### Fonts

The five fonts are pixel fonts redrawn from free fonts by `tools/make_font.py`, at the originals'
heights and close to their widths (the game wraps and places text by them). Each
`fonts/NAME.txt` is a recipe with its hand corrections: the source font and pixel size, the
height and baseline, the style (how the 2-bit colours are used), the character set, and each
glyph redrawn by hand as readable rows of `#` and `.`. The tool rasterises the source without
anti-aliasing, trims each glyph to its ink (a proportional font), applies the recipe and writes
`fonts/NAME.png`. Change a recipe and run it again; `make_font.py check` tells whether the sheets
are what the recipes make, `--show` prints the glyphs.

| Font | Height | Source (`fonts/source/`) | Used for |
| --- | --- | --- | --- |
| `FONTTINY` | 6 | Tom Thumb (CC0) | the map's labels, the status panel, most small text |
| `FONTSMAL` | 6 | Tom Thumb (CC0), capitals only | (no code of the game loads it) |
| `FONTKING` | 7 | Tom Thumb (CC0), a row taller | the King's words |
| `FONT-NP` | 8 | Pixel Operator 8 Bold (CC0), capitals only | the woodcuts' name plates |
| `FONTINTR` | 9 | Pixel Operator 8 (CC0) | the messages and menus |

- **Characters**: the game draws the codes 1-127 (a code of 128 or more ends the text) and has
  no accented letters. Each font has the original's set (FONTINTR printable ASCII without
  `` \ ^ ` { | } ~ ``, FONTTINY fewer), so the texts' mark-up (`~ ^ { } |`) stays invisible
  where the game draws it unprocessed. Some codes are symbols: `[` and `]` the check boxes, empty
  and ticked (`message_add_checkbox`); in FONTINTR `<` and `>` an arrow up and one down; `#` a
  blank as wide as a digit in FONTTINY and FONTSMAL; character 1 a one-pixel space in FONTKING.
- **Colours** (from the game's calls of `font_set_colors`): the small fonts get the same colour
  in all three (style `plain`: colour 1). Messages and menus set 1 to the text, 2 to the style's
  shadow and 3 to a dark edge: FONTINTR's ink is 1 with a shadow under it in 2 (`emboss`). The
  King's text sets 3 to his dark ink (`king`). The name plates set 1-3 to the plate's shades,
  dark to light: the letters in 2, a dark shadow in 1 down and to the right (`plate`).
- **Hand corrections** (all in the recipes): M, N, W, m, w widened in the 6- and 7-pixel fonts
  (3 pixels make them blobs); the digits kept at one width; a one-column l; the check boxes and
  arrows; FONTINTR's small letters narrowed to 4 pixels where a column only repeats another
  (`narrow`), so lines keep the original's length, an I with serifs, a 1 as wide as the other
  digits, a rounder @; FONTKING's glyphs a row taller (`stretch`), its a, e, s, z and % redrawn.
- **Widths**, against the originals over the original game's texts: FONTTINY +0.9%, FONTINTR
  -1.4%, FONTKING -6.8%, FONT-NP -1.4% (FONTSMAL, unused, -32%).
- **The Declaration's handwriting** (`sprites/DEC-*`) is written by `make_font.py declaration`
  from Pinyon Script (OFL), an English round hand of the kind the 18th century wrote: each
  letter's sprite set is the letter in the steps of its writing (sprite 0 blank, its width the
  step to the next letter; then 10 steps for a capital, 7 for a small letter, the last the whole
  letter), in two browns of the shared colours (252, 137); the flourish `DEC-SQIG` is drawn by
  the tool. `--preview FILE` shows the alphabets and two signatures as the game writes them.
- **Licences**: the sources are in `fonts/source/`, unmodified, each with its licence text, and
  `fonts/source/CREDITS.txt` says where each came from and its version. Pixel Operator is CC0,
  Tom Thumb CC0 (or MIT or CC-BY 3.0, its authors' choice), Pinyon Script OFL 1.1 (no Reserved
  Font Name). The sheets and sprites made from them are CC0 like the rest of the pack: the OFL
  covers the font software, not pictures made with it; the font file itself stays under the OFL.

### HD fonts

For the HD renderer (full colour, N times the resolution, art in `assets/hd/`),
`assets/hd/fonts/fonts.txt` (written by `make_font.py hd`) says how to draw each font at N x: the
five game fonts are pixel art, drawn by repeating each pixel of `fonts/NAME.png` (nearest
neighbour); the Declaration's handwriting comes from a vector font and can be rasterised afresh
at N x from `fonts/source/pinyon-script/PinyonScript-Regular.ttf` with the numbers given there
(the 1x sprites' times N).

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

## The messages (`GAME.TXT`)

Every message of the game (menus, advisers, the King, native leaders, foreign envoys, events,
reports, the tutorial: 499 sections) is written for reCol in new words, in the period's voice,
and kept as C in `src/platform/game_text.c`: one string per line of the file, in the original's
order. With no `GAME.TXT` in the custom folder or the game's folder, `pack_open` serves it
(`game_text_file()` makes the file), in every build, the browser's too. With the player's
Colonization its own `GAME.TXT` is read, unchanged; a `custom/GAME.TXT` overrides both.

Serving the file, rather than having the text loader read the table, keeps the game's code as it
is: the messages are read through the C library's `fgets` in the emulated DOS (section by
section, some by line number), the same path as the original file, so the checked functions
(`tests/verify_lifted.py`) and the original's behaviour are untouched; only the file layer knows.

The text keeps the original's structure exactly, since the program relies on it: the section
keys, directives (`@width=`, `@options`, `@default=`, ...), blank lines (text, then choices),
the number of lines (some sections are lists read line by line), and in each line the leading
`^`/`^^`, the substitutions (`%STRINGn`, `%NUMBERn`, `%HEXn`, `%COUNTRY`, `%YEAR`) in order,
the `{ }` highlights and the `~X` keys. Lines of text are wrapped to the box, so a paragraph may
break anywhere. The limits: the game reads a line into 80 bytes (78 characters and the newline),
lines read as strings go into 64-byte buffers, and a message's lines and choices share a
3,072-byte arena; each line is kept no longer than the original's line, so every section is also
no longer than the original's. `tests/game_text_test.py` checks all this against the player's
`GAME.TXT` (when there is one), and that no line is the same and no run of 6 words is shared
with it (the original's text is copyrighted and must not enter the repository: it is read only
to compare). `tools/game_text.py dump custom/GAME.TXT` writes the built-in text out to start a
custom one from; `tools/game_text.py check` runs the same checks.

## Tools

| Tool | What |
| --- | --- |
| `tools/pack_layout.py GAME_DIR` | `assets/layout.txt` from an install (sizes, counts, header fields) |
| `tools/make_placeholders.py` | the placeholders (palette, pictures, sprites); keeps imported art and the fonts |
| `tools/make_font.py` | the fonts (`fonts/NAME.txt` to `fonts/NAME.png`), the Declaration's handwriting, the HD font notes |
| `tools/placeholder_text.py GAME_DIR` | the placeholder texts (`assets/text/`, all but `GAME.TXT`) |
| `tools/game_text.py` | the built-in `GAME.TXT`: `dump` it as a file, `check` it against a player's |
| `tools/art_catalog.py` | what each picture and sprite is for (used by the others) |
| `tools/art_spec.py` | `assets/art_spec.json` and `.csv` (docs/ART_SPEC.md) |
| `tools/generate_art.py` | optional: the spec's images and videos with the Gemini API |
| `tools/import_art.py` | generated images and clips into the pack |
| `tools/art_preview.py` | contact sheets, the map and the colony screen put together from the pack |
| `tests/pack_run.py` | the standalone build with no Colonization: menus, a new game, screenshots |
| `tests/pack_formats_test.py`, `tests/import_art_test.py` | the conversions and the importer |
| `tests/game_text_test.py` | the built-in `GAME.TXT`: its limits, how it is served, against the original |

## What is still missing

- Real art (docs/ART_SPEC.md), texts other than the messages (the placeholders show `PEDIA KEY
  n` and the like), a designed palette (the placeholder's colours
  are arbitrary, so some screens' text colours are odd), colour cycling.
- `AMER2.MP` ("Start a Game in AMERICA" fails without it), `PATH.DAT`, `ERRORS.DB` and
  `MODULES.DB` (only read on errors), `COLONY.TXT`'s real colony names.
- Music and effects (silent), the opening and ending videos and their playback.
