#!/usr/bin/env bash
# Run an original 32-bit game in Wine on the clock of a scripted run. Usage: [DATE=YYYY-MM-DD TIME=HH:MM:SS] run.sh GAME_DIR PROGRAM OUT_DIR SCRIPT
set -euo pipefail
[ $# -eq 4 ] || { sed -n 2p "$0"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
game=$(cd "$1" && pwd); mkdir -p "$3/shots"; out=$(cd "$3" && pwd)
docker image inspect jazz-winetest >/dev/null 2>&1 || docker build -t jazz-winetest - <"$here/Dockerfile"
# The game runs on a copy inside the container, and what it writes comes back in OUT_DIR/saved.
docker run --rm --init --network none -v "$here/../..:/repo:ro" -v "$game:/ro:ro" -v "$out:/out" -e WINETEST_SCRIPT="$4" -e WINETEST_DATE="${DATE:-1999-06-15}" -e WINETEST_TIME="${TIME:-12:00:00}" -e PROGRAM="$2" \
  -e LIMIT="${LIMIT:-300}" -e OWNER="$(id -u):$(id -g)" jazz-winetest bash -c '
    cp -r /ro /game; chmod -R u+w /game; mkdir /build; cp /repo/runtime/{time.c,script.c,pad.c,pad.h} /repo/tools/winetest/{hooks.c,machine.h} /build
    i686-w64-mingw32-gcc -shared -O2 -Wl,--kill-at -static-libgcc -Wall -Werror -D_WINMM_ "-DPROGRAM_FILE=\"$PROGRAM\"" -o /game/winmm.dll /build/*.c -Wl,-Bstatic -lwinpthread -Wl,-Bdynamic -lole32 -luuid -lgdi32 || exit 1
    export WINEDEBUG="${WINEDEBUG:--all}" WINEPREFIX=/prefix WINEARCH=win32 DISPLAY=:9
    Xvfb :9 -screen 0 640x480x24 >/dev/null 2>&1 & sleep 1
    wineboot -i >/out/wine.log 2>&1
    wine reg add "HKCU\\Software\\Wine\\Direct3D" /v renderer /d no3d /f >>/out/wine.log 2>&1
    # A virtual desktop offers the 8-bit modes of a PC of the time; a bare X server offers only its own.
    wine reg add "HKCU\\Software\\Wine\\Explorer" /v Desktop /d Default /f >>/out/wine.log 2>&1
    wine reg add "HKCU\\Software\\Wine\\Explorer\\Desktops" /v Default /d 640x480 /f >>/out/wine.log 2>&1; wineserver -w
    touch /tmp/start; sleep 0.1; cd /game; rc=0
    WINETEST_OUT=Z:/out WINEDLLOVERRIDES="winmm=n;mscoree,mshtml=" timeout "$LIMIT" wine "$PROGRAM" >>/out/wine.log 2>&1 || rc=$?
    mkdir -p /out/saved; find /game -type f -newer /tmp/start -exec cp {} /out/saved/ \;
    chown -R "$OWNER" /out; exit $rc'
