# Jazz Jackrabbit 2 recompile pipeline

Turns **your own copy** of Jazz Jackrabbit 2 (Windows, 1999) into C, and compiles that into a native program for Linux,
Raspberry Pi, Windows, macOS, LG webOS TVs, Switch and the browser. It is the original game code, not a remake.
Battery Check (1998), a game on the same engine, works the same way.

This repository holds only the tools and the runtime. There is no game data, no executable and no generated C in it.
It was split from [jj1-recomp](https://github.com/ArnoldDeRuiter/jj1-recomp), which does the same for the first game.

1. `scripts/decompile.sh` checks your copy against known checksums and lifts the program to C in `gen-ID/`.
2. `scripts/recompile.sh` compiles that with `runtime/`, which plays the part of Windows 98 on SDL2, through
   [pcrecomp](https://github.com/sp00nznet/pcrecomp)'s Windows layer.
3. The result reads graphics, levels and music from your copy while you play. Saves and settings go to a folder of its
   own, never into your copy.

## What you need

### Your own copy of the game

| Game | Program | Folder |
|---|---|---|
| Jazz Jackrabbit 2: The Secret Files 1.24 | `Jazz2_NonPlus.exe` | `games/jj2` |
| Jazz Jackrabbit 2: The Christmas Chronicles 1999, 1.24 | `Jazz2.exe` | `games/jj2-christmas` |
| Battery Check 1.00 (Dutch) | `Battery.exe` | `games/battery-check` |

Other versions are refused; run `scripts/decompile.sh` without arguments for the accepted checksums. JJ2+ is not
supported: it patches the running program. `make unpack PACK=DIR` takes the games out of zip files in `DIR`.

### Tools

| For | Install |
|---|---|
| Lifting | Bash, Git, Python 3.8 or later with `python3-venv`, and internet the first time: the pinned pcrecomp, and Capstone and pefile at the versions in `tools/requirements.txt`, which go into `work/venv` |
| Ubuntu, Debian, Raspberry Pi OS | `sudo apt install make cmake gcc git python3 python3-venv libsdl2-dev` |
| Any other target | Docker: the right compiler comes in a container |
| Tests | Docker (the original in Wine), Wine and Chrome for the other targets |

## Build and play

    git clone git@github.com:ArnoldDeRuiter/jj2-recomp.git && cd jj2-recomp
    make unpack PACK=/path/to/zips   # or put the folders in games/ yourself
    make jj2                         # lift once, build build-jj2/ubuntu/jj2 and play

| Command | Does |
|---|---|
| `make jj2`, `make jj2-christmas`, `make battery-check` | lift if needed, build for this machine and play |
| `make jj2 TARGET=raspberrypi` | build for another machine: `ubuntu raspberrypi windows webos wasm switch macos`; the package is in `build-jj2/TARGET/package/` |
| `make wine-test` | each game against its original running in Wine, picture by picture and the sound to the byte; about 5 minutes |
| `make network-test` | two copies of Jazz Jackrabbit 2 play each other, by address and through a list server; about 2 minutes |
| `make browser-network-test` | a copy in Chrome plays with one outside it; about a minute |
| `make targets` | every target; each one that runs here (Pi and TV under qemu, Windows under Wine, the browser in Chrome) must match Ubuntu; an hour or more |

| Target | Checked with |
|---|---|
| Ubuntu | the original in Wine: the same pictures, and the sound to the byte |
| Windows, browser | Ubuntu: byte for byte the same, in Wine and Chrome |
| Raspberry Pi, webOS | Ubuntu: byte for byte the same, in an emulator |
| macOS, Switch | builds |

A game controller works from the start: A jumps, X or the right trigger shoots, B or the left trigger runs, Y takes the
next weapon and Start pauses. A second controller can be chosen for another player under Controls.

Jazz Jackrabbit 2 plays over a network: Party Mode, Local Network TCP. `--args "-connect ADDRESS"` joins a game at an
address straight away, and `--args "-server -battle battle1.j2l"` hosts one. A host needs port 10052 open, TCP
and UDP. This is network code from 1998: play with people you trust, and do not leave a host open to the internet.

Internet Play asks a list server which games are open. The game knows three addresses of 1998, `list.jazzjackrabbit.com` first,
which still answered in December 2026. `tests/list_server.py ADDRESS` is a small list server for your own network. The
game asks yours first if `registry.txt` in its save folder has this line (for the Christmas Chronicles, the name of its own lines):

    HKEY_LOCAL_MACHINE\Software\Epic MegaGames\Jazz Jackrabbit 2 Special Edition\1.24\List Servers\000=sz:ADDRESS

In the browser all of this works too while the page comes from `scripts/serve.py`, which opens the connections for it.

**F8**, in Jazz Jackrabbit 2, opens a menu of levels, bosses, creatures and items that the game holds but does not lead you to:
[docs/menus.md](docs/menus.md).

F11 switches to full screen. The program takes `--headless`, `--script`, `--shots`, `--audio`, `--date` and `--time`
for tests: [docs/scripts.md](docs/scripts.md).

## Layout

- `runtime/`: the runtime, in front of pcrecomp's Windows layer
- `tools/lift.py`: the lift; `tools/winetest/`: the original in Wine on the same clock and script
- `scripts/`: lift, build, unpack, and a web server for the browser build
- `tests/`: the test scripts and the comparisons; `tests/stand-in/` is a small Windows program of our own that GitHub plays on every
  target, since no game goes there
- `docs/`: [menus](docs/menus.md), [decisions](docs/decisions.md), [census](docs/census.md), [tasks](docs/tasks.md)

## LG webOS TV

Copy your game to a USB stick as the folder `jazz/jj2`. Saves go to `jazz/saves/` on the stick, or to the TV if the stick can't be written to.

Remote: arrows, OK chooses, channel up jumps, channel down shoots, and Back and Home leave the game. A gamepad is much better.

The package needs a TV with a 64-bit ARM processor. For an older one, add `-DWEBOS_CPU=cortex-a9` to the `scripts/recompile.sh webos` command.

Your own icon and splash screen: [docs/webos-pictures.md](docs/webos-pictures.md).

### If the app doesn't see the stick

webOS runs each app in a closed-off folder of its own (a jail), `/var/palm/jail/org.jazzrecompiled.jj2`. A stick that was plugged in
after that folder was set up is empty for the app. When the app finds no game, it asks Homebrew Channel to link the stick into that folder, and
looks again. That needs a rooted TV. By hand, over SSH as root, with the app closed:

    for m in /tmp/usb/*/*; do mkdir -p "/var/palm/jail/org.jazzrecompiled.jj2$m" && mount --bind "$m" "/var/palm/jail/org.jazzrecompiled.jj2$m"; done

On a TV without root, restart the TV with the stick plugged in.

## Licence

MIT, see `LICENSE`. pcrecomp is MIT as well.
