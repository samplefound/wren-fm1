/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
 * The screen's color sets. Written by tools/genfont/palettes.py: change that and run it again.
 * A color under COLORS is a place in the set the install page chose; any other is itself. */
enum { BG, LANE, BEAT, ROW, HEAD, INK, DIM, MAJ, MIN, DOM, SUS, AUG, COLORS };
enum { PALETTES = 4 };
static const uint16_t palette_colors[PALETTES][COLORS] = {
    {0x0924, 0x0984, 0x11c6, 0x1288, 0x234a, 0x7776, 0x444e, 0xeb0a, 0x4e19, 0xc49b, 0xf48b, 0x9e8f},    /* GREEN */
    {0x0842, 0x18c6, 0x2927, 0x3148, 0x4a2c, 0xf79f, 0x94b4, 0xfbed, 0x56fd, 0xe4de, 0xfd8a, 0xa70d},    /* NEON */
    {0x0000, 0x0903, 0x11c5, 0x1226, 0x2349, 0x9ff9, 0x4ccf, 0xfbed, 0x56fd, 0xe4de, 0xfd8a, 0xa70d},    /* PHOSPHOR */
    {0xff9b, 0xf738, 0xeed7, 0xde97, 0xc5b4, 0x28c6, 0x730d, 0xb900, 0x0b51, 0x89f4, 0x9280, 0x3360},    /* CANDY */
};
static uint8_t palette;
static uint16_t shade(uint16_t color) { return color < COLORS ? palette_colors[palette][color] : color; }
