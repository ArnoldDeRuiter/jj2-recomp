#!/usr/bin/env python3
"""Jazz Jackrabbit 2 in a page plays with a copy outside it, through scripts/serve.py. In containers that reach no network; about a minute.

Usage: test_network_browser.py PROGRAM WASM_BUILD GAME_DIR   the games' pictures and logs stay in the printed folder
  join: the page joins a battle by address    host: the page opens one    internet: the page finds one through the list server
"""
import os
import subprocess
import sys
import tempfile
import threading
import time

TESTS = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, TESTS)
import browser  # noqa: E402
import test_internet as internet  # noqa: E402

WAIT = 'gameloop started'
CONNECT, SERVE = '-connect 127.0.0.1', '-server -battle battle1.j2l'
# who: (in a page?, seconds after the start, the game's own arguments, script)
RUNS = {
    'join': {'host': (False, 0, SERVE, '45000:shot,50000:end'), 'guest': (True, 5, CONNECT, '15000:shot,17000:right*700,20000:end')},
    'host': {'host': (True, 0, SERVE, '45000:shot,50000:end'), 'guest': (False, 22, CONNECT, '12000:shot,14000:right*700,16000:end')},
    'internet': {'host': (False, 0, '', internet.HOST), 'guest': (True, 15, '', internet.GUEST)},
}


def copy(which, who):
    page, delay, args, script = RUNS[which][who]
    out = f'/out/{which}/{who}'
    os.makedirs(out + '/save')
    time.sleep(delay)
    where = '/jazz/out' if page else out
    words = ['--headless', '--realtime', '--save', where + '/save', '--shots', where, '--script', script] + (['--args', args] if args else [])
    if page:
        print(which, who, 'in a page:', browser.play('/wasm', '/game', out, words)[1] or 'done', flush=True)
        return
    with open(out + '/log', 'w', encoding='utf-8') as log:
        print(which, who, 'exit', subprocess.run(['/program', *words, '/game'], stdout=log, stderr=log, check=False).returncode, flush=True)


def inside(which):
    if which == 'internet':
        subprocess.Popen([sys.executable, '-u', TESTS + '/list_server.py'], stdout=open('/out/internet/list.log', 'w', encoding='utf-8'), stderr=subprocess.STDOUT)
    threads = [threading.Thread(target=copy, args=(which, who)) for who in RUNS[which]]
    for t in threads:
        t.start()
    for t in threads:
        t.join()


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--inside':
        inside(sys.argv[2])
        return
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    program, wasm, game = map(os.path.abspath, sys.argv[1:])
    out = tempfile.mkdtemp(prefix='network-browser-')
    names = [word for name in internet.LISTS for word in ('--add-host', name + ':127.0.0.1')]
    jobs = []
    for which in RUNS:
        os.mkdir(os.path.join(out, which))
        # The container borrows this machine's programs: Chrome, Python and the libraries.
        jobs.append(subprocess.Popen(
            ['docker', 'run', '--rm', '--network', 'none', *names, '--user', f'{os.getuid()}:{os.getgid()}', '-e', 'HOME=/tmp', '-e', 'SDL_AUDIODRIVER=dummy',
             '-e', 'CHROME_FLAGS=--no-sandbox --disable-dev-shm-usage', '-v', '/usr:/usr:ro', '-v', '/opt:/opt:ro', '-v', '/etc/alternatives:/etc/alternatives:ro',
             '-v', '/etc/fonts:/etc/fonts:ro', '-v', os.path.dirname(TESTS) + ':/repo:ro', '-v', program + ':/program:ro', '-v', wasm + ':/wasm:ro', '-v', game + ':/game:ro',
             '-v', out + ':/out', 'debian:bookworm-slim', 'bash', '-c',
             f'export LD_LIBRARY_PATH=$(ls -d /usr/lib/*-linux-gnu | head -1) PYTHONDONTWRITEBYTECODE=1; exec python3 /repo/tests/test_network_browser.py --inside {which}']))
    bad = sum(job.wait() != 0 for job in jobs)
    for which in RUNS:
        for who in RUNS[which]:
            try:
                with open(os.path.join(out, which, who, 'save', 'jazz2.log'), encoding='latin-1') as f:
                    log = f.read()
            except FileNotFoundError:
                log = ''
            fine = "'Battle Game' (BATTLE1.j2l)".lower() in log.lower() and WAIT in log
            print('ok  ' if fine else 'FAIL', which, who, 'in the battle' if fine else 'NOT in the battle')
            bad += not fine
    print('see', out)
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
