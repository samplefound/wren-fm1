/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
#include "instrument.h"
#include "fm_patch.h"
#include <string.h>

/* Frank x FM-1 drops the DX7 to make room for Frank (CLAUDE.md, 2026-10-23): no factory
 * bank and no voice library. The fixed engine still calls groove_fm_library_init and
 * groove_fm_program, and the browser preview still binds the library calls, so they stay as
 * stubs. A DX7 track from an older project keeps the voice it was saved with, which loading or
 * pasting it copies in, but a MIDI program change gives it the silent voice below. */
void groove_fm_library_init(void) {}
unsigned groove_fm_library_available(void) { return 0; }
int groove_fm_library_read(unsigned bank, uint8_t vmem[4096])
{
    (void)bank; (void)vmem;
    return GROOVE_PROJECT_INVALID;
}
int groove_fm_library_write(unsigned bank, const uint8_t vmem[4096])
{
    (void)bank; (void)vmem;
    return GROOVE_PROJECT_INVALID;
}
/* In RAM for the engine's audio side, so it calls nothing in flash: memset is in flash, and a loop
 * of zeros would become one, so each store is volatile (found by the 1.1 beta 1 build's
 * disassembly, 2026-10-27). */
FM1_DSP_CODE void groove_fm_program(uint8_t p[156], unsigned program)
{
    (void)program;
    volatile uint8_t *v = p;
    for (unsigned i = 0; i < 156; ++i) v[i] = 0;
}
