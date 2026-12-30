#!/usr/bin/env python3
"""Hold Wren x FM-1's chord engine, app/render/rn_engine.c, to Wren's own page, chord for chord.

    python3 -I tools/rnparity/rnparity.py [--quick] [--break NAME]

The page, samplefound.com's wren.html, is the authority on how chords are made. Wren for
MPC's tools/parity.py holds its vst/engine.h to the page by running the page's own generator code in
JavaScriptCore with Math.random replaced by engine.h's xorshift32, from the same seeds, and requiring
every chord to match. This does the same for the FM-1's port, which has no floating point, and adds:

  1. page     the port against the page's own code: 9 scales, 7 genres, 3 sizes, 3 Deviations, 3
              bass modes, Voice-lead on and off, 4 seeds each, keys and octaves varied (the page's
              -2 to +2). Names must match, the page's numerals after romanLabel (the FM-1 writes
              dim, aug, dim7 and m7b5 in ASCII where the page writes its signs).
  2. engine   the port against engine.h on 200,000 random grids (40,000 with --quick).
  3. takes    every setting the FM-1 can reach (122,472 of them, keys and octaves included): the port's
              Rows takes, found by hashing rows a few candidates at a time, against render_vst.c's
              fill_takes, which compares whole chords; and the grid a random take gives against the
              takes' own chords. Skipped with --quick.
  4. lengths  the longest names over every setting and take, against the port's 16-byte buffers.
  5. versions Sus, Color and Flip against Wren for MPC's vst/versions.h: every version of every chord
              dealt over every setting and key, its notes, name, class and notes out of the key.
  6. source   app/render holds no float literal, no floor, pow, snprintf, qsort or math.h, since the
              FM-1's libc has none and the build turns float literals into single precision.

--break NAME plants one fault and expects a check to fail: roman (the page's numerals compared raw),
draw (one random draw dropped), version (one shape's sixth moved), takes (one take renumbered), float (a float literal in a copy of the
port). Each run prints what it compared. Standard-library python3 only, plus Apple's clang and
JavaScriptCore.
"""
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PORT = os.path.join(ROOT, "app", "render")
# Wren for MPC's vst folder and the web page: checkouts beside this one, or wherever WREN_MPC and WREN_PAGE say.
VST = os.environ.get("WREN_MPC") or os.path.join(os.path.dirname(ROOT), "wren-mpc", "vst")
PAGE = os.environ.get("WREN_PAGE") or os.path.join(os.path.dirname(ROOT), "sample-found", "public", "apps", "wren.html")
JSC = "/System/Library/Frameworks/JavaScriptCore.framework/Versions/A/Helpers/jsc"
if not os.path.exists(JSC):
    JSC = shutil.which("node") or JSC       # off the Mac, Node runs the page's code
DEVS, BASSES = ["tight", "balanced", "loose"], ["off", "root", "tone"]

JS_DRIVER = r'''
if (typeof print === 'undefined') globalThis.print = s => require('fs').writeFileSync(1, s + '\n');
let VL = false, X = 1;
const tgVoice = {_on: () => VL};
Math.random = function () {
  X ^= (X << 13); X >>>= 0; X ^= (X >>> 17); X ^= (X << 5); X >>>= 0;
  return (X >>> 8) / 16777216;
};
%(pickOne)s
%(engine)s
const ROMAN_RAW = %(raw)s;
function romanLabel(r){return ROMAN_RAW?r:r.replace("\u00f87","m7b5").replace("\u00b07","dim7").replace("\u00b0","dim").replace("+","aug");}
const CASES = %(cases)s, SCALE_KEYS = Object.keys(SCALES), GENRE_KEYS = Object.keys(GENRES);
const out = [];
for (const c of CASES) {
  const scale = SCALES[SCALE_KEYS[c[0]]], genre = GENRE_KEYS[c[1]], gen = GENRES[genre];
  VL = !!c[5]; X = c[8] >>> 0;
  const g = {scale, tonicMidi: 60 + c[6] + 12 * c[7], numNotes: c[2], genre, manual: false,
             deviation: %(devs)s[c[3]], bassMode: %(basses)s[c[4]], count: 16,
             isMinorish: scale[2] === 3, invert: gen.invert, register: gen.register || 0};
  out.push(rowChords(g, null).map(ch => [ch.midis, ch.letter, romanLabel(ch.roman), ch.quality]));
}
print(JSON.stringify(out));
'''


def region(src, start, end):
    a = src.index(start)
    return src[a:src.index(end, a)]


def fail(msg):
    print("FAIL " + msg)
    return 1


def build(tmp, port_dir, defines):
    exe = os.path.join(tmp, "driver")
    subprocess.check_call(["clang", "-std=gnu11", "-O2", "-fwrapv", "-fno-fast-math", "-ffp-contract=off", "-Wall",
                           "-Wextra", "-Werror", "-Wno-unused-function", "-I", VST, "-I", port_dir] + defines +
                          ["-o", exe, os.path.join(HERE, "driver.c"), os.path.join(port_dir, "rn_engine.c"), "-lm"])
    return exe


def page_check(exe, raw):
    src = open(PAGE, encoding="utf-8").read()
    engine = region(src, "  const NOTE_NAMES=", "  /* ---------- WAV encode")
    pick = [l for l in src.splitlines() if l.strip().startswith("const pickOne=")]
    assert len(pick) == 1, "pickOne not found once in the page"
    rnd = random.Random(20261122)
    cases = []
    for sc in range(9):
        for ge in range(7):
            for sz in (3, 4, 5):
                for dv in range(3):
                    for bs in range(3):
                        for vl in (0, 1):
                            for _ in range(4):
                                cases.append([sc, ge, sz, dv, bs, vl, rnd.randrange(12), rnd.randrange(5) - 2,
                                              rnd.randrange(1, 1 << 32)])
    with tempfile.TemporaryDirectory() as tmp:
        js = os.path.join(tmp, "page.js")
        with open(js, "w", encoding="utf-8") as f:
            f.write(JS_DRIVER % {"pickOne": pick[0], "engine": engine, "cases": json.dumps(cases),
                                 "devs": json.dumps(DEVS), "basses": json.dumps(BASSES),
                                 "raw": "true" if raw else "false"})
        page = json.loads(subprocess.check_output([JSC, js], text=True))
    feed = "\n".join(" ".join(map(str, c)) for c in cases) + "\n"
    port = json.loads(subprocess.run([exe, "page"], input=feed, capture_output=True, text=True, check=True).stdout)
    assert len(page) == len(port) == len(cases)
    bad = 0
    for c, a, b in zip(cases, page, port):
        for i, (x, y) in enumerate(zip(a, b)):
            if x != y:
                bad += 1
                if bad <= 5:
                    print("MISMATCH case %s pad %d:\n  page %s\n  port %s" % (c, i + 1, x, y))
    print("page: %d grids, %d chords against render.html: %d differ" % (len(cases), 16 * len(cases), bad))
    return 1 if bad else 0


def source_check(port_dir):
    bad = 0
    for name in sorted(os.listdir(port_dir)):
        if not name.endswith((".c", ".h")):
            continue
        text = open(os.path.join(port_dir, name), encoding="utf-8").read()
        code = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
        code = re.sub(r'"(\\.|[^"\\])*"', '""', code)
        for pattern, what in ((r"\b\d+\.\d*([eE][-+]?\d+)?[fF]?\b|\b\d*\.\d+([eE][-+]?\d+)?[fF]?\b", "a float literal"),
                              (r"\b(floor|ceil|pow|lround|llround|fabs|snprintf|sprintf|printf|qsort)\s*\(", "a libc call the FM-1 lacks"),
                              (r"#include\s*<math\.h>", "math.h"), (r"\b(float|double)\b", "floating point")):
            for m in re.finditer(pattern, code):
                bad += 1
                print("FAIL source: %s in %s: %s" % (what, name, m.group(0)))
    print("source: app/render checked for floating point and missing libc calls: %d found" % bad)
    return 1 if bad else 0


def main():
    args = sys.argv[1:]
    quick = "--quick" in args
    broken = args[args.index("--break") + 1] if "--break" in args else None
    if broken not in (None, "roman", "draw", "takes", "float", "version"):
        sys.exit("--break roman | draw | takes | float | version")
    for need in (PAGE, JSC, os.path.join(VST, "engine.h")):
        if not os.path.exists(need):
            sys.exit("missing " + need)
    with tempfile.TemporaryDirectory() as tmp:
        port_dir = PORT
        if broken in ("draw", "float", "version"):
            port_dir = os.path.join(tmp, "render")
            shutil.copytree(PORT, port_dir)
            path = os.path.join(port_dir, "rn_engine.c")
            text = open(path, encoding="utf-8").read()
            if broken == "draw":
                old = "else if (gen->invert) invert(t, n, pick(rng, n));"
                assert text.count(old) == 1
                text = text.replace(old, "else if (gen->invert) invert(t, n, 0);")
            elif broken == "version":
                old = "{-1, 9, 10, 10, 0}"
                assert text.count(old) == 1
                text = text.replace(old, "{-1, 8, 10, 10, 0}")
            else:
                old = "int r = a % b;"
                assert text.count(old) == 1
                text = text.replace(old, "int r = a % b + (int)(0.25 * 0);")
            open(path, "w", encoding="utf-8").write(text)
        defines = ["-DBREAK_TAKES"] if broken == "takes" else []
        exe = build(tmp, port_dir, defines)
        failed = page_check(exe, broken == "roman")
        failed |= subprocess.run([exe, "engine", "40000" if quick else "200000"]).returncode
        failed |= subprocess.run([exe, "versions"]).returncode
        if not quick or broken == "takes":
            failed |= subprocess.run([exe, "takes"]).returncode
            if not quick:
                failed |= subprocess.run([exe, "lengths"]).returncode
        failed |= source_check(port_dir)
    if broken:
        print("break %s: %s" % (broken, "caught" if failed else "NOT CAUGHT"))
        sys.exit(0 if failed else 1)
    print("rnparity: " + ("FAILED" if failed else "passed"))
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
