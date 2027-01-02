#!/usr/bin/env python3
"""Writes app/cover.h: the crew member's picture for the startup screen, from tools/splash/cover.png.

The picture is the one the Firmware Hub shows, 240 x 240 in up to 16 flat colors that the screen's
RGB565 holds exactly. Its commonest color is the ground, which the page is cleared to before it draws.
This file is the same in every Sample Found firmware for the FM-1; cover.png and cover.h are each one's own.

  python3 -m venv /tmp/v && /tmp/v/bin/pip install pillow==13.0.0 fonttools==4.69.1 brotli==1.2.1
  /tmp/v/bin/python tools/splash/cover.py        run from the repo's root"""
from PIL import Image

from packed import pack
from splash import HERE, ROOT, rgb565, table


def main():
    image = Image.open(HERE / "cover.png").convert("RGB")
    if image.size != (240, 240):
        raise SystemExit("cover.png is not 240 x 240")
    counts = sorted(((n, c) for n, c in image.getcolors(maxcolors=57600)), reverse=True)
    colors = [c for _, c in counts]
    data = pack(240, 240, [colors.index(c) for c in image.get_flattened_data()])
    text = f"""/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * The startup picture. Written by tools/splash/cover.py from cover.png: change those and run it again.
 * packed.h draws it, on a page cleared to COVER_GROUND. */
enum {{ COVER_GROUND = 0x{rgb565(colors[0]):04x} }};
static const uint16_t cover_colors[{len(colors) - 1}] = {{{", ".join(f"0x{rgb565(c):04x}" for c in colors[1:])}}};
{table("cover_bits", data)}"""
    (ROOT / "app/cover.h").write_text(text, encoding="ascii")
    print(f"app/cover.h: {len(colors)} colors, {len(data)} bytes")


if __name__ == "__main__":
    main()
