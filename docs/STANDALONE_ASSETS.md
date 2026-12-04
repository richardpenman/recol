# What a standalone reCol needs to replace

To run without the player's Colonization, every file below that the game uses needs a
replacement made for reCol. The standalone build does run without it now, on the free asset pack
(`assets/`, docs/ASSETS.md), whose pictures and sprites are placeholders until the real ones are
made (docs/ART_SPEC.md for the art); its fonts, texts, palette and sound effects are its own. This
lists the files, by kind, with
what each is for.

Counts are from the DOS version (GOG's), 3.0 of 7 February 1995.

## Summary

| Kind | Files | Items to make | In the pack (`assets/`) |
| --- | ---: | ---: | --- |
| [Pictures](#pictures-pik) (`.PIK`) | 35 | 35 full screens | placeholders: `pictures/NAME.png` |
| [Sprites](#sprites-ss) (`.SS`) | 206 | about 1,500 | placeholders: `sprites/NAME/nnn.png` (the opening's and ending's: video) |
| [Fonts](#fonts-ff) (`.FF`) | 5 | 5 fonts | made from free fonts (`fonts/NAME.png`, `tools/make_font.py`); the Declaration's handwriting too |
| [Palette](#palette-and-colour-cycling) (`VICEROY.PAL`, `CYCLE.DAT`) | 2 | 1 palette, its cycles | **done**: the pack's own palette and water cycle (`palette/VICEROY.gpl`, `palette/CYCLE.DAT.hex`, `tools/pack_palette.py`) |
| [Texts and rules](#texts-and-rules-txt) (`.TXT`) | 18 (13 used) | about 200 KB of text | all eleven written afresh and built in (`src/platform/game_text.c`, `src/platform/pack_texts.c`), the rules' numbers the original's |
| [Map](#the-map-of-america-mp) (`AMER2.MP`) | 1 | 1 map | FreeCol's map, converted at build time (`make freecol-assets`; GPL v2, not in the repository) |
| [Music and sound](#music-and-sound) | 5 (+ GOG's CD music) | the music, about 30 effects | FreeCol's music and some effects, downloaded at build time (`make freecol-assets`; CC BY 4.0 and GPL v2, not in the repository); the pack's own: every effect and two short pieces, synthesized (`tools/make_sounds.py`, CC0), no other music |
| [Programs](#programs) | `VICEROY.EXE`, `OPENING.EXE`, `CLOSING.EXE` | the code | C: all 1,333 functions, and the opening and the ending |

`make custom-template GAME=...` exports every picture and sprite as an indexed PNG in the custom
folder's layout (`tools/export_custom.py`), as a starting point and to see what each one is.

## Pictures (`.PIK`)

Full-screen pictures, 320 x 200 unless noted, each with its own 256-colour palette (except
`COLONY.PIK`, which uses the game's). Replace with `custom/NAME.png`.

| Pictures | What they are |
| --- | --- |
| `OPENMENU` | the title screen with the main menu |
| `OPENING` (960 x 132), `OPENBORD` | the opening's scrolling landscape and its border |
| `DIFFICUL`, `NATIONS`, `CUSTOMIZ` | choosing the difficulty, the nation, the new world's options |
| `LEVN0001`–`LEVN0010` (10) | the voyage from Europe at the start, frame by frame |
| `EUROPE` | the port in Europe (the market and the docks) |
| `COLONY` (320 x 72) | the colony screen's top band (the buildings' backdrop) |
| `WOODPANL`, `WOODPAN2` | wooden backgrounds (message boxes, the panel) |
| `REPORT1`–`REPORT9` (9) | the advisers' reports' backgrounds |
| `CCBKGD` | the Continental Congress |
| `KINGLSS1`, `KINGLSS2` | the King's audience |
| `DECLARAT`, `DECOIND` | the Declaration of Independence |
| `CLOS-BKG` | the ending (used by `CLOSING.EXE`) |

## Sprites (`.SS`)

Sets of transparent sprites (the game's palette; colour 0 is transparent). Replace any sprite
with `custom/NAME/nnn.png` (its index in the set, from 000); the others in the set stay.

| Sets | Sprites | What they are |
| --- | ---: | --- |
| `PHYS0` | 154 | the map: terrain blends, coasts, rivers, roads, forests, hills, mountains, resources |
| `TERRAIN` | 12 | the base terrain tiles |
| `ICONS` | 131 | units, goods, colonies, villages and other icons (map and screens) |
| `BUILDING`, `BDARK` | 48, 46 | the colony's buildings, and the same darkened |
| `CURSOR` | 2 | the mouse pointer |
| `WOODTILE`, `WOODFRAM`, `PARCH`, `NAMEPLAT` | 1, 1, 1, 3 | backgrounds and frames (wood, parchment, name plates) |
| `DUTCH1/2`, `ENGLND1/2`, `FRANCE1/2`, `SPAIN1/2` | 8 | the European nations' leaders |
| `KING`, `KING1` + `KING2`, `KINGWIN`, `KINGLOSE` | 1, 9, 1, 1 | the King and his moods; the war of independence won or lost |
| `IND0A0`–`IND7A3` | 33 | the native leaders: 8 tribes in 4 moods |
| `CC-00`–`CC-24` | 25 | the founding fathers' portraits (Continental Congress) |
| `MSS0`–`MSS5`, `MYR0`–`MYR3` | 6, 4 | the advisors' portraits beside messages: a figure on a see-through ground, kept out of the bottom rows the message box covers (the sheet's lift in `assets/layout.txt`, the set's 5th word: MSS0 20, MSS1 62, MYR0 36, the others 6–13) |
| `WDCUT01`–`WDCUT13` | 13 | the woodcuts of the game's "firsts" (meeting the natives, the first colony, ...) |
| `DEC-UPPA`–`DEC-UPPZ`, `DEC-LOWA`–`DEC-LOWZ`, `DEC-SQIG` | 286, 208, 11 | the Declaration's handwriting: each letter in the steps of its writing, the flourish. Replaced: written from Pinyon Script (OFL) by `tools/make_font.py declaration` (docs/ASSETS.md, Fonts) |
| `SCORE01`–`SCORE24` | 24 | the score's pictures at the end of the game |
| `WIN`, `WIN-FWRK` | 1, 46 | winning: the picture and the fireworks |
| `OPEN*` (`OPENBONK`, `OPENCRD1-3`, `OPENFISH`, `OPENGUY`, `OPENLOGO`, `OPENMON1-3`, `OPENSHIP`, `OPENSUN`, `OPENTILE`, `OPENWND1-2`) | about 200 | the opening animation (`OPENING.EXE`) |
| `CLOS-*` (`BEL`, `FWK`, `HAT`, `LDY`, `MAN`, `MIL`, `ROC`) | about 190 | the ending (`CLOSING.EXE`) |
| `MPSLOGO`, `MPSNAME` | 16, 29 | the publisher's logo animation: to drop, not replace |

The game also asks for `MENUCOLR.SS` and `TEXTCOLR.SS` (the menus' and messages' colours) if they
exist; the release has neither, so they need no replacement.

## Fonts (`.FF`)

| Font | Height | Used for | Replaced by (licence) |
| --- | --- | --- | --- |
| `FONTTINY` | 6 | the map's labels, the status panel, most small text | Tom Thumb (CC0) |
| `FONTINTR` | 9 | the messages and menus | Pixel Operator 8 (CC0) |
| `FONTSMAL` | 6 | capitals-only small text (no code of the game loads it) | Tom Thumb (CC0) |
| `FONT-NP` | 8 | the woodcuts' name plates | Pixel Operator 8 Bold (CC0) |
| `FONTKING` | 7 | the King's words | Tom Thumb (CC0), a row taller |

2-bit glyphs, up to 128 characters (docs/FORMATS.md), no accented letters. All five are replaced
in the pack: font sheets (`assets/fonts/NAME.png`) made by `tools/make_font.py` from free fonts
and hand corrections, at the originals' heights and close to their widths (docs/ASSETS.md, Fonts;
the sources and their licences in `assets/fonts/source/CREDITS.txt`).

## Palette and colour cycling

- `VICEROY.PAL`: the 256 colours of the map and the sprites (6-bit VGA values). New sprites
  drawn to this palette can keep it; a new palette means redrawing everything that uses it.
- `CYCLE.DAT`: the colour ranges rotated for animated water and fire.

Both are replaced in the pack by `tools/pack_palette.py`: a palette of reCol's own that keeps each
range in the role the game's code gives it (the basic colours and the nations', the ramps the
code's text, frames and buttons take their colours from, the water, the pictures' own colours),
and one cycle, the water's eight colours (docs/ASSETS.md, Colours).

## Texts and rules (`.TXT`)

The texts are the game's words; several also hold its rules, which are facts that can be written
afresh (numbers, names of real places and people), while the prose needs rewriting.

| File | Size | What it holds |
| --- | ---: | --- |
| `GAME.TXT` | 87 KB | every message (advisers, events, the King, natives, ...): **done**, written afresh and built into the program (`src/platform/game_text.c`, docs/ASSETS.md) |
| `PEDIA.TXT` | 56 KB | the Colonizopedia's articles: **done**, 164 pages written afresh, built in (`src/platform/pack_texts.c`, docs/ASSETS.md "The texts") |
| `NAMES.TXT` | 14 KB | the rules' tables: units, terrain, buildings, goods, nations, tribes, founding fathers, with their numbers: **done**, the original's numbers with names written for reCol, built in |
| `LABELS.TXT` | 3 KB | short labels (screens' titles, buttons): **done**, built in |
| `MENU.TXT` | 2 KB | the menu bar: **done**, built in |
| `COLONY.TXT`, `TRIBE.TXT`, `WOODCUT.TXT`, `OPENING.TXT`, `CLOSING.TXT` | 6 KB | colony names, the villages' places on the map of America, woodcut captions, the opening's and ending's animations and texts: **done**, built in (`TRIBE.TXT`'s places are the original map's; FreeCol's map brings its own) |
| `MAPEDIT.TXT`, `MAPMENU.TXT` | 6 KB | the map editor's (not needed) |
| `DEBUG.TXT` | 4 KB | the cheat menu's dialogs (Reveal Map, Set Human Player, Create Unit, ...): without it they answer nothing: **done**, written afresh and built in |
| `README.TXT`, `CONFIG.TXT`, `MEMORY*.TXT`, `AUTOEXEC.TXT` | | documentation of the release (not needed) |

Also read: `ERRORS.DB`, `MODULES.DB` (error messages for the program's own failures).

## The map of America (`.MP`)

`AMER2.MP`: the "Start a Game in AMERICA" map (58 x 72 tiles: terrain, then its layers). The
"New World" games are generated by the code, so only this one map needs remaking. Without
Colonization it comes from FreeCol: `make freecol-assets` downloads FreeCol's map of America
(`data/maps/L_America_Mazim.fsm`, GPL v2, at the commit `tools/freecol_assets.txt` pins, never in
reCol's repository) and converts it (`tools/freecol_map.py`) into `map/AMER2.MP`, with the native
villages' sites for it (`text/TRIBE.TXT`), in FreeCol's files' folder (docs/ASSETS.md, "FreeCol's
map of America"). A map of the pack's own (CC0) is still to make.

`PATH.DAT` (6 KB) is data the code reads (path finding; still to document); it may be
derivable rather than an asset.

## Music and sound

Without Colonization, FreeCol's music and sounds play (`make freecol-assets`, downloaded at build
time; docs/ASSETS.md), through a sound driver in C that plays files (`src/game/files_driver.c`).
The pack has its own sound effects, one for each of the game's 30 effect commands, and the two
short pieces 8024 and 8025, synthesized from noise and sine waves by `tools/make_sounds.py`
(8-bit WAV at 11,025 Hz, about 550 KB in all, CC0); FreeCol's come first where it has one. The
pack has no other music. What the original has:

- `ASOUND.COL` (AdLib), `GSOUND.COL` (General MIDI), `RSOUND.COL` (Roland), `PSOUND.COL` (Sound
  Blaster 16 / Pro Audio Spectrum OPL3): the sound drivers, each a DOS program holding the music in its own format. reCol runs
  the AdLib driver (`CONFIG.COL` chooses it) with an emulated OPL chip. A standalone build needs
  new music (MIDI or Ogg files played by the platform) and the code that starts it moved off the
  driver.
- `COLDIG.BIN` (1 MB): the digitised sound effects (cannons, ships, the crowd, ...).
- GOG's `COLONIZE.GOG` + `COLONIZE.DAT`: the music as CD audio, a bonus of GOG's release (reCol
  does not use it).

## Programs

- `VICEROY.EXE`: the game. All C: every one of its 1,333 functions (docs/FUNCTIONS_LEFT.md).
- `OPENING.EXE` (the opening animation) and `CLOSING.EXE` (the ending): separate programs the
  game starts, now C in every build (`src/game/opening.c`, `closing.c`, on `cinematics.c`; see
  [STANDALONE.md](STANDALONE.md)), so neither file is needed. What they read: `OPENING.TXT`
  (@CREDITS, @OPENING: the animations' frames and places, @MESSAGES), `PATH.DAT` (the ship's
  course over the panorama), `CLOSING.TXT` (@CLOSING), `FONTINTR.FF`, the pictures and sprites
  above (`OPENING`, `OPENBORD`, `CLOS-BKG`; `MPSLOGO`, `MPSNAME`, `OPEN*`, `CLOS-*`), `CONFIG.COL`
  and the sound driver (the opening's music is the driver's command 0x34, the ending's 0x3d). Their
  single entries (`play_opening`, `play_ending`) are where videos could take their place for a
  player without the files.
- Not needed: `MAPEDIT.EXE`, `INSTALL.EXE` and its files, `MPSCOPY.EXE`, `PKUNZJR.COM`, the
  `.BAT` files, `INSTALL.GIF`.

## Files the game writes

Saved games (`COLONY00.SAV` ...) and `HALLFAME.DAT` (the hall of fame) are made by the game, not
assets. Their formats are the game's own and would stay, so old saves keep working.

## Order of work

1. Pictures and sprites: the custom folder already takes them, so artists can start now, set by
   set. `ICONS`, `PHYS0`, `TERRAIN` and `BUILDING` first: they are the screens players see most.
2. Fonts and the texts: done (the fonts made from free fonts, the texts written afresh and built
   in).
3. Sound: platform playback of new music and effects in place of the drivers.
4. The map of America, the opening and the ending.
5. With `VICEROY.EXE` all C, reCol starts with the new files alone.
