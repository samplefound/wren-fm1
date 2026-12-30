#!/usr/bin/env python3
"""Writes app/title.h: an app's name for its startup screen, in the lettering its MPC plugin uses.

That is Oswald, in mixed case. This file is the same in every Sample Found firmware for the FM-1, and
app/title.h is each one's own.

  python3 -m venv /tmp/v && /tmp/v/bin/pip install pillow==13.0.0 fonttools==4.69.1 brotli==1.2.1
  /tmp/v/bin/python tools/splash/title.py Frank '#2f1237' '#e39af8' 33

The name, the ground, the ink and the size in pixels, from the repo's root. At 33 the capitals are 27 px,
beside a 34 px symbol: the plugin page header's proportion. The header gives the picture's width and
height, and from its top the capitals' top (TITLE_CAP_TOP) and the baseline (TITLE_BASELINE), the
first row under the letters that sit on it.

Needs page/fonts/oswald-latin.woff2 and splash.py beside this one."""
import sys

from PIL import Image, ImageDraw

from splash import ROOT, face, mask, ramp, table

CODE = r"""
/* The name's letters up to x = w (title_ends[n - 1] for n of them), its top left at x, y. */
static void title_draw(unsigned x, unsigned y, unsigned w)
{
    if (y >= paint_top + PAINT_ROWS || y + TITLE_H <= paint_top) return;      /* not in this band */
    for (unsigned i = 0; i < TITLE_W * TITLE_H; ++i) {
        unsigned level = title_bits[i / 4] >> (6 - 2 * (i & 3U)) & 3U;
        if (level && i % TITLE_W < w) paint_fill(x + i % TITLE_W, y + i / TITLE_W, 1, 1, title_ramp[level - 1]);
    }
}
"""


def main():
    name, ground, ink, size = *sys.argv[1:4], int(sys.argv[4])
    font = face(ROOT / "page/fonts/oswald-latin.woff2", size)
    image = Image.new("L", (240, 80), 0)
    ImageDraw.Draw(image).text((10, 50), name, fill=255, font=font, anchor="ls")
    left, top = image.getbbox()[:2]
    w, h, bits = mask(image)
    ends = []
    for n in range(1, len(name) + 1):           # each letter's last column, so none shows a neighbor's
        part = Image.new("L", image.size, 0)
        ImageDraw.Draw(part).text((10, 50), name[:n], fill=255, font=font, anchor="ls")
        ends.append(min(part.getbbox()[2] - left, w))
    colors = ", ".join(f"0x{c:04x}" for c in ramp(ground, ink))
    text = f"""/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * {name}'s name for the startup screen. Written by tools/splash/title.py: change that and run it again.
 * It draws with paint_fill(), so include it after that. The letters are Oswald's, under the SIL Open
 * Font License 1.1 (THIRD_PARTY.md). */
enum {{ TITLE_W = {w}, TITLE_H = {h}, TITLE_CAP_TOP = {50 + font.getbbox("H", anchor="ls")[1] - top}, TITLE_BASELINE = {50 - top},
       TITLE_LETTERS = {len(name)} }};
static const uint8_t title_ends[TITLE_LETTERS] = {{{", ".join(map(str, ends))}}};
static const uint16_t title_ramp[3] = {{{colors}}};
{table("title_bits", bits)}{CODE.lstrip()}"""
    (ROOT / "app/title.h").write_text(text, encoding="ascii")
    print(f"app/title.h: {name} {w} x {h}, {len(bits)} bytes")


if __name__ == "__main__":
    main()
