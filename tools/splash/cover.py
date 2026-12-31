#!/usr/bin/env python3
"""Writes app/render/cover.h: Wren's startup picture, six small birds on three wires under the name.

cover.png is the approved picture, 240 x 240, every pixel exact in the screen's RGB565. The same picture without
the name is cover.png at the top of the repository, for the Firmware Hub. Needs Pillow:

  python3 tools/splash/cover.py

The table is runs along the rows, from the top left, going on over a row's end. A byte is a color's place in the
palette (its high four bits) and a length of 1 to 15; a length of 0 means the next byte has it, up to 255. tools/screens/cover_sum.h
is FNV-1a over the picture's own pixels, low byte first, which tools/screens holds the drawn screen to.
"""
import pathlib

from PIL import Image

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent.parent


def rgb565(r, g, b):
    v = (r >> 3) << 11 | (g >> 2) << 5 | b >> 3
    if (r, g, b) != ((r >> 3) << 3 | r >> 5, (g >> 2) << 2 | g >> 6, (b >> 3) << 3 | b >> 5):
        raise SystemExit(f"cover.png has a color the screen can't show: {(r, g, b)}")
    return v


def main():
    image = Image.open(HERE / "cover.png").convert("RGB")
    if image.size != (240, 240):
        raise SystemExit("cover.png isn't 240 x 240")
    data = image.tobytes()
    pixels = [rgb565(*data[i:i + 3]) for i in range(0, len(data), 3)]
    palette = sorted(set(pixels), key=lambda c: (-pixels.count(c), c))      # the ground first
    if len(palette) > 16:
        raise SystemExit("cover.png has more than 16 colors")
    out, i = [], 0
    while i < len(pixels):
        n = 1
        while n < 255 and i + n < len(pixels) and pixels[i + n] == pixels[i]:
            n += 1
        at = palette.index(pixels[i]) << 4
        out += [at | n] if n < 16 else [at, n]
        i += n
    total = 0x811c9dc5
    for p in pixels:
        for byte in (p & 255, p >> 8):
            total = (total ^ byte) * 0x01000193 & 0xffffffff
    rows = ",\n".join("    " + ", ".join(f"0x{b:02x}" for b in out[k:k + 16]) for k in range(0, len(out), 16))
    colors = ", ".join(f"0x{c:04x}" for c in palette)
    (ROOT / "app/render/cover.h").write_text(f"""/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Wren's startup picture. Written by tools/splash/cover.py, which has the format: change that and run it
 * again. It draws with paint_fill(), so include it after that. The name is Oswald's, under the SIL Open
 * Font License 1.1 (THIRD_PARTY.md). */
enum {{ COVER_GROUND = 0x{palette[0]:04x} }};
static const uint16_t cover_colors[{len(palette)}] = {{{colors}}};
static const uint8_t cover_runs[{len(out)}] = {{
{rows}}};
/* The whole picture. Draw it on a page cleared to COVER_GROUND, which is the palette's first and is skipped. */
static void cover(void)
{{
    for (unsigned i = 0, at = 0; i < sizeof cover_runs;) {{
        unsigned color = cover_runs[i] >> 4, n = cover_runs[i] & 15U;
        ++i;
        if (!n) n = cover_runs[i++];
        while (n) {{
            unsigned x = at % FM1_SCREEN_WIDTH, w = n < FM1_SCREEN_WIDTH - x ? n : FM1_SCREEN_WIDTH - x;
            if (color) paint_fill(x, at / FM1_SCREEN_WIDTH, w, 1, cover_colors[color]);
            at += w;
            n -= w;
        }}
    }}
}}
""", encoding="ascii")
    (ROOT / "tools/screens/cover_sum.h").write_text(
        "/* FNV-1a over tools/splash/cover.png's pixels as the screen holds them. Written by tools/splash/cover.py. */\n"
        f"#define COVER_SUM 0x{total:08x}U\n", encoding="ascii")
    print(f"app/render/cover.h: {len(palette)} colors, {len(out)} bytes, sum {total:08x}")


if __name__ == "__main__":
    main()
