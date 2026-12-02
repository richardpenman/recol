#!/usr/bin/env python3
"""FreeCol's files for the browser: freecol_web.py [--src build/freecol] [--pack build/freecol-web]
[--served build/web-standalone/freecol] [--cache DIR] [--copy]

The browser version loads FreeCol's files (tools/fetch_freecol.py: build/freecol) as a data file
of its own (make web-freecol: freecol.data), which the page loads before the game starts. The
music is most of them (19 pieces, about 90 MB), so it is left out of that file and fetched over
HTTP when the game first plays a piece (src/platform/sdl_platform.c: plat_file_fetch), and made
smaller first:

  --pack DIR     what freecol.data holds: everything but the music's files (the effects, the map,
                 the tables, the credits and licences), and sound/music/remote.txt, the index of the
                 pieces to fetch ("FILE BYTES" lines)
  --served DIR   next to the page (build/web-standalone/freecol): sound/music/FILE, the pieces
                 converted, with CREDITS.txt, COPYING-GPL-2.0.txt and licences/ alongside, and
                 originals/sound/music/ the GPL v2 pieces as FreeCol has them (their source)

Each piece is converted to what the game plays anyway (src/platform/sound_files.c mixes every
file to mono and plays it at 22,050 Hz): Ogg Vorbis (the only compressed format its decoder,
stb_vorbis, reads), mono, 22,050 Hz (band-limited resampling), Vorbis quality QUALITY (about
40-50 kbit/s). CREDITS.txt (in both) says so, file by file. Needs the Python modules soundfile
(libsndfile, with its Vorbis encoder) and numpy; without them (or with --copy) the pieces are
served as they are, still fetched when played. Conversions are kept in the cache by the
original's checksum. Never committed: build/ is git-ignored."""
import argparse
import hashlib
import os
import shutil
import sys
import tempfile

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
RATE = 22050                 # src/dos/sound.c's OUT_RATE: what the game's mixer plays
QUALITY = 0.3                # Vorbis quality (-0.1 to 1)
FORMAT = 'ogg-vorbis-mono-%d-q%.2f-v1' % (RATE, QUALITY)
GPL_NOTE = 'GNU General Public License version 2'


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def convert(data):
    """An Ogg Vorbis file's bytes, converted: mono, RATE Hz, Vorbis quality QUALITY."""
    import io

    import numpy as np
    import soundfile as sf
    samples, rate = sf.read(io.BytesIO(data), dtype='float64', always_2d=True)
    mono = samples.mean(axis=1)                       # (as src/platform/sound_files.c mixes)
    if rate != RATE:
        # band-limited: the spectrum cut at the new rate's half (a whole piece is a few million
        # samples: one transform), padded against the ends' wrapping round
        n = len(mono)
        pad = rate // 10
        x = np.concatenate([np.zeros(pad), mono, np.zeros(pad)])
        out_n = int(round(len(x) * RATE / rate))
        spectrum = np.fft.rfft(x)[:out_n // 2 + 1]
        y = np.fft.irfft(spectrum, out_n) * (out_n / len(x))
        cut = int(round(pad * RATE / rate))
        mono = y[cut:cut + int(round(n * RATE / rate))]
    peak = np.abs(mono).max() if len(mono) else 0
    if peak > 1:
        mono = mono / peak
    out = io.BytesIO()
    # libsndfile's compression level for Vorbis is 1 - quality; written a block at a time (a whole
    # piece at once crashes libsndfile's Vorbis encoder)
    with sf.SoundFile(out, 'w', RATE, 1, format='OGG', subtype='VORBIS', compression_level=1 - QUALITY) as f:
        for at in range(0, len(mono), 4096):
            f.write(mono[at:at + 4096])
    return out.getvalue()


def converted(original, cache, copy):
    """The piece as served: converted (from the cache when done before), or as it is."""
    if copy:
        return original
    path = os.path.join(cache, '%s-%s.ogg' % (sha256(original), FORMAT))
    if os.path.exists(path):
        return open(path, 'rb').read()
    data = convert(original)
    os.makedirs(cache, exist_ok=True)
    with open(path + '.tmp', 'wb') as f:
        f.write(data)
    os.replace(path + '.tmp', path)
    return data


def music_licences(credits):
    """Each music file's licence line in CREDITS.txt (fetch_freecol.py's), by its name."""
    licences, name = {}, None
    for line in credits.splitlines():
        if line.startswith('sound/music/'):
            name = os.path.basename(line.strip())
        elif name and line.strip().startswith('licence:'):
            licences[name] = line.split(':', 1)[1].strip()
            name = None
    return licences


def credits_note(pieces, copy):
    lines = ['', 'In the browser', '--------------', '']
    if copy:
        lines += ['The browser version fetches each piece of music from next to the page when the game first plays',
                  'it (freecol/sound/music/); the files are the ones above, unchanged.']
        return '\n'.join(lines) + '\n'
    lines += [
        'The browser version fetches each piece of music from next to the page when the game first plays',
        'it (freecol/sound/music/). Those files are converted copies, not the originals above: reCol\'s',
        'tools/freecol_web.py mixed each to mono, resampled it to %d Hz and encoded it again as Ogg' % RATE,
        'Vorbis (quality %.1f), which is what reCol plays anyway (it mixes every file to mono at %d Hz),' % (QUALITY, RATE),
        'in less space. Nothing else was changed. The originals are the files above (their sources, at',
        'their URLs); the GPL v2 pieces\' originals are also next to the page, in',
        'freecol/originals/sound/music/. The sound effects, the map and the rest are as above.',
        '',
    ]
    for name, original, data in pieces:
        lines.append('sound/music/%s: converted from the original (sha-256 %s, %d bytes): sha-256 %s, %d bytes'
                     % (name, sha256(original), len(original), sha256(data), len(data)))
    return '\n'.join(lines) + '\n'


def write_tree(out, files):
    """The folder written anew (next to it, then moved into place)."""
    parent = os.path.dirname(os.path.abspath(out))
    os.makedirs(parent, exist_ok=True)
    work = tempfile.mkdtemp(prefix='.freecol-web-', dir=parent)
    try:
        for dest, data in files.items():
            path = os.path.join(work, dest)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, 'wb') as f:
                f.write(data)
        os.chmod(work, 0o755)
        if os.path.exists(out):
            shutil.rmtree(out)
        os.rename(work, out)
    except BaseException:
        shutil.rmtree(work, ignore_errors=True)
        raise


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--src', default=os.path.join(REPO, 'build', 'freecol'))
    ap.add_argument('--pack', default=os.path.join(REPO, 'build', 'freecol-web'))
    ap.add_argument('--served', default=os.path.join(REPO, 'build', 'web-standalone', 'freecol'))
    ap.add_argument('--cache', default=os.path.join(REPO, 'build', 'freecol-web-cache'))
    ap.add_argument('--copy', action='store_true', help='serve the pieces as they are (no conversion)')
    a = ap.parse_args()
    copy = a.copy
    if not copy:
        try:
            import numpy  # noqa: F401
            import soundfile  # noqa: F401
        except ImportError as e:
            print('freecol_web.py: WARNING: %s: the music is served unconverted (about 90 MB, fetched piece by '
                  'piece); for the smaller copies: pip install soundfile numpy' % e, file=sys.stderr)
            copy = True

    everything = {}
    for top, _, names in os.walk(a.src):
        for name in names:
            path = os.path.join(top, name)
            everything[os.path.relpath(path, a.src).replace(os.sep, '/')] = open(path, 'rb').read()
    if 'CREDITS.txt' not in everything:
        sys.exit('%s: no CREDITS.txt (make freecol-assets first)' % a.src)
    music = sorted(n for n in everything if n.startswith('sound/music/') and n.endswith('.ogg'))
    credits = everything['CREDITS.txt'].decode('utf-8')
    licences = music_licences(credits)

    pieces = []
    for n in music:
        original = everything[n]
        pieces.append((os.path.basename(n), original, converted(original, a.cache, copy)))
    credits += credits_note(pieces, copy)

    pack = {n: d for n, d in everything.items() if n not in music}
    pack['CREDITS.txt'] = credits.encode('utf-8')
    pack['sound/music/remote.txt'] = (
        '# The pieces fetched from next to the page when first played (tools/freecol_web.py). FILE BYTES\n' +
        ''.join('%s %d\n' % (name, len(data)) for name, _, data in pieces)).encode()
    served = {'sound/music/' + name: data for name, _, data in pieces}
    for n, d in pack.items():
        if n == 'CREDITS.txt' or n == 'COPYING-GPL-2.0.txt' or n.startswith('licences/'):
            served[n] = d
    if not copy:
        for name, original, _ in pieces:
            if GPL_NOTE in licences.get(name, ''):
                served['originals/sound/music/' + name] = original
    write_tree(a.pack, pack)
    write_tree(a.served, served)
    before = sum(len(o) for _, o, _ in pieces)
    after = sum(len(d) for _, _, d in pieces)
    print('%s: %d files (%.1f MB) for freecol.data; %s: %d pieces of music (%.1f MB, %s %.1f MB)' %
          (os.path.relpath(a.pack), len(pack), sum(map(len, pack.values())) / 1e6, os.path.relpath(a.served),
           len(pieces), after / 1e6, 'as they are:' if copy else 'converted from', before / 1e6))


if __name__ == '__main__':
    main()
