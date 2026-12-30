#!/bin/bash
# Draws the FM-1's screens for Wren x FM-1's Play step: play.c over run.sh's build.
#   tools/screens/play.sh [output folder]      default: build/screens/play
# page/img/play holds the 1x PNGs the page inlines, and page/test/play/moves.txt what was done to reach each; copy both
# there when a screen changes.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
dest="${1:-$root/build/screens/play}"
mkdir -p "$dest"
SCREENS_DRIVER="$here/play.c" "$here/run.sh" "$dest"
# The same picture under two names goes by the first, and the others are dropped.
python3 -I - "$dest" <<'PY'
import sys, pathlib
dest = pathlib.Path(sys.argv[1])
first, out = {}, []
for line in (dest / "moves.txt").read_text().splitlines():
    if not line.startswith("=="):
        name, did = line.split(" ", 1)
        line = first.setdefault((dest / (name + ".565")).read_bytes(), name) + " " + did
    out.append(line)
(dest / "moves.txt").write_text("\n".join(out) + "\n")
kept = set(first.values())
for p in dest.iterdir():
    if p.suffix in (".565", ".png") and p.stem.split("@")[0] not in kept:
        p.unlink()
PY
