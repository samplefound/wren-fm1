#!/usr/bin/env python3
"""Writes app/letters.h: the lettering of an FM-1 firmware's screens, the same as its MPC plugin's.

Text is IBM Plex Mono Medium, 10 px to a letter with capitals 12 px tall, which keeps the 22 letters
a line the screens were laid out for. Headings are Oswald. Both are smoothed: a pixel is one of four
levels between what is under it and the ink. This file is the same in every Sample Found firmware for
the FM-1, and app/letters.h is each one's own, since each draws only the letters it needs.

  python3 -m venv /tmp/v && /tmp/v/bin/pip install freetype-py==2.5.1 fonttools==4.69.1 brotli==1.2.1
  /tmp/v/bin/python tools/genfont/letters.py TEXT CAP HEADING        run from the repo's root

TEXT is the letters the text needs and HEADING the headings', as A-Z ranges (a backslash before a
real hyphen); CAP is the height of a heading's capitals in pixels. Frank's:

  letters.py ' -_' 16 ' A-Z'          Wren's text would be ' -_a-z'

Needs page/fonts/ibm-plex-mono-500-latin.woff2 and page/fonts/oswald-latin.woff2."""
import io
import pathlib
import sys

import freetype
from fontTools.ttLib import TTFont

ROOT = pathlib.Path(__file__).resolve().parent.parent.parent
HINTED = freetype.FT_LOAD_RENDER | freetype.FT_LOAD_FORCE_AUTOHINT | freetype.FT_LOAD_TARGET_NORMAL

CODE = r"""
/* The face lt_width() and lt_draw() use: the text's, unless a caller is drawing a heading. */
static const struct lt_face *lt;    /* set by the screen's init: a start value would cost RAM the heap needs */
static unsigned lt_index(char c)
{
    const char *at = memchr(lt->chars, c, lt->count);
    if (!at && c >= 'a' && c <= 'z') at = memchr(lt->chars, c - 'a' + 'A', lt->count);
    return at ? (unsigned)(at - lt->chars) : 0;         /* the first is the space */
}
static __attribute__((noinline)) unsigned lt_width(const char *s)
{
    unsigned w = 0;
    for (; *s; ++s) w += lt->advance ? lt->advance[lt_index(*s)] : LT_ADVANCE;
    return w;
}
/* ink over what is there, by the pixel's level of 3. */
static uint16_t lt_mix(uint16_t under, uint16_t ink, unsigned level)
{
    static const uint8_t part[4] = {0, 11, 21, 32};
    uint32_t a = (under | (uint32_t)under << 16) & 0x7e0f81fU, b = (ink | (uint32_t)ink << 16) & 0x7e0f81fU;
    a = (a * (32U - part[level]) + b * part[level]) >> 5 & 0x7e0f81fU;
    return (uint16_t)(a | a >> 16);
}
/* s from x, its capitals' top at `top`, inside the band being painted; the marking pass draws nothing. */
static void lt_draw(unsigned x, unsigned top, const char *s, uint16_t ink)
{
    int y = (int)top - lt->cap;
    if (!paint_rendering || y >= (int)(paint_top + PAINT_ROWS) || y + lt->line <= (int)paint_top) return;
    for (; *s; ++s) {
        unsigned at = lt_index(*s), left = x + lt->glyph[at].x;
        const struct lt_glyph *g = &lt->glyph[at];
        int row0 = y + (int)g->y;
        x += lt->advance ? lt->advance[at] : LT_ADVANCE;
        for (unsigned i = 0; i < g->w * g->h; ++i) {
            unsigned level = lt->bits[g->bits + i / 4] >> (6 - 2 * (i & 3U)) & 3U, px = left + i % g->w;
            int row = row0 + (int)(i / g->w) - (int)paint_top;
            if (!level || row < 0 || row >= PAINT_ROWS || px < paint_x || px >= paint_end) continue;
            uint16_t *pixel = &paint_pixels[(unsigned)row * (paint_end - paint_x) + px - paint_x];
            *pixel = lt_mix(*pixel, ink, level);
        }
    }
}
"""


def spread(ranges):
    """' A-Z_' as the letters it stands for."""
    out, i = "", 0
    while i < len(ranges):
        if ranges[i] == "\\":
            i += 1
            out += ranges[i]
        elif i + 2 < len(ranges) and ranges[i + 1] == "-":
            out += "".join(map(chr, range(ord(ranges[i]), ord(ranges[i + 2]) + 1)))
            i += 2
        else:
            out += ranges[i]
        i += 1
    assert out[0] == " " and len(set(out)) == len(out), "the space first, and each letter once"
    return out


def load(name):
    font = TTFont(ROOT / "page/fonts" / name)
    font.flavor = None
    data = io.BytesIO()
    font.save(data)
    data.seek(0)
    return freetype.Face(data)


def draw(font, c):
    """A letter's place from the pen and the baseline, its size and its pixels, trimmed to the ink."""
    font.load_char(c, HINTED)
    bitmap = font.glyph.bitmap
    rows = [[round(v * 3 / 255) for v in bitmap.buffer[r * bitmap.pitch:][:bitmap.width]] for r in range(bitmap.rows)]
    x, up = font.glyph.bitmap_left, font.glyph.bitmap_top
    while rows and not any(rows[0]):
        rows, up = rows[1:], up - 1
    while rows and not any(rows[-1]):
        rows = rows[:-1]
    while rows and not any(r[0] for r in rows):
        rows, x = [r[1:] for r in rows], x + 1
    while rows and not any(r[-1] for r in rows):
        rows = [r[:-1] for r in rows]
    if x < 0:
        x = 0           # a hair to the right, never into the letter before
    return x, up, rows, round(font.glyph.advance.x / 64)


def pack(rows):
    flat = [v for r in rows for v in r]
    flat += [0] * (-len(flat) % 4)
    return [a << 6 | b << 4 | c << 2 | d for a, b, c, d in zip(*[iter(flat)] * 4)]


def emit(name, font, chars, fixed):
    drawn = [draw(font, c) for c in chars]
    cap = draw(font, "H")[1]
    above = max(up for _, up, rows, _ in drawn if rows)
    line = max(above - up + len(rows) for _, up, rows, _ in drawn if rows)
    bits, glyphs = [], []
    for c, (x, up, rows, advance) in zip(chars, drawn):
        w, h, y = (len(rows[0]), len(rows), above - up) if rows else (0, 0, 0)
        if fixed:
            x = min(x, fixed - w)       # '#' fills its whole ten pixels
        assert x < 8 and y < 32 and w < 32 and h < 32 and len(bits) < 1 << 14, c
        assert not fixed or advance == fixed and x >= 0, (c, x, w, advance)
        glyphs.append(f"{{{len(bits)}, {x}, {y}, {w}, {h}}}")
        bits += pack(rows)
    spelled = chars.replace("\\", "\\\\").replace('"', '\\"')
    lines = lambda v, n: ",\n    ".join(", ".join(v[i:i + n]) for i in range(0, len(v), n))
    out = f"static const uint8_t {name}_bits[{len(bits)}] = {{\n    " + lines([f"0x{b:02x}" for b in bits], 16) + "};\n"
    out += f"static const struct lt_glyph {name}_glyph[{len(chars)}] = {{\n    " + lines(glyphs, 6) + "};\n"
    if not fixed:
        out += f"static const uint8_t {name}_advance[{len(chars)}] = {{\n    " + lines([str(a) for *_, a in drawn], 24) + "};\n"
    out += (f"static const struct lt_face {name} = {{{above - cap}, {line}, {len(chars)}, \"{spelled}\", {name}_glyph,\n"
            f"    {'0' if fixed else name + '_advance'}, {name}_bits}};\n")
    size = len(bits) + len(chars) * (5 if fixed else 6)
    print(f"{name}: {len(chars)} letters, capitals {cap} px, line {line} px, {size} bytes")
    return out


def main():
    text, cap, heading = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    plex, oswald = load("ibm-plex-mono-500-latin.woff2"), load("oswald-latin.woff2")
    plex.set_char_size(round(10 / 0.6 * 64))
    oswald.set_char_size(round(cap / 0.81 * 64))
    out = """/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * The screens' lettering. Written by tools/genfont/letters.py: change that and run it again. The
 * text is IBM Plex Mono Medium and the headings are Oswald, each under the SIL Open Font License 1.1
 * (THIRD_PARTY.md). Include it after the band painter, whose pixels it draws in.
 *
 * A letter is a box of 2-bit levels, row after row from the high bits. x places the box from the pen
 * and y from the top of the line; cap is the capitals' top on the line. */
struct lt_glyph { uint32_t bits : 14, x : 3, y : 5, w : 5, h : 5; };
struct lt_face {
    uint8_t cap, line, count;
    const char *chars;
    const struct lt_glyph *glyph;
    const uint8_t *advance;             /* none: LT_ADVANCE for every letter */
    const uint8_t *bits;
};
enum { LT_ADVANCE = 10 };
""" + emit("lt_text", plex, spread(text), 10) + emit("lt_heading", oswald, spread(heading), 0) + CODE.lstrip()
    (ROOT / "app/letters.h").write_text(out, encoding="ascii")


if __name__ == "__main__":
    main()
