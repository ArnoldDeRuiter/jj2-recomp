#!/usr/bin/env python3
"""One copy of Jazz Jackrabbit 2 hosts a battle and another joins it, in a container that reaches no network. About a minute.

Usage: test_network.py PROGRAM GAME_DIR
The guest is told only the address: the level's name can only have come from the host. Pictures stay in the printed folder.
"""
import os
import subprocess
import sys
import tempfile

BOTH = '''
play() { mkdir -p /out/$1/save; /program --headless --realtime --save /out/$1/save --shots /out/$1 --args "$2" --script "$3" /game >/out/$1/log 2>&1; }
export HOME=/tmp SDL_AUDIODRIVER=dummy LD_LIBRARY_PATH=$(ls -d /usr/lib/*-linux-gnu | head -1)
play host '-server -battle battle1.j2l' '20000:shot,30000:shot,32000:end' & sleep 8
play guest '-connect 127.0.0.1' '12000:shot,14000:right*700,16000:end' & wait'''


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    program, game = map(os.path.abspath, sys.argv[1:])
    out = tempfile.mkdtemp(prefix='network-test-')
    # The program is built for this machine, so the container borrows this machine's libraries.
    subprocess.run(['docker', 'run', '--rm', '--network', 'none', '--user', f'{os.getuid()}:{os.getgid()}', '-v', '/usr:/usr:ro', '-v', program + ':/program:ro',
                    '-v', game + ':/game:ro', '-v', out + ':/out', 'debian:bookworm-slim', 'bash', '-c', BOTH], check=True)
    bad = 0
    for who in 'host', 'guest':
        with open(os.path.join(out, who, 'save', 'jazz2.log'), encoding='latin-1') as f:
            log = f.read()
        fine = "'Battle Game' (BATTLE1.j2l)" in log and 'gameloop started' in log
        print(f'{who}: ' + ('in the battle' if fine else 'NOT in the battle'))
        bad += not fine
    print('see', out)
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
