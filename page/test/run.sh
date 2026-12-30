#!/bin/bash
# Wren x FM-1's install page, held to a stand-in for the laptop's firmware build and to a fake FM-1.
#
#   page/test/run.sh
#
# fixture.py makes a stand-in for the laptop's firmware build from known bytes; package.py holds
# page/build.py to refusing a missing, malformed, mismatched or stale one, and to naming the firmware by
# RENDER_RELEASE and RENDER_BETA from app/screen.c, refusing without them. The tests build with
# --test-fixture, since a fixture's source link names no commit here.
#
# Then the built page in headless Chrome, built into a temporary folder from the fixture, never into
# build/page, where only a page with the laptop's real firmware belongs: the installer against
# fakefm1.js, a fake FM-1 at the SysEx level, from a stock unit to Wren and back, an update over
# another build, the tagged updater, the errors, the rail and phone width (generate.py).
#
# Nothing here needs another repo or folder: only this one, standard-library python3 and Google Chrome.
# Run it after any change to page/ or to the release in app/screen.c.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
out="$(mktemp -d "${TMPDIR:-/tmp}/fm1page.XXXXXX")"
trap 'rm -rf "$out"' EXIT
# The firmware stand-in, and build.py's refusals of everything wrong with one.
python3 -I "$here/fixture.py" "$out/fw"
python3 -I "$here/package.py" "$out/fw"
# Then the built page itself in headless Chrome, where Web MIDI happens.
python3 -I "$repo/page/build.py" --test-fixture --firmware "$out/fw/firmware/FM1-Official-Open-Source.html" --out "$out/pages" > /dev/null
python3 -I "$here/generate.py" "$out/fw" "$out/pages"
