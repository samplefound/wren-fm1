/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* Wren's chord engine for the FM-1, ported 2026-11-22 from Wren for MPC's vst/engine.h, which
 * tools/parity there holds to apps/render.html chord for chord. The page is the authority on how
 * chords are made; tools/rnparity holds this port to the page and to engine.h, and its Rows takes to
 * Wren for MPC's fill_takes.
 *
 * What changed from engine.h: no floating point, no floor, no snprintf and no qsort, since the FM-1's
 * libc has none of them and the build turns float literals into single precision. Every random draw
 * stays in the page's order, marked RNG, and that order is the one thing never to tidy. The roman
 * numerals come out as the screen shows them, in ASCII: dim, aug, dim7 and m7b5 where the page writes
 * its degree and slashed-o signs and its plus. */
#ifndef RN_ENGINE_H
#define RN_ENGINE_H
#include <stdint.h>

enum { RN_SCALES = 9, RN_GENRES = 7, RN_KEYS = 12, RN_NOTES = 6, RN_PADS = 16, RN_ROWS = 4,
       RN_ROW_TAKES = 20, RN_ROW_SEARCH = 160, RN_NAME = 16 };
/* chordClass, in the page's order: the first five are the bands' colors. */
enum { RN_MAJ, RN_MIN, RN_DOM, RN_SUS, RN_AUG, RN_DIM };
enum { RN_DEV_TIGHT, RN_DEV_BALANCED, RN_DEV_LOOSE };
enum { RN_BASS_OFF, RN_BASS_ROOT, RN_BASS_TONE };

/* gather(): size is the notes in a chord before any bass, 3 to 5; tonic is the page's root of 60,
 * plus the key, plus the octave in semitones (Wren for MPC's Octave 0 is the page's -1). */
struct rn_settings { uint8_t scale, genre, dev, bass, voicelead, size, tonic, zero; };
struct rn_chord {
    uint8_t degree, cls, n;
    uint8_t midis[RN_NOTES];        /* the page's order: the bass first when there is one */
    char letter[RN_NAME], roman[RN_NAME];
};
/* The page's own Math.random, as xorshift32. */
uint32_t rn_next(uint32_t *x);
/* rowChords without locks: sixteen chords, four rows of four, drawn from *rng. */
void rn_row_chords(const struct rn_settings *e, uint32_t *rng, struct rn_chord out[RN_PADS]);
/* The row's numeral of degree d: its roman, in lower case when the scale's triad there is minor. */
const char *rn_numeral(unsigned scale, unsigned degree, char out[4]);
extern const int8_t RN_SCALE[RN_SCALES][7];
/* Each genre's own Size (3 to 5) and Bass, which the genre sets until either is moved by hand. */
unsigned rn_genre_size(unsigned genre);
unsigned rn_genre_bass(unsigned genre);

/* Wren for MPC's Rows dials: take t of row h is the t-th different row the page's generator makes
 * for that row, over candidate seeds 0, 1, 2 and on, up to RN_ROW_SEARCH seeds and RN_ROW_TAKES
 * takes. A take is kept as its candidate's number, and a row as a hash of its four chords, so the
 * search holds 80 seeds and 80 hashes rather than 320 chords. The search runs a few candidates at a
 * time (rn_takes_step), so a setting's change never stalls the control pass for long. */
struct rn_takes {
    struct rn_settings settings;
    uint8_t next, count[RN_ROWS], seed[RN_ROWS][RN_ROW_TAKES];
    uint32_t hash[RN_ROWS][RN_ROW_TAKES][2];
};
uint32_t rn_cand_seed(unsigned c);
void rn_takes_start(struct rn_takes *t, const struct rn_settings *e);
/* Tries up to `budget` more candidates; returns 1 once the search is done. */
unsigned rn_takes_step(struct rn_takes *t, unsigned budget);
static inline unsigned rn_takes_done(const struct rn_takes *t) { return t->next >= RN_ROW_SEARCH; }
/* The grid the takes give: row h on take take[h], held to the row's count. */
void rn_takes_grid(const struct rn_takes *t, const uint8_t take[RN_ROWS], struct rn_chord out[RN_PADS]);

/* Sus, Color and Flip: a chord stepped through other versions of itself while its key is held.
 *   SUS    sus2, sus4, 7sus4, 9sus4.
 *   COLOR  the chord's own third: plain, 6, add9, 7, 9, less the shape that was dealt, the first four.
 *   FLIP   the other third: plain, 6, 7, 9, the 7 a flat seventh.
 * Each is a true shape on the dealt chord's root, never stacked in the key, so a version can hold a
 * note the key doesn't. A note keeps its place and its job in the chord and moves to that job's note
 * in the version. A key's code is 0 for the chord as dealt, else 1 + family * 4 + step. Sample Found's
 * own, from Wren for the OP-1 Field (render/versions_int.h) and Found OS before it. Nothing here
 * draws a random number. */
enum { RN_SUS_FAMILY, RN_COLOR_FAMILY, RN_FLIP_FAMILY, RN_FAMILIES, RN_STEPS = 4, RN_CODES = 1 + RN_FAMILIES * RN_STEPS };
/* How many versions a family offers the dealt chord c, RN_STEPS at most. */
unsigned rn_offered(const struct rn_settings *e, const struct rn_chord *c, unsigned family);
/* A tap on a family that offers `count`: its first version, or its next, and past its last the chord
 * as dealt. */
unsigned rn_version_step(unsigned code, unsigned family, unsigned count);
/* The key a tap steps, of those held (a bit each): the last pressed while it is held, else the
 * lowest; -1 with none held. */
int rn_version_key(uint32_t held, int last);
/* The chord a key plays: `dealt` as version `code`, or as dealt when its family offers no such
 * version. *outside gets its notes out of the key, a bit a pitch class from C, none for a chord as
 * dealt. A version's numeral is left empty. Returns the code played. */
unsigned rn_version(const struct rn_settings *e, const struct rn_chord *dealt, unsigned code, struct rn_chord *out,
                    uint32_t *outside);
#endif
