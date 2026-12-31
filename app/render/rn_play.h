/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* The white keys' chords out as MIDI, on channel 1 to the OP-1 Field over both USB and Bluetooth:
 * Wren for MPC's press, strum, humanize and release (render_vst.c), on the FM-1's control pass. */
#ifndef RN_PLAY_H
#define RN_PLAY_H
#include <stdint.h>
#include "rn_engine.h"
#include "rn_arp.h"

enum { RN_HUMANIZES = 5, RN_STRUMS = 5, RN_DIRECTIONS = 5, RN_VELOCITY = 100 };
/* render_vst.c's strum_order, from the chord's notes sorted low to high. */
enum { RN_DIR_UP, RN_DIR_DOWN, RN_DIR_OUTIN, RN_DIR_INOUT, RN_DIR_RANDOM };
void rn_play_init(uint32_t seed);
/* Key `key` strikes the n notes, sorted low to high, ending whatever its last strike started. */
void rn_play_press(unsigned key, const uint8_t *notes, unsigned n, unsigned humanize, unsigned strum, unsigned dir,
                   uint32_t now);
/* The arp's settings, each pass before the keys. True when it went on or off, which ends every chord
 * and what sounds: the caller presses the keys still held again, the new way. While it's on, a chord's
 * notes go to the arp together, in Direction's order for As Played, with no strum and no delay. It
 * plays one key at a time: a new key takes over from the one before, held or kept by Hold, and a key
 * that has been taken over changes its chord unheard. */
unsigned rn_play_arp(const struct rn_arp *a);
/* Notes sounding stop now; notes still waiting in a strum play anyway, each held as long as the key
 * was, 40 ms at least. */
void rn_play_release(unsigned key, uint32_t now);
/* Sends what is due by `now` and what the ports' queues hold. Once a control pass. */
void rn_play_poll(uint32_t now);
/* The ports a note went out on lately: FM1_MIDI_USB and FM1_MIDI_BLE bits, ready now. */
unsigned rn_play_ready(void);
/* Counts the times a port's queue overflowed and its notes were ended, for the notice. */
uint32_t rn_play_resets(void);
#ifdef FM1_HOST_TEST
/* tools/screens: the strum's onsets and velocities for the last press, in its play order. */
void rn_play_last(unsigned *n, uint32_t onset_ms[RN_NOTES], uint8_t vel[RN_NOTES], uint8_t notes[RN_NOTES]);
/* tools/screens: the strum's curve for chords of n notes, 2 to 6, as the player holds it. */
const uint16_t *rn_play_curve(unsigned n);
#endif
#endif
