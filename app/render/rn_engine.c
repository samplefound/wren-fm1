/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* Wren's chord engine for the FM-1: rn_engine.h says what it is and what changed from engine.h.
 * The functions keep engine.h's order and its names in the page's terms, so the two read side by
 * side. Each random draw is marked RNG. */
#include "rn_engine.h"
#include <string.h>

static const char *const NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const ROMAN[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
/* engine_data.h, which tools/extract_engine.py writes from render.html. */
const int8_t RN_SCALE[RN_SCALES][7] = {{0, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 10},
    {0, 1, 3, 5, 7, 8, 10}, {0, 2, 4, 6, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10}, {0, 1, 3, 5, 6, 8, 10},
    {0, 2, 3, 5, 7, 8, 11}, {0, 2, 3, 5, 7, 9, 11}};
enum { Q_TRIAD, Q_SEVENTH, Q_NINTH, Q_SUS2, Q_SUS4, Q_SUS4_7, Q_SIX, Q_ADD9, QUALS };
static const uint8_t QUAL_N[QUALS] = {3, 4, 5, 3, 3, 4, 4, 4};
static const int8_t QUAL_STEPS[QUALS][5] = {{0, 2, 4}, {0, 2, 4, 6}, {0, 2, 4, 6, 8}, {0, 1, 4}, {0, 3, 4},
                                             {0, 3, 4, 6}, {0, 2, 4, 5}, {0, 2, 4, 8}};
enum { OPEN_CLOSED, OPEN_DROP2, OPEN_WIDE };
enum { RANGE_LO = 36, RANGE_HI = 88, BASS_FLOOR = 28 };
struct genre {
    uint8_t nmajor, nminor, majlen[6], minlen[6];
    int8_t major[6][4], minor[6][4];
    uint8_t ncore, ncolor, core[3], color[3];
    uint8_t size, size_floor, bass, invert, nopen, open[3];
    int8_t reg;
};
static const struct genre GENRE[RN_GENRES] = {
    {3, 3, {4, 4, 4}, {4, 4, 4}, {{0, 3, 5, 3}, {0, 5, 3, 0}, {0, 2, 3, 5}}, {{0, 5, 2, 6}, {0, 3, 0, 6}, {0, 6, 3, 5}}, 3, 2, {Q_SUS2, Q_SUS4, Q_ADD9}, {Q_NINTH, Q_SEVENTH}, 5, 0, 0, 1, 1, {OPEN_WIDE}, 0},  /* Ambient */
    {5, 3, {4, 4, 4, 4, 4}, {4, 4, 4}, {{5, 1, 4, 0}, {0, 2, 3, 4}, {3, 4, 2, 5}, {0, 4, 5, 3}, {0, 3, 4, 0}}, {{0, 3, 6, 2}, {0, 5, 3, 4}, {0, 2, 5, 4}}, 2, 3, {Q_NINTH, Q_SIX}, {Q_ADD9, Q_SEVENTH, Q_SUS4}, 5, 0, 2, 1, 1, {OPEN_DROP2}, 0},  /* Gospel */
    {4, 4, {4, 4, 4, 4}, {4, 4, 4, 4}, {{1, 4, 0, 3}, {5, 1, 4, 0}, {1, 4, 5, 3}, {0, 3, 1, 4}}, {{0, 6, 5, 3}, {0, 3, 6, 5}, {1, 4, 0, 5}, {0, 5, 3, 6}}, 2, 1, {Q_SEVENTH, Q_NINTH}, {Q_SUS4_7}, 4, 1, 1, 0, 1, {OPEN_CLOSED}, 12},  /* House */
    {3, 3, {4, 4, 4}, {4, 4, 4}, {{1, 4, 0, 5}, {0, 5, 1, 4}, {3, 2, 1, 0}}, {{0, 5, 3, 6}, {1, 4, 0, 5}, {0, 3, 6, 5}}, 2, 1, {Q_SEVENTH, Q_NINTH}, {Q_ADD9}, 4, 1, 1, 0, 1, {OPEN_CLOSED}, 0},  /* Lo-fi / Boom Bap */
    {4, 4, {4, 4, 4, 4}, {4, 4, 4, 4}, {{1, 4, 0, 5}, {3, 2, 1, 4}, {0, 3, 1, 4}, {1, 4, 2, 5}}, {{0, 3, 6, 2}, {1, 4, 0, 3}, {0, 5, 1, 4}, {0, 3, 5, 4}}, 2, 3, {Q_SEVENTH, Q_NINTH}, {Q_ADD9, Q_SIX, Q_SUS4_7}, 5, 0, 2, 1, 1, {OPEN_DROP2}, 0},  /* Neo-Soul / R&B */
    {6, 4, {4, 4, 4, 3, 3, 4}, {4, 3, 4, 4}, {{0, 4, 5, 3}, {0, 5, 3, 4}, {5, 3, 0, 4}, {0, 3, 4}, {3, 4, 0}, {0, 4, 3, 4}}, {{0, 5, 2, 6}, {0, 3, 4}, {0, 5, 3, 4}, {0, 6, 5, 4}}, 1, 2, {Q_TRIAD}, {Q_SUS4, Q_ADD9}, 3, 0, 1, 0, 1, {OPEN_CLOSED}, 0},  /* Pop / Rock */
    {3, 4, {4, 4, 4}, {4, 4, 4, 4}, {{5, 3, 0, 4}, {5, 4, 3, 4}, {5, 2, 3, 4}}, {{0, 5, 6, 5}, {0, 6, 5, 6}, {0, 5, 2, 6}, {0, 3, 0, 5}}, 2, 1, {Q_TRIAD, Q_SEVENTH}, {Q_SUS2}, 3, 0, 1, 0, 1, {OPEN_CLOSED}, -12},  /* Trap */
};
unsigned rn_genre_size(unsigned genre) { return GENRE[genre].size; }
unsigned rn_genre_bass(unsigned genre) { return GENRE[genre].bass; }

uint32_t rn_next(uint32_t *x)
{
    uint32_t v = *x;
    v ^= v << 13; v ^= v >> 17; v ^= v << 5;
    return *x = v;
}
/* Math.floor(Math.random() * n), exactly: the draw is a 24-bit fraction, so with n under 256 the
 * product fits 32 bits and its top eight are the floor. */
static unsigned pick(uint32_t *x, unsigned n) { return (unsigned)(((rn_next(x) >> 8) * n) >> 24); }
static int floor_div7(int a) { return a >= 0 ? a / 7 : -((6 - a) / 7); }
static int mod(int a, int b) { int r = a % b; return r < 0 ? r + b : r; }
static void sort(int *m, unsigned n)
{
    for (unsigned a = 1; a < n; ++a)
        for (unsigned b = a; b > 0 && m[b] < m[b - 1]; --b) { int t = m[b]; m[b] = m[b - 1]; m[b - 1] = t; }
}
/* realizeSteps, and buildChord as its triad */
static void realize(const int8_t *scale, int degree, unsigned q, int *out)
{
    for (unsigned i = 0; i < QUAL_N[q]; ++i) {
        int idx = degree + QUAL_STEPS[q][i];
        out[i] = scale[mod(idx, 7)] + floor_div7(idx) * 12;
    }
}
/* voiceLead: the rotation whose mean is nearest the last chord's, the first of equals winning. The
 * means are compared as fractions over the same two counts, sum over n against prev_sum over prev_n. */
static void voice_lead(int *t, unsigned n, int have_prev, int prev_sum, int prev_n)
{
    if (!have_prev) return;
    int best[RN_NOTES], best_d = -1;
    for (unsigned inv = 0; inv < n; ++inv) {
        int c[RN_NOTES], sum = 0;
        for (unsigned k = 0; k < n; ++k) sum += c[k] = t[k] + (k < inv ? 12 : 0);
        int d = sum * prev_n - prev_sum * (int)n;
        if (d < 0) d = -d;
        if (best_d < 0 || d < best_d) { best_d = d; memcpy(best, c, sizeof c); }
    }
    memcpy(t, best, n * sizeof *t);
}
/* invert: the first `inv` notes up an octave, then sorted */
static void invert(int *t, unsigned n, unsigned inv)
{
    for (unsigned k = 0; k < inv && k < n; ++k) t[k] += 12;
    sort(t, n);
}
/* OPEN: closed, drop2, wide */
static void open_style(int *m, unsigned n, unsigned style)
{
    if (style == OPEN_CLOSED || n < 3) return;
    m[n - 2] -= 12;
    if (style == OPEN_WIDE) {
        if (n >= 4) m[n - 4] -= 12;
        else m[n - 1] += 12;
    }
    sort(m, n);
}
static int imin(const int *m, unsigned n) { int v = m[0]; for (unsigned i = 1; i < n; ++i) if (m[i] < v) v = m[i]; return v; }
static int imax(const int *m, unsigned n) { int v = m[0]; for (unsigned i = 1; i < n; ++i) if (m[i] > v) v = m[i]; return v; }
/* fitRange: whole octaves, and only while the other end stays inside */
static void fit_range(int *m, unsigned n)
{
    while (imax(m, n) > RANGE_HI && imin(m, n) - 12 >= RANGE_LO) for (unsigned i = 0; i < n; ++i) m[i] -= 12;
    while (imin(m, n) < RANGE_LO && imax(m, n) + 12 <= RANGE_HI) for (unsigned i = 0; i < n; ++i) m[i] += 12;
}
/* qualityPool: the genre's vocabulary that fits the chord size, weighted by Deviation by repetition,
 * in the page's order, since a pick is an index into it. */
static unsigned quality_pool(const struct genre *g, unsigned cap, unsigned dev, uint8_t *pool)
{
    uint8_t core[3], color[3];
    unsigned ncore = 0, ncolor = 0, n = 0;
#define FITS(q) (QUAL_N[q] <= cap && (!g->size_floor || QUAL_N[q] >= cap))
    for (unsigned i = 0; i < g->ncore; ++i) if (FITS(g->core[i])) core[ncore++] = g->core[i];
    for (unsigned i = 0; i < g->ncolor; ++i) if (FITS(g->color[i])) color[ncolor++] = g->color[i];
#undef FITS
    if (!ncore) { core[0] = cap >= 5 ? Q_NINTH : cap >= 4 ? Q_SEVENTH : Q_TRIAD; ncore = 1; }
    unsigned sig_w = dev == RN_DEV_TIGHT ? 1 : dev == RN_DEV_LOOSE ? 2 : 3, color_w = dev == RN_DEV_TIGHT ? 0 : dev == RN_DEV_LOOSE ? 2 : 1;
    for (unsigned i = 0; i < ncore; ++i) for (unsigned k = 0; k < sig_w; ++k) pool[n++] = core[i];
    for (unsigned i = 0; i < ncolor; ++i) for (unsigned k = 0; k < color_w; ++k) pool[n++] = color[i];
    if (!n) pool[n++] = Q_TRIAD;
    return n;
}
/* chordClass */
static unsigned chord_class(const int *t, unsigned n, unsigned q)
{
    if (q == Q_SUS2 || q == Q_SUS4 || q == Q_SUS4_7) return RN_SUS;
    int third = t[1] - t[0], fifth = t[2] - t[0];
    if (fifth == 6) return n >= 4 && t[3] - t[0] == 10 ? RN_MIN : RN_DIM;
    if (fifth == 8) return RN_AUG;
    if (third == 3) return RN_MIN;
    if (n >= 4 && t[3] - t[0] == 10) return RN_DOM;
    return RN_MAJ;
}
static char *cat(char *at, const char *s)
{
    while (*s) *at++ = *s++;
    *at = 0;
    return at;
}
/* chordLabel: the roman numeral with its quality, as the screen writes it */
static void chord_label(unsigned degree, const int *t, unsigned q, char *out)
{
    char *r = cat(out, ROMAN[degree % 7]);
    int third = t[1] - t[0], fifth = t[2] - t[0];
    if (q == Q_SUS2) { cat(r, "sus2"); return; }
    if (q == Q_SUS4) { cat(r, "sus4"); return; }
    if (q == Q_SUS4_7) { cat(r, "7sus4"); return; }
    if (third == 3) for (char *c = out; *c; ++c) *c = (char)(*c - 'A' + 'a');
    if (q == Q_SIX) { cat(r, "6"); return; }
    if (q == Q_ADD9) { cat(r, "add9"); return; }
    if (q == Q_TRIAD) { cat(r, fifth == 6 ? "dim" : fifth == 8 ? "aug" : ""); return; }
    int sev = t[3] - t[0];
    const char *core = fifth == 6 && sev == 9 ? "dim7" : fifth == 6 && sev == 10 ? "m7b5" : sev == 11 ? "maj7" : "7";
    if (q == Q_NINTH) core = sev == 11 ? "maj9" : "9";
    cat(r, core);
}
/* letterLabel */
static void letter_label(int root_pc, const int *t, unsigned n, unsigned q, char *out)
{
    char *l = cat(out, NOTE[mod(root_pc, 12)]);
    if (n < 2) return;
    int third = t[1] - t[0], fifth = n > 2 ? t[2] - t[0] : 7, min = third == 3;
    if (q == Q_SUS2) { cat(l, "sus2"); return; }
    if (q == Q_SUS4) { cat(l, "sus4"); return; }
    if (q == Q_SUS4_7) { cat(l, "7sus4"); return; }
    if (q == Q_SIX) { cat(l, min ? "m6" : "6"); return; }
    if (q == Q_ADD9) { cat(l, min ? "m(add9)" : "add9"); return; }
    if (q == Q_TRIAD) { cat(l, fifth == 6 ? "dim" : fifth == 8 ? "aug" : min ? "m" : ""); return; }
    int sev = n > 3 ? t[3] - t[0] : 10;
    if (q == Q_NINTH) { cat(l, min ? "m9" : sev == 11 ? "maj9" : "9"); return; }
    if (fifth == 6 && sev == 9) { cat(l, "dim7"); return; }
    if (fifth == 6 && sev == 10) { cat(l, "m7b5"); return; }
    if (sev == 11) { cat(l, min ? "mMaj7" : "maj7"); return; }
    cat(l, min ? "m7" : "7");
}
static uint8_t midi(int m) { return (uint8_t)(m < 0 ? 0 : m > 127 ? 127 : m); }
/* buildRandomChord, with every class on: a pool entry is legal unless it makes a bare dim, and with
 * nothing filtered the wanted list is the legal list. The chord's mean, before openness and register
 * so voice-leading follows the harmony, comes back as *sum over the chord's note count. */
static unsigned build_random_chord(const struct rn_settings *e, uint32_t *rng, int deg, int have_prev, int prev_sum,
                                   int prev_n, const uint8_t *pool, unsigned npool, int force_qual, unsigned open,
                                   struct rn_chord *out, int *sum)
{
    const int8_t *scale = RN_SCALE[e->scale];
    const struct genre *gen = &GENRE[e->genre];
    unsigned qual;
    int tb[5];
    memset(out, 0, sizeof *out);    /* so a chord's bytes past its names are always the same */
    if (force_qual >= 0) {
        qual = (unsigned)force_qual;
    } else {
        uint8_t legal[16];
        unsigned nl = 0;
        for (unsigned i = 0; i < npool; ++i) {
            realize(scale, deg, pool[i], tb);
            if (chord_class(tb, QUAL_N[pool[i]], pool[i]) == RN_DIM) continue;
            legal[nl++] = pool[i];
        }
        qual = nl ? legal[pick(rng, nl)] : pool[pick(rng, npool)];                   /* RNG: the quality */
    }
    unsigned n = QUAL_N[qual];
    realize(scale, deg, qual, tb);
    if (chord_class(tb, n, qual) == RN_DIM) { qual = Q_SUS4; n = QUAL_N[qual]; realize(scale, deg, qual, tb); }
    int t[RN_NOTES];
    memcpy(t, tb, n * sizeof *t);
    if (e->voicelead) voice_lead(t, n, have_prev, prev_sum, prev_n);
    else if (gen->invert) invert(t, n, pick(rng, n));                                 /* RNG: the inversion */
    int m[RN_NOTES];
    *sum = 0;
    for (unsigned i = 0; i < n; ++i) *sum += m[i] = e->tonic + t[i];
    open_style(m, n, open);
    if (gen->reg) for (unsigned i = 0; i < n; ++i) m[i] += gen->reg;
    fit_range(m, n);
    char slash[4] = "";
    out->n = (uint8_t)n;
    if (e->bass != RN_BASS_OFF) {
        int bd, is_root = 1;
        if (e->bass == RN_BASS_ROOT) {
            bd = scale[deg % 7];
        } else {
            int st = QUAL_STEPS[qual][pick(rng, n)];                                  /* RNG: the bass's chord tone */
            is_root = st % 7 == 0;
            int idx = deg + st;
            bd = scale[mod(idx, 7)] + floor_div7(idx) * 12;
        }
        int bm = e->tonic + bd - 12, lo = imin(m, n);
        while (bm >= lo) bm -= 12;
        while (bm < BASS_FLOOR && bm + 12 < lo) bm += 12;
        int root_pc = mod(e->tonic + scale[deg % 7], 12), bass_pc = mod(bm, 12);
        if (!is_root && bass_pc != root_pc) cat(cat(slash, "/"), NOTE[bass_pc]);
        out->midis[0] = midi(bm);
        for (unsigned i = 0; i < n; ++i) out->midis[1 + i] = midi(m[i]);
        out->n = (uint8_t)(n + 1);
    } else {
        for (unsigned i = 0; i < n; ++i) out->midis[i] = midi(m[i]);
    }
    int rpc = mod(e->tonic + scale[deg % 7], 12);
    chord_label((unsigned)deg, tb, qual, out->roman);
    cat(out->roman + strlen(out->roman), slash);
    letter_label(rpc, tb, n, qual, out->letter);
    cat(out->letter + strlen(out->letter), slash);
    out->cls = (uint8_t)chord_class(tb, n, qual);
    out->degree = (uint8_t)deg;
    return n;
}
/* rowChords, without locks: four rows, each one progression from the genre's list for the scale's
 * third, with Tight's one quality per row (pickRowQual, which draws) and one openness per row,
 * voice-leading along the row. */
void rn_row_chords(const struct rn_settings *e, uint32_t *rng, struct rn_chord out[RN_PADS])
{
    const int8_t *scale = RN_SCALE[e->scale];
    const struct genre *gen = &GENRE[e->genre];
    int minorish = scale[2] == 3;
    unsigned nlib = minorish ? gen->nminor : gen->nmajor;
    uint8_t pool[16];
    unsigned npool = quality_pool(gen, e->size, e->dev, pool);
    for (unsigned r = 0; r < RN_ROWS; ++r) {
        unsigned pi = pick(rng, nlib);                                                /* RNG: the progression */
        const int8_t *prog = minorish ? gen->minor[pi] : gen->major[pi];
        unsigned plen = minorish ? gen->minlen[pi] : gen->majlen[pi];
        int row_qual = e->dev == RN_DEV_TIGHT ? pool[pick(rng, npool)] : -1;           /* RNG: the row's quality */
        unsigned row_open = gen->open[pick(rng, gen->nopen)];                         /* RNG: the row's openness */
        int have_prev = 0, prev_sum = 0, prev_n = 1;
        for (unsigned k = 0; k < 4; ++k) {
            int sum;
            prev_n = (int)build_random_chord(e, rng, prog[k % plen], have_prev, prev_sum, prev_n, pool, npool, row_qual,
                                             row_open, &out[r * 4 + k], &sum);
            prev_sum = sum;
            have_prev = 1;
        }
    }
}
const char *rn_numeral(unsigned scale, unsigned degree, char out[4])
{
    int t[3];
    realize(RN_SCALE[scale], (int)degree, Q_TRIAD, t);
    char *end = cat(out, ROMAN[degree % 7]);
    if (t[1] - t[0] == 3) for (char *c = out; c < end; ++c) *c = (char)(*c - 'A' + 'a');
    return out;
}

/* ---- Wren for MPC's Rows dials (render_vst.c, cand_seed and fill_takes) ---- */
/* The seed for candidate grid c. Never change it: every row take would be renumbered. */
uint32_t rn_cand_seed(unsigned c)
{
    uint32_t x = (uint32_t)(c + 1) * 0x9e3779b1u ^ 0x5346526eu;
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x ? x : 1;
}
/* same_chord, four chords at a time: their note counts, notes and letter names, hashed two ways
 * (FNV-1a and a second multiplier), 64 bits in all. tools/rnparity runs every setting the FM-1 can
 * reach against the full comparison and requires the same takes. */
static void row_hash(const struct rn_chord *c, uint32_t out[2])
{
    uint32_t a = 2166136261U, b = 0x9e3779b9U;
    for (unsigned k = 0; k < 4; ++k) {
        uint8_t bytes[1 + RN_NOTES + RN_NAME];
        unsigned n = 0;
        bytes[n++] = c[k].n;
        for (unsigned i = 0; i < c[k].n; ++i) bytes[n++] = c[k].midis[i];
        for (const char *s = c[k].letter; *s; ++s) bytes[n++] = (uint8_t)*s;
        bytes[n++] = 0;
        for (unsigned i = 0; i < n; ++i) {
            a = (a ^ bytes[i]) * 16777619U;
            b = (b ^ bytes[i]) * 0x85ebca6bU;
            b ^= b >> 13;
        }
    }
    out[0] = a;
    out[1] = b;
}
void rn_takes_start(struct rn_takes *t, const struct rn_settings *e)
{
    memset(t, 0, sizeof *t);
    t->settings = *e;
}
unsigned rn_takes_step(struct rn_takes *t, unsigned budget)
{
    while (budget-- && t->next < RN_ROW_SEARCH) {
        unsigned need = 0;
        for (unsigned h = 0; h < RN_ROWS; ++h) need |= t->count[h] < RN_ROW_TAKES;
        if (!need) { t->next = RN_ROW_SEARCH; break; }
        uint32_t rng = rn_cand_seed(t->next);
        struct rn_chord grid[RN_PADS];
        rn_row_chords(&t->settings, &rng, grid);
        for (unsigned h = 0; h < RN_ROWS; ++h) {
            if (t->count[h] >= RN_ROW_TAKES) continue;
            uint32_t hash[2];
            row_hash(&grid[h * 4], hash);
            unsigned dup = 0;
            for (unsigned k = 0; k < t->count[h] && !dup; ++k)
                dup = t->hash[h][k][0] == hash[0] && t->hash[h][k][1] == hash[1];
            if (dup) continue;
            t->seed[h][t->count[h]] = t->next;
            memcpy(t->hash[h][t->count[h]++], hash, sizeof hash);
        }
        ++t->next;
    }
    return rn_takes_done(t);
}
void rn_takes_grid(const struct rn_takes *t, const uint8_t take[RN_ROWS], struct rn_chord out[RN_PADS])
{
    struct rn_chord grid[RN_PADS];
    for (unsigned h = 0; h < RN_ROWS; ++h) {
        unsigned n = t->count[h], k = take[h] < n ? take[h] : n ? n - 1 : 0;
        uint32_t rng = rn_cand_seed(n ? t->seed[h][k] : 0);
        rn_row_chords(&t->settings, &rng, grid);
        memcpy(&out[h * 4], &grid[h * 4], 4 * sizeof *out);
    }
}

/* ---- Sus, Color and Flip: rn_engine.h says what they are ---- */
enum { JOB_ROOT, JOB_THIRD, JOB_FIFTH, JOB_SEVENTH, JOB_NINTH, JOBS };
struct shape { int8_t iv[JOBS]; };      /* each job's semitones above the root, -1 for none */

static unsigned shape_mask(const struct shape *s)
{
    unsigned m = 0;
    for (unsigned j = 0; j < JOBS; ++j) if (s->iv[j] >= 0) m |= 1U << s->iv[j];
    return m;
}
static int root_of(const struct rn_settings *e, const struct rn_chord *c) { return mod(e->tonic + RN_SCALE[e->scale][c->degree], 12); }
/* Where the notes over the bass start. */
static unsigned uppers(const struct rn_settings *e) { return e->bass != RN_BASS_OFF; }
static unsigned dealt_mask(const struct rn_settings *e, const struct rn_chord *c)
{
    unsigned m = 0;
    int root = root_of(e, c);
    for (unsigned i = uppers(e); i < c->n; ++i) m |= 1U << mod(c->midis[i] - root, 12);
    return m;
}
/* What a family offers a dealt chord, in order; returns how many. */
static unsigned family_shapes(const struct rn_settings *e, const struct rn_chord *c, unsigned family, struct shape out[RN_STEPS])
{
    /* 0 is the scale's own third or seventh on that degree. */
    static const int8_t THIRD[RN_FAMILIES][5] = {{2, 5, 5, 5, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}};
    static const int8_t SEVENTH[RN_FAMILIES][5] = {{-1, -1, 10, 10, 0}, {-1, 9, -1, 0, 0}, {-1, 9, 10, 10, 0}};
    static const int8_t NINTH[RN_FAMILIES][5] = {{-1, -1, -1, 2, 0}, {-1, -1, 2, -1, 2}, {-1, -1, -1, 2, 0}};
    static const uint8_t MANY[RN_FAMILIES] = {4, 5, 4};
    int t[5];
    realize(RN_SCALE[e->scale], c->degree, Q_SEVENTH, t);
    int third = t[1] - t[0] == 3 ? 3 : 4, seventh = t[3] - t[0] == 11 ? 11 : 10;
    unsigned n = 0, dealt = dealt_mask(e, c);
    if (family == RN_FLIP_FAMILY) third = 7 - third;
    for (unsigned i = 0; i < MANY[family] && n < RN_STEPS; ++i) {
        struct shape *s = &out[n];
        s->iv[JOB_ROOT] = 0;
        s->iv[JOB_THIRD] = THIRD[family][i] ? THIRD[family][i] : (int8_t)third;
        s->iv[JOB_FIFTH] = 7;
        s->iv[JOB_SEVENTH] = SEVENTH[family][i] ? SEVENTH[family][i] : (int8_t)seventh;
        s->iv[JOB_NINTH] = NINTH[family][i];
        if (shape_mask(s) != dealt) ++n;        /* else the next is written over it */
    }
    return n;
}
unsigned rn_offered(const struct rn_settings *e, const struct rn_chord *c, unsigned family)
{
    struct shape s[RN_STEPS];
    return family_shapes(e, c, family, s);
}
unsigned rn_version_step(unsigned code, unsigned family, unsigned count)
{
    unsigned first = 1 + family * RN_STEPS;
    if (!count) return code;
    if (code < first || code >= first + RN_STEPS) return first;
    return code - first + 1 < count ? code + 1 : 0;
}
int rn_version_key(uint32_t held, int last)
{
    if (last >= 0 && (held >> last & 1U)) return last;
    for (int k = 0; k < RN_PADS; ++k) if (held >> k & 1U) return k;
    return -1;
}
static const char *shape_name(const struct shape *s)
{
    int t = s->iv[JOB_THIRD], v = s->iv[JOB_SEVENTH], nine = s->iv[JOB_NINTH] >= 0;
    if (t == 2) return "sus2";
    if (t == 5) return v == 10 ? nine ? "9sus4" : "7sus4" : "sus4";
    if (t == 3) return v == 9 ? "m6" : v == 10 ? nine ? "m9" : "m7" : v == 11 ? nine ? "mMaj9" : "mMaj7" : nine ? "madd9" : "m";
    return v == 9 ? "6" : v == 10 ? nine ? "9" : "7" : v == 11 ? nine ? "maj9" : "maj7" : nine ? "add9" : "";
}
/* The nearest way from one pitch class to another: -6 to 5 semitones. */
static int nearest(int from, int to) { return mod(to - from + 6, 12) - 6; }
unsigned rn_version(const struct rn_settings *e, const struct rn_chord *dealt, unsigned code, struct rn_chord *out,
                    uint32_t *outside)
{
    struct shape all[RN_STEPS];
    unsigned step = (code - 1) % RN_STEPS;
    *outside = 0;
    *out = *dealt;
    if (!code || code >= RN_CODES || !dealt->n || step >= family_shapes(e, dealt, (code - 1) / RN_STEPS, all)) return 0;
    const struct shape *s = &all[step];
    const int8_t *scale = RN_SCALE[e->scale];
    int root = root_of(e, dealt);
    unsigned first = uppers(e), n = dealt->n - first, mask = dealt_mask(e, dealt);
    /* Each pitch class's job in the chord as dealt, from the quality that stacks to exactly its notes. */
    uint8_t job[12];
    for (unsigned p = 0; p < 12; ++p) job[p] = p == 0 ? JOB_ROOT : p <= 5 ? JOB_THIRD : p <= 8 ? JOB_FIFTH : JOB_SEVENTH;
    for (unsigned q = 0; q < QUALS; ++q) {
        static const uint8_t STEP_JOB[9] = {JOB_ROOT, JOB_THIRD, JOB_THIRD, JOB_THIRD, JOB_FIFTH, JOB_SEVENTH, JOB_SEVENTH,
                                            JOB_NINTH, JOB_NINTH};
        int t[5];
        unsigned m = 0;
        realize(scale, dealt->degree, q, t);
        for (unsigned i = 0; i < QUAL_N[q]; ++i) m |= 1U << mod(t[i] - t[0], 12);
        if (m != mask) continue;
        for (unsigned i = 0; i < QUAL_N[q]; ++i) job[mod(t[i] - t[0], 12)] = STEP_JOB[QUAL_STEPS[q][i]];
        break;
    }
    int m[JOBS], sum = 0;
    unsigned c = 0, done = 0;
    for (unsigned i = 0; i < n; ++i) sum += dealt->midis[first + i];
    for (unsigned i = 0; i < n; ++i) {
        int at = dealt->midis[first + i], pc = mod(at - root, 12);
        unsigned j = job[pc];
        if (s->iv[j] >= 0 && !(done >> j & 1U)) { m[c++] = at + nearest(pc, s->iv[j]); done |= 1U << j; }
    }
    /* A job the version adds goes in the octave nearest the chord's middle, ties up. */
    for (unsigned j = 0; j < JOBS; ++j) {
        if (s->iv[j] < 0 || (done >> j & 1U)) continue;
        int at = root + s->iv[j];
        while ((at + 6) * (int)n <= sum) at += 12;
        while ((at - 6) * (int)n > sum) at -= 12;
        m[c++] = at;
    }
    sort(m, c);
    fit_range(m, c);
    unsigned k = 0;
    int bass_pc = root;
    if (first) {
        int b = dealt->midis[0], pc = mod(b - root, 12), iv = s->iv[job[pc]];
        b += nearest(pc, iv >= 0 ? iv : 0);
        while (b >= m[0]) b -= 12;
        while (b < BASS_FLOOR && b + 12 < m[0]) b += 12;
        out->midis[k++] = midi(b);
        bass_pc = mod(b, 12);
    }
    for (unsigned i = 0; i < c; ++i) out->midis[k++] = midi(m[i]);
    out->n = (uint8_t)k;
    int third = s->iv[JOB_THIRD];
    out->cls = third == 2 || third == 5 ? RN_SUS : third == 3 ? RN_MIN : s->iv[JOB_SEVENTH] == 10 ? RN_DOM : RN_MAJ;
    memset(out->letter, 0, sizeof out->letter);
    memset(out->roman, 0, sizeof out->roman);
    char *l = cat(cat(out->letter, NOTE[root]), shape_name(s));
    if (bass_pc != root) cat(cat(l, "/"), NOTE[bass_pc]);
    unsigned key = 0;
    for (unsigned i = 0; i < 7; ++i) key |= 1U << mod(e->tonic + scale[i], 12);
    for (unsigned i = 0; i < k; ++i) *outside |= 1U << (out->midis[i] % 12);
    *outside &= ~key;
    return code;
}
