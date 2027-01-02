/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * Draws a picture packed by tools/splash/packed.py, which says how the bytes read. This file is the same
 * in every Sample Found firmware for the FM-1. It draws with paint_fill(), so include it after that.
 * Nothing is unpacked into memory but the row above, on the stack, so a band is drawn from the top row on. */
static unsigned packed_bits(const uint8_t **at, unsigned *bit, unsigned n)
{
    unsigned v = 0;
    while (n--) {
        v = v << 1 | (**at >> (7U - *bit) & 1U);
        if (++*bit == 8) { *bit = 0; ++*at; }
    }
    return v;
}
/* The picture's top left goes at x, y. Its color 0 is left as it is, and 1 on are colors[0] on. */
static void packed_draw(unsigned x, unsigned y, unsigned w, unsigned h, const uint8_t *at, const uint16_t *colors)
{
    uint8_t row[FM1_SCREEN_WIDTH];
    unsigned bit = 0;
    if (y >= paint_top + PAINT_ROWS || y + h <= paint_top) return;      /* not in this band */
    unsigned depth = packed_bits(&at, &bit, 4), order = packed_bits(&at, &bit, 4);
    memset(row, 0, sizeof row);
    for (unsigned end = y + h; y < end && y < paint_top + PAINT_ROWS; ++y)
        for (unsigned col = 0; col < w;) {
            unsigned above = packed_bits(&at, &bit, 1), color = above ? 0 : packed_bits(&at, &bit, depth), n = order;
            while (!packed_bits(&at, &bit, 1)) ++n;
            for (n = (1U << n | packed_bits(&at, &bit, n)) - (1U << order) + 1; n--; ++col) {
                if (!above) row[col] = (uint8_t)color;
                if (row[col] && y >= paint_top) paint_fill(x + col, y, 1, 1, colors[row[col] - 1]);
            }
        }
}
