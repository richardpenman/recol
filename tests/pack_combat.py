"""Combat in the standalone build on the asset pack (tests/pack_paths.py's games, on the paths of
overlay 16): pack_combat.py [PATH ...] [--compare GAME_DIR] [--verify] [--keep DIR]

Each path is a new game (England, the defaults, a fixed seed) to Jamestown at (40, 43), founded as
tests/pack_paths.py founds it, then the cheat mode's Create Unit (Shift-F1, on the view mode's
cursor; Foreign Unit for the Dutch), Set Human Player (Shift-F5: the Dutch for their moves, then
the English again) and, in the colony screen, "!" (every building: the fortress, the drydock).
A unit is chosen from its tile's list (the move mode, a click on the tile, the list's line; or the
view mode's cursor moved onto the tile and Activate, A, which works wherever the view is) or is the
one the game selects, and is moved with the keypad onto the enemy; the battle's odds (shown in the cheat mode), its result and
what follows are screenshots. Each run must end as its script ends (exit code 0 or 108), take every
screenshot and reach no call without C nor a failed assertion.

  village   six soldiers and an artillery made next to the Arawak village at (41, 46) attack it
            in turn (the woodcut, Attack Village, the odds): braves killed, soldiers promoted, the
            village burned on the sixth win and its treasure train made (the loot's message)
  raid      three armed braves of the Apaches (the nearest village's tribe) and an artillery in
            Jamestown made, the game saved; the tribe's and its villages' alarm toward the English
            set to 100 in the saved game (a prepared save: tribes' records, src/game/game.h); the
            game loaded from the opening menu and turns ended: the braves raid Jamestown (the
            surprise, the native raid's woodcut), the artillery defends (+100% against a raid)
  european  three English soldiers, a Dutch soldier in a forest, a Dutch colonist and a Dutch
            artillery on a mountain; as the Dutch, the colonist founds New Amsterdam at (41, 45);
            as the English, a soldier beats the Dutch soldier (terrain +50%: demoted), another
            takes New Amsterdam (the loot, the captured colony's screen), the third damages the
            artillery (mountain +150%, guns in the open -75%)
  fortress  Jamestown given every building (its fortress: +200%); three Dutch soldiers next to it;
            as the Dutch, one attacks the colony's veteran soldier
  naval     the drydock in Jamestown; an English merchantman and frigate at (41, 42), a Dutch
            caravel, merchantman and frigate at (42, 42), two Dutch privateers at (43, 42); the
            English frigate beats the Dutch stack (damaged ships limp to Amsterdam); as the Dutch,
            a privateer damages the English frigate (it limps to Jamestown's drydock) and another
            meets a merchantman that eludes it
  dragoon   the veteran soldier in Jamestown made a dragoon (horses and muskets, the job menu);
            three Dutch soldiers next to Jamestown attack it at the turn's end (the dragoon
            defends: they are beaten), the next turn the dragoon attacks the one left (seized)
  fortified an English soldier in the open given Fortify (F), fortified when next selected (the
            Dutch computer player's soldiers attack him meanwhile and lose); two turns on a Dutch
            soldier played by the human attacks him: terrain +50%, fortified +50%
  sinking   two English frigates, the veteran soldier aboard one; after a turn (the nations'
            ships counted again: more frigates than colonies, so a beaten one is sunk) a Dutch
            frigate attacks them: one is sunk with the soldier ("lost to"), the other damaged and
            sent to London (no drydock); the saved game must hold no English frigate nor soldier
            left in America

The war of independence's landing of the King's force is tests/pack_paths.py's war.

--compare GAME_DIR plays each path also on the player's Colonization (GAME_DIR, the classic files:
not the pack's) in the standalone build (without VICEROY.EXE) and in the independent build (the
program's own code loaded, RECOL_BUILTIN_DATA=1), and compares their screenshots: the two must end
alike and take the same screenshots; those that differ are listed. --verify (with --compare) plays
the independent build again with RECOL_VERIFY=all,-ai_unit_turn, every replacement checked against
the original code (but a computer player's unit's turn, which waits for the clock when it attacks
the human's), and lists the calls that differ. The classic files' music draws random numbers the pack's
does not, so on them the battles go otherwise than on the pack (the scripts' keys are the pack's:
on the classic files a path may not reach every battle). --keep DIR keeps the screenshots (PNG)."""
import argparse
import os
import shutil
import struct
import sys
import tempfile

sys.path.insert(0, os.path.dirname(__file__))
from scripted_game import REPO  # noqa: E402
import pack_paths  # noqa: E402
from pack_paths import LANDING, EXIT_COLONY, keys, held, shot, save  # noqa: E402

# Jamestown founded (tests/pack_paths.py's diplomacy); the view: (36, 36) at the top left, a tile 16
# pixels, the map from y = 8; the caravel at (40, 42) is the active unit, the view mode's cursor on it.
JAMESTOWN = list(LANDING)
JAMESTOWN += keys('space', 'Return', 'Return', wait=2)
JAMESTOWN += keys('b', wait=3) + keys('Return', wait=5) + keys('Return', wait=4)
JAMESTOWN += keys('Escape', 'Escape', wait=3) + keys('s', 's', 's', wait=2) + keys('Return', wait=3) + shot('jamestown')

# CREATE's lines (Down presses from the first) and CSHIP's
MILITIA, ARTILLERY, SHIP, ARMED_BRAVES, FOREIGN = 2, 5, 8, 10, 13
CARAVEL, MERCHANTMAN, PRIVATEER, FRIGATE = 0, 1, 3, 4
SOLDIER_TYPE, FRIGATE_TYPE = 1, 17      # enum UnitType (src/game/game.h)
DUTCH = (FOREIGN, 3)


def tile(x, y):
    """The screen point of a tile in the view after the founding."""
    return 16 * (x - 36) + 8, 8 + 16 * (y - 36) + 8


def create(*downs):
    """Create Unit (Shift-F1) on the cursor: each menu's line in turn."""
    out = []
    for i, d in enumerate(downs):
        out += (held('Shift_L', 'F1', wait=2) if i == 0 else []) + keys(*['Down'] * d, wait=0.3) + keys('Return', wait=2)
    return out


def play_as(dutch):
    """Set Human Player: the Dutch, or the English again."""
    return held('Shift_L', 'F5', wait=2) + keys(*['Down'] * (3 if dutch else 0), wait=0.3) + keys('Return', wait=3)


def colony_cheat(text):
    """Jamestown's colony screen (the view mode's cursor on it), the cheat keys typed, left."""
    return keys('v', wait=1) + keys('Down', wait=1) + keys('Return', wait=3) + ['type %s\nwait 2\n' % text] + EXIT_COLONY


def attack(at, entry, direction, name, replies=3, twice=False):
    """The unit on the list's line `entry` of the tile `at` moves in `direction` (twice: a step,
    then the attack); the odds, then each reply's screen (Return), then the colony screen left (as
    after a capture)."""
    out = keys('v', wait=2) + keys('m', wait=2) + ['click %d %d\nwait 2\n' % tile(*at)] + shot(name + '_list')
    out += keys(*['Down'] * entry, wait=0.3) + keys('Return', wait=2)
    out += keys(direction, wait=3) * (2 if twice else 1) + shot(name + '_odds')
    for i in range(replies):
        out += keys('Return', wait=3) + shot('%s_%d' % (name, i))
    return out + EXIT_COLONY


def village_lines():
    lines = JAMESTOWN + keys('v', wait=1) + keys('Right', 'Down', 'Down', 'Down', wait=1)     # (41, 45)
    for i in range(6):
        lines += create(MILITIA)
    lines += create(ARTILLERY) + shot('created')
    # the artillery (the last made: the list's first) and the soldiers attack in turn; after each
    # battle the next unit of the stack is the active one
    lines += keys('m', wait=2) + ['click %d %d\nwait 2\n' % tile(41, 45)] + keys('Return', wait=2)
    for i in range(7):
        lines += keys('KP_2', wait=3) + keys('Return', wait=3) + shot('odds%d' % i) + keys('Return', wait=6)
        lines += shot('battle%d' % i) + keys('Return', wait=3) + shot('result%d' % i) + keys('Return', wait=3)
    lines.append('quit\n')
    return lines


def raid_setup_lines():
    lines = JAMESTOWN + keys('v', wait=1) + keys('Down', wait=1) + create(ARTILLERY)        # in Jamestown
    lines += keys('Left', wait=1)                                                           # (39, 43)
    for i in range(3):
        lines += create(ARMED_BRAVES)
    lines += shot('created') + save(3) + shot('saved')
    lines.append('quit\n')
    return lines


def raid_lines():
    lines = ['wait 6\n'] + keys('Down', 'Down', 'Down', wait=0.5) + keys('Return', wait=4)
    lines += keys(*['Down'] * 3, wait=0.5) + keys('Return', wait=8) + shot('loaded')
    for i in range(14):     # the units' turns passed (No Orders), the natives' turns
        lines += keys('space', wait=3) + shot('turn%02d' % i)
    lines.append('quit\n')
    return lines


def saved_game(path):
    """A saved game's bytes (src/game/saves.c's blocks) and where its records are: (data, the
    units' offset and count, the villages' offset and count, the tribes' offset)."""
    data = bytearray(open(path, 'rb').read())
    at = data.index(b'\0') + 2 + 2 + 4               # "COLONIZE\0", 0x1a, the version, the map's size
    villages, units, colonies = struct.unpack_from('<HHH', data, at + 0x1a)
    at += 0x8e + 4 * 0x34 + 0x18                     # the header, the players, the nations' views
    units_at = at + colonies * 0xca
    villages_at = units_at + units * 0x1c + 4 * 0x13c
    return data, units_at, units, villages_at, villages, villages_at + villages * 0x12


def saved_units(path):
    """The units of a saved game: (x, y, type, nation) each."""
    data, at, count = saved_game(path)[:3]
    return [(data[u], data[u + 1], data[u + 2], data[u + 3] & 0xf) for u in range(at, at + count * 0x1c, 0x1c)]


def raise_alarm(path, nation, value=100):
    """In a saved game, the tribe of `nation` (4 to 11) and its villages alarmed at the English."""
    data, _, _, at, villages, tribes = saved_game(path)
    for v in range(villages):
        if data[at + v * 0x12 + 2] == nation:
            struct.pack_into('<H', data, at + v * 0x12 + 0x0a, value)     # VILLAGE_ALARM
    struct.pack_into('<H', data, tribes + (nation - 4) * 0x4e + 0x46, value)  # TRIBE_ALARM
    open(path, 'wb').write(data)


def european_lines():
    lines = JAMESTOWN + keys('v', wait=1) + keys('Right', 'Down', 'Down', wait=1)            # (41, 44)
    for i in range(3):
        lines += create(MILITIA)
    lines += keys('Left', wait=1) + create(*DUTCH, MILITIA)                                  # (40, 44)
    lines += keys('Right', 'Down', wait=1) + create(*DUTCH, 0)                               # (41, 45)
    lines += keys('Left', wait=1) + create(*DUTCH, ARTILLERY)                                # (40, 45)
    lines += shot('created') + play_as(True)
    # the Dutch colonist founds New Amsterdam (its hint closed first), the colony screen left
    lines += keys('m', wait=2) + ['click %d %d\nwait 2\n' % tile(41, 45)] + keys('Return', wait=2)
    lines += keys('b', wait=3) + keys('Return', wait=4) + shot('new_amsterdam') + EXIT_COLONY + play_as(False)
    lines += attack((41, 44), 0, 'KP_4', 'soldier')
    lines += attack((41, 44), 1, 'KP_2', 'colony')
    lines += attack((41, 44), 1, 'KP_1', 'artillery')
    lines.append('quit\n')
    return lines


def fortress_lines():
    lines = JAMESTOWN + colony_cheat('!') + keys('v', wait=1) + keys('Right', 'Down', wait=1)  # (41, 44)
    for i in range(3):
        lines += create(*DUTCH, MILITIA)
    lines += shot('created') + play_as(True)
    lines += attack((41, 44), 0, 'KP_7', 'fortress')
    lines += play_as(False) + shot('english')
    lines.append('quit\n')
    return lines


def naval_lines():
    lines = JAMESTOWN + colony_cheat('!') + keys('v', wait=1) + keys('Up', 'Right', wait=1)   # (41, 42)
    lines += create(SHIP, MERCHANTMAN) + create(SHIP, FRIGATE)
    lines += keys('Right', wait=1) + create(*DUTCH, SHIP, CARAVEL) + create(*DUTCH, SHIP, MERCHANTMAN)
    lines += create(*DUTCH, SHIP, FRIGATE)
    lines += keys('Right', wait=1) + create(*DUTCH, SHIP, PRIVATEER) + create(*DUTCH, SHIP, PRIVATEER)
    lines += shot('created')
    lines += attack((41, 42), 0, 'KP_6', 'frigate', replies=4)
    lines += play_as(True)
    lines += attack((43, 42), 0, 'KP_4', 'privateer', replies=4, twice=True)
    lines += attack((43, 42), 0, 'KP_4', 'privateer2', replies=4, twice=True)
    lines += play_as(False) + shot('english')
    lines.append('quit\n')
    return lines


def turns(count, name):
    """No Orders (Space) for the selected unit, `count` times, a screenshot after each: the turn
    ends when no unit wants orders, the other nations play, a new turn starts."""
    lines = []
    for i in range(count):
        lines += keys('space', wait=3) + shot('%s%d' % (name, i))
    return lines


# Jamestown's colony screen: its goods row (a cargo every 19 pixels from x = 0), the units on its
# tile (the colonist working inside first, then the veteran soldier at x = 17)
HORSES_GOODS, MUSKETS_GOODS, TILE_SOLDIER = (161, 190), (294, 190), (17, 157)


def dragoon_lines():
    """The veteran soldier made a dragoon in the colony screen: 100 horses and 100 muskets (the
    cheat's "%" on the goods clicked), his job menu (Return), its second page ((More): Up, Return),
    Dragoon (two lines below Soldier). Three Dutch soldiers next to Jamestown; at the turn's end the
    Dutch (a computer player) attack Jamestown: the dragoon defends (veteran +50%, colony +50%).
    The next turn the caravel is passed and the dragoon, the selected unit, attacks the Dutch
    soldier left beaten into a colonist: he is seized."""
    lines = JAMESTOWN + keys('v', wait=1) + keys('Down', wait=1) + keys('Return', wait=3)
    for goods in HORSES_GOODS, MUSKETS_GOODS:
        lines += ['click %d %d\nwait 2\n' % goods, 'type %\nwait 2\n']
    lines += ['click %d %d\nwait 2\n' % TILE_SOLDIER] + keys('Return', wait=2) + keys('Up', wait=1) + keys('Return', wait=2)
    lines += keys('Down', 'Down', wait=1) + keys('Return', wait=2) + shot('dragoon') + EXIT_COLONY
    lines += keys('v', wait=1) + keys('Right', 'Down', wait=1)                                # (41, 44)
    for i in range(3):
        lines += create(*DUTCH, MILITIA)
    lines += keys('m', wait=1) + turns(5, 'turn')
    lines += keys('KP_3', wait=3) + shot('attack_odds')
    for i in range(3):
        lines += keys('Return', wait=3) + shot('attack_%d' % i)
    lines.append('quit\n')
    return lines


def fortified_lines():
    """An English soldier at (40, 44) given Fortify (F): fortified when next selected, in the next
    turn (the Dutch computer player's soldiers next to him attack him meanwhile, not yet
    fortified, and lose); two turns later a Dutch soldier made at (41, 44) attacks him, played by
    the human (Set Human Player): terrain +50%, fortified +50%."""
    lines = JAMESTOWN + keys('v', wait=1) + keys('Right', 'Down', 'Down', wait=1)              # (41, 44)
    lines += create(*DUTCH, MILITIA) + create(*DUTCH, MILITIA)
    lines += keys('Left', wait=1) + create(MILITIA) + keys('a', wait=2) + keys('f', wait=2) + shot('fortify')
    lines += keys('m', wait=1) + turns(9, 'turn')
    # a new turn: the view mode's cursor on the selected unit, the caravel at (40, 42)
    lines += keys('v', wait=1) + keys('Right', 'Down', 'Down', wait=1) + create(*DUTCH, MILITIA)
    lines += play_as(True) + keys('v', wait=1) + keys('a', wait=2) + keys('KP_4', wait=3) + shot('fortified_odds')
    for i in range(5):
        lines += keys('Return', wait=3) + shot('fortified_%d' % i)
    lines += play_as(False) + shot('english')
    lines.append('quit\n')
    return lines


def sinking_lines():
    """Two English frigates at (41, 42); the veteran soldier in Jamestown activated (A in the view
    mode) boards one (a step onto it). The turns end (the nations' counts of their ships are made
    again: the English have more frigates than colonies, so a beaten one is sunk rather than
    damaged). A Dutch frigate made next to them, as the Dutch it attacks: the English frigate on
    top is sunk with the soldier aboard ("lost to"), the other beaten too, damaged: no drydock in
    Jamestown, it limps to London. The game is saved for the check of the units lost."""
    lines = JAMESTOWN + keys('v', wait=1) + keys('Right', wait=1)                           # (41, 42)
    lines += create(SHIP, FRIGATE) + create(SHIP, FRIGATE)
    lines += keys('Left', 'Down', wait=1) + keys('a', wait=2) + keys('KP_9', wait=3) + shot('boarded')
    lines += keys('m', wait=1) + turns(7, 'turn')
    # the view mode's cursor on the selected unit, a frigate at (41, 42)
    lines += keys('v', wait=1) + keys('Right', wait=1) + create(*DUTCH, SHIP, FRIGATE)        # (42, 42)
    lines += play_as(True) + keys('v', wait=1) + keys('a', wait=2) + keys('KP_4', wait=3) + shot('sink_odds')
    for i in range(5):
        lines += keys('Return', wait=3) + shot('sink_%d' % i)
    lines += play_as(False) + shot('english') + save(3)
    lines.append('quit\n')
    return lines


PATHS = {'village': village_lines, 'raid': None, 'european': european_lines, 'fortress': fortress_lines,
         'naval': naval_lines, 'dragoon': dragoon_lines, 'fortified': fortified_lines,
         'sinking': sinking_lines}
# the screenshots that must show the battles (on the pack): the path's own checks
RESULTS = {'village': ['odds0', 'result5'], 'raid': ['turn07', 'turn08'], 'european': ['soldier_0', 'colony_1', 'artillery_0'],
           'fortress': ['fortress_odds', 'fortress_0'], 'naval': ['frigate_0', 'privateer_odds', 'privateer2_0'],
           'dragoon': ['turn0', 'turn1', 'attack_odds', 'attack_0'], 'fortified': ['fortified_odds', 'fortified_0'],
           'sinking': ['sink_odds', 'sink_0', 'sink_1']}


def play(path, binary, folder, work, tag, pack, extra):
    """One path in one build: (good, the screenshots' folder, the standard error)."""
    if path == 'sinking':
        good, shots, err = pack_paths.run(binary, folder, work, tag, PATHS[path](), 900, pack, extra)
        saved = os.path.join(folder, 'COLONY03.SAV')
        if os.path.exists(saved):
            # (Europe, where the damaged ship and the docks' colonist are: (236, 236), EUROPE_POSITION)
            english = [u for u in saved_units(saved) if u[3] == 0 and u[:2] != (236, 236)]
            frigates = [u for u in english if u[2] == FRIGATE_TYPE]
            soldiers = [u for u in english if u[2] == SOLDIER_TYPE]
            print('  %s: English frigates left in America: %d, soldiers: %d' % (tag, len(frigates), len(soldiers)))
            if pack:    # (on the classic files the battle may go otherwise)
                good = good and not frigates and not soldiers
        else:
            print('  %s: no saved game' % tag)
            good = False
        return good, shots, err
    if path != 'raid':
        return pack_paths.run(binary, folder, work, tag, PATHS[path](), 900, pack, extra)
    good, _, err = pack_paths.run(binary, folder, work, tag + '-setup', raid_setup_lines(), 900, pack, extra)
    saved = os.path.join(folder, 'COLONY03.SAV')
    if not os.path.exists(saved):
        print('  %s: no saved game' % tag)
        return False, _, err
    raise_alarm(saved, 9)      # the braves' tribe: the nearest village's, at (37, 42)
    good2, shots, err2 = pack_paths.run(binary, folder, work, tag, raid_lines(), 900, pack, extra)
    return good and good2, shots, err + err2


# --verify: every replacement checked but these callers (what they call is checked on its own
# calls): a computer player's unit that attacks the human's waits for the clock while the battle
# is shown, which a checked call cannot do ("not checkable")
VERIFY = 'all,-ai_unit_turn'


def compare(a, b):
    names = sorted(set(os.listdir(a)) | set(os.listdir(b)))
    missing = [n[:-4] for n in names if not os.path.exists(os.path.join(a, n)) or not os.path.exists(os.path.join(b, n))]
    differing = [n[:-4] for n in names if n[:-4] not in missing and
                 open(os.path.join(a, n), 'rb').read() != open(os.path.join(b, n), 'rb').read()]
    return missing, differing


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('paths', nargs='*', default=list(PATHS))
    ap.add_argument('--compare')
    ap.add_argument('--verify', action='store_true')
    ap.add_argument('--keep')
    ap.add_argument('--binary', default=os.path.join(REPO, 'build', 'recol-standalone'))
    ap.add_argument('--reference', default=os.path.join(REPO, 'build', 'recol-independent'))
    a = ap.parse_args()
    os.makedirs(os.path.join(REPO, 'build'), exist_ok=True)
    ok, kept = True, {}
    with tempfile.TemporaryDirectory(dir=os.path.join(REPO, 'build')) as work:
        for path in a.paths:
            folder = os.path.join(work, path)
            os.makedirs(folder)
            good, shots, err = play(path, a.binary, folder, work, path, True, None)
            taken = [f[:-4] for f in os.listdir(shots)] if os.path.isdir(shots) else []
            lacking = [r for r in RESULTS[path] if r not in taken]
            if lacking:
                print('  %s: the battles\' screenshots missing: %s' % (path, ', '.join(lacking)))
            ok = ok and good and not lacking
            kept[path] = shots
            if not a.compare:
                continue
            runs = [('standalone', a.binary, True, {}), ('reference', a.reference, False, {'RECOL_BUILTIN_DATA': '1'})]
            if a.verify:
                runs.append(('verify', a.reference, False, {'RECOL_BUILTIN_DATA': '1', 'RECOL_VERIFY': VERIFY}))
            results = {}
            for name, binary, without_exe, extra in runs:
                classic = os.path.join(work, '%s-%s' % (path, name))
                ignore = shutil.ignore_patterns('*.SAV', 'VICEROY.EXE', 'viceroy.exe') if without_exe else \
                    shutil.ignore_patterns('*.SAV')
                shutil.copytree(a.compare, classic, ignore=ignore)
                results[name] = play(path, binary, classic, work, '%s-%s' % (path, name), False, extra)
                kept['%s-%s' % (path, name)] = results[name][1]
            missing, differing = compare(results['standalone'][1], results['reference'][1])
            print('  %s on the classic files: standalone %s, reference %s; screenshots missing in one: %s; differing: %s' % (
                path, 'good' if results['standalone'][0] else 'FAILED', 'good' if results['reference'][0] else 'FAILED',
                ', '.join(missing) or 'none', ', '.join(differing) or 'none'))
            ok = ok and results['standalone'][0] and results['reference'][0] and not missing
            if a.verify:
                calls = [l for l in results['verify'][2].splitlines() if l.startswith('verify ')]
                print('  %s verified against the original: %d differing calls' % (path, len(calls)))
                for line in calls[:10]:
                    print('    ' + line)
                ok = ok and results['verify'][0] and not calls
        if a.keep:
            from PIL import Image
            for name, d in kept.items():
                out = os.path.join(a.keep, name)
                shutil.rmtree(out, ignore_errors=True)
                os.makedirs(out)
                for f in os.listdir(d):
                    Image.open(os.path.join(d, f)).save(os.path.join(out, f[:-4] + '.png'))
    print('OK' if ok else 'FAILED')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
