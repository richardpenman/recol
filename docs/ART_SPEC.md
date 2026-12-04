# The art spec

What to draw for reCol's free asset pack (docs/ASSETS.md), and how to get it into the game. The
pack's placeholders (`tools/make_placeholders.py`) show where each picture and sprite goes; this
spec replaces them with real art, one family at a time.

The complete list is machine-readable:

- `assets/art_spec.csv`: one line per picture and sprite (1,552): its id, exact size, category,
  style family, the job (API call) that makes it, and how it is made (the image model, the tools,
  derived from another sprite, or video). Work through it; `tools/import_art.py status` counts
  what is still a placeholder.
- `assets/art_spec.json`: the same with the jobs (prompts, grids, aspect ratios, references), the
  style families, the video shot list and the cost estimate; `tools/generate_art.py` and
  `tools/import_art.py` read it. `tools/art_spec.py` makes both from `assets/layout.txt` (the
  sizes) and `tools/art_catalog.py` (what each one is for).

All art must be original: describe function and content to the model, never ask for a copy or a
likeness of Colonization's art (or anyone else's). The pack is CC0 (`assets/LICENSE.md`).

## The workflow

The art is planned for **Gemini 3 Pro Image** ("Nano Banana Pro"), which makes 1K, 2K or 4K
images in fixed aspect ratios (1:1, 3:2, 2:3, 4:3, 3:4, 4:5, 5:4, 16:9, 9:16, 21:9) and takes up
to 14 reference images. It does not make 16-pixel sprites: it makes clean, flat illustrations
that `tools/import_art.py` scales down, so the prompts ask for bold shapes and strong silhouettes
that survive the reduction.

1. **Style references, one per family** (12 families: map, units, settlements, goods, icons,
   buildings, portraits, woodcuts, screens, reports, opening, ui):
   `GEMINI_API_KEY=... tools/generate_art.py styles` makes three candidates each in `build/art/style/`.
   Pick the best of each family and copy it to `build/art/style/FAMILY.png` (regenerate with
   `--family F --force` until one is right). Every later image of the family is made with it as a
   reference, which keeps a set consistent.
2. **The images**: `tools/generate_art.py images [--family F] [--batch]` makes each job's image
   in `build/art/generated/JOB.png`. Most jobs are **sprite sheets**: a grid of cells on a flat
   magenta `#FF00FF` background, one sprite per cell, so one image covers up to 16-30 sprites and
   they share one look. `--batch` uses the Batch API (about half the price, results within hours:
   `generate_art.py collect`). Runs resume: what exists is skipped; `--tries 2` makes a second
   take of each to choose from (`JOB-try2.png`).
3. **Import**: `tools/import_art.py job JOB build/art/generated/JOB.png` cuts the sheet into its
   grid, keys out the background, trims, scales each sprite to its exact size (bottom-centred for
   figures and buildings, centred for icons, cropped to fill for pictures and tiles), quantises
   to the pack palette and writes it into `assets/`, then remakes what is derived from it.
   Options: `--dither 0..1`, `--key #RRGGBB` (another background), `--tolerance N`, `--fill F`
   (leave a margin), `--outline` (a dark outline: helps the smallest sprites), `--own-colours`
   (pictures: up to 100 colours of their own). Any image can also go in alone
   (`import_art.py entry sprite/ICONS/005 ship.png`) or as a sheet of your own layout
   (`import_art.py sheet ICONS mysheet.png --grid 4x4 --first 81`).
4. **Look at it in place**: `tools/art_preview.py sheet ICONS` (a contact sheet),
   `tools/art_preview.py map` (a small map put together from TERRAIN, PHYS0 and ICONS as the
   game layers them), `tools/art_preview.py colony` (the buildings on the colony band); then the
   game itself: `build/recol-standalone` with no folder, or `python3 tests/pack_run.py --keep DIR`
   for screenshots of the menus, the King, the voyage, the map and a colony.
5. Commit `assets/` (the PNGs are small: indexed, 256 colours).

Without the API, any image tool works the same way: make the sheet as the job's prompt says
(`assets/art_spec.json`, or `generate_art.py images --dry-run` to list them) and import it.

### What is not drawn by the model

- **Masks and simple shapes** (made by `tools/make_placeholders.py`, editable by hand): the map's
  edge blends and coast quarters and bays (`PHYS0` 104-139, 150-153: colour 0 marks where the
  neighbour or the water shows), rivers, roads and river mouths (lines in a 16x16 tile), the
  plowed overlay, the map cursors, the red cross and prohibition sign, the small nation flags, the
  mouse pointer, the fireworks frames, empty slots.
- **Derived** (by `tools/import_art.py` after the source is imported): the darkened buildings
  (`BDARK` from `BUILDING`), the goods' partial-load icons (`ICONS` 38-53 from 22-37), the name
  plate's end pieces.
- **Written from a font (done)**: the Declaration's handwriting (`DEC-UPPA`-`Z`, `DEC-LOWA`-`Z`,
  `DEC-SQIG`: 505 sprites) is in the pack, made by `tools/make_font.py declaration` from the
  script font Pinyon Script (OFL; `assets/fonts/source/CREDITS.txt`, docs/ASSETS.md): each
  letter in the steps of its writing, the flourish drawn along its stroke. To change the hand,
  change `DECLARATION` in the tool (the font, the sizes, the ink) and run it again.
- **Composed**: the 48 joined variants of mountains, hills and forest (`PHYS0` 32-79: the centre
  clump plus smaller ones towards each side with the same terrain) from one sheet of nine clumps
  (job `relief`).
- **Video**: the original opening's and ending's ~440 animation frames (`OPEN*`, `CLOS-*`) are
  replaced by two videos (below). Their still pictures (`OPENING`, `OPENBORD`, `CLOS-BKG`) and
  the title logo stay images.

## Rules for every image

- **Size**: exactly the size in the CSV (the importer scales to it). Pictures are 320x200
  (`OPENING` 960x132, `COLONY` 320x72); sprites from 2x2 to 320x200. The game shows 320x200
  pixels at 4:3, so pixels are a little taller than wide: keep circles a little flat if it matters.
- **Palette**: the game draws in 256 colours. Sprites are quantised to the 152 colours every
  screen shares (palette 0-151 and 252-255, without 0, 253 and the water's 120-127, which cycle);
  pictures may add up to 100 of
  their own (152-251, `--own-colours`). So: limited, muted palettes with a few strong accents, flat
  areas rather than smooth gradients (they band), strong value contrast. Never pure magenta
  (`#FF00FF`) in the art (it is the background), and no pure black areas in map art (colour 0 is
  reserved; the importer keeps it out anyway).
- **Transparency**: sprites on flat magenta, no shadow on the background, no anti-aliased glow; the
  importer keys it out (alpha below 50% becomes transparent: colour 253). Pictures and map tiles
  are fully opaque.
- **View and light**: map art is a top-down three-quarter view (as from high above, no horizon);
  figures, buildings and settlements are three-quarter views from the front-left. Light comes
  from the **upper left** everywhere, shadows fall to the lower right.
- **Map tiles join**: terrain tiles (16x16) must tile seamlessly with copies of themselves
  (`import_art.py` blends the edges to help); the edge masks blend one terrain into the next
  (the game draws a dither of the neighbour's tile along the side), so tiles of similar
  brightness blend best. Forest, hills and mountains are clumps that join their neighbours (the
  composer does it); rivers and roads run from the tile's centre to the middle of its sides.
- **Scale**: units are 6-16 pixels wide and 16 tall, goods 6-13 x 12, buildings 23x27 to 75x48:
  one strong silhouette, two or three colour masses, a dark outline. Faces and fine detail only in
  portraits (65-214 pixels).
- **Nations**: England red, France blue, Spain yellow, the Netherlands orange (the small flags,
  the leaders' clothes, the nations screen). The game marks a unit's owner with a flag of its own,
  so unit sprites are not nation-coloured. Natives: earthy reds and browns; the King and his
  forces: royal red and gold; the Continental army: blue and buff.
- **Text**: no text in any image, except the title logo (`OPENLOGO`: "reCol"). The game draws
  its own text over pictures; keep their middles calm where menus go.

## The style families

Each family has its own style note (in `assets/art_spec.json`, prepended to its prompts after the
common one): `map` (top-down tiles), `units` (chunky full figures facing right, no ground),
`settlements`, `goods` (single objects), `icons`, `buildings` (three-quarter view from the
front-left, on a strip of grass, one scale), `portraits` (painted, period costume, no likeness of
any existing artwork), `woodcuts` (ink and hatching on aged paper), `screens`, `reports`,
`opening` (an old illuminated sea chart), `ui` (seamless wood and parchment). The common note: original art for a historical strategy game about colonising the
Americas, clean, flat and readable, bold shapes, a dark outline, muted natural colours with a
few accents, light from the upper left, no text, no logos.

A ready-made prompt for every job is in `assets/art_spec.json` (`jobs[].prompt`); for example
the job `units-1`:

> Original artwork for a historical strategy game about colonising the Americas (1492-1800).
> Clean, flat, readable illustration ... Small full-figure characters and vehicles in
> three-quarter view facing right, standing on nothing (no ground), seventeenth-century colonial
> dress, chunky proportions (large head and hands) so they read at 16 pixels tall. A sprite sheet:
> a grid of 4 columns by 4 rows of equal cells. Each item sits alone in its own cell, centred,
> fully inside the cell with a margin of at least one tenth of the cell, on a perfectly flat pure
> magenta #FF00FF background ... Cells: cell 1 (row 1, column 1): colonist: seasoned scout (on
> horseback); cell 2 ...

## The sets

Regenerate these tables with `tools/art_spec.py --tables`. "Made by": model (the image model),
tools (masks, simple shapes, empty slots), derived (from another sprite), font (written from a
font by `tools/make_font.py`: done), video.

| Set | Sprites | Sizes | Made by | What |
| --- | ---: | --- | --- | --- |
| BDARK | 46 | 23x27, 44x22, 53x37 ... | tools 46 | the same, darkened (not yet built) |
| BUILDING | 48 | 23x27, 44x22, 73x18 ... | model 43, tools 5 | the colony's buildings |
| CC-* | 25 | 54x125, 72x97, 52x126 ... | model 25 | the founding fathers' portraits |
| opening/ending frames | 439 | 0x0, 155x119, 12x10 ... | video 439 | the original opening's and ending's animations |
| CURSOR | 2 | 17x17 | tools 2 | the mouse pointer |
| DEC-LOW* | 208 | 8x22, 6x22, 7x22 ... | font 208 | small letters (7 steps each) |
| DEC-SQIG | 11 | 28x22 | font 11 | the flourish (10 steps) |
| DEC-UPP* | 286 | 13x22, 14x22, 11x22 ... | font 286 | the Declaration's handwriting, capitals (each written in 10 steps) |
| leaders | 8 | 175x120, 170x131, 172x122 ... | model 8 | the European players' leaders |
| ICONS | 131 | 8x16, 6x16, 14x16 ... | model 96, tools 19, derived 16 | units, ships, settlements, goods, map cursors, flags, small icons |
| IND* | 33 | 114x142, 68x177, 65x181 ... | model 32, derived 1 | native leaders, 8 tribes x 4 moods |
| KING* | 12 | 79x161, 189x187, 149x179 ... | model 12 | the King |
| MSS*, MYR* | 10 | 75x91, 72x139, 122x84 ... | model 10 | messengers and officials beside messages |
| NAMEPLAT | 3 | 18x14, 16x14 | derived 2, model 1 | name plate pieces |
| OPENLOGO | 1 | 276x50 | model 1 | the title logo |
| OPENTILE | 1 | 32x24 | model 1 | tile behind the start-up menus |
| PARCH | 1 | 32x24 | model 1 | parchment texture |
| PHYS0 | 154 | 16x16, 8x8, 1x1 | tools 91, model 63 | drawn on the terrain: rivers, relief, forest, roads, resources, coast and edge masks |
| SCORE* | 24 | 142x99, 140x97 | model 24 | score illustrations |
| TERRAIN | 12 | 16x16 | model 12 | the terrain and water tiles |
| WDCUT* | 13 | 192x115, 192x113 | model 13 | woodcuts of the historic firsts |
| WIN | 1 | 320x200 | model 1 | the winning picture |
| WIN-FWRK | 46 | 198x90, 199x90, 195x87 ... | tools 46 | fireworks frames |
| WOODFRAM | 1 | 274x170 | model 1 | wooden frame |
| WOODTILE | 1 | 32x24 | model 1 | wood texture |

| Picture | Size | What |
| --- | --- | --- |
| CCBKGD | 320x200 | The Continental Congress: an assembly hall; the founding fathers' portraits are placed on it |
| CLOS-BKG | 320x200 | The ending's background: a celebration in the new nation's town square |
| COLONY | 320x72 | The colony screen's top band (320x72): open ground and sky on which the buildings are placed |
| CUSTOMIZ | 320x200 | Customising the new world (land mass, temperature, climate): an explorer's map table |
| DECLARAT | 320x200 | The Declaration of Independence: a parchment document, handwritten text is drawn on it |
| DECOIND | 320x200 | Declaring independence: the signing scene |
| DIFFICUL | 320x200 | Choosing the difficulty: five framed figures from humble to grand, one per level, each in a 68x90 panel the game frames when chosen: levels 1 and 2 at the top (x 128 and 233, y 7), 3 to 5 below (x 23, 128, 233, y 103); the top left (128x103) left plain for the title text |
| EUROPE | 320x200 | The home port in Europe: quay and ships at the top, the market's row of goods along the bottom |
| KINGLSS1 | 320x200 | The King's audience hall (throne room), first view |
| KINGLSS2 | 320x200 | The King's audience hall, second view |
| LEVN0001 | 320x200 | The voyage from Europe at the start, frame 1 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0002 | 320x200 | The voyage from Europe at the start, frame 2 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0003 | 320x200 | The voyage from Europe at the start, frame 3 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0004 | 320x200 | The voyage from Europe at the start, frame 4 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0005 | 320x200 | The voyage from Europe at the start, frame 5 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0006 | 320x200 | The voyage from Europe at the start, frame 6 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0007 | 320x200 | The voyage from Europe at the start, frame 7 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0008 | 320x200 | The voyage from Europe at the start, frame 8 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0009 | 320x200 | The voyage from Europe at the start, frame 9 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| LEVN0010 | 320x200 | The voyage from Europe at the start, frame 10 of 10: a ship crossing the Atlantic towards the New World, the ship further along in each frame |
| NATIONS | 320x200 | Choosing the European nation: a figure or banner per nation, each in an 88x82 panel the game frames when chosen: England (x 112, y 13), France (211, 13), Spain (112, 104), the Netherlands (211, 104); the left column (112 wide) left plain for the title text |
| OPENBORD | 320x200 | The frame drawn around the opening's scrolling landscape |
| OPENING | 960x132 | The opening's wide landscape (960x132), scrolled sideways behind the ship |
| OPENMENU | 320x200 | Title screen behind the main menu: the game's title art (a colonial landscape, ships arriving at a new coast); the menu box is drawn over its middle by the game |
| REPORT1 | 320x200 | Adviser report background 1 (the domestic affairs adviser, to confirm): a study or office scene with room for text and tables |
| REPORT2 | 320x200 | Adviser report background 2 (the trade adviser, to confirm): a study or office scene with room for text and tables |
| REPORT3 | 320x200 | Adviser report background 3 (the military adviser, to confirm): a study or office scene with room for text and tables |
| REPORT4 | 320x200 | Adviser report background 4 (the naval adviser, to confirm): a study or office scene with room for text and tables |
| REPORT5 | 320x200 | Adviser report background 5 (the foreign affairs adviser, to confirm): a study or office scene with room for text and tables |
| REPORT6 | 320x200 | Adviser report background 6 (the native affairs adviser, to confirm): a study or office scene with room for text and tables |
| REPORT7 | 320x200 | Adviser report background 7 (the religious adviser, to confirm): a study or office scene with room for text and tables |
| REPORT8 | 320x200 | Adviser report background 8 (the colonies' report, to confirm): a study or office scene with room for text and tables |
| REPORT9 | 320x200 | Adviser report background 9 (the continental army / score report, to confirm): a study or office scene with room for text and tables |
| WOODPAN2 | 320x200 | Second wooden panel background (darker planks) |
| WOODPANL | 320x200 | Wooden panel background for messages and dialogs |

| Shot | Seconds | First frame (still) | Motion (Veo) |
| --- | ---: | --- | --- |
| open-01-chart | 6 | An old sea chart of the Atlantic, parchment with compass roses and rhumb lines, a small three-masted ship at the right edge. | The camera pans slowly from right to left along the chart as the ship begins to sail west. |
| open-02-wind | 6 | A puffing wind face in the clouds at the corner of the chart, blowing on the ship's sails. | The wind face puffs its cheeks and blows; the sails fill; waves ripple. |
| open-03-sun | 6 | A smiling sun with long rays rising over the painted sea of the chart. | The sun rises and its rays slowly turn; the light warms over the sea. |
| open-04-credits-1 | 6 | A blank parchment scroll unrolled over the chart's sea (for credits drawn by the game over it). | The scroll unrolls gently and settles; waves move behind it. |
| open-05-monster-1 | 8 | A sea serpent with coils rising out of the waves beside the little ship, drawn like a map decoration. | The serpent rises, arches over the waves and dives again as the ship sails past. |
| open-06-wind-2 | 6 | A second wind face, stormy, blowing from the west. | Gusts push the ship onward; the waves roughen. |
| open-07-monster-2 | 8 | A whale-like sea monster spouting water near the ship, chart illustration. | The monster surfaces and spouts; the spray falls back. |
| open-08-credits-2 | 6 | A second blank parchment scroll over the chart's sea. | The scroll unrolls and settles. |
| open-09-monster-3 | 8 | A great kraken-like creature reaching toward the ship, chart illustration. | Tentacles rise and sink back as the ship slips past unharmed. |
| open-10-fish | 6 | Flying fish leaping in arcs around the ship. | The fish leap in a row, arc through the air and splash. |
| open-11-landfall | 6 | The coast of the New World on the chart: forest, beach, the ship approaching. | The ship sails up and runs gently aground on the beach with a jolt. |
| open-12-ashore | 8 | A colonist in seventeenth-century dress on the ship's bow above the beach. | The colonist climbs down, steps onto the sand and plants a flag. |
| open-13-title | 6 | The beach at sunset with the planted flag, an open sky above for the title. | The light deepens to sunset; the camera rises slowly to the sky where the game shows its title. |
| end-01-fireworks | 6 | Night sky over a colonial town square, the first fireworks bursting. | Fireworks burst in several colours and fade. |
| end-02-bell | 6 | A great bronze bell in a wooden tower above the square. | The bell swings and rings; birds fly up. |
| end-03-crowd | 8 | The town square full of celebrating townspeople in eighteenth-century dress. | People cheer; a hat is thrown high into the air and caught. |
| end-04-lady | 6 | A lady in an eighteenth-century gown waving a handkerchief. | She waves and curtsies, smiling. |
| end-05-gentleman | 6 | A gentleman in a tricorn hat raising his glass. | He raises the glass in a toast and laughs. |
| end-06-soldier | 6 | A soldier of the new nation's army presenting arms before the flag. | He salutes; the flag waves behind him; fireworks light the sky. |

Per sprite, the CSV says what each one is: for example `ICONS` 0-3 the colony on the map by its
defences, 5-7 and 14-15 the ships, 22-37 the sixteen goods, 81-108 the colonists by profession,
109-112 the native units, 125-129 the royal and continental troops; `PHYS0` 1-15 the major river
by the sides it flows to, 32-47 mountains by the sides with mountains, 89-102 the special
resources, 103 the Lost City Rumour; `BUILDING` by building (the stockade, fort, fortress,
armory ..., iron works), 42-45 the empty lots. Some meanings are marked "to confirm": the
placeholders show them in the game, which settles them.

## The opening and the ending: video

The original opening (a ship sailing across an old sea chart past winds, the sun, sea monsters and
fish, running aground, a colonist stepping ashore, the title, with the credits) and ending (the
celebration of independence: fireworks, the liberty bell, a hat thrown, townspeople and a soldier
cheering) become two short videos. Each shot is at most 8 seconds (Veo's lengths: 4, 6, 8):

1. **First frame**: `generate_art.py stills` makes each shot's still with Gemini 3 Pro Image (the
   `opening` or `screens` style reference attached): `build/art/video/SHOT.png`. Check them side
   by side: they fix the look of the whole sequence.
2. **Motion**: `generate_art.py videos [--fast]` gives each still to Veo 3.1 as the starting image
   with the shot's motion prompt: `build/art/video/SHOT.mp4` (long-running: rerun to resume).
   `--tries 3` makes three takes of each to choose from.
3. **Sound**: Veo always generates audio. Mute it (the default: `import_art.py video` drops it
   and writes a silent track): the game plays its own music over the video, as over the
   original's animation. Keep it only if the music is redone to fit.
4. **Encode**: `tools/import_art.py video opening build/art/video/open-*.mp4` (in the shot
   list's order) writes `assets/video/OPENING.MPG`: MPEG-1 video + MP2 audio for pl_mpeg, 320x200
   at 24 frames a second, the frames mapped to the game's palette (`--dither` sets the dithering);
   `--large` also writes `OPENING-L.MPG` at 640x400 for the wide window. The ending:
   `import_art.py video ending build/art/video/end-*.mp4` (`CLOSING.MPG`). Needs ffmpeg.

The credits are reCol's own; the game draws them over the scroll shots (`open-04`, `open-08`).
The standalone build plays them in place of the animations (docs/ASSETS.md, "The opening and
the ending: video"): full colour through the HD renderer, so the mapping to the palette is a matter
of style, not a need; `tools/mpeg1_clip.py` makes a test clip without ffmpeg.

## Cost

From `assets/art_spec.json` (`cost`; `tools/generate_art.py plan` prints it):

| | Calls / seconds | Standard | Batch API |
| --- | ---: | ---: | ---: |
| Images: 95 jobs, one call each | 95 | | |
| x1.5 for retries | 143 | | |
| + style references: 12 families x 3 tries | 36 | | |
| + the videos' first frames | 19 | | |
| **Images in all** | **198** | **USD 27** (0.134 each, 1K-2K) | **USD 13** (0.067) |
| Video: 19 shots, 124 s, x3 tries | 372 s | USD 149 (Veo 3.1, 0.40/s) | USD 37 (Veo 3.1 Fast 720p, 0.10/s) |

4K images cost more and gain nothing here: everything is reduced to at most 320x200 (2K is the
spec's default; 1K is enough for most sprite sheets).

Images per family (calls once, before retries): portraits 21 (natives 8, fathers 7, leaders 2,
the King 2, messengers 2), woodcuts 19 (woodcuts 13, scores 6), screens 16 (the full-screen
pictures, the winning picture, the title logo), opening 12 (the landscape, its border, the
voyage's 10 frames), reports 9, buildings 6, units 4, map 3 (terrain, relief, resources), ui 2,
settlements 1, goods 1, icons 1. (The Declaration's handwriting, once 7 calls and a style family
of its own, is written from a font: 505 sprites fewer to make, 13 images and about USD 2 less.)
