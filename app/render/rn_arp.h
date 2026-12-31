/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* The arp: Found OS's 25 patterns, by its names and in its order, from Wren for the OP-1 Field
 * (wren/arp.h), Sample Found's own. It stands between the player and the ports (rn_play.c): while
 * it's on, the notes the player starts and ends are keys pressed and let go here, and one of them
 * plays at a time.
 *
 * What differs from the Field's:
 *   - It keeps its own tempo, since Wren ignores incoming MIDI, clock included. Time is counted in
 *     pulses, 96 a quarter, from the control pass's milliseconds with the remainder carried, so it
 *     never drifts, and every rate stays on the one grid when the rate changes.
 *   - The rates stop at 1/32T. MIDI leaves only from a control pass, every 10 ms and 12 at worst, so
 *     a 1/64 step would land over a third of itself off at 120 BPM.
 *   - A note past MIDI 127 comes down by octaves, where the Field's stops at 127. */
#ifndef RN_ARP_H
#define RN_ARP_H
#include <stdint.h>

enum { RN_PATTERNS = 25, RN_RATES = 8, RN_ARP_OCTAVES = 4, RN_GATES = 20, RN_TEMPO_LOW = 40, RN_TEMPO_HIGH = 240 };
/* pattern from 0; octaves 1 to 4; gate in twentieths of a step, 1 to 20; tempo in BPM. */
struct rn_arp { uint8_t on, pattern, rate, octaves, gate, hold, tempo; };
void rn_arp_init(uint32_t seed);
/* The pattern, rate, octaves, gate, hold and tempo to play from now on; `on` is rn_play.c's. Hold going
 * off lets go of the notes it kept. */
void rn_arp_set(const struct rn_arp *a);
/* A note pressed or let go. With Hold on, a note let go stays, unless `truly`. The first note into an
 * empty arp starts the pattern, on the next poll. While its steps still run, for a beat
 * after the last note ends, it waits for the next step instead. Sixteen at most; more are left out. */
void rn_arp_key(unsigned down, uint8_t note, uint8_t vel, unsigned truly);
/* The notes only Hold keeps go. */
void rn_arp_let_go(void);
/* Every note goes, since a new chord takes over: from the pattern's start, on the next step. What sounds
 * plays out its length. */
void rn_arp_take_over(void);
/* Every note goes, what sounds ends, and the steps stop. */
void rn_arp_stop(void);
/* Ends and starts what is due by `now`, through rn_arp_out. Once a control pass. */
void rn_arp_poll(uint32_t now);
/* rn_play.c's: a note the arp starts (vel over 0) or ends (vel 0). */
void rn_arp_out(uint8_t note, uint8_t vel);
/* One time round `pattern` over `span` places, lowest first, into out[256]; returns its length, or 0
 * for Random and the two As Played, which have none. */
unsigned rn_arp_round(unsigned pattern, unsigned span, uint8_t out[256]);
#endif
