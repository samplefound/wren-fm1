#!/usr/bin/env python3
"""Writes app/palettes.h, the screen's color sets, one file the same in Frank's and Wren's FM-1
repositories.
    tools/genfont/palettes.py frank      or: wren
The page asks for a set by its place in the list, and it is saved by that number: add a set at the
end and never move one. GREEN is the screen as the firmware first had it. NEON, PHOSPHOR and CANDY
are Found OS's palettes of those names, and NEON's bright shapes are the MPC plugins'. Every color
is held to a contrast on the grounds it is drawn on: no set may read worse than GREEN, which has been
in use since beta 3. Frank's ghosts are teal, as on the MPC and the web, since 2026-12-28, and on GREEN since 2027-01-01.
A set that reads worse writes nothing."""
import os
import sys

SETS = ["GREEN", "NEON", "PHOSPHOR", "CANDY", "PAPER"]
BRIGHT = {"red": "#ff7f6f", "blue": "#92adff", "green": "#a6e36b", "teal": "#52ddf0", "plum": "#e39af8", "orange": "#ffb454"}
PRINT = {"red": "#b23a2f", "blue": "#31469c", "green": "#4f7d14", "teal": "#1f7a86", "plum": "#7c4d8a", "orange": "#905002"}
DARK = {"red": "#bd2200", "blue": "#245eb9", "green": "#336d03", "teal": "#066888", "plum": "#8c3da5", "orange": "#905002"}
# the page, the lanes and dark chips, the beat stripe, the selected row, the playhead, text, dim text
GROUNDS = {
    "GREEN": [0x0924, 0x0984, 0x11C6, 0x1288, 0x234A, 0x7776, 0x444E],
    "NEON": ["#0a0814", "#1c182e", "#272338", "#2e2944", "#4b4562", "#f4f2ff", "#9694a1"],
    "PHOSPHOR": ["#000000", "#0a2219", "#103828", "#14432f", "#1f6a4e", "#9cffd0", "#4a9a78"],
    "CANDY": ["#fff4db", "#f7e6c5", "#ebdabc", "#ddd1c0", "#c8b8a4", "#2c1830", "#726168"],
    "PAPER": ["#ecede9", "#f8f8f5", "#d4d5cf", "#d4d5cf", "#b8b9b2", "#33302a", "#66675f"],
}
NAMES = ["BG", "LANE", "BEAT", "ROW", "HEAD", "INK", "DIM"]
SHAPES = {
    "frank": (["KICK", "SNARE", "HATS", "GHOSTS", "EXTRA"], [0xEB0A, 0x84DD, 0x9E8F, 0x4E19, 0xD58B],
              ["red", "blue", "green", "teal", "orange"]),
    "wren": (["MAJ", "MIN", "DOM", "SUS", "AUG"], [0xEB0A, 0x4E19, 0xC49B, 0xF48B, 0x9E8F],
             ["red", "teal", "plum", "orange", "green"]),
}


def rgb565(c):
    if isinstance(c, int):
        return c
    r, g, b = (int(c[i:i + 2], 16) for i in (1, 3, 5))
    return round(r * 31 / 255) << 11 | round(g * 63 / 255) << 5 | round(b * 31 / 255)


def rgb(v):
    return (round((v >> 11) * 255 / 31), round((v >> 5 & 63) * 255 / 63), round((v & 31) * 255 / 31))


def contrast(a, b):
    def light(v):
        c = [x / 255 for x in rgb(v)]
        c = [x / 12.92 if x <= .04045 else ((x + .055) / 1.055) ** 2.4 for x in c]
        return .2126 * c[0] + .7152 * c[1] + .0722 * c[2]
    a, b = sorted((light(a), light(b)))
    return (b + .05) / (a + .05)


def colors(crew):
    """{set: [its colors]} in NAMES' order, then the shapes'."""
    _, own, keys = SHAPES[crew]
    return {s: [rgb565(c) for c in GROUNDS[s]] +
            (own if s == "GREEN" else [rgb565({"CANDY": DARK, "PAPER": PRINT}.get(s, BRIGHT)[k]) for k in keys]) for s in SETS}


def main(crew):
    table = colors(crew)
    names = NAMES + SHAPES[crew][0]
    bad, least = 0, None
    for s, c in table.items():
        # text on the page, the dark chips, the selected row and, lettered in BG, on INK; a shape on all of them
        low = {"INK": min(contrast(c[5], c[g]) for g in (0, 1, 3)), "DIM": min(contrast(c[6], c[g]) for g in (0, 1))}
        low.update({n: min(contrast(c[7 + i], c[g]) for g in (0, 1, 2, 3)) for i, n in enumerate(SHAPES[crew][0])})
        print(s, " ".join("%s %.1f" % p for p in low.items()))
        shape = min(v for n, v in low.items() if n not in ("INK", "DIM"))
        now = (low["INK"], low["DIM"], shape)
        least = least or now
        bad += sum(a < b for a, b in zip(now, least))
    if bad:
        sys.exit("%d color%s hard to read: app/palettes.h not written" % (bad, " is" if bad == 1 else "s are"))
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../app/palettes.h")
    with open(out, "w") as f:
        f.write("""/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * The screen's color sets. Written by tools/genfont/palettes.py: change that and run it again.
 * A color under COLORS is a place in the set the install page chose; any other is itself. */
enum { %s, COLORS };
enum { PALETTES = %d };
static const uint16_t palette_colors[PALETTES][COLORS] = {
%s};
static uint8_t palette;
static uint16_t shade(uint16_t color) { return color < COLORS ? palette_colors[palette][color] : color; }
""" % (", ".join(names), len(SETS), "".join("    {%s},    /* %s */\n" % (", ".join("0x%04x" % v for v in c), s) for s, c in table.items())))


if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in SHAPES:
        sys.exit(__doc__)
    main(sys.argv[1])
