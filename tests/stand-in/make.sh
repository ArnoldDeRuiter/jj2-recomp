#!/usr/bin/env bash
# Usage: make.sh. Compiles the stand-in into work/stand-in/ and lifts it into gen-stand-in/. Needs i686-w64-mingw32-gcc, or Docker.
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd)
game=$root/work/stand-in; mkdir -p "$game"
# The processor of the time, no library of the compiler's, and the same bytes from every run.
build="i686-w64-mingw32-gcc -std=gnu11 -Wall -Wextra -Werror -march=pentium-mmx -mfpmath=387 -O2 -fno-tree-loop-distribute-patterns -fno-ident -nostdlib
  -Wl,--entry=_start,--subsystem=windows,--image-base=0x400000,--disable-dynamicbase,--no-insert-timestamp,-s"
libs="-lwinmm -luser32 -lkernel32 -ldxguid"
if command -v i686-w64-mingw32-gcc >/dev/null; then $build -o "$game/stand-in.exe" "$root/tests/stand-in/stand-in.c" $libs
else
  docker image inspect jazz-winetest >/dev/null 2>&1 || docker build -t jazz-winetest - <"$root/tools/winetest/Dockerfile"
  docker run --rm --network none --user "$(id -u):$(id -g)" -v "$root:/repo:ro" -v "$game:/out" jazz-winetest $build -o /out/stand-in.exe /repo/tests/stand-in/stand-in.c $libs
fi
venv=${JAZZ_VENV:-$root/work/venv}
[ -x "$venv/bin/python" ] || { python3 -m venv "$venv"; "$venv/bin/python" -m pip install -q -r "$root/tools/requirements.txt"; }
rm -rf "$root/gen-stand-in"
"$venv/bin/python" "$root/tools/lift.py" --pcrecomp "${PCRECOMP_DIR:-$root/third_party/pcrecomp}" --id stand-in --title Stand-in "$game/stand-in.exe" "$root/gen-stand-in"
