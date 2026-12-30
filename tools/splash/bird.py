#!/usr/bin/env python3
"""Writes app/render/bird.h: Wren's symbol, the singing bird, at the intro's three sizes.

wren.path and wren-small.path are copies of the drawing kept in sample-found, mockups/wren-bird: change
it there, never here. The small one, with no wing, is for under 24 px. Run as tools/splash/splash.py is."""
import re

from PIL import Image, ImageChops, ImageDraw

from splash import HERE, ROOT, mask, ramp, rgb565, table

GROUND, INK = "#121d44", "#92adff"
OVER = 16


def bird(height):
    """The drawing with its ink `height` px tall. Its rings fill even-odd, so the eye and the wing are holes."""
    path = (HERE / ("wren.path" if height >= 24 else "wren-small.path")).read_text()
    rings = [[tuple(map(float, p.split())) for p in re.split("[ML]", ring) if p.strip()]
             for ring in path.strip().split("Z") if ring.strip()]
    xs, ys = zip(*(p for ring in rings for p in ring))
    scale = height * OVER / (max(ys) - min(ys))
    wide = -(-(max(xs) - min(xs)) * scale // OVER)
    left = (wide * OVER - (max(xs) - min(xs)) * scale) / 2
    image = Image.new("1", (int(wide) * OVER, height * OVER), 0)
    for ring in rings:
        one = Image.new("1", image.size, 0)
        ImageDraw.Draw(one).polygon([((x - min(xs)) * scale + left, (y - min(ys)) * scale) for x, y in ring], fill=1)
        image = ImageChops.logical_xor(image, one)
    return mask(image.convert("L").resize((int(wide), height), Image.BOX))


def main():
    out, sizes = "", []
    for name, height in (("bird_55", 19), ("bird_112", 38), ("bird_full", 34)):
        w, h, data = bird(height)
        out += table(name, data)
        sizes.append(f"{{{w}, {h}, {name}}}")
    colors = ", ".join(f"0x{c:04x}" for c in ramp(GROUND, INK))
    (ROOT / "app/render/bird.h").write_text(f"""/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Wren's singing bird, for splash_mask(). Written by tools/splash/bird.py: change that and run it
 * again. The intro's pop shows it at 55%, at 112%, then at its full 34 px. */
enum {{ WREN_GROUND = 0x{rgb565(GROUND):04x}, WREN_INK = 0x{rgb565(INK):04x} }};
static const uint16_t bird_ramp[3] = {{{colors}}};
{out}static const struct {{ uint8_t w, h; const uint8_t *bits; }} birds[3] = {{{", ".join(sizes)}}};
""", encoding="ascii")
    print("app/render/bird.h:", ", ".join(sizes))


if __name__ == "__main__":
    main()
