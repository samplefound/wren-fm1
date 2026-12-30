#!/usr/bin/env python3
"""Writes app/splash.h: Sample Found's startup screen, for every Sample Found firmware on the FM-1.

The screen is samplefound.com's look at 240 x 240: the site's mark on the site's one dark, the name in
the header's Bricolage Grotesque, and the credit in the screens' own text (app/letters.h) under a
hairline. This file and app/splash.h are the same in every firmware that shows the screen: change both together.

  python3 -m venv /tmp/v && /tmp/v/bin/pip install pillow==13.0.0 fonttools==4.69.1 brotli==1.2.1
  /tmp/v/bin/python tools/splash/splash.py        run from the repo's root

Needs the Bricolage Grotesque file beside this one."""
import io
import pathlib

from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from PIL import Image, ImageDraw, ImageFont

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent
GROUND, PAPER, PAD, QUIET, HAIR = "#33302a", "#ecede9", "#ff87b9", "#b8b9b2", "#66675f"


def rgb(color):
    return tuple(int(color[i:i + 2], 16) for i in (1, 3, 5))


def rgb565(c):
    r, g, b = rgb(c) if isinstance(c, str) else c
    return round(r * 31 / 255) << 11 | round(g * 63 / 255) << 5 | round(b * 31 / 255)


def ramp(ground, ink):
    """The three colors a mask's levels 1 to 3 stand for, from the ground up to the ink."""
    a, b = rgb(ground), rgb(ink)
    return [rgb565(tuple(round(x + (y - x) * k / 3) for x, y in zip(a, b))) for k in (1, 2, 3)]


def face(path, size, axes=None):
    font = TTFont(path)
    if axes:
        font = instantiateVariableFont(font, axes)
    font.flavor = None
    data = io.BytesIO()
    font.save(data)
    data.seek(0)
    return ImageFont.truetype(data, size)


def pack(values):
    """2-bit values, four to a byte from the high bits."""
    values = list(values) + [0] * (-len(values) % 4)
    return [a << 6 | b << 4 | c << 2 | d for a, b, c, d in zip(*[iter(values)] * 4)]


def mask(gray):
    """An 8-bit coverage image as 2-bit levels, trimmed to its ink: width, height, bytes."""
    gray = gray.point([round(v * 3 / 255) for v in range(256)])
    gray = gray.crop(gray.getbbox())
    return gray.width, gray.height, pack(gray.tobytes())


def table(name, data):
    lines = [", ".join(f"0x{b:02x}" for b in data[i:i + 16]) for i in range(0, len(data), 16)]
    return f"static const uint8_t {name}[{len(data)}] = {{\n    " + ",\n    ".join(lines) + "};\n"


def wordmark():
    font = face(HERE / "bricolage-grotesque-latin.woff2", 26, {"wght": 700, "opsz": 24})
    image = Image.new("L", (240, 60), 0)
    ImageDraw.Draw(image).text((10, 40), "Sample Found", fill=255, font=font, anchor="ls")
    return mask(image)


CODE = r"""
/* A picture in 2-bit levels, packed row after row: 0 leaves the ground, 1 to 3 take ramp's colors. */
static void splash_mask(unsigned x, unsigned y, unsigned w, unsigned h, const uint8_t *bits, const uint16_t *ramp)
{
    if (y >= paint_top + PAINT_ROWS || y + h <= paint_top) return;      /* not in this band */
    for (unsigned row = 0, i = 0; row < h; ++row)
        for (unsigned col = 0; col < w; ++col, ++i) {
            unsigned level = bits[i / 4] >> (6 - 2 * (i & 3U)) & 3U;
            if (level) paint_fill(x + col, y + row, 1, 1, ramp[level - 1]);
        }
}
/* The whole screen, in Worn PK's words. Draw it on a page cleared to SPLASH_GROUND. The mark is the
 * site's own drawing at one unit to a pixel: three bars, and the pad as rows cut in at its corners. */
static void splash(void)
{
    enum { X = 20, Y = 22 };
    static const uint8_t bars[3][3] = {{0, 40, 32}, {23, 16, 72}, {46, 50, 28}}, corner[4] = {4, 3, 2, 1};
    for (unsigned i = 0; i < 3; ++i) {
        paint_fill(X + bars[i][0] + 1, Y + bars[i][1], 11, bars[i][2], SPLASH_PAPER);
        paint_fill(X + bars[i][0], Y + bars[i][1] + 1, 13, bars[i][2] - 2U, SPLASH_PAPER);
    }
    for (unsigned row = 0; row < 32; ++row) {
        unsigned edge = row < 16 ? row : 31 - row, in = edge < 4 ? corner[edge] : 0;
        paint_fill(X + 56 + in, Y + row, 32 - 2 * in, 1, SPLASH_PAD);
    }
    splash_mask(X, 128, SPLASH_NAME_W, SPLASH_NAME_H, splash_name, splash_ramp);
    paint_fill(0, 166, 240, 1, SPLASH_HAIR);
    lt_draw(X, 180, "CREATED BY WORN PK", SPLASH_PAPER);
    lt_draw(X, 198, "FOLLOW ME ON IG", SPLASH_QUIET);
    lt_draw(X, 214, "@WORNPK AND @SMPLFND", SPLASH_QUIET);
}
"""


def main():
    w, h, name = wordmark()
    colors = ", ".join(f"0x{c:04x}" for c in ramp(GROUND, PAPER))
    text = f"""/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Sample Found's startup screen. Written by tools/splash/splash.py: change that and run it again.
 * It draws with paint_fill() and lt_draw(), so include it after app/letters.h. The name is Bricolage
 * Grotesque's, under the SIL Open Font License 1.1 (THIRD_PARTY.md). */
enum {{
    SPLASH_GROUND = 0x{rgb565(GROUND):04x}, SPLASH_PAPER = 0x{rgb565(PAPER):04x}, SPLASH_PAD = 0x{rgb565(PAD):04x},
    SPLASH_QUIET = 0x{rgb565(QUIET):04x}, SPLASH_HAIR = 0x{rgb565(HAIR):04x},
    SPLASH_NAME_W = {w}, SPLASH_NAME_H = {h}
}};
static const uint16_t splash_ramp[3] = {{{colors}}};
{table("splash_name", name)}{CODE.lstrip()}"""
    (ROOT / "app/splash.h").write_text(text, encoding="ascii")
    print(f"app/splash.h: name {w} x {h}, {len(name)} bytes")


if __name__ == "__main__":
    main()
