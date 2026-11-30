#!/bin/sh
# Writes the patch of everything that changed since a tag (or commit) for the periodic code review: upload review.patch to the chat instead of
# the whole history (a zip with .git would also carry every old screenshot).
#   tools/review-patch.sh m122 [review.patch]
set -eu
[ $# -ge 1 ] || { echo "usage: $0 <tag-or-commit> [output file]" >&2; exit 2; }
since=$1; out=${2:-review.patch}
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
git rev-parse --verify --quiet "$since^{commit}" >/dev/null || { echo "unknown tag or commit: $since" >&2; exit 2; }
git diff --no-color -M "$since" HEAD -- . ':!docs/images' ':!*.png' ':!*.bmp' > "$out"
echo "$out: $(wc -l < "$out") lines, $(git diff --stat -M "$since" HEAD -- . ':!docs/images' | tail -1)"
