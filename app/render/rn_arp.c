/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* The arp: rn_arp.h says what it is and how it differs from the OP-1 Field's. */
#include "rn_arp.h"
#include "rn_engine.h"
#include <string.h>

enum { KEYS_MOST = 16, SPAN_MOST = KEYS_MOST * RN_ARP_OCTAVES, BEAT = 192, QUARTER = 96 };   /* BEAT: the shortest run of pulses every rate goes into */
static const uint8_t RATE[RN_RATES] = {96, 64, 48, 32, 24, 16, 12, 8};         /* pulses a step: 1/4, 1/4T, 1/8 and on to 1/32T */

/* ---- One time round a pattern ----
 * Places in the held notes, lowest first and stacked over the octaves. A pattern is a way there and a
 * way back: the first, the second, there and back, or back and there. Going both ways, a note at a
 * turn plays once, or twice for the two that repeat. A thumb plays the lowest note before each of the
 * others, a pinky the highest after each. */
enum { PLAIN, THUMB, PINKY, SKIP, MEET, RANDOM, PLAYED };
enum { THERE, BACK, THERE_BACK, BACK_THERE };
static const struct { uint8_t way, legs, twice; } SHAPE[RN_PATTERNS] = {
    {PLAIN, THERE, 0}, {PLAIN, BACK, 0}, {PLAIN, THERE_BACK, 0}, {PLAIN, BACK_THERE, 0}, {PLAIN, THERE_BACK, 1},
    {PLAIN, BACK_THERE, 1}, {RANDOM, 0, 0},
    {THUMB, THERE, 0}, {THUMB, BACK, 0}, {THUMB, THERE_BACK, 0}, {THUMB, BACK_THERE, 0},
    {PINKY, THERE, 0}, {PINKY, BACK, 0}, {PINKY, THERE_BACK, 0}, {PINKY, BACK_THERE, 0},
    {SKIP, THERE, 0}, {SKIP, BACK, 0}, {SKIP, THERE_BACK, 0}, {SKIP, BACK_THERE, 0},
    {MEET, THERE, 0}, {MEET, BACK, 0}, {MEET, THERE_BACK, 0}, {MEET, BACK_THERE, 0},
    {PLAYED, THERE, 0}, {PLAYED, BACK, 0}};

/* The way there over `span` places, 2 or more: at most 126 of them, for Skip. */
static unsigned there(unsigned way, int span, uint8_t *to)
{
    unsigned n = 0;
    if (way == MEET) {
        for (int lo = 0, hi = span - 1; lo <= hi; ++lo, --hi) {
            to[n++] = (uint8_t)lo;
            if (hi != lo) to[n++] = (uint8_t)hi;
        }
        return n;
    }
    if (way == SKIP && span > 2) {      /* two up, one back, until the top plays with every note heard */
        int at = 0;
        to[n++] = 0;
        for (unsigned up = 1;; up = !up) {
            int next = at + (up ? 2 : -1);
            if (next >= span || (at == span - 1 && n > 2)) return n;
            to[n++] = (uint8_t)next;
            at = next;
        }
    }
    for (int i = way == THUMB; i < (way == PINKY ? span - 1 : span); ++i) to[n++] = (uint8_t)i;
    return n;
}
unsigned rn_arp_round(unsigned pattern, unsigned span, uint8_t out[256])
{
    static uint8_t go[2 * SPAN_MOST], come[2 * SPAN_MOST];
    unsigned way = SHAPE[pattern].way, legs = SHAPE[pattern].legs;
    if (!span || way == RANDOM || way == PLAYED) return 0;
    if (span > SPAN_MOST) span = SPAN_MOST;
    if (span == 1) { out[0] = 0; return 1; }
    unsigned m = there(way, (int)span, go);
    for (unsigned i = 0; i < m; ++i) come[i] = way == SKIP ? (uint8_t)(span - 1 - go[i]) : go[m - 1 - i];
    const uint8_t *one = legs & 1U ? come : go, *two = legs & 1U ? go : come;
    unsigned from = 0, to = legs & 2U ? m : 0, n = 0;
    if (to && !SHAPE[pattern].twice) {
        if (two[from] == one[m - 1]) ++from;
        if (to > from && two[to - 1] == one[0]) --to;
    }
    for (unsigned i = 0; i < m + to - from; ++i) {
        if (way == THUMB) out[n++] = 0;
        out[n++] = i < m ? one[i] : two[from + i - m];
        if (way == PINKY) out[n++] = (uint8_t)(span - 1);
    }
    return n;
}

/* ---- The notes held, the clock and the note that sounds ---- */
static struct held { uint8_t note, vel, kept; } keys[KEYS_MOST];     /* in the order pressed; kept: let go, and held by Hold */
static uint8_t low[KEYS_MOST];                  /* which key is the lowest, the next and so on */
static unsigned nkeys, start, rolling, idle;    /* start: the first step is due at once; rolling: the steps run, so a first note
                                                 * waits for the next one; idle: pulses since anything was held or sounded */
static struct rn_arp set;
static uint8_t round_[256];
static unsigned round_n, round_span, round_pattern;
static uint32_t position, rng, pulse, part, polled;     /* pulse: 0 to BEAT - 1; part: of the next one, in 625ths */
static int sounding, left;                      /* left: pulses until the sounding note ends */

static void sort(void)
{
    for (unsigned i = 0; i < nkeys; ++i) {
        unsigned j = i;
        for (; j > 0 && keys[low[j - 1]].note > keys[i].note; --j) low[j] = low[j - 1];
        low[j] = (uint8_t)i;
    }
    if (!nkeys) position = start = 0;
}
/* The kept notes go, or the one with this note. */
static void drop(unsigned kept_only, uint8_t note)
{
    unsigned to = 0;
    for (unsigned i = 0; i < nkeys; ++i)
        if (kept_only ? !keys[i].kept : keys[i].note != note) keys[to++] = keys[i];
    nkeys = to;
    sort();
}
void rn_arp_let_go(void) { drop(1, 0); }
void rn_arp_take_over(void)
{
    nkeys = 0;
    sort();
}
void rn_arp_key(unsigned down, uint8_t note, uint8_t vel, unsigned truly)
{
    unsigned i = 0;
    while (i < nkeys && keys[i].note != note) ++i;
    if (!down) {
        if (i == nkeys) return;
        if (set.hold && !truly) keys[i].kept = 1;
        else drop(0, note);
        return;
    }
    if (i < nkeys) { keys[i].vel = vel; keys[i].kept = 0; return; }
    if (nkeys == KEYS_MOST) return;
    if (!nkeys) start = !rolling;
    keys[nkeys++] = (struct held){note, vel, 0};
    sort();
}
static void silence(void)
{
    if (sounding >= 0) rn_arp_out((uint8_t)sounding, 0);
    sounding = -1;
}
void rn_arp_stop(void)
{
    silence();
    nkeys = rolling = 0;
    sort();
}
void rn_arp_set(const struct rn_arp *a)
{
    if (set.hold && !a->hold) rn_arp_let_go();
    set = *a;
}
static void step(void)
{
    unsigned span = nkeys * set.octaves, way = SHAPE[set.pattern].way, place;
    if (way == RANDOM) place = (rn_next(&rng) >> 8) % span;
    else if (way == PLAYED) place = position % span;
    else {
        if (span != round_span || set.pattern != round_pattern) {
            round_n = rn_arp_round(set.pattern, span, round_);
            round_span = span;
            round_pattern = set.pattern;
        }
        place = round_[position % round_n];
    }
    ++position;
    unsigned octave = place / nkeys;
    place %= nkeys;
    const struct held *k = &keys[way == PLAYED ? (SHAPE[set.pattern].legs ? nkeys - 1 - place : place) : low[place]];
    unsigned note = k->note + 12U * octave;
    while (note > 127) note -= 12;
    silence();
    sounding = (int)note;
    rn_arp_out((uint8_t)note, k->vel);
    left = (RATE[set.rate] * set.gate + 10) / 20;       /* a whole step ends on the pulse the next begins */
    if (left < 1) left = 1;
}
void rn_arp_poll(uint32_t now)
{
    uint32_t passed = now - polled;
    unsigned played = 0;
    polled = now;
    if (start) {                /* the first note plays at once, and the count begins with it */
        start = pulse = part = idle = 0;
        rolling = 1;
        step();
        return;
    }
    if (passed > 1000U) passed = 1000U;
    /* 96 pulses a quarter at `tempo` a minute: a pulse is 625 / tempo ms. */
    for (part += passed * set.tempo; part >= 625U; part -= 625U) {
        if (++pulse == BEAT) pulse = 0;
        if (sounding >= 0) --left;
        /* Changing keys by hand leaves a gap, and the steps run through it, for a beat. */
        if (nkeys || sounding >= 0) idle = 0;
        else if (rolling && ++idle > QUARTER) rolling = 0;
        if (pulse % RATE[set.rate]) continue;
        /* A pass held up by SAVE can owe several steps: only one sounds, and the rest are let pass. */
        if (nkeys && !played) { step(); played = 1; }
    }
    /* Never in the pass that started it, or a short note would have no length. */
    if (!played && sounding >= 0 && left <= 0) silence();
}
void rn_arp_init(uint32_t seed)
{
    nkeys = start = rolling = idle = 0;
    memset(&set, 0, sizeof set);
    set.octaves = set.gate = 1;
    set.tempo = 120;
    round_span = 0;
    position = pulse = part = polled = 0;
    rng = seed ? seed : 1;
    sounding = -1;
    left = 0;
}
