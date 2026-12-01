"""The art spec of the free asset pack: art_spec.py [--check]

Writes assets/art_spec.json (everything, for tools/generate_art.py and tools/import_art.py) and
assets/art_spec.csv (one line per picture and sprite, to work through), from assets/layout.txt
(the sizes) and tools/art_catalog.py (what each one is). docs/ART_SPEC.md explains them.

The spec is planned for an image model that makes 1K-4K images in fixed aspect ratios
(Gemini 3 Pro Image): each API call ("job") makes one image, mostly a sheet of several sprites
on a grid over a flat chroma-key background, which tools/import_art.py cuts, keys out, scales
and quantises. Each style family first gets one approved reference image ("style" jobs), passed
to every later job of the family. Some sprites are not drawn by the model: the map's masks,
empty slots and simple shapes are made by the tools (procedural), the darkened buildings and
the partial-load goods icons are derived from others, the opening and the ending are videos.
--check only verifies that every entry has a job or a reason."""
import argparse
import collections
import csv
import json
import math
import re
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import art_catalog  # noqa: E402
import packlib  # noqa: E402

IMAGE_MODEL = 'gemini-3-pro-image-preview'
VIDEO_MODEL = 'veo-3.1-generate-preview'
VIDEO_MODEL_FAST = 'veo-3.1-fast-generate-preview'
KEY = '#FF00FF'
ASPECTS = {'1:1': 1.0, '4:3': 4 / 3, '3:4': 3 / 4, '3:2': 1.5, '2:3': 2 / 3, '16:9': 16 / 9, '9:16': 9 / 16,
           '5:4': 1.25, '4:5': 0.8, '21:9': 21 / 9}
PRICE_IMAGE, PRICE_IMAGE_BATCH = 0.134, 0.067          # per 1K-2K image (USD)
PRICE_VIDEO_FAST, PRICE_VIDEO = 0.10, 0.40             # per second (Veo 3.1 Fast 720p, Veo 3.1)
RETRY_FACTOR = 1.5          # images: tries per accepted image, on average
STYLE_TRIES = 3             # the style references: tries to get one approved
VIDEO_TRIES = 3

STYLE = ('Original artwork for a historical strategy game about colonising the Americas (1492-1800). '
         'Clean, flat, readable illustration with bold simple shapes, a clear dark outline, limited '
         'palette of muted natural colours with a few strong accents, soft light from the upper left, '
         'no text, no letters, no logos, no watermark, no frame unless asked.')
SPRITE_RULES = ('Each item sits alone in its own cell, centred, fully inside the cell with a margin of at '
                'least one tenth of the cell, on a perfectly flat pure magenta #FF00FF background (no '
                'shadow on the background, no gradient, no grid lines, no magenta or pink in the items). '
                'Items must read clearly when shrunk to {size} pixels: big shapes, strong silhouette, few '
                'details.')
FAMILIES = {
    'map': 'Map tiles of a top-down three-quarter view map, as seen from high above: textures fill the '
           'whole square edge to edge, no horizon, no perspective; light from the upper left; muted '
           'natural colours; textures must tile seamlessly with copies of themselves.',
    'units': 'Small full-figure characters and vehicles in three-quarter view facing right, standing on '
             'nothing (no ground), seventeenth-century colonial dress, chunky proportions (large head and '
             'hands) so they read at 16 pixels tall.',
    'settlements': 'Small map symbols of settlements seen from a high three-quarter view, a cluster of '
                   'buildings on a tiny patch of ground, no background.',
    'goods': 'Simple bold icons of trade goods, each a single object in three-quarter view, chunky and '
             'readable at 12 pixels.',
    'icons': 'Simple bold user-interface icons, flat colours, thick outlines.',
    'buildings': 'Colony buildings of a seventeenth-century colonial town in three-quarter view from the '
                 'front-left, each standing on a thin strip of grass, timber and stone, warm light from the '
                 'upper left; consistent scale between buildings.',
    'portraits': 'Painted portraits in a consistent illustrative style: head and upper body (or full figure '
                 'where the size is tall), plain background removed (flat magenta), period costume, '
                 'expressive faces, no likeness of any existing artwork or real photograph.',
    'woodcuts': 'Illustrations in the manner of early modern woodcut prints: black ink lines and hatching '
                'on aged paper, dramatic composition, no text.',
    'letters': 'Calligraphic handwriting in iron-gall ink with a quill, eighteenth-century copperplate '
               'style, dark brown ink on a flat magenta background.',
    'screens': 'Full-screen painted scenes, rich but not busy, the middle kept calm where the game draws '
               'menus and text over it.',
    'reports': 'Full-screen backgrounds of studies and offices of colonial advisers: desks, maps, shelves, '
               'calm middle area for text.',
    'opening': 'Wide painted scenes in the style of an old illuminated sea chart: the Atlantic with ships, '
               'winds, sea monsters, coastlines.',
    'ui': 'Seamless material textures and frames for the user interface: wood, parchment, metal, flat and '
          'even so text stays readable on them.',
    'effects': 'Simple particle effects.',
}


def cell_prompt(e):
    return e['what']


def plan_jobs(entries):
    """Group the entries into image jobs: (family, sheet of similar sizes)."""
    by_id = {e['id']: e for e in entries}
    jobs = []

    def job(jid, family, items, cols, rows, aspect, fit, note='', size='2K', variants=1):
        jobs.append({'id': jid, 'family': family, 'kind': 'sheet' if cols * rows > 1 else 'single',
                     'cols': cols, 'rows': rows, 'aspect': aspect, 'image_size': size, 'fit': fit,
                     'entries': items, 'note': note, 'variants': variants})
        for i in items:
            if i:
                by_id[i].setdefault('jobs', []).append(jid)

    def sprites(name, idx):
        return ['sprite/%s/%03d' % (name, i) for i in idx]

    def sheets(prefix, family, ids, fit, max_cells=16):
        """ids in sheets of up to max_cells, the grid's aspect from the sprites' aspect."""
        for k in range(0, len(ids), max_cells):
            part = ids[k:k + max_cells]
            w = max(by_id[i]['width'] for i in part)
            h = max(by_id[i]['height'] for i in part)
            best = None
            for cols in range(1, len(part) + 1):
                rows = math.ceil(len(part) / cols)
                ratio = cols * w / (rows * h)
                for name, a in ASPECTS.items():
                    score = abs(math.log(ratio / a)) + 0.05 * (cols * rows - len(part))
                    if best is None or score < best[0]:
                        best = (score, cols, rows, name)
            _, cols, rows, aspect = best
            job('%s-%d' % (prefix, k // max_cells + 1), family, part + [None] * (cols * rows - len(part)), cols,
                rows, aspect, fit)

    pictures = [e for e in entries if e['kind'] == 'picture']
    for e in pictures:
        aspect = '21:9' if e['width'] / e['height'] > 3 else '16:9' if e['width'] / e['height'] > 1.7 else '3:2'
        if e['name'] == 'COLONY':
            aspect = '21:9'
        job('picture-%s' % e['name'], e['family'], [e['id']], 1, 1, aspect, 'cover')
    # the map
    job('terrain', 'map', sprites('TERRAIN', range(12)) + ['sprite/PHYS0/148', None, None, None],
        4, 4, '1:1', 'tile', 'textures filling each cell edge to edge (no magenta in this sheet): one per terrain')
    job('relief', 'map', [None] * 9, 3, 3, '1:1', 'clumps',
        'row 1: three mountain clumps; row 2: three hill clumps; row 3: three forest clumps (trees seen from '
        'above at three-quarter view); tools/import_art.py composes the 48 joined variants of PHYS0 32-79 from '
        'them')
    job('resources', 'map', sprites('PHYS0', range(89, 104)) + [None], 4, 4, '1:1', 'fit-center')
    for e in entries:
        if e['name'] == 'PHYS0' and 32 <= e['index'] < 80:
            e['composed_from'] = 'relief'
            e.setdefault('jobs', []).append('relief')
    # units, ships, settlements, goods, icons
    ic = {e['index']: e for e in entries if e['name'] == 'ICONS'}
    people = [e['id'] for i, e in sorted(ic.items()) if e['category'] in ('unit', 'native')
              and i not in (8, 9, 16, 65) and not 113 <= i <= 117]
    sheets('units', 'units', people, 'fit-bottom')
    job('vehicles', 'units', sprites('ICONS', (5, 6, 7, 14, 15, 127, 8, 9, 16)), 3, 3, '1:1', 'fit-bottom')
    job('settlements', 'settlements', sprites('ICONS', (0, 1, 2, 3, 10, 11, 12, 13)) + [None], 3, 3, '1:1',
        'fit-bottom')
    job('goods', 'goods', sprites('ICONS', list(range(22, 38)) + [54, 56, 57, 65]), 5, 4, '5:4', 'fit-center')
    for i in range(38, 54):
        ic[i]['derived_from'] = 'sprite/ICONS/%03d' % (i - 16)
        ic[i]['derive'] = 'partial'
    job('icons', 'icons', sprites('ICONS', (17, 62, 122, 123, 124, 67, 68, 69, 113, 114, 115, 116, 117)) + [None] * 3,
        4, 4, '1:1', 'fit-center')
    # buildings (BDARK derived)
    bl = [e for e in entries if e['name'] == 'BUILDING' and e['category'] != 'unused']
    by_size = collections.defaultdict(list)
    for e in bl:
        by_size[(e['width'], e['height'])].append(e['id'])
    for (w, h), ids in sorted(by_size.items()):
        sheets('buildings-%dx%d' % (w, h), 'buildings', ids, 'fit-bottom', 12)
    for e in entries:
        if e['name'] == 'BDARK':
            e['derived_from'] = 'sprite/BUILDING/%03d' % e['index']
            e['derive'] = 'dark'
    # portraits
    for t in range(8):
        ids = ['sprite/IND%dA%d/000' % (t, m) for m in range(4)]
        job('natives-%d' % t, 'portraits', ids, 4, 1, '16:9', 'fit-bottom',
            'the same leader of the %s in four moods, left to right: %s' % (art_catalog.TRIBES[t], ', '.join(art_catalog.MOODS)))
    by_id['sprite/IND2A0/001']['derived_from'] = 'sprite/IND2A0/000'
    by_id['sprite/IND2A0/001']['derive'] = 'copy'
    sheets('fathers', 'portraits', ['sprite/CC-%02d/000' % n for n in range(25)], 'fit-bottom', 4)
    sheets('leaders', 'portraits', ['sprite/%s/000' % n for n in ('ENGLND1', 'ENGLND2', 'FRANCE1', 'FRANCE2',
                                                                  'SPAIN1', 'SPAIN2', 'DUTCH1', 'DUTCH2')], 'fit-bottom', 4)
    job('king', 'portraits', ['sprite/KING/000', 'sprite/KING1/000', 'sprite/KINGWIN/000', 'sprite/KINGLOSE/000'],
        2, 2, '1:1', 'fit-bottom', 'the same King in four scenes')
    job('king-audience', 'portraits', sprites('KING2', range(8)), 4, 2, '16:9', 'fit-bottom',
        'eight frames of one short gesture of the same King, same scale and position in every cell')
    sheets('messengers', 'portraits', ['sprite/MSS%d/000' % n for n in range(6)] + ['sprite/MYR%d/000' % n for n in range(4)],
           'fit-bottom', 6)
    for n in range(1, 14):
        job('woodcut-%02d' % n, 'woodcuts', ['sprite/WDCUT%02d/000' % n], 1, 1, '16:9', 'cover')
    sheets('scores', 'woodcuts', ['sprite/SCORE%02d/000' % n for n in range(1, 25)], 'cover', 4)
    job('win', 'screens', ['sprite/WIN/000'], 1, 1, '3:2', 'cover')
    # the Declaration's handwriting: 3 generations of each alphabet, the variants filled in turn
    for case, sets, variants in (('upper', 'DEC-UPP', 11), ('lower', 'DEC-LOW', 8)):
        ids = ['sprite/%s%s/000' % (sets, chr(65 + k)) for k in range(26)]
        job('letters-%s' % case, 'letters', ids + [None] * 4, 6, 5, '5:4', 'fit-bottom',
            'the %s-case letters A to Z in order, one per cell' % case, variants=3)
        for k in range(26):
            for v in range(variants):
                e = by_id.get('sprite/%s%s/%03d' % (sets, chr(65 + k), v))
                if e and v:
                    e['derived_from'] = 'sprite/%s%s/000' % (sets, chr(65 + k))
                    e['derive'] = 'variant %d of 3' % (v % 3 + 1)
    job('flourishes', 'letters', sprites('DEC-SQIG', range(11)) + [None], 4, 3, '1:1', 'fit-center')
    job('ui-textures', 'ui', ['sprite/WOODTILE/000', 'sprite/PARCH/000', 'sprite/OPENTILE/000',
                              'sprite/NAMEPLAT/001'], 2, 2, '1:1', 'tile')
    job('ui-frame', 'ui', ['sprite/WOODFRAM/000'], 1, 1, '3:2', 'frame', 'a wooden picture frame, the inside magenta')
    job('title-logo', 'screens', ['sprite/OPENLOGO/000'], 1, 1, '21:9', 'fit-center',
        'a wide title banner reading "reCol" in ornate period lettering')
    for e in entries:
        if e['name'] == 'NAMEPLAT' and e['index'] != 1:
            e['derived_from'] = 'sprite/NAMEPLAT/001'
            e['derive'] = 'end cap'
    return jobs


def clean(what):
    """The description for the model: without the notes meant for people (what draws what)."""
    out = re.sub(r' ?\([^()]*(PHYS0|to confirm|importer|sprite|ICONS|the game)[^()]*\)', '', what)
    out = out.replace('colonist on the map and in colonies: ', 'colonist: ')
    return re.sub(r', to confirm', '', out)


def entry_prompt(job, by_id):
    parts = []
    for k, i in enumerate(job['entries']):
        what = clean(by_id[i]['what']) if i else 'empty (leave blank)'
        parts.append('cell %d (row %d, column %d): %s' % (k + 1, k // job['cols'] + 1, k % job['cols'] + 1, what))
    return parts


def make_prompt(job, by_id):
    fam = FAMILIES.get(job['family'], '')
    size = 'about %d' % min(max(by_id[i]['height'] for i in job['entries'] if i) if any(job['entries']) else 16, 200)
    if job['kind'] == 'single':
        e = by_id[job['entries'][0]]
        what = clean(e['what'])
        bg = ('' if job['fit'] in ('cover', 'tile') else
              ' On a perfectly flat pure magenta #FF00FF background, no shadow on it.')
        return '%s %s Subject: %s. Final size in the game: %dx%d pixels, so keep it bold and readable.%s %s' % (
            STYLE, fam, what, e['width'], e['height'], bg, job.get('note', ''))
    cells = entry_prompt(job, by_id) if job['id'] != 'relief' else []
    if job['fit'] == 'tile':
        rules = ('A grid of %d columns by %d rows of equal square swatches, each filling its cell edge to edge, '
                 'separated by thin flat magenta #FF00FF gutters; each swatch must tile seamlessly.' % (job['cols'], job['rows']))
    else:
        rules = 'A sprite sheet: a grid of %d columns by %d rows of equal cells. %s' % (
            job['cols'], job['rows'], SPRITE_RULES.format(size=size))
    return ' '.join([STYLE, fam, rules, job.get('note', '')] + ['Cells: ' + '; '.join(cells) + '.' if cells else ''])


# ---- the opening and the ending: video ----

def video_shots():
    """The shot list: content, order and length from what OPENING.EXE and CLOSING.EXE show (OPENING.TXT,
    CLOSING.TXT: a sea chart scrolled past a ship, winds, a sun, sea monsters and fish, the ship running
    aground, the colonist stepping ashore, the title; the ending: fireworks, a ringing bell, a hat thrown,
    a lady, a gentleman and a soldier cheering in the town square). The credits are reCol's own."""
    S = []

    def shot(sid, seconds, still, motion, part):
        seconds = min(d for d in (4, 6, 8) if d >= seconds)     # (Veo's lengths)
        S.append({'id': sid, 'part': part, 'seconds': seconds, 'subject': still, 'first_frame': 'video/%s.png' % sid,
                  'still_prompt': STYLE + ' ' + FAMILIES['opening' if part == 'opening' else 'screens'] + ' ' + still,
                  'video_prompt': motion + ' Smooth, slow camera; painted illustration style kept throughout; '
                  'no text appears; no people speaking.',
                  'audio': 'mute (the game plays its own music over the video)'})
    o = 'opening'
    shot('open-01-chart', 6, 'An old sea chart of the Atlantic, parchment with compass roses and rhumb lines, '
         'a small three-masted ship at the right edge.', 'The camera pans slowly from right to left along the chart '
         'as the ship begins to sail west.', o)
    shot('open-02-wind', 6, 'A puffing wind face in the clouds at the corner of the chart, blowing on the ship\'s '
         'sails.', 'The wind face puffs its cheeks and blows; the sails fill; waves ripple.', o)
    shot('open-03-sun', 5, 'A smiling sun with long rays rising over the painted sea of the chart.',
         'The sun rises and its rays slowly turn; the light warms over the sea.', o)
    shot('open-04-credits-1', 5, 'A blank parchment scroll unrolled over the chart\'s sea (for credits drawn by the '
         'game over it).', 'The scroll unrolls gently and settles; waves move behind it.', o)
    shot('open-05-monster-1', 7, 'A sea serpent with coils rising out of the waves beside the little ship, '
         'drawn like a map decoration.', 'The serpent rises, arches over the waves and dives again as the ship '
         'sails past.', o)
    shot('open-06-wind-2', 5, 'A second wind face, stormy, blowing from the west.', 'Gusts push the ship '
                                                                                     'onward; the waves roughen.', o)
    shot('open-07-monster-2', 7, 'A whale-like sea monster spouting water near the ship, chart illustration.',
         'The monster surfaces and spouts; the spray falls back.', o)
    shot('open-08-credits-2', 5, 'A second blank parchment scroll over the chart\'s sea.', 'The scroll unrolls and '
                                                                                            'settles.', o)
    shot('open-09-monster-3', 7, 'A great kraken-like creature reaching toward the ship, chart illustration.',
         'Tentacles rise and sink back as the ship slips past unharmed.', o)
    shot('open-10-fish', 5, 'Flying fish leaping in arcs around the ship.', 'The fish leap in a row, arc '
                                                                           'through the air and splash.', o)
    shot('open-11-landfall', 6, 'The coast of the New World on the chart: forest, beach, the ship approaching.',
         'The ship sails up and runs gently aground on the beach with a jolt.', o)
    shot('open-12-ashore', 7, 'A colonist in seventeenth-century dress on the ship\'s bow above the beach.',
         'The colonist climbs down, steps onto the sand and plants a flag.', o)
    shot('open-13-title', 6, 'The beach at sunset with the planted flag, an open sky above for the title.',
         'The light deepens to sunset; the camera rises slowly to the sky where the game shows its title.', o)
    e = 'ending'
    shot('end-01-fireworks', 6, 'Night sky over a colonial town square, the first fireworks bursting.',
         'Fireworks burst in several colours and fade.', e)
    shot('end-02-bell', 6, 'A great bronze bell in a wooden tower above the square.', 'The bell swings and '
                                                                                     'rings; birds fly up.', e)
    shot('end-03-crowd', 7, 'The town square full of celebrating townspeople in eighteenth-century dress.',
         'People cheer; a hat is thrown high into the air and caught.', e)
    shot('end-04-lady', 5, 'A lady in an eighteenth-century gown waving a handkerchief.', 'She waves and '
                                                                                         'curtsies, smiling.', e)
    shot('end-05-gentleman', 5, 'A gentleman in a tricorn hat raising his glass.', 'He raises the glass in a '
                                                                                    'toast and laughs.', e)
    shot('end-06-soldier', 6, 'A soldier of the new nation\'s army presenting arms before the flag.',
         'He salutes; the flag waves behind him; fireworks light the sky.', e)
    return S


# ---- the tables of docs/ART_SPEC.md ----

GROUP_WHAT = {
    'ICONS': 'units, ships, settlements, goods, map cursors, flags, small icons',
    'PHYS0': 'drawn on the terrain: rivers, relief, forest, roads, resources, coast and edge masks',
    'TERRAIN': 'the terrain and water tiles', 'BUILDING': "the colony's buildings",
    'BDARK': 'the same, darkened (not yet built)', 'IND*': 'native leaders, 8 tribes x 4 moods',
    'CC-*': "the founding fathers' portraits", 'leaders': "the European players' leaders", 'KING*': 'the King',
    'MSS*, MYR*': 'messengers and officials beside messages', 'WDCUT*': 'woodcuts of the historic firsts',
    'SCORE*': 'score illustrations', 'DEC-UPP*': "the Declaration's handwriting, capitals (11 variants each)",
    'DEC-LOW*': 'small letters (8 variants each)', 'DEC-SQIG': 'flourishes', 'WIN': 'the winning picture',
    'WIN-FWRK': 'fireworks frames', 'opening/ending frames': "the original opening's and ending's animations",
    'CURSOR': 'the mouse pointer', 'OPENTILE': 'tile behind the start-up menus', 'OPENLOGO': 'the title logo',
    'WOODTILE': 'wood texture', 'WOODFRAM': 'wooden frame', 'PARCH': 'parchment texture',
    'NAMEPLAT': 'name plate pieces'}


def group_of(name):
    for prefix, g in (('IND', 'IND*'), ('CC-', 'CC-*'), ('DEC-UPP', 'DEC-UPP*'), ('DEC-LOW', 'DEC-LOW*'),
                      ('WDCUT', 'WDCUT*'), ('SCORE', 'SCORE*'), ('MSS', 'MSS*, MYR*'), ('MYR', 'MSS*, MYR*'),
                      ('KING', 'KING*'), ('CLOS-', 'opening/ending frames'), ('MPS', 'opening/ending frames')):
        if name.startswith(prefix):
            return g
    if name in ('ENGLND1', 'ENGLND2', 'FRANCE1', 'FRANCE2', 'SPAIN1', 'SPAIN2', 'DUTCH1', 'DUTCH2'):
        return 'leaders'
    if name.startswith('OPEN') and name not in ('OPENTILE', 'OPENLOGO'):
        return 'opening/ending frames'
    return name


def tables(spec):
    out = ['| Set | Sprites | Sizes | Made by | What |', '| --- | ---: | --- | --- | --- |']
    groups = collections.OrderedDict()
    for e in spec['entries']:
        if e['kind'] == 'sprite':
            groups.setdefault(group_of(e['name']), []).append(e)
    for g, es in groups.items():
        sizes = collections.Counter('%dx%d' % (e['width'], e['height']) for e in es)
        sz = ', '.join(k for k, _ in sizes.most_common(3)) + (' ...' if len(sizes) > 3 else '')
        hows = collections.Counter()
        for e in es:
            r = e.get('status_reason')
            hows['model' if not r else 'video' if 'video' in r else 'derived' if 'derived' in r else 'tools'] += 1
        out.append('| %s | %d | %s | %s | %s |' % (g, len(es), sz, ', '.join('%s %d' % kv for kv in hows.most_common()),
                                                   GROUP_WHAT.get(g, es[0]['what'][:70])))
    out += ['', '| Picture | Size | What |', '| --- | --- | --- |']
    for e in spec['entries']:
        if e['kind'] == 'picture':
            out.append('| %s | %dx%d | %s |' % (e['name'], e['width'], e['height'], e['what']))
    out += ['', '| Shot | Seconds | First frame (still) | Motion (Veo) |', '| --- | ---: | --- | --- |']
    for sh in spec['video']['shots']:
        out.append('| %s | %d | %s | %s |' % (sh['id'], sh['seconds'], sh['subject'],
                                             sh['video_prompt'].split(' Smooth')[0]))
    return '\n'.join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--tables', action='store_true', help='print the tables of docs/ART_SPEC.md')
    args = ap.parse_args()
    entries = art_catalog.catalog()
    by_id = {e['id']: e for e in entries}
    jobs = plan_jobs(entries)
    for j in jobs:
        j['prompt'] = make_prompt(j, by_id)
        j['references'] = ['style/%s.png' % j['family']]
        j['output'] = 'generated/%s.png' % j['id']
    _, sets, _ = art_catalog.read_layout()
    for e in entries:
        e['transparency'] = 'none' if e['kind'] == 'picture' else (
            'colour 0 marks where the map shows the neighbour or the water; 253 transparent'
            if e['category'] == 'mask' else 'colour 253 (transparent) around the drawing')
        e['palette'] = ('its own colours in %s, the rest the game palette' % sets.get(e['name'], {}).get('own', '')
                        if False else 'the pack palette (assets/palette/VICEROY.gpl); never colour 0 or 253 '
                        'except as the transparency rule says')
        if e['video']:
            e['status_reason'] = 'replaced by video (opening and ending): see "video"'
        elif e['procedural'] or e['category'] == 'unused':
            e['status_reason'] = 'made by tools/make_placeholders.py (masks, empty slots, simple shapes)'
        elif e.get('derived_from'):
            e['status_reason'] = 'derived from %s (%s) by tools/import_art.py' % (e['derived_from'], e['derive'])
    # the simple ui shapes stay procedural
    for i in (4, 18, 19, 20, 21, 55, 63, 64, 118, 119, 120, 121, 130):
        e = by_id['sprite/ICONS/%03d' % i]
        if not e.get('jobs'):
            e['status_reason'] = 'a simple shape: made by tools/make_placeholders.py (hand-edit if wanted)'
    for e in entries:
        if e['name'] in ('CURSOR', 'WIN-FWRK', 'MPSLOGO', 'MPSNAME') or (e['name'] == 'PHYS0' and not e.get('jobs')):
            e.setdefault('status_reason', 'made by tools/make_placeholders.py (procedural)')
    missing = [e['id'] for e in entries if not e.get('jobs') and not e.get('status_reason')]
    if missing:
        print('without a job or reason: %d: %s' % (len(missing), ' '.join(missing[:20])))
        if args.check:
            sys.exit(1)
    pictures = sum(1 for e in entries if e['kind'] == 'picture')
    families = sorted({j['family'] for j in jobs})
    image_calls = sum(j['variants'] for j in jobs)
    style_calls = len(families) * STYLE_TRIES
    shots = video_shots()
    seconds = sum(s['seconds'] for s in shots)
    cost = {
        'image_jobs': len(jobs), 'image_calls_once': image_calls, 'style_reference_calls': style_calls,
        'retry_factor': RETRY_FACTOR,
        'image_calls_expected': math.ceil(image_calls * RETRY_FACTOR) + style_calls + len(shots),
        'video_shots': len(shots), 'video_seconds': seconds, 'video_tries': VIDEO_TRIES,
    }
    n = cost['image_calls_expected']
    cost['usd_images_standard'] = round(n * PRICE_IMAGE, 2)
    cost['usd_images_batch'] = round(n * PRICE_IMAGE_BATCH, 2)
    cost['usd_video_fast'] = round(seconds * VIDEO_TRIES * PRICE_VIDEO_FAST, 2)
    cost['usd_video_standard'] = round(seconds * VIDEO_TRIES * PRICE_VIDEO, 2)
    cost['note'] = ('images: %d jobs (%d calls with the handwriting\'s 3 generations), x%.1f for retries, '
                    '+%d style-reference tries (%d families x %d), +%d first-frame stills for the video; '
                    'USD %.3f each standard, %.3f with the Batch API at 1K-2K. Video: %d shots, %d s, x%d tries, '
                    'USD %.2f/s Veo 3.1 Fast 720p or %.2f/s Veo 3.1.' % (
                        len(jobs), image_calls, RETRY_FACTOR, style_calls, len(families), STYLE_TRIES, len(shots),
                        PRICE_IMAGE, PRICE_IMAGE_BATCH, len(shots), seconds, VIDEO_TRIES, PRICE_VIDEO_FAST, PRICE_VIDEO))
    spec = {
        'version': 1,
        'about': 'reCol free asset pack: art spec (docs/ART_SPEC.md). Made by tools/art_spec.py.',
        'models': {'image': IMAGE_MODEL, 'video': VIDEO_MODEL, 'video_fast': VIDEO_MODEL_FAST},
        'key_colour': KEY,
        'style': STYLE,
        'families': [{'id': f, 'style': FAMILIES.get(f, ''), 'reference': 'style/%s.png' % f,
                      'reference_prompt': '%s %s A style sheet: four sample subjects of this family side by side '
                      'on flat magenta #FF00FF, to fix the look of the whole family.' % (STYLE, FAMILIES.get(f, ''))}
                     for f in families],
        'jobs': jobs,
        'entries': entries,
        'video': {'format': 'MPEG-1 video + MP2 audio (.mpg) for pl_mpeg; 320x200 quantised to the game palette, '
                            'optionally 640x400', 'shots': shots},
        'cost': cost,
    }
    out = packlib.pack_path('art_spec.json')
    json.dump(spec, open(out, 'w'), indent=1)
    with open(packlib.pack_path('art_spec.csv'), 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['id', 'width', 'height', 'category', 'family', 'job', 'how', 'what'])
        for e in entries:
            w.writerow([e['id'], e['width'], e['height'], e['category'], e['family'], ' '.join(e.get('jobs', [])),
                        e.get('status_reason', 'image model'), e['what']])
    if args.tables:
        print(tables(spec))
        return
    print('%d entries (%d pictures, %d sprites), %d jobs; %s' % (len(entries), pictures, len(entries) - pictures,
                                                                 len(jobs), json.dumps(cost)))


if __name__ == '__main__':
    main()
