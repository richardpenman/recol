"""What each of the game's pictures and sprites is for: the catalogue behind the placeholder
generator (tools/make_placeholders.py), the art spec (tools/art_spec.py) and the importer.

Every entry describes a picture or sprite by its function in the game (what the player sees it
as), never by how the original artwork looks. Sizes come from assets/layout.txt (facts read
from an install by tools/pack_layout.py). Sprite numbers are 0-based (the custom folder's
NAME/nnn.png); the C code of src/game names some of them 1-based.

catalog(layout) -> list of dicts:
  id        'picture/NAME' or 'sprite/NAME/nnn'
  kind      'picture' | 'sprite'
  name      the picture or set (NAME.PIK, NAME.SS); index (sprites)
  width, height
  category  terrain, water, river, relief, forest, road, resource, mask, unit, native, ship,
            goods, colony, village, building, portrait, woodcut, ui, letter, animation, score,
            screen, unused
  label     a short text for the placeholder (a few letters)
  what      what it shows in the game (for the spec)
  family    the style family (one approved reference image per family)
  procedural  True: made by the tools, not by an image model (masks, empty slots)
  video     True: frames of the opening or the ending (replaced by video in the pack)
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
LAYOUT = os.path.join(HERE, '..', 'assets', 'layout.txt')

NATIONS = [('England', 'red', (200, 40, 40)), ('France', 'blue', (40, 80, 210)),
           ('Spain', 'yellow', (230, 200, 40)), ('Netherlands', 'orange', (240, 130, 30))]
TRIBES = ['Inca', 'Aztec', 'Arawak', 'Iroquois', 'Cherokee', 'Apache', 'Sioux', 'Tupi']
TRIBE_NOTES = {
    'Inca': 'Andean empire, mountain cities of fitted stone', 'Aztec': 'Mesoamerican empire, temple cities',
    'Arawak': 'Caribbean island farmers and fishers', 'Iroquois': 'north-eastern woodland confederacy, longhouses',
    'Cherokee': 'south-eastern woodland farmers', 'Apache': 'south-western desert and mountain people',
    'Sioux': 'northern plains people, buffalo hunters', 'Tupi': 'Amazon and Atlantic forest people'}
MOODS = ['content (friendly, at peace)', 'uneasy', 'angry', 'at war (furious)']
FATHERS = ['Adam Smith', 'Jakob Fugger', 'Peter Minuit', 'Peter Stuyvesant', 'Jan de Witt',
           'Ferdinand Magellan', 'Francisco Coronado', 'Hernando de Soto', 'Henry Hudson',
           'Sieur de La Salle', 'Hernan Cortes', 'George Washington', 'Paul Revere', 'Francis Drake',
           'John Paul Jones', 'Thomas Jefferson', 'Pocahontas', 'Thomas Paine', 'Simon Bolivar',
           'Benjamin Franklin', 'William Brewster', 'William Penn', 'Jean de Brebeuf',
           'Juan Gines de Sepulveda', 'Bartolome de las Casas']
GOODS = [('Food', 'Fd', (90, 170, 40), 'a sheaf or ear of grain'),
         ('Sugar', 'Su', (240, 240, 230), 'a cone or sack of sugar'),
         ('Tobacco', 'To', (150, 110, 40), 'a bundle of tobacco leaves'),
         ('Cotton', 'Co', (250, 250, 250), 'a cotton boll'),
         ('Furs', 'Fu', (120, 80, 40), 'a pelt'),
         ('Lumber', 'Lu', (170, 120, 60), 'a stack of sawn planks'),
         ('Ore', 'Or', (110, 110, 120), 'a lump of ore'),
         ('Silver', 'Si', (200, 200, 215), 'a silver bar or nugget'),
         ('Horses', 'Ho', (150, 90, 50), 'a horse'),
         ('Rum', 'Ru', (130, 60, 30), 'a rum bottle or small cask'),
         ('Cigars', 'Ci', (110, 70, 30), 'a bundle of cigars'),
         ('Cloth', 'Cl', (60, 110, 200), 'a bolt of cloth'),
         ('Coats', 'Ct', (140, 70, 140), 'a fur coat'),
         ('Trade goods', 'TG', (220, 160, 60), 'a crate or bundle of trade goods'),
         ('Tools', 'Tl', (90, 90, 90), 'tools: hammer and saw'),
         ('Muskets', 'Mu', (100, 60, 30), 'a musket')]
TERRAINS = [('Tundra', 'Tu', (150, 160, 130)), ('Desert', 'De', (225, 200, 140)), ('Plains', 'Pl', (170, 180, 80)),
            ('Prairie', 'Pr', (210, 200, 100)), ('Grassland', 'Gr', (80, 160, 60)), ('Savannah', 'Sa', (150, 170, 60)),
            ('Marsh', 'Ma', (90, 130, 100)), ('Swamp', 'Sw', (60, 100, 80))]
RESOURCES = ['depleted mine', 'oasis', 'wheat', 'prime cotton', 'prime tobacco', 'prime sugar', 'minerals',
             'fishery (fish)', 'beaver', 'game (deer)', 'prime timber', 'prime timber (second kind)',
             'silver deposit', 'ore deposit']
BUILDINGS = ['Stockade', 'Fort', 'Fortress', 'Armory', 'Magazine', 'Arsenal', 'Docks', 'Drydock', 'Shipyard',
             'Town hall', 'Town hall (2)', 'Town hall (3)', 'Schoolhouse', 'College', 'University', 'Warehouse',
             'Warehouse expansion', 'Stable', 'Custom house', 'Printing press', 'Newspaper', "Weaver's house",
             "Weaver's shop", 'Textile mill', "Tobacconist's house", "Tobacconist's shop", 'Cigar factory',
             "Rum distiller's house", 'Rum distillery', 'Rum factory', 'Capitol', 'Capitol expansion',
             "Fur trader's house", 'Fur trading post', 'Fur factory', "Carpenter's shop", 'Lumber mill', 'Church',
             'Cathedral', "Blacksmith's house", "Blacksmith's shop", 'Iron works']
# the experts and other colonists, in the game's job order (ICONS 81-108)
JOBS = ['Expert farmer', 'Master sugar planter', 'Master tobacco planter', 'Master cotton planter',
        'Expert fur trapper', 'Expert lumberjack', 'Expert ore miner', 'Expert silver miner', 'Expert fisherman',
        'Master distiller', 'Master tobacconist', 'Master weaver', 'Master fur trader', 'Master carpenter',
        'Master blacksmith', 'Master gunsmith', 'Firebrand preacher', 'Elder statesman', 'Expert teacher',
        'Free colonist', 'Hardy pioneer (with tools)', 'Veteran soldier (with musket)', 'Seasoned scout (on horseback)',
        'Veteran dragoon (mounted soldier)', 'Jesuit missionary', 'Indentured servant', 'Petty criminal',
        'Native convert']
WOODCUTS = ['discovering the New World (first sight of land)', 'building the first colony',
            'meeting the natives', 'the Aztec empire', 'the Inca nation', 'discovering the Pacific Ocean',
            'entering a native village', 'the Fountain of Youth', 'cargo from the New World arriving in Europe',
            'meeting fellow Europeans', 'a colony burning', 'a colony destroyed', 'a native raid']
SIDES = ['north', 'east', 'south', 'west']
CORNERS = ['north-west', 'north-east', 'south-east', 'south-west']
DIRECTIONS = ['north', 'north-east', 'east', 'south-east', 'south', 'south-west', 'west', 'north-west']

PICTURES = {
    'OPENMENU': ('screen', 'Title screen behind the main menu: the game\'s title art (a colonial landscape, '
                 'ships arriving at a new coast); the menu box is drawn over its middle by the game'),
    'OPENING': ('screen', 'The opening\'s wide landscape (960x132), scrolled sideways behind the ship'),
    'OPENBORD': ('screen', 'The frame drawn around the opening\'s scrolling landscape'),
    'DIFFICUL': ('screen', 'Choosing the difficulty: five framed figures from humble to grand, one per level, each '
                 'in a 68x90 panel the game frames when chosen: levels 1 and 2 at the top (x 128 and 233, y 7), 3 to 5 '
                 'below (x 23, 128, 233, y 103); the top left (128x103) left plain for the title text'),
    'NATIONS': ('screen', 'Choosing the European nation: a figure or banner per nation, each in an 88x82 panel the '
                'game frames when chosen: England (x 112, y 13), France (211, 13), Spain (112, 104), the '
                'Netherlands (211, 104); the left column (112 wide) left plain for the title text'),
    'CUSTOMIZ': ('screen', 'Customising the new world (land mass, temperature, climate): an explorer\'s map table'),
    'EUROPE': ('screen', 'The home port in Europe: quay and ships at the top, the market\'s row of goods along the bottom'),
    'COLONY': ('screen', 'The colony screen\'s top band (320x72): open ground and sky on which the buildings are placed'),
    'WOODPANL': ('screen', 'Wooden panel background for messages and dialogs'),
    'WOODPAN2': ('screen', 'Second wooden panel background (darker planks)'),
    'CCBKGD': ('screen', 'The Continental Congress: an assembly hall; the founding fathers\' portraits are placed on it'),
    'KINGLSS1': ('screen', 'The King\'s audience hall (throne room), first view'),
    'KINGLSS2': ('screen', 'The King\'s audience hall, second view'),
    'DECLARAT': ('screen', 'The Declaration of Independence: a parchment document, handwritten text is drawn on it'),
    'DECOIND': ('screen', 'Declaring independence: the signing scene'),
    'CLOS-BKG': ('screen', 'The ending\'s background: a celebration in the new nation\'s town square'),
}
for _i in range(1, 11):
    PICTURES['LEVN%04d' % _i] = ('screen', 'The voyage from Europe at the start, frame %d of 10: a ship crossing '
                                 'the Atlantic towards the New World, the ship further along in each frame' % _i)
_REPORTS = ['the domestic affairs adviser', 'the trade adviser', 'the military adviser',
            'the naval adviser', 'the foreign affairs adviser', 'the native affairs adviser',
            'the religious adviser', 'the colonies\' report', 'the continental army / score report']
for _i in range(1, 10):
    PICTURES['REPORT%d' % _i] = ('screen', 'Adviser report background %d (%s, to confirm): a study or office '
                                 'scene with room for text and tables' % (_i, _REPORTS[_i - 1]))

ICONS = {
    0: ('colony', 'Co', 'colony on the map: settlement with a stockade (to confirm the order of 0-3)'),
    1: ('colony', 'Co', 'colony on the map: with a fort'),
    2: ('colony', 'Co', 'colony on the map: with a fortress (stone walls)'),
    3: ('colony', 'Co', 'colony on the map: a small open settlement, no walls'),
    5: ('ship', 'Cv', 'caravel (small ship)'), 6: ('ship', 'Me', 'merchantman (cargo ship)'),
    7: ('ship', 'Ga', 'galleon (large cargo ship)'), 8: ('unit', 'Wg', 'wagon train (covered wagon)'),
    9: ('unit', 'Ar', 'artillery (cannon on a carriage)'),
    10: ('village', 'Ca', 'native settlement: camp of tents (semi-nomadic tribes)'),
    11: ('village', 'Vi', 'native settlement: village of houses (agrarian tribes)'),
    12: ('village', 'Ci', 'native settlement: city with a stepped temple (Aztec)'),
    13: ('village', 'Ci', 'native settlement: mountain city of stone (Inca)'),
    14: ('ship', 'Pv', 'privateer (armed ship, no flag)'), 15: ('ship', 'Fr', 'frigate (warship)'),
    16: ('unit', 'Tr', 'treasure (gold pile or chest)'),
    17: ('ui', '*', 'star / burst marker (to confirm: shown with the stack of units menu)'),
    18: ('ui', '[]', 'map cursor at zoom level 0 (a 16x16 selection square)'),
    19: ('ui', '[]', 'map cursor at zoom level 1 (8x8)'), 20: ('ui', '.', 'map cursor at zoom level 2 (4x4)'),
    21: ('ui', '.', 'map cursor at zoom level 3 (2x2)'),
    54: ('goods', 'Hm', 'hammers (construction points)'),
    55: ('ui', 'X', 'red cross drawn over an icon in deficit'),
    56: ('goods', '+', 'crosses (religious points)'), 57: ('goods', 'Lb', 'liberty bell (political points)'),
    58: ('unit', 'c', 'small colonist figure (population row, kind 1; to confirm)'),
    59: ('unit', 'c', 'small colonist figure (kind 2)'), 60: ('unit', 'c', 'small colonist figure (kind 3)'),
    61: ('unit', 'c', 'small colonist figure (kind 4)'),
    62: ('ui', 'Pi', 'pillar / monument icon (to confirm)'),
    63: ('ui', '[]', 'red selection frame (16x16)'), 64: ('ui', 'No', 'red prohibition sign: a tile that cannot be worked'),
    65: ('unit', 'Ad', 'damaged artillery'), 66: ('unit', 'Ct', 'colonist (to confirm)'),
    67: ('ui', 'Tl', 'framed button: tools'), 68: ('ui', 'Mu', 'framed button: muskets'),
    69: ('ui', 'Hm', 'framed button: hammer'),
    73: ('unit', 'Co', 'colonist figure (to confirm)'), 74: ('unit', 'Co', 'colonist figure (to confirm)'),
    75: ('unit', 'Sc', 'mounted figure (to confirm)'), 76: ('unit', 'Dr', 'mounted soldier (to confirm)'),
    77: ('unit', 'Co', 'colonist figure (to confirm)'),
    109: ('native', 'Br', 'native brave (on foot, unarmed)'), 110: ('native', 'AB', 'armed brave (musket)'),
    111: ('native', 'MB', 'mounted brave'), 112: ('native', 'MW', 'mounted warrior (armed, on horseback)'),
    118: ('ui', 'f', 'small flag: England (red)'), 119: ('ui', 'f', 'small flag: France (blue)'),
    120: ('ui', 'f', 'small flag: Spain (yellow)'), 121: ('ui', 'f', 'small flag: the Netherlands (orange)'),
    122: ('ui', '--', 'empty cargo hold (an empty crate outline)'),
    123: ('ui', 'US', 'the flag of the independent nation (stars and stripes style, own design allowed)'),
    124: ('ui', 'Cr', 'the royal crown (the King, the Crown\'s forces)'),
    125: ('unit', 'Re', 'royal regular (the King\'s infantry)'), 126: ('unit', 'Cv', 'royal cavalry'),
    127: ('ship', 'MW', 'man-o-war (the King\'s great warship)'),
    128: ('unit', 'CA', 'continental army soldier (the rebels\' infantry)'),
    129: ('unit', 'CC', 'continental cavalry'), 130: ('ui', 'f', 'small flag: the independent nation'),
}
for _i in range(16):
    _g = GOODS[_i]
    ICONS[22 + _i] = ('goods', _g[1], 'goods: %s - %s (a full load, 100 or more)' % (_g[0].lower(), _g[3]))
    ICONS[38 + _i] = ('goods', _g[1], 'goods: %s - the same icon for a partial load (below 100): '
                      'a smaller or lighter version' % _g[0].lower())
for _i, _job in enumerate(JOBS):
    ICONS[81 + _i] = ('unit', ''.join(w[0] for w in _job.split()[:2]).upper()[:2], 'colonist on the map and in colonies: %s' % _job.lower())
for _i in range(113, 118):
    ICONS[_i] = ('native', 'Ch', 'a native chief\'s or tribe\'s face, kind %d (to confirm)' % (_i - 112))


def read_layout(path=LAYOUT):
    pictures, sets, fonts = {}, {}, {}
    with open(path) as f:
        lines = f.read().splitlines()
    for line in lines:
        f = line.split()
        if not f or f[0].startswith('#'):
            continue
        if f[0] == 'picture':
            pictures[f[1]] = {'width': int(f[2]), 'height': int(f[3]), 'palette': f[4] == '1', 'own': f[5]}
        elif f[0] == 'set':
            sets[f[1]] = {'count': int(f[2]), 'mode': int(f[3]), 'flags': int(f[4]), 'words': f[5], 'sprites': []}
        elif f[0] == 'sprite':
            sets[f[1]]['sprites'].append({'index': int(f[2]), 'width': int(f[3]), 'height': int(f[4]),
                                          'x': int(f[5]), 'y': int(f[6])})
        elif f[0] == 'font':
            fonts[f[1]] = {'height': int(f[2]), 'maxwidth': int(f[3])}
    return pictures, sets, fonts


def phys0(i):
    """PHYS0.SS: what is drawn on the terrain (src/game/terrain.c)."""
    def mask(m):
        return ', '.join(SIDES[k] for k, bit in enumerate((8, 1, 4, 2)) if m & bit) or 'no side (alone)'
    if i < 16:
        return ('river', 'R', 'major river through the tile, flowing to the sides: %s' % mask(i), False) if i else \
            ('unused', '', 'unused slot (a major river with no sides is drawn as sprite 15)', True)
    if i < 32:
        return ('river', 'r', 'minor river (stream) to the sides: %s' % mask(i - 16), False) if i > 16 else \
            ('unused', '', 'unused slot', True)
    if i < 48:
        return ('relief', 'Mt', 'mountains, joining neighbouring mountains at the sides: %s' % mask(i - 32), False)
    if i < 64:
        return ('relief', 'Hi', 'hills, joining neighbouring hills at the sides: %s' % mask(i - 48), False)
    if i < 80:
        return ('forest', 'Fo', 'forest canopy over the tile, joining neighbouring forest at the sides: %s'
                % mask(i - 64), False)
    if i == 80:
        return ('road', 'Rd', 'road with no neighbouring road (a short stub in the middle)', False)
    if i < 89:
        return ('road', 'Rd', 'road from the tile\'s centre towards the %s neighbour' % DIRECTIONS[i - 81], False)
    if i < 103:
        return ('resource', 'Re', 'special resource on the tile: %s' % RESOURCES[i - 89], False)
    if i == 103:
        return ('resource', '?', 'Lost City Rumour (ruins or a mysterious marker on the land)', False)
    if i < 108:
        return ('mask', '', 'edge blend towards the %s: a dither pattern of colour 0 along that side, where the '
                'neighbour\'s terrain shows through' % SIDES[i - 104], True)
    if i < 140:
        k = i - 108
        corner, land = CORNERS[k % 4], k // 4
        parts = [n for n, bit in (('side after', 1), ('diagonal', 2), ('side before', 4)) if land & bit]
        return ('mask', '', 'coast, %s quarter (8x8) of a water tile with land at: %s; colour 0 where the water '
                'shows, beach and land colours elsewhere' % (corner, ', '.join(parts) or 'nothing (open water)'), True)
    if i < 144:
        return ('river', 'R', 'major river mouth flowing into the sea from the %s side' % SIDES[i - 140], False)
    if i < 148:
        return ('river', 'r', 'minor river mouth from the %s side' % SIDES[i - 144], False)
    if i == 148:
        return ('ui', '', 'unexplored tile (the dark unknown: deep shadow or old map parchment)', False)
    if i == 149:
        return ('relief', 'Pl', 'plowed fields: furrows over the tile', False)
    return ('mask', '', 'coast bay: land around the %s corner only (land on its two sides and diagonal), colour 0 '
            'where the water shows' % CORNERS[(0, 1, 3, 2)[i - 150]], True)


def describe(kind, name, index=None):
    """(category, label, what, family, procedural, video)"""
    if kind == 'picture':
        cat, what = PICTURES.get(name, ('screen', 'full-screen picture %s' % name))
        fam = 'opening' if name.startswith(('LEVN', 'OPENING', 'OPENBORD')) else 'screens'
        if name.startswith('REPORT'):
            fam = 'reports'
        return cat, name[:8], what, fam, False, False
    i = index
    if name == 'TERRAIN':
        if i < 8:
            t = TERRAINS[i]
            return 'terrain', t[1], 'terrain tile, seen from above: %s (unforested ground; a forest is drawn over it ' \
                'by PHYS0)' % t[0].lower(), 'map', False, False
        return ('terrain', 'Sc', 'terrain tile: scrub forest on desert (a tile of its own, no forest drawn over it)', 'map', False, False) if i == 8 else \
            ('terrain', 'Ar', 'terrain tile: arctic (snow and ice)', 'map', False, False) if i == 9 else \
            ('water', 'Oc', 'water tile: ocean (coastal sea)', 'map', False, False) if i == 10 else \
            ('water', 'SL', 'water tile: high seas / sea lane to Europe (deeper, darker water)', 'map', False, False)
    if name == 'PHYS0':
        cat, label, what, proc = phys0(i)
        return cat, label, what, 'map', proc, False
    if name == 'ICONS':
        if i not in ICONS:
            return 'unused', '', 'unused slot (1x1)', 'icons', True, False
        cat, label, what = ICONS[i]
        fam = {'goods': 'goods', 'ui': 'icons'}.get(cat, 'units')
        if cat in ('colony', 'village'):
            fam = 'settlements'
        return cat, label, what, fam, False, False
    if name in ('BUILDING', 'BDARK'):
        dark = name == 'BDARK'
        extra = {16: 'the stockade\'s place when the colony has none: an open fence line',
                 42: 'empty lot (large)', 43: 'empty lot (medium)', 44: 'empty lot (small)',
                 45: 'empty waterfront lot (where the docks go)', 46: 'stable on its own (no warehouse)',
                 47: 'warehouse with a stable beside it'}
        if i in (10, 11, 17, 30, 31) and not dark:
            return 'unused', '', 'unused slot', 'buildings', True, False
        what = extra.get(i) or ('colony building: %s' % BUILDINGS[i] if i < len(BUILDINGS) else 'building %d' % i)
        if dark:
            what += ' - darkened version (the same drawing in shadow: buildings not yet built); made from BUILDING by the importer'
        return 'building', ''.join(w[0] for w in what.split(': ')[-1].split()[:2]).upper()[:2], what, 'buildings', dark, False
    if name.startswith('IND') and len(name) == 6:
        t, m = int(name[3]), int(name[5])
        return 'portrait', TRIBES[t][:2], 'native leader of the %s (%s), mood: %s%s' % (
            TRIBES[t], TRIBE_NOTES[TRIBES[t]], MOODS[m], ', pose %d' % (i + 1) if name == 'IND2A0' else ''), \
            'portraits', False, False
    for code, nation in (('ENGLND', 'England'), ('FRANCE', 'France'), ('SPAIN', 'Spain'), ('DUTCH', 'the Netherlands')):
        if name.startswith(code):
            return 'portrait', code[:2], 'the %s player\'s leader (a governor or colonial leader), portrait %s' % (
                nation, name[-1]), 'portraits', False, False
    if name.startswith('CC-'):
        n = int(name[3:])
        return 'portrait', 'FF', 'founding father portrait for the Continental Congress: %s (a historical figure: '\
            'use period dress, no likeness of any artwork)' % FATHERS[n], 'portraits', False, False
    if name in ('KING', 'KING1', 'KING2', 'KINGWIN', 'KINGLOSE'):
        what = {'KING': 'the King, standing figure (in his throne room)', 'KING1': 'the King at the audience, at rest',
                'KING2': 'the King at the audience, animation frame %d of 8 (gesturing, speaking)' % (i + 1),
                'KINGWIN': 'the King when the war of independence is won by the colonies (defeated, dismayed)',
                'KINGLOSE': 'the King when the colonies lose the war (triumphant)'}[name]
        return 'portrait', 'Ki', what, 'portraits', False, False
    if name.startswith('MSS'):
        who = ['a military officer', 'a soldier with a musket', 'a cavalier with a plumed hat',
               'a scout with a rifle, looking out', 'a man in a wide-brimmed hat', 'a nun or missionary'][int(name[3])]
        return 'portrait', 'Ms', 'messenger portrait shown beside messages: %s (to confirm)' % who, 'portraits', False, False
    if name.startswith('MYR'):
        return 'portrait', 'My', 'colonial official\'s portrait %d (a mayor or governor in period dress, shown with '\
            'colony messages; to confirm)' % (int(name[3]) + 1), 'portraits', False, False
    if name.startswith('WDCUT'):
        n = int(name[5:])
        return 'woodcut', 'W%d' % n, 'woodcut-style illustration of a historic first: %s' % WOODCUTS[n - 1], \
            'woodcuts', False, False
    if name.startswith('SCORE'):
        return 'score', 'S%s' % name[5:], 'end-of-game score illustration %s (a small scene of the colonies\' '\
            'achievements, to confirm)' % name[5:], 'woodcuts', False, False
    if name.startswith('DEC-'):
        if name == 'DEC-SQIG':
            return 'letter', '~', 'flourish %d for the handwritten Declaration (a calligraphic swash)' % (i + 1), \
                'letters', False, False
        letter = name[-1] if name.startswith('DEC-UPP') else name[-1].lower()
        return 'letter', letter, 'handwritten letter "%s" for the Declaration, variant %d (quill copperplate, '\
            'dark ink)' % (letter, i + 1), 'letters', False, False
    if name == 'WIN':
        return 'screen', 'WIN', 'winning picture: the independent nation\'s celebration (full screen, 320x200)', 'screens', False, False
    if name == 'WIN-FWRK':
        return 'animation', 'Fw', 'fireworks over the winning picture, frame %d' % (i + 1), 'effects', False, False
    if name == 'CURSOR':
        return 'ui', '>', 'mouse pointer %d (an arrow pointing up-left, its tip at the top left)' % (i + 1), 'icons', False, False
    ui = {'WOODTILE': 'wood texture tile, repeated to fill panels (must tile seamlessly)',
          'WOODFRAM': 'wooden frame around a panel (the inside transparent)',
          'PARCH': 'parchment texture tile, repeated (must tile seamlessly)',
          'NAMEPLAT': 'name plate piece %d (left end, middle, right end of a plaque behind names)' % (i + 1)}
    if name in ui:
        return 'ui', '', ui[name], 'ui', False, False
    if name in ('MPSLOGO', 'MPSNAME'):
        return 'animation', 'reCol', 'the original publisher\'s logo animation: not used by reCol (a blank placeholder)', \
            'opening', True, True
    if name == 'OPENTILE':
        return 'ui', '', 'background tile repeated behind the start-up menus (the area around the title; must tile '\
            'seamlessly)', 'ui', False, False
    if name == 'OPENLOGO':
        return 'ui', 'reCol', 'the game\'s title logo (a wide banner with the game\'s name; reCol\'s own title)', \
            'screens', False, False
    if name.startswith('OPEN'):
        return 'animation', name[4:7], 'opening animation (%s), frame %d: replaced by video in the pack' % (name, i + 1), \
            'opening', False, True
    if name.startswith('CLOS-'):
        return 'animation', name[5:8], 'ending animation (%s), frame %d: replaced by video in the pack' % (name, i + 1), \
            'opening', False, True
    return 'unused', '', name, 'other', False, False


def catalog(path=LAYOUT):
    pictures, sets, _ = read_layout(path)
    out = []
    for name, p in sorted(pictures.items()):
        cat, label, what, fam, proc, video = describe('picture', name)
        out.append({'id': 'picture/%s' % name, 'kind': 'picture', 'name': name, 'width': p['width'],
                    'height': p['height'], 'category': cat, 'label': label, 'what': what, 'family': fam,
                    'procedural': proc, 'video': False})
    for name, s in sorted(sets.items()):
        for sp in s['sprites']:
            i = sp['index']
            cat, label, what, fam, proc, video = describe('sprite', name, i)
            if sp['width'] <= 2 and sp['height'] <= 2 and cat not in ('ui',):
                cat, proc, what = 'unused', True, 'unused slot (%dx%d)' % (sp['width'], sp['height'])
            out.append({'id': 'sprite/%s/%03d' % (name, i), 'kind': 'sprite', 'name': name, 'index': i,
                        'width': sp['width'], 'height': sp['height'], 'category': cat, 'label': label,
                        'what': what, 'family': fam, 'procedural': proc, 'video': video})
    return out


if __name__ == '__main__':
    import collections
    c = catalog()
    print(len(c), collections.Counter(e['category'] for e in c))
