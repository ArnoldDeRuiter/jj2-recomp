#!/usr/bin/env python3
"""Compare a script played by the recompiled Windows game and by the original in Wine: every picture, and the sound."""
import os
import shutil
import subprocess
import sys
import tempfile

DATE, TIME = '1999-06-15', '12:00:00'

USAGE = '''usage: test_wine.py PROGRAM GAME_DIR SCRIPT_FILE
  PROGRAM is the build, named by its id in versions/windows-programs.tsv, or stand-in. Needs Docker; nothing leaves this machine.'''

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def script(path):
    with open(path, encoding='utf-8') as f:
        return ''.join(line.strip() for line in f if not line.startswith('#'))


def pictures(folder):
    return sorted(name for name in os.listdir(os.path.join(folder, 'shots')) if name.endswith('.ppm'))


def main():
    if len(sys.argv) != 4:
        sys.exit(USAGE)
    program, game, script_file = sys.argv[1:]
    with open(os.path.join(ROOT, 'versions', 'windows-programs.tsv'), encoding='utf-8') as f:
        exe = {line.split('\t')[2]: line.split('\t')[3] for line in f if not line.startswith('#')}.get(os.path.basename(program), 'stand-in.exe')
    work = tempfile.mkdtemp(prefix='wine-test-')
    ours, theirs = os.path.join(work, 'ours'), os.path.join(work, 'original')
    os.makedirs(os.path.join(ours, 'shots')), os.makedirs(os.path.join(ours, 'save'))
    run = subprocess.run([program, '--headless', '--save', os.path.join(ours, 'save'), '--shots', os.path.join(ours, 'shots'),
                          '--audio', os.path.join(ours, 'a.raw'), '--date', DATE, '--time', TIME, '--script', '@' + os.path.abspath(script_file), game])
    if run.returncode:
        sys.exit(f'the recompiled game stopped with {run.returncode}')
    run = subprocess.run([os.path.join(ROOT, 'tools', 'winetest', 'run.sh'), game, exe, theirs, script(script_file)],
                         env=dict(os.environ, DATE=DATE, TIME=TIME))
    if run.returncode:
        sys.exit(f'the original stopped with {run.returncode}; see {theirs}/wine.log')
    bad = 0
    mine, original = pictures(ours), pictures(theirs)
    if mine != original:
        print(f'pictures at other times: {len(mine)} here, {len(original)} in the original')
        bad += 1
    for name in mine:
        with open(os.path.join(ours, 'shots', name), 'rb') as a, open(os.path.join(theirs, 'shots', name), 'rb') as b:
            if os.path.exists(b.name) and a.read() != b.read():
                print(f'{name} differs')
                bad += 1
    with open(os.path.join(ours, 'a.raw'), 'rb') as a, open(os.path.join(theirs, 'a.raw'), 'rb') as b:
        x, y = a.read(), b.read()
    if x != y:
        first = next((i for i in range(min(len(x), len(y))) if x[i] != y[i]), min(len(x), len(y)))
        print(f'sound differs from byte {first} ({first / 88200:.2f} s at 22 kHz stereo); {len(x)} and {len(y)} bytes')
        bad += 1
    print(f'{len(mine)} pictures and {len(x)} bytes of sound compared: ' + ('all the same' if not bad else f'{bad} differences; both runs are in {work}'))
    if not bad:
        shutil.rmtree(work)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
