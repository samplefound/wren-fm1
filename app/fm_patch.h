/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#ifndef FM1_FM_PATCH_H
#define FM1_FM_PATCH_H
#include "engine.h"
enum { FM1_FM_PROGRAMS = 128 };
/* Frank x FM-1 has no DX7 (fm_library.c): these remain for the fixed engine and the
 * browser preview. groove_fm_program gives a silent voice, used only on a MIDI program change;
 * the library is never available. */
FM1_DSP_CODE void groove_fm_program(uint8_t patch[156], unsigned program);
void groove_fm_library_init(void);
unsigned groove_fm_library_available(void);
int groove_fm_library_read(unsigned bank, uint8_t vmem[4096]);
int groove_fm_library_write(unsigned bank, const uint8_t vmem[4096]);
#endif
