#!/usr/bin/env python3
"""unpack.py DISC.cue [GAMEDIR]: lay out the Destruction Derby CD (DOS, 1995).

It takes a whole image, CUE and BINs: the game checks that its CD has its 20
tracks and stops without them, so an ISO or a copy of the files can't run.
GAMEDIR/cd is the disc as it is (drive D:).
GAMEDIR/derby is what its installer puts in C:\\GAMES\\DERBY: the lines of the
disc's DD.FIL, each "psyunzip X.zip [\\DIR\\", unpacked here. GAMEDIR/disc.cue
and its BINs are the CD audio.

The disc's .ZIP files are not ZIPs but PSYUNZIP's: for each file a 17h-byte
header (name in 15 bytes, zero-ended with rubbish after it; packed size, u32;
a zero u32) and one PKWARE DCL stream. No unpacked size or checksum is stored,
so the check is that every stream ends with its end code on its last byte, and
the entries end with the file.
"""
import os
import re
import shutil
import struct
import sys

_PC = os.environ.get('PCRECOMP') or os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'pcrecomp')
sys.path.insert(0, os.path.join(_PC, 'tools', 'assets'))
from is3extract import explode                              # noqa: E402
from iso_peek import Reader, walk                           # noqa: E402

HEAD = 0x17


def psyunzip(data):
    """[(name, bytes)] of one PSYUNZIP archive; ValueError if anything doesn't add up."""
    p, out = 0, []
    while p < len(data):
        if p + HEAD > len(data):
            raise ValueError('%d bytes after the last entry' % (len(data) - p))
        name = data[p:p + 15].split(b'\0')[0].decode('ascii')
        size, zero = struct.unpack_from('<II', data, p + 15)
        body = data[p + HEAD:p + HEAD + size]
        if not re.fullmatch(r'[A-Z0-9_]{1,8}(\.[A-Z0-9_]{1,3})?', name) or zero or len(body) != size:
            raise ValueError('bad entry at %#x' % p)
        raw = explode(body)
        try:                                                # one byte less must not decode
            explode(body[:-1])
        except ValueError:
            pass
        else:
            raise ValueError('%s: the stream ends before its stored size' % name)
        out.append((name, raw))
        p += HEAD + size
    return out


class BinReader:
    """iso_peek's Reader on a raw BIN: 2352-byte sectors (mode 1, or mode 2 form 1) holding 2048 of data."""

    def __init__(self, path, mode):
        self.fh, self.head = open(path, 'rb'), 24 if 'MODE2' in mode else 16

    def read(self, off, size):
        first, last = off // 2048, (off + size + 2047) // 2048
        self.fh.seek(first * 2352)
        raw = self.fh.read((last - first) * 2352)
        data = b''.join(raw[i + self.head:i + self.head + 2048] for i in range(0, len(raw), 2352))
        return data[off - first * 2048:][:size]


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(data)


def main():
    src, game = sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else 'game'
    if not src.lower().endswith('.cue'):
        sys.exit('unpack: give the .cue of the whole CD: the game stops without its 20 tracks, and an .iso has only one')
    cue = open(src, encoding='utf-8', errors='replace').read()
    bins = [os.path.basename(b) for b in re.findall(r'FILE\s+"([^"]+)"', cue)]
    mode, tracks = re.search(r'TRACK\s+01\s+(\S+)', cue), len(re.findall(r'^\s*TRACK\s', cue, re.M))
    if not bins or not mode or tracks != 20:
        sys.exit('unpack: %s has %d tracks; the Destruction Derby CD has 20' % (src, tracks))
    first = os.path.join(os.path.dirname(src), bins[0])
    r = Reader(first) if '/2048' in mode[1] else BinReader(first, mode[1])
    read = {p.upper(): (lambda o=o, s=s: r.read(o, s)) for p, o, s in walk(r)}
    if 'DD.ZIP' not in read or 'DD.FIL' not in read:
        sys.exit('unpack: %s is not the Destruction Derby CD for DOS (no DD.ZIP and DD.FIL)' % src)
    for p, get in sorted(read.items()):
        parts = p.split('/')
        if '..' in parts or ':' in p or '\\' in p:
            continue
        put(os.path.join(game, 'cd', *parts), get())
    n, derby = 0, os.path.join(game, 'derby')
    for line in read['DD.FIL']().decode('ascii').splitlines():
        made = re.fullmatch(r'mkdir \[\\(\w+)\s*', line)
        if made:
            os.makedirs(os.path.join(derby, made[1].upper()), exist_ok=True)
        got = re.fullmatch(r'psyunzip (\w+\.zip) \[\\(?:(\w+)\\)?\s*', line)
        if got:
            for name, raw in psyunzip(read[got[1].upper()]()):
                put(os.path.join(derby, (got[2] or '').upper(), name), raw)
                n += 1
    print('%d files unpacked in %s' % (n, derby))

    for b in bins:                       # the music: linked where the disk allows, else copied
        a, to = os.path.join(os.path.dirname(src), b), os.path.join(game, b)
        if os.path.exists(to):
            continue
        try:
            os.link(a, to)
        except OSError:
            shutil.copyfile(a, to)
    put(os.path.join(game, 'disc.cue'), re.sub(r'(FILE\s+")[^"]*[\\/]', r'\1', cue).encode('utf-8'))
    print('CD audio: %d BIN files in %s' % (len(bins), game))


if __name__ == '__main__':
    main()
