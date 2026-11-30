#!/bin/sh
# Linux counterpart of tools/win-replay.ps1: replays every *.zwm of a folder and compares with the <movie>.hashes next to it.
#   tools/replay.sh path/to/zelda.nes [movies-dir] [--rebase]        (the replay program: $ZW_REPLAY or build/zelda-wide-replay)
set -u
[ $# -ge 1 ] && [ -f "$1" ] || { echo "usage: $0 zelda.nes [dir] [--rebase]" >&2; exit 2; }
rom=$1; dir=movies; rebase=
shift
for a in "$@"; do case "$a" in --rebase) rebase=1;; *) dir=$a;; esac; done
root=$(cd "$(dirname "$0")/.." && pwd)
exe=${ZW_REPLAY:-$root/build/zelda-wide-replay}
[ -x "$exe" ] || { echo "$exe not found: build first (cmake -B build && cmake --build build) or set ZW_REPLAY" >&2; exit 2; }
n=0; bad=0
for m in "$dir"/*.zwm; do
  [ -f "$m" ] || { echo "no *.zwm movies in $dir" >&2; exit 2; }
  base="${m%.zwm}.hashes"; n=$((n + 1))
  if [ -n "$rebase" ] || [ ! -f "$base" ]; then out=$("$exe" --out "$base" "$rom" "$m" 2>&1); rc=$?; label="baseline written"
  else out=$("$exe" --compare "$base" "$rom" "$m" 2>&1); rc=$?; label=""; fi
  if [ $rc -eq 0 ]; then echo "ok        $(basename "$m") $label"; else echo "FAILED    $(basename "$m"): $(echo "$out" | tail -3 | tr '\n' ' ')"; bad=$((bad + 1)); fi
done
echo "$n movies, $bad differ"
[ $bad -eq 0 ]
