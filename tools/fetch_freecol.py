#!/usr/bin/env python3
"""FreeCol's music, sounds and map of America for the standalone build: fetch_freecol.py [--out DIR] [--cache DIR]
[--update COMMIT] [--manifest FILE]

Downloads the files tools/freecol_assets.txt lists from FreeCol's repository at its pinned commit
(raw.githubusercontent.com), checks each against its SHA-256 (any mismatch fails: nothing is
written), and writes the layer reCol reads (docs/ASSETS.md) to build/freecol/:

  sound/music/*.ogg, sound/effects/*.ogg   the files, under the manifest's names
  sound/music.txt, sound/effects.txt       the game's music and effect numbers -> files
  CREDITS.txt                              authors, licences, the source at the commit, what was done
  COPYING-GPL-2.0.txt, licences/           the GPL v2 (FreeCol's LICENSE) and FreeCol's notices

  map/AMER2.MP, text/TRIBE.TXT            the map of America (tools/freecol_map.py), its villages
  originals/                               FreeCol's map as it is (the converted file's source)

The music and sounds are used as FreeCol has them (Ogg Vorbis, which reCol decodes): each is its
own original, byte for byte (CREDITS.txt gives its checksum and FreeCol path). The map is
converted from FreeCol's map (a saved game) into the game's AMER2.MP.
Downloads are kept in the cache (build/freecol-cache, by checksum), so a second run fetches
nothing. --update COMMIT fetches every listed file at another commit and rewrites the manifest's
commit and checksums (a file missing there fails); check the licences again after (the notices'
checksums change when FreeCol changes them).

FreeCol's files are never committed to reCol: build/ is git-ignored."""
import argparse
import hashlib
import os
import re
import shutil
import sys
import tempfile
import urllib.request

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
MANIFEST = os.path.join(REPO, 'tools', 'freecol_assets.txt')
RAW = 'https://raw.githubusercontent.com/FreeCol/freecol/%s/%s'
TREE = 'https://github.com/FreeCol/freecol/tree/%s'
LICENCES = {
    'CC-BY-4.0': 'Creative Commons Attribution 4.0 International, https://creativecommons.org/licenses/by/4.0/',
    'GPL-2.0-only': 'GNU General Public License version 2 (COPYING-GPL-2.0.txt)',
}


class Manifest:
    def __init__(self, path):
        self.path = path
        self.lines = open(path, encoding='utf-8').read().splitlines()
        self.commit = None
        self.evidence, self.files, self.music, self.effects = [], [], [], []
        for number, line in enumerate(self.lines):
            words = line.split('#', 1)[0].split()
            if not words:
                continue
            kind = words[0]
            where = '%s:%d' % (path, number + 1)
            if kind == 'commit' and len(words) == 2:
                if not re.fullmatch(r'[0-9a-f]{40}', words[1]):
                    sys.exit('%s: the commit must be a full SHA-1, not a branch' % where)
                self.commit = words[1]
            elif kind == 'evidence' and len(words) == 4:
                self.evidence.append(dict(line=number, path=words[1], sha=words[2], dest=words[3]))
            elif kind == 'file' and len(words) >= 6:
                if words[3] not in LICENCES:
                    sys.exit('%s: unknown licence %s' % (where, words[3]))
                self.files.append(dict(line=number, path=words[1], sha=words[2], licence=words[3], dest=words[4],
                                       author=' '.join(words[5:])))
            elif kind in ('music', 'effect') and len(words) in (3, 4):
                int(words[1], 16)
                (self.music if kind == 'music' else self.effects).append(words[1:])
            else:
                sys.exit('%s: cannot read "%s"' % (where, line))
        if not self.commit:
            sys.exit('%s: no commit line' % path)
        names = {os.path.basename(f['dest']) for f in self.files}
        for kind, entries in (('music', self.music), ('effect', self.effects)):
            for entry in entries:
                if entry[1] not in names:
                    sys.exit('%s: %s %s plays %s, which no file line gives' % (path, kind, entry[0], entry[1]))

    def entries(self):
        return self.evidence + self.files

    def rewrite(self, commit, checksums):
        out = []
        for number, line in enumerate(self.lines):
            words = line.split()
            if words[:1] == ['commit']:
                line = 'commit ' + commit
            for entry in self.entries():
                if entry['line'] == number:
                    words[2] = checksums[entry['path']]
                    line = ' '.join(words)
            out.append(line)
        open(self.path, 'w', encoding='utf-8').write('\n'.join(out) + '\n')


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def download(commit, path):
    url = RAW % (commit, path)
    request = urllib.request.Request(url, headers={'User-Agent': 'recol-fetch-freecol'})
    for attempt in range(3):
        try:
            with urllib.request.urlopen(request, timeout=120) as response:
                return response.read()
        except OSError as e:
            error = e
    sys.exit('cannot download %s: %s' % (url, error))


def fetch(entry, commit, cache, verify=True):
    """The file's bytes: from the cache (by checksum) or downloaded; checked against the manifest."""
    cached = os.path.join(cache, entry['sha']) if re.fullmatch(r'[0-9a-f]{64}', entry['sha']) else None
    if verify and cached and os.path.exists(cached):
        data = open(cached, 'rb').read()
        if sha256(data) == entry['sha']:
            return data, False
    data = download(commit, entry['path'])
    if verify and sha256(data) != entry['sha']:
        sys.exit('checksum mismatch: %s at %s is %s, the manifest says %s' %
                 (entry['path'], commit, sha256(data), entry['sha']))
    os.makedirs(cache, exist_ok=True)
    with open(os.path.join(cache, sha256(data)), 'wb') as f:
        f.write(data)
    return data, True


def credits_text(manifest, sizes):
    commit = manifest.commit
    lines = [
        "FreeCol's music and sounds for reCol",
        '=' * 36,
        '',
        "These files are FreeCol's (https://github.com/FreeCol/freecol), taken from its repository at",
        'commit %s:' % commit,
        '  ' + TREE % commit,
        "They are not part of reCol: reCol's build downloads them (make freecol-assets,",
        'tools/fetch_freecol.py, from the list tools/freecol_assets.txt) and ships them in this folder,',
        'next to the program, which plays them when there is no Colonization to play its own music.',
        '',
        'Licences. FreeCol\'s README.md: "The source code is licensed under the GPL v2. Most of the',
        'content, like artwork, music and sound effects, are also licensed under GPL v2. Some of the',
        'content is licensed using CC BY 4.0. Please refer to the README file in the same directory as',
        'the included content for more details." (licences/FreeCol-README.md). The music of',
        'data/default/resources/music/default/ is CC BY 4.0, by the authors its README names',
        '(licences/music-default-README.md); the other files are GPL v2 (COPYING-GPL-2.0.txt, FreeCol\'s',
        'LICENSE).',
        '',
        'Changes. The music and sounds: none. Each is FreeCol\'s, byte for byte (its SHA-256 below),',
        'only renamed and put in another folder: they are their own originals (for the GPL v2 files,',
        'their source in the form FreeCol distributes them). sound/music.txt and sound/effects.txt,',
        'written by reCol\'s tool, say which of the game\'s pieces of music and sound effects each one',
        'plays. The map: FreeCol\'s map of America converted by reCol\'s tools/freecol_map.py into the',
        'game\'s format (map/AMER2.MP: resampled to 58 x 72 tiles, FreeCol\'s terrain types, hills,',
        'mountains, rivers, lakes and high seas carried over) with the native villages\' sites for it',
        '(text/TRIBE.TXT); FreeCol\'s file, unconverted, is in originals/ (its source).',
        '',
        'Files',
        '-----',
    ]
    for f in manifest.files:
        lines += [
            '',
            f['dest'],
            '  title:    ' + os.path.splitext(os.path.basename(f['path']))[0],
            '  author:   ' + f['author'],
            '  licence:  ' + LICENCES[f['licence']],
            '  source:   ' + RAW % (commit, f['path']),
            '  sha-256:  %s (%d bytes)' % (f['sha'], sizes[f['path']]),
        ]
        if converted(f):
            lines += ['  original: originals/' + f['path'], '  also:     text/TRIBE.TXT (made from it)']
    lines += ['', 'Notices copied from FreeCol', '---------------------------', '']
    for e in manifest.evidence:
        lines.append('%s: %s' % (e['dest'], RAW % (commit, e['path'])))
    return '\n'.join(lines) + '\n'


def converted(entry):
    """Whether a file is converted (FreeCol's map into the game's AMER2.MP), not copied."""
    return entry.get('dest', '').upper().endswith('.MP')


def table(entries, kind):
    lines = ['# The game\'s %s numbers (hexadecimal) and the files they play: written by' % kind,
             '# tools/fetch_freecol.py from tools/freecol_assets.txt (docs/ASSETS.md). NN FILE [loop]']
    for entry in entries:
        lines.append(' '.join(entry))
    return '\n'.join(lines) + '\n'


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--out', default=os.path.join(REPO, 'build', 'freecol'))
    ap.add_argument('--cache', default=os.environ.get('RECOL_FREECOL_CACHE', os.path.join(REPO, 'build', 'freecol-cache')))
    ap.add_argument('--manifest', default=MANIFEST)
    ap.add_argument('--update', metavar='COMMIT', help='move the manifest to this FreeCol commit (full SHA-1)')
    a = ap.parse_args()
    manifest = Manifest(a.manifest)

    if a.update:
        if not re.fullmatch(r'[0-9a-f]{40}', a.update):
            sys.exit('--update takes a full commit SHA-1 (not a branch)')
        checksums = {}
        for entry in manifest.entries():
            data, _ = fetch(entry, a.update, a.cache, verify=False)
            checksums[entry['path']] = sha256(data)
            changed = '' if checksums[entry['path']] == entry['sha'] else '  (changed)'
            print('%s %s%s' % (checksums[entry['path']], entry['path'], changed))
        manifest.rewrite(a.update, checksums)
        print('%s: commit %s, %d checksums. Check the licences again (licences/ in the output).' %
              (os.path.relpath(a.manifest), a.update, len(checksums)))
        manifest = Manifest(a.manifest)

    contents, sizes, fetched = {}, {}, 0
    for entry in manifest.entries():
        data, downloaded = fetch(entry, manifest.commit, a.cache)
        sizes[entry['path']] = len(data)
        if converted(entry):
            # FreeCol's map: the game's map and the villages' sites, and the original as it is
            import freecol_map
            terrain = freecol_map.convert(data)
            contents[entry['dest']] = freecol_map.map_file(terrain)
            contents['text/TRIBE.TXT'] = freecol_map.tribe_text(terrain).encode()
            contents['originals/' + entry['path']] = data
        else:
            contents[entry['dest']] = data
        fetched += downloaded

    # everything checked: the folder written anew (next to it, then moved into place)
    parent = os.path.dirname(os.path.abspath(a.out))
    os.makedirs(parent, exist_ok=True)
    work = tempfile.mkdtemp(prefix='.freecol-', dir=parent)
    try:
        for dest, data in contents.items():
            path = os.path.join(work, dest)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'wb') as f:
                f.write(data)
        open(os.path.join(work, 'sound', 'music.txt'), 'w').write(table(manifest.music, 'music'))
        open(os.path.join(work, 'sound', 'effects.txt'), 'w').write(table(manifest.effects, 'sound effect'))
        open(os.path.join(work, 'CREDITS.txt'), 'w', encoding='utf-8').write(credits_text(manifest, sizes))
        if os.path.exists(a.out):
            shutil.rmtree(a.out)
        os.chmod(work, 0o755)    # (mkdtemp makes it private)
        os.rename(work, a.out)
    except BaseException:
        shutil.rmtree(work, ignore_errors=True)
        raise
    total = sum(len(d) for d in contents.values())
    print('%s: %d files from FreeCol %s (%.1f MB; %d downloaded, %d from the cache)' %
          (os.path.relpath(a.out), len(contents), manifest.commit[:10], total / 1e6, fetched, len(contents) - fetched))


if __name__ == '__main__':
    main()
