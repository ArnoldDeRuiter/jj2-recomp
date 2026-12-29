#!/usr/bin/env python3
"""Every target has to play a game's test script with the same pictures and sound as Ubuntu, down to the byte.

Usage: test_targets.py ID GAME_DIR [target ...]   builds in build-ID/TARGET, script tests/ID.txt; ID+NAME plays tests/ID-NAME.txt
Without build-ID/ubuntu, the pictures already in work/targets-ID/ubuntu are the reference.
Emulators: qemu in the build container, Wine, and Chrome for wasm.
"""
import filecmp
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tests'))
DATE, TIME = '1999-06-15', '12:00:00'
ARMEL = '/opt/armel/lib/arm-linux-gnueabi:/opt/armel/usr/lib/arm-linux-gnueabi:/opt/webos/arm-webos-linux-gnueabi/sysroot/usr/lib'
QEMU = {'raspberrypi': ['qemu-aarch64'], 'webos': ['qemu-arm', '-L', '/opt/armel', '-E', 'LD_LIBRARY_PATH=' + ARMEL]}
TARGETS = ['raspberrypi', 'windows', 'webos', 'wasm', 'switch', 'macos']


def arguments(script, out, sep='/'):
    return ['--headless', '--save', out + sep + 'save', '--shots', out, '--audio', out + sep + 'audio.raw', '--date', DATE, '--time', TIME,
            '--script', script]


def command(program, builds, target, game, script, out, work):
    """The command that plays the script on this machine, its environment, or why it cannot."""
    build = os.path.join(builds, target)
    if not os.path.isdir(build):                         # Docker would make an empty one, owned by root
        return None, 'is not built'
    if target in QEMU and os.uname().machine != 'aarch64':
        user = f'{os.getuid()}:{os.getgid()}'
        return ['docker', 'run', '--rm', '--network', 'none', '--user', user, '-v', f'{build}:/build:ro', '-v', f'{game}:/game:ro', '-v', f'{out}:/work',
                'jazz-build-' + target, *QEMU[target], '/build/' + program, *arguments(script, '/work'), '/game'], None
    if target == 'windows' and os.name != 'nt':
        if not shutil.which('wine'):
            return None, 'needs Wine'
        env = dict(os.environ, WINEPREFIX=os.path.join(work, 'wine'), WINEDEBUG='-all', WINEDLLOVERRIDES='mscoree,mshtml=;winedbg.exe=d')
        return ['wine', os.path.join(build, program + '.exe'), *arguments(script, 'Z:' + out), 'Z:' + game], env
    if target == 'macos' and sys.platform != 'darwin':
        return None, 'needs a Mac'
    if target == 'switch':
        return None, 'needs a Switch'
    return [os.path.join(build, program + ('.exe' if target == 'windows' else '')), *arguments(script, out), game], None


def play(program, builds, target, game, script, work):
    """Returns the folder with what the target drew and played, or the reason there is none."""
    out = os.path.join(work, target)
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(os.path.join(out, 'save'))
    if target == 'wasm':
        import browser
        return browser.play(os.path.join(builds, 'wasm'), game, out, arguments(script, '/jazz/out'))
    run, env = command(program, builds, target, game, script, out, work)
    if run is None:
        return None, env
    with open(os.path.join(out, 'log'), 'w', encoding='utf-8') as log:
        code = subprocess.run(run, env=env, stdout=log, stderr=log, stdin=subprocess.DEVNULL, check=False).returncode
    return (out, None) if code == 0 else (None, f'stopped with {code}, see {out}/log')


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    program, name, game = sys.argv[1].split('+')[0], sys.argv[1].replace('+', '-'), os.path.abspath(sys.argv[2])
    builds, work = os.path.join(ROOT, 'build-' + program), os.path.join(ROOT, 'work', 'targets-' + name)
    with open(os.path.join(ROOT, 'tests', name + '.txt'), encoding='utf-8') as f:
        script = ''.join(line.strip() for line in f if not line.startswith('#'))
    targets = [t for t in sys.argv[3:] or TARGETS if t != 'ubuntu']
    if os.path.isdir(os.path.join(builds, 'ubuntu')):
        reference, why = play(program, builds, 'ubuntu', game, script, work)
    else:                                                # on GitHub another machine played it
        reference, why = os.path.join(work, 'ubuntu'), None
    if not reference:
        sys.exit(f'FAIL ubuntu       {why}')
    files = sorted(n for n in os.listdir(reference) if n.endswith(('.ppm', '.raw')))
    print(f'ok   ubuntu       {len(files) - 1} pictures and the sound: the reference', flush=True)
    bad = 0
    for target in targets:
        out, why = play(program, builds, target, game, script, work)
        if not out:
            needs = why.startswith('needs')
            bad |= not needs
            print(f'{"skip" if needs else "FAIL"} {target:<12} {why}', flush=True)
            continue
        got = sorted(n for n in os.listdir(out) if n.endswith(('.ppm', '.raw')))
        _, wrong, missing = filecmp.cmpfiles(reference, out, files, shallow=False)
        extra = sorted(set(got) - set(files))
        good = not (wrong or missing or extra)
        bad |= not good
        print(f'{"ok  " if good else "FAIL"} {target:<12} ' + ('the same as ubuntu' if good else
              f'{len(wrong)} differ, {len(missing)} missing, {len(extra)} extra; first: {min(wrong + missing + extra)}'), flush=True)
    sys.exit(bad)


if __name__ == '__main__':
    main()
