"""Placeholder texts for the free asset pack: placeholder_text.py GAME_DIR [OUT_DIR] (default assets/text).

The game's .TXT files are its words and, in NAMES.TXT, its rules. GAME.TXT, the messages, is
written afresh and built into the program (src/platform/game_text.c, tools/game_text.py). For
the others, until new texts are written for the pack (docs/ASSETS.md), this makes stand-ins that
keep only what the program needs to find its way through them, never the original wording:

- the section keys (@NAME) and layout directives (@width=..., @options, @default=...), which the
  program looks up;
- the shape of each section: its lines, blank lines and indentation, so menus and choices keep
  their number of entries;
- the control codes in a line: the substitutions (%STRING0, %NUMBER1, ...), highlighting ({ }),
  centring (^), and a menu entry's key (~ and its letter; a key spelt out, "~s~p~a~c~e~ ", kept
  whole);
- in the rules' tables (NAMES.TXT and the like): the numbers and the one-letter codes, which are
  the game's rules (facts), with names written here (tools/art_catalog.py's lists) or "Name n".

Every word of text becomes a placeholder naming the file, section and line ("GAME DOS 1", or
"DO1" where the original line is shorter: no line grows, since the program keeps the texts in
fixed room), so a screen shows where its text comes from. Comments (;) are dropped."""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import art_catalog  # noqa: E402

FILES = ['NAMES.TXT', 'LABELS.TXT', 'MENU.TXT', 'PEDIA.TXT', 'COLONY.TXT', 'TRIBE.TXT',
         'WOODCUT.TXT', 'OPENING.TXT', 'CLOSING.TXT', 'DEBUG.TXT']
TOKEN = re.compile(r'%[A-Z]+[0-9]*|\$[A-Z]*[0-9]*|[{}^]|_+|~.')
NUMBER = re.compile(r'^\s*[-+]?[0-9]+\s*$|^\s*-\s*$|^\s*[A-Z]\s*$')

forests = ['Boreal forest', 'Scrub forest', 'Mixed forest', 'Broadleaf forest', 'Conifer forest',
           'Tropical forest', 'Wetland forest', 'Rain forest']
units = ['Colonist', 'Soldier', 'Pioneer', 'Missionary', 'Dragoon', 'Scout', 'Regular', 'Continental cavalry',
         'Cavalry', 'Continental army', 'Treasure', 'Artillery', 'Wagon train', 'Caravel', 'Merchantman', 'Galleon',
         'Privateer', 'Frigate', 'Man-o-war', 'Brave', 'Armed brave', 'Mounted brave', 'Mounted warrior']
nations = [n[0] for n in art_catalog.NATIONS]
# names for the rules' tables: section -> names of the first field (other word fields: "Name n")
NAMES = {
    'SEASONS': ['Spring', 'Autumn'],
    'UNFORESTED': [t[0] for t in art_catalog.TERRAINS],
    'FORESTED': forests,
    'OTHER': ['Arctic', 'Ocean', 'Sea lane', 'Mountains', 'Hills'],
    'OTHER_NAMES': ['Forest', 'River', 'Major river', 'Minor river', 'Unexplored'],
    'RESOURCE': [r[0].upper() + r[1:] for r in art_catalog.RESOURCES],
    'COUNTRY': nations,
    'NATIONALITY': ['English', 'French', 'Spanish', 'Dutch'],
    'NATIONABBREV': ['Eng.', 'Fr.', 'Sp.', 'Du.'],
    'HOMEPORT': ['London', 'La Rochelle', 'Seville', 'Amsterdam'],
    'COLONYNAME': ['New ' + n for n in nations],
    'INDEPENDENT': ['Republic of New ' + n for n in nations],
    'DIFFICULTY': ['Level 1', 'Level 2', 'Level 3', 'Level 4', 'Level 5'],
    'BUILDING': art_catalog.BUILDINGS,
    'JOB': [j.split(' (')[0] for j in art_catalog.JOBS],
    'CARGO': [g[0] for g in art_catalog.GOODS] + ['Hammers', 'Crosses', 'Liberty bells', 'Flags'],
    'UNIT': units,
    'TRIBES': [t + 's' for t in art_catalog.TRIBES],
    'FATHERS': art_catalog.FATHERS,
}


def strip_comment(line):
    i = line.find(';')
    return line if i < 0 else line[:i].rstrip()


def placeholder(words, tokens):
    return ' '.join([words] + tokens)


def convert(name, text):
    out, section, n = [], '', 0
    stem = name.split('.')[0]
    table = name in ('NAMES.TXT',)
    for raw in text.splitlines():
        if raw.lstrip().startswith(';'):
            continue
        line = strip_comment(raw)
        if not line.strip():
            out.append('')
            continue
        if line.startswith('@'):
            if '=' not in line and not line[1:].islower() and line[1:].strip():
                section, n = line[1:].strip().split()[0], 0
            out.append(line.strip())
            continue
        n += 1
        indent = line[:len(line) - len(line.lstrip())]
        fields = line.split(',')
        if table or (len(fields) > 1 and all(NUMBER.match(f) for f in fields[1:] if f.strip())):
            new = []
            for k, f in enumerate(fields):
                if NUMBER.match(f) or not f.strip():
                    new.append(f.strip())
                elif k == 0 and section in NAMES and n <= len(NAMES[section]):
                    new.append(NAMES[section][n - 1][:len(f.strip())])
                else:
                    new.append(('Name %d' % n if k == 0 else '%s %d' % (section.title()[:6], n))[:max(1, len(f.strip()))])
            out.append(indent + ', '.join(new))
            continue
        tokens = TOKEN.findall(line)
        if not re.search('[A-Za-z0-9]', TOKEN.sub('', line)):
            out.append(line.rstrip())       # (input fields, rules: no words)
            continue
        lead = re.match(r'^[\s^{]*', line).group(0)
        key = next((t for t in tokens if t.startswith('~')), None)
        # as long as the original's words at most (the program keeps the texts in fixed room)
        room = len(TOKEN.sub('', line).strip()) - len(lead.strip())
        body = '%s %s %d' % (stem, section, n)
        if len(body) > room:
            body = '%s%d' % (section[:2], n)
        run = re.search(r'(?:~.){2,}', line)
        if run:
            # a key spelt out ("~s~p~a~c~e~ bar": the key is the character after the last '~', here
            # a space): the run kept whole and not last on the line, whose end the game trims
            tokens = [t for t in tokens if t not in TOKEN.findall(run.group(0))]
            avail = len(line.rstrip()) - len(lead) - len(run.group(0)) - 3
            if len(body) > avail:
                body = '%s%d' % (section[:2], n)
            body = body[:max(1, avail)] + ' (' + run.group(0) + ')'
        elif key:
            tokens = [t for t in tokens if t != key]
            body = key + body
            room += 2
        if not run:
            body = body[:max(1, room)]
        tokens = [t for t in tokens if t not in ('^',) or not lead]
        out.append(lead.replace('{', '') + placeholder(body, tokens))
    return '\n'.join(out).rstrip('\n') + '\n'


def main():
    game = sys.argv[1]
    dest = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '..', 'assets', 'text')
    os.makedirs(dest, exist_ok=True)
    files = {f.upper(): f for f in os.listdir(game)}
    for name in FILES:
        if name not in files:
            continue
        text = open(os.path.join(game, files[name]), encoding='latin-1').read()
        with open(os.path.join(dest, name), 'w', encoding='latin-1', newline='\r\n') as f:
            f.write('; reCol placeholder text (tools/placeholder_text.py): CC0, to be replaced by new texts.\n')
            f.write(convert(name, text))
        print('%s: %s' % (name, os.path.join(dest, name)))


if __name__ == '__main__':
    main()
