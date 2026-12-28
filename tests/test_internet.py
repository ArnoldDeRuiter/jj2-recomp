#!/usr/bin/env python3
"""Internet Play of Jazz Jackrabbit 2 through the menus: one copy opens a battle, the list server lists it, another finds it there and joins.

Usage: test_internet.py PROGRAM GAME_DIR   about a minute, in a container that reaches no network; pictures stay in the printed folder
The names of the list servers of 1998 lead to tests/list_server.py there, so the games run as they are.
"""
import os
import subprocess
import sys
import tempfile

TESTS = os.path.dirname(os.path.abspath(__file__))
LISTS = 'list.jazzjackrabbit.com', 'mail.godgames.com', 'jazz.logicware.com'
BOTH = '''
play() { mkdir -p /out/$1/save; /program --headless --realtime --save /out/$1/save --shots /out/$1 --script "$2" /game >/out/$1/log 2>&1; }
export HOME=/tmp SDL_AUDIODRIVER=dummy LD_LIBRARY_PATH=$(ls -d /usr/lib/*-linux-gnu | head -1)
python3 -I -u /tests/list_server.py >/out/list.log 2>&1 &
play host "$HOST" & host=$!
sleep 17
play guest "$GUEST"
wait $host'''


def keys(start, step, names):
    return ','.join(f'{start + i * step}:{name}' for i, name in enumerate(names.split()))


INTRO = keys(1000, 1200, 'esc esc esc esc esc esc esc esc') + ','                # past the films; in the menu Esc goes to Quit
MENU = 'up up up up enter down enter down enter '                                          # New Game, Party Mode, Internet Play
PLAYER = ' enter enter y n p enter enter enter enter down enter enter'         # one player here, called ynp, and start
HOST = INTRO + keys(11000, 600, MENU + 'down enter up enter y p enter down down enter' + PLAYER) + ',55000:shot,56000:end'
GUEST = INTRO + keys(11000, 600, MENU + 'enter' + PLAYER) + ',28000:shot,29000:enter,35000:shot,36000:end'


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    program, game = map(os.path.abspath, sys.argv[1:])
    out = tempfile.mkdtemp(prefix='internet-test-')
    names = [word for name in LISTS for word in ('--add-host', name + ':127.0.0.1')]
    # The program is built for this machine, so the container borrows this machine's libraries, and its Python.
    subprocess.run(['docker', 'run', '--rm', '--network', 'none', *names, '--user', f'{os.getuid()}:{os.getgid()}', '-e', 'HOST=' + HOST, '-e', 'GUEST=' + GUEST,
                    '-v', '/usr:/usr:ro', '-v', program + ':/program:ro', '-v', game + ':/game:ro', '-v', TESTS + ':/tests:ro', '-v', out + ':/out',
                    'debian:bookworm-slim', 'bash', '-c', BOTH], check=True)

    def read(*path):
        with open(os.path.join(out, *path), encoding='latin-1') as f:
            return f.read()
    lists, host, guest = read('list.log'), read('host', 'save', 'jazz2.log'), read('guest', 'save', 'jazz2.log')
    checks = {'the host is listed': 'listed: 127.0.0.1:10052 "yp" 1/32' in lists, 'the guest is told of it': 'of 1 games' in lists,
              'the guest is in the battle': "'Battle Game' (battle1.j2l)" in guest.replace('BATTLE1', 'battle1') and 'gameloop started' in guest,
              'the list hears of two players': 'now has 2 players' in lists, 'the host is in the battle': 'gameloop started' in host}
    for what, fine in checks.items():
        print('ok  ' if fine else 'FAIL', what)
    print('see', out)
    sys.exit(not all(checks.values()))


if __name__ == '__main__':
    main()
