#!/usr/bin/env python3
"""Unpack the Windows games from a folder of zip files into games/. Usage: unpack.py PACK_DIR GAMES_DIR"""
import hashlib
import os
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def known():
    with open(os.path.join(ROOT, 'versions', 'windows-programs.tsv')) as f:
        rows = [line.rstrip('\n').split('\t') for line in f if not line.startswith('#')]
    return {(int(size), digest): (name, program, label) for digest, size, name, program, label in rows}


def unpack(archive, top, out):
    """Everything below the folder `top` of the archive; a half-done copy never gets the final name."""
    part = os.path.realpath(out + '.part')
    for item in archive.infolist():
        if item.is_dir() or not item.filename.startswith(top):
            continue
        to = os.path.realpath(os.path.join(part, item.filename[len(top):]))
        if not to.startswith(part + os.sep):
            sys.exit(f'unpack: {item.filename} points outside the archive')
        os.makedirs(os.path.dirname(to), exist_ok=True)
        with archive.open(item) as src, open(to, 'wb') as dst:
            while block := src.read(1 << 20):
                dst.write(block)
    os.rename(part, out)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    pack, games = sys.argv[1:]
    programs, found = known(), set()
    for name in sorted(os.listdir(pack)):
        if not name.lower().endswith('.zip'):
            continue
        with zipfile.ZipFile(os.path.join(pack, name)) as archive:
            for item in archive.infolist():
                if not any(size == item.file_size for size, _ in programs):
                    continue
                game = programs.get((item.file_size, hashlib.sha256(archive.read(item)).hexdigest()))
                if not game:
                    continue
                found.add(game[0])
                out = os.path.join(games, game[0])
                if os.path.exists(out):
                    print(f'kept     {out}')
                    continue
                unpack(archive, item.filename[:-len(os.path.basename(item.filename))], out)
                print(f'unpacked {out}: {game[2]}')
    for name, _, label in programs.values():
        if name not in found:
            print(f'missing  {name}: no zip in {pack} holds {label}')


if __name__ == '__main__':
    main()
