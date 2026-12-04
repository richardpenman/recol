# The free asset pack

reCol's standalone build (`make standalone`, docs/STANDALONE.md) plays without any copy of
Colonization: every file the game opens that the player does not supply comes from the **free
asset pack** in `assets/`, which is part of the repository and dedicated to the public domain
(CC0, `assets/LICENSE.md`). The pack holds its files in editable source forms (PNG pictures,
sprite folders, font sheets, a GIMP palette, plain texts); reCol turns them into the game's own
formats when the game opens them (`pack_open` in `src/platform/custom.c`).

Today the pack's pictures and most sprites are **placeholders** (flat shapes, labels, colours by
category: `tools/make_placeholders.py`). Its palette and colour cycles are the pack's own,
designed for the roles the game's code gives each range of colours (`tools/pack_palette.py`,
Colours below). Its **texts** are
written afresh and built into the program: the messages (`GAME.TXT`) and the others, the
Colonizopedia, the rules' tables, the labels, the menus, the colonies' names ... (below: The
texts). Its
**fonts** and the Declaration's **handwriting** are real: made from free fonts by
`tools/make_font.py` (Fonts, below). The art is to be replaced by new art following
docs/ART_SPEC.md; palette, map, music and sounds by new versions in the forms below.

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
page's files) and FreeCol's music and sounds (`make web-freecol`: `freecol.data` next to the page,
below); "Use my Colonization folder (optional)" copies the player's files into the
browser (IndexedDB) to play with the classic assets, and "Use the free art instead" forgets them
again (the saved games stay). The other browser builds still ask for the folder first.

Saved games are the game's own format in both modes (the same rules and data: the built-in
NAMES.TXT has the original's numbers; the names in a save made with the built-in texts are
theirs, such as the leaders' and colonies' names).

## Which file wins

For each file the game opens to read:

1. the **custom folder** (`custom` in the game's folder, or `$RECOL_CUSTOM`): the player's own
   replacements, in the game's format or in a source form (below);
2. the **game's folder**: the player's Colonization if given (and the saved games);
3. **FreeCol's files** (`freecol/` next to the program, one folder up from it, in a macOS app's
   `Resources`, or in the current folder, recognised by its `CREDITS.txt`; `$RECOL_FREECOL` names
   another, `RECOL_FREECOL=none` turns it off): FreeCol's music and sounds, which
   `make freecol-assets` downloads into `build/freecol` (below); not part of reCol;
4. the **pack** (`assets/` next to the program, one folder up from it, in a macOS app's
   `Resources`, or in the current folder; `$RECOL_ASSETS` names another, `RECOL_ASSETS=none`
   turns it off); the texts are built in instead (they need no pack folder), though a text in
   `text/` of FreeCol's folder or the pack is read first (FreeCol's `TRIBE.TXT`, for its map).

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
| `*.TXT` (texts, rules) | built in: `src/platform/pack_texts.c`; or `text/NAME.TXT` | see The texts below. A `text/NAME.TXT` in the pack (or FreeCol's folder) is read instead of the built-in one: the game's own text format, as it is (sections `@NAME`, directives, `%STRING0` substitutions, `{ }` highlights, `~X` keys), lines within the program's room for them. |
| `GAME.TXT` (messages) | built in: `src/platform/game_text.c` | see The messages below. |
| any file | `data/NAME.EXT` or `data/NAME.EXT.hex` | as it is, or as hexadecimal text (pairs of hex digits, white space, `#` comments). |
| `AMER2.MP` (the map of America) | `map/AMER2.MP` or `map/AMER2.MP.hex` | the game's map: width, height and a layer count (16-bit words), then the terrain layer and its other layers, a byte per tile, row by row (docs/FORMATS.md). Not in the pack: FreeCol's map, converted, is in FreeCol's files (below); "Start a Game in AMERICA" needs it, new worlds do not. |
| `CYCLE.DAT` (colour cycling) | `palette/CYCLE.DAT.hex` | the colour ranges rotated for water (34 bytes). Optional: without it nothing cycles. |
| `CONFIG.COL` (sound card) | `data/CONFIG.COL` or `.hex` | optional; without it, and without a sound driver, the game is silent. |
| music, sound effects | `sound/music/`, `sound/effects/` | Ogg Vorbis or WAV files, played by the files' sound driver: see below |
| the opening and the ending | `video/OPENING.MPG`, `video/CLOSING.MPG` | see below: played by the standalone build in place of the animations |

The custom folder takes the same source forms, flat: `NAME.png` for a picture or a font,
`NAME/nnn.png` for sprites, `NAME.gpl` for the palette, `NAME.EXT.hex` for any file; music and
effects in `sound/` as in the pack (below).

Also in the pack: `layout.txt` (the sizes, counts and header fields: facts read from an install by
`tools/pack_layout.py`, no content), `placeholders.txt` (the files that are still placeholders:
`tools/make_placeholders.py` rewrites only these, `tools/import_art.py` removes what it
replaces), `art_spec.json` and `art_spec.csv` (docs/ART_SPEC.md), `LICENSE.md`.

### HD art (the HD renderer, docs/HD.md)

The HD renderer draws a full-colour picture at N times the game's resolution (`RECOL_HD`, 4 by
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

The palette (`palette/VICEROY.gpl`) and its colour cycles (`palette/CYCLE.DAT.hex`) are made by
`tools/pack_palette.py` (`check`: whether they are what it makes; `show FILE.png`: the colours).
The game's code picks many colours by number (text, frames, buttons, the nations' colours, the
reports), so each range keeps the role the code gives it, with colours of the pack's own: ramps
from light to dark between end points chosen for reCol, mixed in linear light.

| Colours | Role (where the code uses them) |
| --- | --- |
| 0 | black: outlines, the map's see-through colour |
| 1-7, 8-15 | the basic colours, dark and bright partners 8 apart (the code takes 8 off a nation's colour for a sentried unit's flag letter, a village's threat bar, a mission's cross): 12 England red, 9 France blue, 14 Spain yellow, 13 the Dutch orange; 10 and 14 mark choices, 12 warnings, 15 white the plain text and the minimap's frame |
| 16-47 | 32 greys (34: the status panel's background) |
| 48-63 | 16 blues (48 and 57: the buttons' bevel; 57, 61: labels) |
| 64-71, 72-79, 80-87, 88-95 | greens (68: the default text), olives, oranges, leather tans (93: the woodcuts' captions) |
| 96-103, 104-111, 112-119 | creams to ochre (97: the reports' text), parchment, reds (119: the reports' rules) |
| 120-127 | the water: the only colours `CYCLE.DAT` turns, so the importer and the placeholders keep all other art out of them |
| 128-138 | woods (128: the large font's shadow; 134, 138: frames, the Colonizopedia's panel) |
| 139-143 | skin tones |
| 144-151 | golds (145, 146: the reports' headers; 149: highlighted text) |
| 152-251 | a picture's own colours (flags 0); the pack's are ten ramps for its pictures |
| 252-255 | 252 dark ink (the Declaration), 253 transparent (shown only as the new game's text shadow), 254 light parchment, 255 white |

The land map of the colony screen is dithered within the ramps (16-47 as one of 32, 48-63 of 16,
the others of 8: `src/game/screen_effects.c`), so each ramp runs one way, light to dark.

`CYCLE.DAT` has one cycle: the eight colours of the water, 120-127, one blue whose brightness
rises and falls once over the eight, turned one step every 20 ticks of the game's clock (a third
of a second). The sea tiles (`TERRAIN` 10 and 11) lay them out in diagonal bands that repeat every
8 pixels, so the swell runs across the map; the high seas mix in a dark blue of the shared ramp.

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

### Music and sound effects

The original's music and effects live in its four sound drivers' data and `COLDIG.BIN`, which
reCol plays with the drivers written in C (src/game/*_driver.c) when the player's folder has
them. Without them (no Colonization, or `RECOL_MUSIC=files`), a fifth driver in C,
`src/game/files_driver.c`, takes the game's sound commands (the AdLib driver's: 0x20-0x3f and
0x8020-0x8026 a piece of music, 0x40-0x5d a sound effect, 0-8 stop, fade, pause, "is a piece
playing?") and plays files, mixed into the same audio output as the emulated cards
(`src/platform/sound_files.c`: Ogg Vorbis through stb_vorbis, or PCM WAV; any rate, mono or
stereo). It is loaded only when a layer has such files; otherwise the game is silent, as before.
With Colonization's drivers in the folder it is not loaded in place of a missing one: the sound
card "none" (`-c:none`, NSOUND.COL) stays silent, as in the original.

For each command, each layer in turn (custom folder, game folder, FreeCol's files, pack) is asked:

- **`sound/music/NN.ogg`** (or `.wav`), `NN` the command in upper-case hexadecimal (`24`, `3A`,
  `8020`); effects: `sound/effects/NN.ogg` (or `.wav`);
- else **`sound/music.txt`** (effects: `sound/effects.txt`), lines `NN FILE [loop]` (`#` starts a
  comment): FILE in that layer's `sound/music/` (`sound/effects/`).

So one `custom/sound/music/24.ogg` replaces the treasure's music and nothing else, and a
`custom/sound/music.txt` replaces FreeCol's whole table. A piece plays once (the game starts the
next one of the mood when it ends, as with the original's drivers) unless its line says `loop`;
up to five effects play together. No file for a command: silence (the game moves on to another
piece; a command found without a file is not looked for again in the run, since without music the
game asks for a new piece many times a second). `RECOL_TRACE_MUSIC=1` prints each command and the
file it plays.

The game's pieces (src/game/screen_effects.c's `music_piece_track` and `music_update`: the game
picks a piece of the mood at random when one ends; the events' pieces from `music_play_track`
and `sound_command`'s callers):

| commands | what for |
| --- | --- |
| 20, 21, 22, 23, 3A, 3B, 38 | mood 1: the colonies' everyday music (pieces 1-7) |
| 24, 25, 26, 27, 39 | mood 2: good news (24 also a treasure, 39 the new game's voyage) |
| 28-2D | mood 3: the founding fathers, the revolution (the everyday music after the declaration) |
| 2E-31 | mood 4: war |
| 33, 35, 36 | moods 5-7: the natives (most tribes and the burial mounds; the Aztecs; the Incas) |
| 32, 37, 3C, 3E, 3F | events: a burial ground desecrated, the fountain of youth, a lost city, the King's ships, a foreign intervention |
| 34, 3D | the opening's and the ending's (OPENING.EXE, CLOSING.EXE; over their videos too, unless a video has sound of its own) |
| 8020-8023 | the European nations' (diplomacy: England, France, Spain, the Netherlands) |
| 8024-8026 | short pieces: a mission founded, a colonist trained, ... |
| 40-5D | the sound effects (combat 40-4D, a wagon train 52, a colony founded or a building finished 54, a ship lost 57, ...) |

The pack's own (`assets/sound/`, CC0) are made by `tools/make_sounds.py` from noise and sine
waves (no recordings): an effect for each command 40-5D the game plays (not 44, 46, 47 and 5D,
which it never plays: silence if asked) (`sound/effects/NN.wav`, 8-bit mono at
11,025 Hz) and the short pieces 8024 and 8025 (`sound/music/8024.wav`, `8025.wav`, 16-bit mono),
about 550 KB in all. `tools/make_sounds.py` writes them, `check` compares them with what it makes
(the same bytes on every run: fixed seeds, no dates), `list` prints the table below. The pack has
no other music: without FreeCol's files the game plays no piece but these two.

| command | the game plays it for | the pack's sound |
| --- | --- | --- |
| 40 | muskets: a fight of soldiers or colonists, its victory in the open | two musket shots |
| 41 | a fight where a side is stronger than a soldier | a ragged volley |
| 42 | a fight with artillery or a ship | a cannon shot |
| 43 | the victory of a ship or artillery | a cannon shot and an explosion |
| 45 | the natives' raid on a colony won | war cries and drums |
| 48 | a village's brave lost in a fight | a shot and a falling shout |
| 49 | a victory over a colony's or village's defender | a volley and timbers breaking |
| 4A | a colony or village destroyed, or a colony taken | a crash and a blaze |
| 4B | a colony captured by the natives, a ship damaged in a raid | timbers breaking and a short cheer |
| 4C | a fight of horsemen (dragoons, scouts, cavalry) | galloping hooves and a sabre clash |
| 4D | a ship damaged (ship against ship, a raid) | a cannon shot and splintering wood |
| 4E, 4F | braves, armed braves attack (a raid takes gold, goods) | war cries; and a musket shot |
| 50, 51 | mounted braves, mounted warriors attack | hooves and war cries; and a shot |
| 52 | a wagon train reaches a colony | a creaking wheel, hooves, a rumble |
| 53 | a colony or building burned by the natives, a mission lost | a bell tolling twice |
| 54 | a colony founded, a building finished, a ship repaired | three hammer blows |
| 55 | a chief has a scout killed | fast war drums and a cry |
| 56 | a tea party | three splashes |
| 57 | a ship sunk | a crash, groaning timbers, bubbles |
| 58 | a unit fortifies; muskets bought in Europe | a drum roll |
| 59, 5A | the ending's fireworks, the hat thrown in the air | a whistle, a bang and sparks; a crowd cheering |
| 5B | a raid that finds nothing | three drum beats |
| 5C | horses bought in Europe | a whinny and hooves |
| 8024 | a mission founded, a missionary blessed or at work | an organ hymn (four chords) |
| 8025 | a colonist trained at a school | a fife and drum tune |

### FreeCol's music and sounds

[FreeCol](https://github.com/FreeCol/freecol), the free game after Colonization, has music and
sounds under free licences. reCol does not include them: `make freecol-assets`
(`tools/fetch_freecol.py`) downloads the files `tools/freecol_assets.txt` lists from FreeCol's
repository at the commit it pins, checks each against the SHA-256 there (a mismatch fails and
writes nothing), and writes `build/freecol/` (git-ignored): the files, unchanged (Ogg Vorbis,
renamed only: each is its own original), `sound/music.txt` and `sound/effects.txt` (the table
below), `CREDITS.txt` (each file's author, licence, source URL at the commit and checksum),
`COPYING-GPL-2.0.txt` (FreeCol's LICENSE) and FreeCol's notices (`licences/`). Downloads are kept
in `build/freecol-cache` (`$RECOL_FREECOL_CACHE`); `--update COMMIT` moves the list to another
commit (new checksums; check the licences again). The releases ship the folder as `freecol/`
next to the program, the browser version as a data file of its own (`make web-freecol`:
`freecol.data`, loaded by the page before the program) and the music apart (below).

In the browser the music is not in `freecol.data` (it would be about 90 MB to load before the game
starts) and is **converted copies**, not FreeCol's files: `make web-freecol` runs
`tools/freecol_web.py`, which mixes each piece to mono, resamples it to 22,050 Hz and encodes it
again as Ogg Vorbis (quality 0.3, about 40 kbit/s: what reCol plays anyway, since it mixes every
file to mono at 22,050 Hz, and Ogg Vorbis is what its decoder, stb_vorbis, reads) into
`build/web-standalone/freecol/sound/music/`, next to the page, with `CREDITS.txt`,
`COPYING-GPL-2.0.txt` and `licences/` alongside and the GPL v2 pieces' originals in
`freecol/originals/sound/music/` (their source). `freecol.data` (`build/freecol-web`) holds the
rest (effects, map, tables, credits, licences) and `sound/music/remote.txt`, the index of the
pieces; the game fetches a piece over HTTP the first time it plays it (`plat_file_fetch`; the
browser's cache keeps it), and goes on meanwhile: the piece starts when it has arrived.
`CREDITS.txt` there adds "In the browser": what was done and each copy's checksum against its
original's. The conversion needs the Python modules `soundfile` and `numpy` (`make venv`;
`MUSIC_PYTHON=...` names another Python); without them the pieces are served as they are (still
fetched one by one). Converted pieces are kept in `build/freecol-web-cache`. The native builds play
FreeCol's files as they are.

Licences (FreeCol's README.md: most content GPL v2; CC BY 4.0 where a README in the folder says
so): the music of `data/default/resources/music/default/` is CC BY 4.0, by Alexander Zhelanov
(el-dorado, fearless-sailors, founders, free-colonist, lost-city, rainy-day, royal-troops,
settlers-routine, sunrise, tailwind, wagon-wheels) and Stian Grenborgen (musicbox); the menu music
(`data/base/resources/sound/intro.ogg`), the anthems and the effects are GPL v2. Left out: the
fonts (used by FreeCol with permission, not free), the David Rumsey maps, `event/alert.ogg`
(derived from a Freesound recording whose licence is not stated) and what reCol does not play.

FreeCol has 13 pieces and a few short sounds for the game's 39 pieces, so some play for several:

| commands | FreeCol's file |
| --- | --- |
| 20, 21, 22, 23, 3A, 3B, 38 | settlers-routine, sunrise, tailwind, wagon-wheels, musicbox, rainy-day, fearless-sailors |
| 24, 25, 26, 27, 39 | el-dorado, founders, free-colonist, sunrise, fearless-sailors |
| 28, 29, 2A, 2B, 2C, 2D | founders, free-colonist, royal-troops, tailwind, sunrise, wagon-wheels |
| 2E, 2F, 30, 31 | royal-troops, rainy-day, lost-city, free-colonist |
| 33, 35, 36 | lost-city, lost-city, el-dorado |
| 32, 37, 3C, 3E, 3F | rainy-day, the fountain of youth's sound, lost-city, royal-troops, founders |
| 34 (looping), 3D | FreeCol's menu music, free-colonist |
| 8020-8023, 8024 | FreeCol's English, French, Spanish and Dutch anthems; the mission's sound |
| effects 40, 41, 4C; 42; 43; 44 | FreeCol's attack sounds: dragoon; artillery; bombard; naval |
| effects 4D, 57; 52; 54 | a ship sunk; loading; a colony |

The driver looks for each command through the layers in turn, so FreeCol's files give the
effects above and 8024, and the pack the other effects and 8025; 8026 (the opening's credits)
has no file (silent).

### FreeCol's map of America

"Start a Game in AMERICA" plays on `AMER2.MP`, the player's map; reCol's has none of its own.
`make freecol-assets` converts FreeCol's `data/maps/L_America_Mazim.fsm` (by Mazim; GPL v2, as
`data/maps/` has no README of its own: FreeCol's README; downloaded at build time, checked by its
SHA-256, never in the repository) with `tools/freecol_map.py` into `map/AMER2.MP` in
`build/freecol`, and keeps the original in `originals/` (the converted file's source). FreeCol's
map is a saved game (a zip with `savegame.xml`): 58 x 261 tiles of FreeCol's staggered rows, each
with its type and its rivers. The conversion (the format: three words, width 58, height 72,
version 4, then three layers of a byte per tile; src/game/map_layers.c's `map_load`):

- **Size**: the same 58 columns; FreeCol's 261 rows shared out among the 72 (each tile covers 3 or
  4 of them).
- **Terrain layer**: water or land by vote of the tiles covered (a lake counts twice, so that the
  lakes stay; the game has no lake type, its lakes are ocean); water is sea lane where most of it
  is FreeCol's high seas (where ships sail to Europe), else ocean. Land: mountains (0xa0) or
  hills (0x20) when a third of the land covered or more is, over a base type (the commonest open
  or forest type covered, else the neighbours', else plains); else the commonest type: FreeCol's
  types are the game's (tundra, desert, plains, prairie, grassland, savannah, marsh, swamp 0-7;
  their forests 8-15; arctic 0x18). Rivers: the middle row's, or the largest when half the land
  covered has one (0x40 minor, 0xc0 major; hills take a minor one, mountains none, as the game's
  bits allow).
- **Flags layer** (roads, plowing, settlements, units: a game's state): zero, as a map starts.
- **Occupation layer** (the regions): zero; the game labels the land and sea regions itself when
  it starts a game on the map (`map_label_regions`), marks the Pacific (the water west of the land)
  and puts its arctic rows at the top and bottom and sea lanes at the edges (`make_edges`).
- Not in a map: the special resources and the Lost City Rumours (the game places them from its
  seed).
- **The native villages** of an America game come from `TRIBE.TXT`: the tool writes one for this
  map (`text/TRIBE.TXT` in `build/freecol`), each tribe's villages in its part of the continent
  (the Sioux on the plains, the Aztecs in Mexico, the Incas in the Andes ...), on land a village
  may be on, 4 tiles apart at least.

`python3 tools/freecol_map.py MAP.fsm [OUT.MP] --preview PNG` draws the converted map.

Without the map (no Colonization and no FreeCol's files), the original's code would go through
the King's audience and the voyage, then end the program (`map_load` failing: its exit value
printed). The standalone build checks for the map first instead: it says there is none (a message
box, and on stderr) and the opening menu comes back (src/game/start.c, `america_map_missing`).

### The opening and the ending: video

In the pack, the opening (`OPENING.EXE`) and the ending (`CLOSING.EXE`) are videos rather than
sprite animations (the classic animations stay, in C, for the player who gives the install):

- `video/OPENING.MPG` and `video/CLOSING.MPG`: MPEG-1 video with an MP2 audio track (silent: the
  game's own music plays over them), 320 x 200 at 24 frames a second, its frames already mapped
  to the game's colours; for the wide window optionally `video/OPENING-L.MPG` and
  `video/CLOSING-L.MPG` at 640 x 400.
- Made by `tools/import_art.py video opening CLIP ...` from the shots of docs/ART_SPEC.md (ffmpeg).
  None is in the pack yet: until there is, the opening and the ending without the install are as
  before (the programs find none of their animations' files and go on to the game).

**Played** by the standalone build (the normal play: native, Windows, macOS and the browser's;
`src/game/video.c`, with pl_mpeg, MIT, a single header: `src/third_party/pl_mpeg.h`). The C of
`OPENING.EXE` and `CLOSING.EXE` (`src/game/opening.c`, `closing.c`) sets up as the original does
(the screen, the mouse, the sound driver and its music), then plays the video in place of the
logo and the voyage, or of the celebration:

- **Which file**: the custom folder's `video/NAME.MPG` always; the pack's (or a FreeCol layer's)
  when the game's folder lacks the classic animation (`MPSLOGO.SS`, `CLOS-BKG.PIK`): with the
  player's Colonization the classic animation plays. `RECOL_VIDEO=0` plays no video, `RECOL_VIDEO=1`
  the pack's even with the install. `NAME-L.MPG` is taken before `NAME.MPG` when the HD renderer
  draws at 2x or more (`RECOL_HD`, 4 by default; at `RECOL_HD=0` the 320 x 200 one). A file that
  is not an MPEG-1 video pl_mpeg can read is reported and the animation plays instead.
- **The picture**: each decoded frame in full colour (not mapped to the palette), shown in place
  of the screen through the HD renderer's frame (`hd_present_picture`): a 320 x 200 or 640 x 400
  video at its own scale (others resampled), fitted to the window as the game's 320 x 200
  screens are (4:3, with their sides). The machine presents the video's frame instead of the
  VGA's picture while it plays (`src/dos/bios.c`); afterwards the game's frame is composed whole
  again. The game's pointer is not over it: with the mouse beside the picture nothing is put
  where the pointer was (`plat_present_hd_picture`).
- **The sound**: the MP2 track is decoded with the picture, mixed to mono and fed into the game's
  own output (`plat_feed_*`, `src/platform/sound_files.c`: resampled to it, mixed with the sound
  card's and the files' music, recorded by `RECOL_WAV`). A track that is silent throughout (what
  `import_art.py video` writes) leaves the program's music (34, 3D) to play over the video, as over
  the animation; a track with sound plays alone (the music is not started). The output is mixed
  ahead of the clock (83 ms), so the sound's lead is fed before the first frame and the picture
  held as long: the two start together.
- **The clock**: the PC's (the virtual one with `RECOL_VCLOCK`), as the animations'.
- **In the browser** the same: the custom folder is the chosen folder's `custom/` (copied into
  the page's files as `/game/custom`), so `custom/video/OPENING.MPG` there plays.
- **Skipping**: Enter, Escape, the space bar or a mouse button stop it, as they stop the original's
  animation (Alt-Q and Alt-X too: back to DOS; in a demonstration a key goes back to DOS, a click
  to the game). The opening then leaves the screen a skip leaves (the game keeps it under its menu,
  `viceroy -o`): the game's logo over the coast's left end (the pack's `OPENING`, `OPENBORD` and
  `OPENLOGO`), dissolved in, with "Loading Game..." when a key stopped the video; played to its
  end, the same without the message. The ending goes on to `viceroy -ow`.

The builds that run the original's code (the call-by-call checks against the original, the test
builds) never play a video: the player in `src/game/video.c` is only compiled into the standalone
builds (the others find none), and their animations stay those `tests/verify_opening.py` compares
with the originals. `tests/video_test.py` makes short clips at run time (`tools/mpeg1_clip.py`, an
MPEG-1 + MP2 writer in plain Python: blocks of one colour, a tone or silence; and one of ffmpeg's
encoders when ffmpeg is installed; neither kept nor committed) and checks the choice of file, the frames decoded and shown
in full colour, the sound in the output, the end, the skip by a key and by a click, no pointer
patch over the frames with the mouse beside them, the ending, and (with the player's Colonization)
that the classic animation stays and the test build plays none. `tests/web_pack_smoke.py` plays
one in the browser's build (Chromium): its frames on the canvas, its sound fed without a sample
dropped, the skip, then the game's menu.

`make_placeholders.py --video-frames` also writes placeholder frames for the original animations'
sprite sets, should the C programs need them in the pack.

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

## The texts

The game's other texts are written for reCol too and built in the same way, in
`src/platform/pack_texts.c` (a table per file, one string per line; `pack_text_file()` makes the
file and `pack_open` serves it when neither the custom folder nor the game's folder has one, the
game's code reading it as it reads the original). The rules' numbers are the original's, so the
game plays and saves the same; the words are new:

| File | What it holds now |
| --- | --- |
| `PEDIA.TXT` | the Colonizopedia: the categories and concepts, and 164 pages in new words (each founding father's life and what he does for you; each kind of goods, unit, terrain, trade and building, with its history and its rules), about four fifths of the original's length; each page within the original's room |
| `NAMES.TXT` | the rules' tables with the original's every number (terrain yields, buildings' costs and sizes, the market, the units, the trades' prices, the founding fathers' weights, the colours ...); the names written for reCol where they are the game's inventions (resources, classes of emigrant, independent republics, the leaders: John Cabot, Jean Ribault, Pedro Menendez, Piet Heyn, mission names, the villages' actions, attitudes, tribal levels, treasures), the generic and historical ones kept (goods, units, buildings, tribes, the founding fathers) |
| `LABELS.TXT` | the screens' and reports' labels, rewritten where they are phrases (report titles, ship states, the scoring), each no longer than the original's |
| `MENU.TXT` | the menu bar, each command with its key as before (the game takes the character after an entry's last `~`, or an F key: "No Orders" keeps Space, the cheat menu its Shift-F keys; `tools/pack_texts.py` checks each key) |
| `COLONY.TXT` | each nation's list of colony names: settlements of the period, chosen and ordered afresh |
| `TRIBE.TXT` | where the tribes' villages are on the original map of America (numbers only; FreeCol's file goes with its map) |
| `WOODCUT.TXT` | the woodcuts' captions |
| `OPENING.TXT`, `CLOSING.TXT` | the animations' frames and places (numbers), and the line shown while the game starts |
| `DEBUG.TXT` | the cheat menu's dialogs (Create Unit, Reveal Map, Set Human Player, the debug options ...) and the program's notices: without it those dialogs answer nothing |

The game finds its way through these files by section and by line number, and keeps much of
what it reads in fixed room, so each keeps the original's sections and the lines the program
reads, and no name or label is longer than the original's. `tests/pack_texts_test.py` checks
that each file parses as the game reads it and has every section and line the program looks up,
that `pack_open` serves the tables, and, with the player's Colonization, the same keys and
structure, the same numbers, nothing longer, and no line or run of 6 words copied from the
original (`tools/pack_texts.py check`). `tools/pack_texts.py dump DIR` writes the texts out as
files (to edit, or to start a custom one from) and `tools/pack_texts.py to-c DIR` writes the C
table back from them.

## Tools

| Tool | What |
| --- | --- |
| `tools/pack_layout.py GAME_DIR` | `assets/layout.txt` from an install (sizes, counts, header fields) |
| `tools/pack_palette.py` | the palette and its colour cycles (`palette/`); `check`, `show` |
| `tools/make_placeholders.py` | the placeholders (pictures, sprites; the palette through `pack_palette.py`); keeps imported art and the fonts |
| `tools/make_font.py` | the fonts (`fonts/NAME.txt` to `fonts/NAME.png`), the Declaration's handwriting, the HD font notes |
| `tools/game_text.py` | the built-in `GAME.TXT`: `dump` it as a file, `check` it against a player's |
| `tools/pack_texts.py` | the other built-in texts: `dump` them as files, `to-c` back, `check` them against a player's |
| `tools/art_catalog.py` | what each picture and sprite is for (used by the others) |
| `tools/art_spec.py` | `assets/art_spec.json` and `.csv` (docs/ART_SPEC.md) |
| `tools/generate_art.py` | optional: the spec's images and videos with the Gemini API |
| `tools/import_art.py` | generated images and clips into the pack |
| `tools/mpeg1_clip.py` | a test clip in the videos' format (MPEG-1 + MP2), in plain Python: no ffmpeg needed |
| `tools/fetch_freecol.py` | FreeCol's music and sounds into `build/freecol` (`make freecol-assets`) |
| `tools/make_sounds.py` | the pack's sound effects and two short pieces, synthesized (`assets/sound/`); `check`, `list` |
| `tools/freecol_web.py` | FreeCol's files for the browser: the music converted and served apart (`make web-freecol`) |
| `tools/art_preview.py` | contact sheets, the map and the colony screen put together from the pack (`--hd N`: with the HD art) |
| `tools/make_hd_demo.py` | demonstration HD art (docs/HD.md) |
| `tests/pack_run.py` | the standalone build with no Colonization: menus, a new game, screenshots |
| `tests/pack_paths.py` | the same on the paths `pack_run.py` does not take: independence and the war, loading a saved game (its own, the player's with `--saves`), diplomacy |
| `tests/pack_combat.py` | the same in combat: a village burned (its treasure), a native raid, a Dutch unit, colony and artillery attacked, a fortress attacked, a dragoon, a unit fortified in the open, naval battles (a ship sunk with a soldier aboard) (`--compare GAME_DIR`: also on the classic files, in the standalone and the independent build) |
| `tests/pack_formats_test.py`, `tests/import_art_test.py` | the conversions and the importer |
| `tests/game_text_test.py` | the built-in `GAME.TXT`: its limits, how it is served, against the original |
| `tests/pack_texts_test.py` | the other built-in texts: what the game reads of them, how they are served, against the original |
| `tests/video_test.py` | the opening's and the ending's videos: chosen, decoded, shown in full colour, heard, skipped (`GAME_DIR`: also the classic animation kept with the install, none in the test build) |

## What is still missing

- Real art (docs/ART_SPEC.md).
- The pack's own `AMER2.MP` (FreeCol's, converted, plays when FreeCol's files are there; without
  them "Start a Game in AMERICA" cannot start: below), `PATH.DAT`, `ERRORS.DB` and
  `MODULES.DB` (only read on errors); `TRIBE.TXT` for a map of the pack's own. (Without
  `PATH.DAT` and no video the opening ends at once, with its exit value 700, and the game starts
  as without it: `viceroy`, not `viceroy -o`, so that it sets up its own screen.)
- The pack's own music (FreeCol's plays when it is there; without it the game has only the
  pack's two short pieces and its synthesized effects), recorded effects in place of the
  synthesized ones, the opening and ending videos (their playback is in: above).
