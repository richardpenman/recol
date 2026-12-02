# The reCol asset pack: licence

Everything in this folder (`assets/`), but for `fonts/source/` (below), is dedicated to the
public domain under the **Creative Commons CC0 1.0 Universal** dedication:
<https://creativecommons.org/publicdomain/zero/1.0/legalcode>.

To the extent possible under law, the authors have waived all copyright and related or
neighbouring rights to these files. You can copy, modify, distribute and use them, even
commercially, without asking permission and without attribution.

What is here, and where it comes from:

- `palette/`: the palette and its colour cycles, designed for reCol by `tools/pack_palette.py`.
- `pictures/`, `sprites/`: placeholders drawn by `tools/make_placeholders.py` (flat
  shapes, labels, original pixel fonts from `tools/placeholder_glyphs.py`), and art made for reCol
  and imported with `tools/import_art.py`. Nothing is traced, scaled or otherwise taken from
  Colonization's artwork.
- `fonts/NAME.png` and `fonts/NAME.txt`, and the Declaration's handwriting (`sprites/DEC-*`):
  made by `tools/make_font.py` from the free fonts in `fonts/source/`, with hand corrections;
  CC0 like the rest (the fonts they come from are CC0, or allow it: pictures made with an
  OFL font are not covered by the OFL).
- `fonts/source/`: those free fonts, unmodified, each under its own licence, its text beside it
  (`fonts/source/CREDITS.txt`): Pixel Operator (CC0 1.0), Tom Thumb (CC0 1.0, or MIT, or CC-BY
  3.0), Pinyon Script (SIL Open Font License 1.1).
- `text/`: placeholder texts from `tools/placeholder_text.py`: the section keys, layout directives
  and control codes the program looks up, the rules' numbers, names written for reCol, and
  placeholders ("GAME DOS 1") in place of every sentence. No wording of the original texts.
- `layout.txt`: the sizes and counts of the game's pictures, sprites and fonts and the header
  fields its loaders read (facts about the file formats, no content).
- `art_spec.json`, `art_spec.csv`: the art specification (docs/ART_SPEC.md).
- `sound/effects/`, `sound/music/`: sound effects and two short pieces of music synthesized by
  `tools/make_sounds.py` from noise and sine waves; no recording, and nothing taken from
  Colonization's or FreeCol's sounds.

Contributions to the pack must be your own work (or CC0 / public domain work; a source font in
`fonts/source/` may be under another free licence that allows it, with its licence beside it),
made without copying, tracing or deriving from Colonization's artwork, texts, music or sounds.

*Sid Meier's Colonization* is a trademark of its owners; reCol is not affiliated with them.
