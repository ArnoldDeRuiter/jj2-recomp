#!/usr/bin/env bash
# Turn your own copy of a game into platform-neutral C in gen-ID/. Usage: decompile.sh GAME_DIR
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
programs=$root/versions/windows-programs.tsv

die() { echo "decompile: $*" >&2; exit 1; }
sha256() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
supported() {
  echo "Supported originals (sha256, program, version):" >&2
  grep -v '^#' "$programs" | while IFS=$'\t' read -r sum _ _ program label; do echo "  $sum  $program  $label"; done >&2
}

[ $# -eq 1 ] || { sed -n 2p "$0" >&2; supported; exit 2; }
[ -d "$1" ] || { supported; die "no such folder: $1"; }
game=$(cd "$1" && pwd)
py=$(command -v python3 || command -v python) || die "Python 3.8 or newer is required"

# 1. Verify: nothing is read further until the program is a known original.
id='' program='' label=''
for candidate in "$game"/*.exe "$game"/*.EXE; do
  candidate=${candidate##*/}
  [ -f "$game/$candidate" ] || continue
  sum=$(sha256 "$game/$candidate")
  line=$(awk -F'\t' -v s="$sum" -v p="$candidate" '$1 == s && $4 == p' "$programs")
  [ -z "$line" ] || { IFS=$'\t' read -r _ _ id program label <<<"$line"; break; }
  echo "found    $sum  $candidate" >&2
done
[ -n "$id" ] || { supported; die "no verified original program in $game"; }
echo "verified $program: $label"
gen=${GEN_DIR:-$root/gen-$id}

missing=0 changed=0
while read -r want name; do
  if [ ! -f "$game/$name" ]; then echo "missing  $name" >&2; missing=$((missing + 1))
  elif [ "$(sha256 "$game/$name")" != "$want" ]; then echo "modified $name" >&2; changed=$((changed + 1)); fi
done <"$root/versions/$id.sha256"
[ "$missing" -eq 0 ] || die "$missing data files are missing"
[ "$changed" -eq 0 ] || echo "warning: $changed data files differ from the reference copy; the program is original, so going on" >&2

# 2. Toolkit: pcrecomp at the pinned commit, or the checkout in PCRECOMP_DIR.
read -r url commit <"$root/versions/pcrecomp.pin"
toolkit=${PCRECOMP_DIR:-$root/third_party/pcrecomp}
if [ -z "${PCRECOMP_DIR:-}" ]; then
  if [ ! -d "$toolkit/.git" ]; then
    git init -q "$toolkit"
    git -C "$toolkit" remote add origin "$url"
  fi
  if [ "$(git -C "$toolkit" rev-parse -q --verify HEAD || true)" != "$commit" ]; then
    git -C "$toolkit" fetch -q --depth 1 origin "$commit" || die "cannot fetch pcrecomp $commit"
    git -C "$toolkit" checkout -q --detach "$commit"
  fi
fi

# 3. The program to C, with Capstone and pefile at the pinned versions in a Python of its own.
venv=${JAZZ_VENV:-$root/work/venv}
pinned=$("$venv/bin/python" -m pip freeze 2>/dev/null | grep -cxF -f "$root/tools/requirements.txt" || true)
if [ "$pinned" != "$(grep -c . "$root/tools/requirements.txt")" ]; then
  echo "decompile: preparing Python packages in $venv (the first time downloads them)"
  "$py" -m venv "$venv" || die "cannot make a Python environment; Ubuntu needs: sudo apt install python3-venv"
  "$venv/bin/python" -m pip install -q -r "$root/tools/requirements.txt" || die "cannot install $(tr '\n' ' ' <"$root/tools/requirements.txt")"
fi
rm -rf "$gen"
"$venv/bin/python" "$root/tools/lift.py" --pcrecomp "$toolkit" --id "$id" --title "$(sed 's/ *[,(].*//' <<<"$label")" "$game/$program" "$gen"
echo "lifted to $gen: $(ls "$gen/src" | wc -l | tr -d ' ') C files. Keep this folder to yourself: it is derived from the game."
