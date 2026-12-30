/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* tools/rnparity's native half: app/render/rn_engine.c, the FM-1's port, compiled beside Wren for
 * MPC's vst/engine.h, which Wren for MPC's own tools/parity.py holds to render.html. Modes:
 *   page         reads cases from stdin and prints the port's grids as JSON, for rnparity.py to
 *                compare with the page's own code in JavaScriptCore
 *   engine N     N random cases, the port against engine.h, every chord
 *   takes        every setting the FM-1 reaches, the port's Rows takes (hashed rows, a few candidates
 *                at a time) against fill_takes from render_vst.c (whole chords compared), and the
 *                grid rn_takes_grid gives against the takes' own chords
 *   lengths      the longest letter and roman names, and the notes, over every setting and take
 *   versions     every version of every chord dealt over every setting, against Wren for MPC's versions.h
 *   time         how long one candidate grid takes on this Mac
 * A break can be planted with -DBREAK_* (rnparity.py --break), so each check is shown to fail. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "engine.h"
#include "versions.h"
#include "rn_engine.h"

static const char *CLS[] = {"maj", "min", "dom", "sus", "aug", "dim"};
/* render.html's romanLabel, as the FM-1 writes its numerals. */
static void roman_label(const char *in, char *out)
{
    static const char *const from[4] = {"\xc3\xb8" "7", "\xc2\xb0" "7", "\xc2\xb0", "+"},
                             *const to[4] = {"m7b5", "dim7", "dim", "aug"};
    char buf[64];
    strcpy(buf, in);
    for (int r = 0; r < 4; r++) {
        char *at = strstr(buf, from[r]);
        if (!at) continue;
        char tail[64];
        strcpy(tail, at + strlen(from[r]));
        strcpy(at, to[r]);
        strcat(at, tail);
    }
    strcpy(out, buf);
}
static void str(const char *s)
{
    putchar('"');
    for (; *s; s++) { if (*s == '"' || *s == '\\') putchar('\\'); putchar(*s); }
    putchar('"');
}
static struct rn_settings settings(int sc, int ge, int sz, int dv, int bs, int vl, int tonic)
{
    struct rn_settings e = {(uint8_t)sc, (uint8_t)ge, (uint8_t)dv, (uint8_t)bs, (uint8_t)vl, (uint8_t)sz, (uint8_t)tonic, 0};
    return e;
}
/* One chord, the port's against engine.h's; 1 when they agree. */
static int same_as_engine(const struct rn_chord *a, const eng_chord_t *b)
{
    char roman[64];
    roman_label(b->roman, roman);
    if (a->n != b->n || a->cls != b->cls || a->degree != b->degree) return 0;
    for (int k = 0; k < b->n; k++) if (a->midis[k] != b->midis[k]) return 0;
    return !strcmp(a->letter, b->letter) && !strcmp(a->roman, roman);
}

static int page_mode(void)
{
    int sc, ge, sz, dv, bs, vl, key, oct, first = 1;
    unsigned long seed;
    printf("[");
    while (scanf("%d %d %d %d %d %d %d %d %lu", &sc, &ge, &sz, &dv, &bs, &vl, &key, &oct, &seed) == 9) {
        struct rn_settings e = settings(sc, ge, sz, dv, bs, vl, 60 + key + 12 * oct);
        uint32_t rng = (uint32_t)seed;
        struct rn_chord ch[16];
        rn_row_chords(&e, &rng, ch);
        printf(first ? "[" : ",[");
        first = 0;
        for (int i = 0; i < 16; i++) {
            printf(i ? ",[[" : "[[");
            for (int k = 0; k < ch[i].n; k++) printf(k ? ",%d" : "%d", ch[i].midis[k]);
            printf("],");
            str(ch[i].letter); putchar(','); str(ch[i].roman); putchar(','); str(CLS[ch[i].cls]); putchar(']');
        }
        printf("]");
    }
    printf("]\n");
    return 0;
}

static uint32_t mix(uint32_t *x) { return rn_next(x); }
static int engine_mode(long cases)
{
    uint32_t r = 20261122;
    long bad = 0, chords = 0;
    for (long c = 0; c < cases; c++) {
        int sc = mix(&r) % 9, ge = mix(&r) % 7, sz = 3 + mix(&r) % 3, dv = mix(&r) % 3, bs = mix(&r) % 3, vl = mix(&r) % 2;
        int tonic = 60 + (int)(mix(&r) % 12) + 12 * ((int)(mix(&r) % 5) - 2);
        uint32_t seed = mix(&r) | 1, a = seed, b = seed;
        struct rn_settings e = settings(sc, ge, sz, dv, bs, vl, tonic);
        eng_t f = {sc, ge, dv, bs, vl, sz, tonic};
        struct rn_chord x[16];
        eng_chord_t y[16];
        rn_row_chords(&e, &a, x);
        row_chords(&f, &b, y);
        for (int i = 0; i < 16; i++, chords++)
            if (!same_as_engine(&x[i], &y[i])) {
                if (++bad <= 5) printf("MISMATCH setting %d %d %d %d %d %d tonic %d seed %u pad %d: %s %s against %s %s\n",
                                       sc, ge, sz, dv, bs, vl, tonic, seed, i + 1, x[i].letter, x[i].roman, y[i].letter, y[i].roman);
            }
        if (a != b && ++bad <= 5) printf("MISMATCH: the generators part after setting %d %d, seed %u\n", sc, ge, seed);
    }
    printf("engine: %ld grids, %ld chords against engine.h: %ld differ\n", cases, chords, bad);
    return bad != 0;
}

/* render_vst.c's fill_takes, whole chords compared, as the reference. */
struct ref_takes { int n[4]; int seed[4][RN_ROW_TAKES]; eng_chord_t c[4][RN_ROW_TAKES][4]; };
static int same_chord(const eng_chord_t *a, const eng_chord_t *b)
{
    return a->n == b->n && !memcmp(a->midis, b->midis, a->n * sizeof a->midis[0]) && !strcmp(a->letter, b->letter);
}
static void ref_fill(const eng_t *e, struct ref_takes *g)
{
    memset(g->n, 0, sizeof g->n);
    for (int c = 0; c < RN_ROW_SEARCH; c++) {
        int need = 0;
        for (int h = 0; h < 4; h++) need |= g->n[h] < RN_ROW_TAKES;
        if (!need) break;
        uint32_t rng = rn_cand_seed((unsigned)c);
        eng_chord_t grid[16];
        row_chords(e, &rng, grid);
        for (int h = 0; h < 4; h++) {
            if (g->n[h] >= RN_ROW_TAKES) continue;
            int dup = 0;
            for (int t = 0; t < g->n[h] && !dup; t++) {
                dup = 1;
                for (int k = 0; k < 4 && dup; k++) dup = same_chord(&g->c[h][t][k], &grid[h * 4 + k]);
            }
            if (!dup) { g->seed[h][g->n[h]] = c; memcpy(g->c[h][g->n[h]++], &grid[h * 4], sizeof g->c[0][0]); }
        }
    }
}
static int takes_mode(void)
{
    static struct ref_takes ref;
    static struct rn_takes mine;
    long settings_n = 0, bad = 0, grids_bad = 0, short_rows = 0, fewest = RN_ROW_TAKES;
    uint32_t r = 7;
    for (int sc = 0; sc < 9; sc++) for (int ge = 0; ge < 7; ge++) for (int sz = 3; sz <= 5; sz++)
    for (int dv = 0; dv < 3; dv++) for (int bs = 0; bs < 3; bs++) for (int vl = 0; vl < 2; vl++)
    for (int key = 0; key < 12; key++) for (int oct = 0; oct < 3; oct++) {
        int tonic = 60 + key + 12 * (oct - 2);     /* Wren for MPC's build(): Octave -1, 0, +1 */
        eng_t f = {sc, ge, dv, bs, vl, sz, tonic};
        struct rn_settings e = settings(sc, ge, sz, dv, bs, vl, tonic);
        ref_fill(&f, &ref);
        rn_takes_start(&mine, &e);
        while (!rn_takes_step(&mine, 1 + mix(&r) % 9)) {}
        settings_n++;
#ifdef BREAK_TAKES
        if (sc == 4 && ge == 2 && sz == 4 && dv == 1 && bs == 1 && vl == 0 && key == 5 && oct == 1 && mine.count[1] > 3)
            mine.seed[1][3] ^= 1;   /* one take of one row of one setting, renumbered */
#endif
        int ok = 1;
        for (int h = 0; h < 4; h++) {
            if (mine.count[h] != ref.n[h]) ok = 0;
            for (int t = 0; ok && t < ref.n[h]; t++) ok = mine.seed[h][t] == ref.seed[h][t];
            if (ref.n[h] < RN_ROW_TAKES) short_rows++;
            if (ref.n[h] < fewest) fewest = ref.n[h];
        }
        if (!ok && ++bad <= 5) printf("MISMATCH takes: setting %d %d %d %d %d %d tonic %d\n", sc, ge, sz, dv, bs, vl, tonic);
        /* A random take on each row, through rn_takes_grid, against the reference's own chords. */
        uint8_t take[4];
        for (int h = 0; h < 4; h++) take[h] = (uint8_t)(mix(&r) % (RN_ROW_TAKES + 3));
        struct rn_chord grid[16];
        rn_takes_grid(&mine, take, grid);
        for (int p = 0; p < 16; p++) {
            int h = p / 4, t = take[h] < ref.n[h] ? take[h] : ref.n[h] - 1;
            if (!same_as_engine(&grid[p], &ref.c[h][t][p % 4]) && ++grids_bad <= 5)
                printf("MISMATCH grid: setting %d %d %d %d %d %d tonic %d pad %d\n", sc, ge, sz, dv, bs, vl, tonic, p + 1);
        }
    }
    printf("takes: %ld settings, %ld differ; grids %ld differ; %ld rows found fewer than %d takes, the fewest %ld\n",
           settings_n, bad, grids_bad, short_rows, RN_ROW_TAKES, fewest);
    return bad || grids_bad;
}

static int lengths_mode(void)
{
    static struct rn_takes mine;
    size_t letter = 0, roman = 0;
    int most_notes = 0, lo = 127, hi = 0;
    char longest_l[RN_NAME] = "", longest_r[RN_NAME] = "";
    for (int sc = 0; sc < 9; sc++) for (int ge = 0; ge < 7; ge++) for (int sz = 3; sz <= 5; sz++)
    for (int dv = 0; dv < 3; dv++) for (int bs = 0; bs < 3; bs++) for (int vl = 0; vl < 2; vl++)
    for (int key = 0; key < 12; key++) for (int oct = 0; oct < 3; oct++) {
        struct rn_settings e = settings(sc, ge, sz, dv, bs, vl, 60 + key + 12 * (oct - 2));
        rn_takes_start(&mine, &e);
        while (!rn_takes_step(&mine, 160)) {}
        for (int t = 0; t < RN_ROW_TAKES; t++) {
            uint8_t take[4] = {(uint8_t)t, (uint8_t)t, (uint8_t)t, (uint8_t)t};
            struct rn_chord g[16];
            rn_takes_grid(&mine, take, g);
            for (int p = 0; p < 16; p++) {
                if (strlen(g[p].letter) > letter) { letter = strlen(g[p].letter); strcpy(longest_l, g[p].letter); }
                if (strlen(g[p].roman) > roman) { roman = strlen(g[p].roman); strcpy(longest_r, g[p].roman); }
                if (g[p].n > most_notes) most_notes = g[p].n;
                for (int k = 0; k < g[p].n; k++) { if (g[p].midis[k] < lo) lo = g[p].midis[k]; if (g[p].midis[k] > hi) hi = g[p].midis[k]; }
            }
        }
    }
    printf("lengths: longest letter %zu (%s), longest roman %zu (%s), at most %d notes, MIDI %d to %d\n",
           letter, longest_l, roman, longest_r, most_notes, lo, hi);
    return letter >= RN_NAME || roman >= RN_NAME || most_notes > RN_NOTES;
}

/* Sus, Color and Flip against Wren for MPC's versions.h: what each family offers, and each version's
 * notes, name, class and notes out of the key, on every chord of candidate grids over every setting. */
static int versions_mode(void)
{
    long versions = 0, dealt_n = 0, bad = 0;
    size_t longest = 0;
    char longest_l[RN_NAME] = "";
    uint32_t r = 12;
    for (int sc = 0; sc < 9; sc++) for (int ge = 0; ge < 7; ge++) for (int sz = 3; sz <= 5; sz++)
    for (int dv = 0; dv < 3; dv++) for (int bs = 0; bs < 3; bs++) for (int vl = 0; vl < 2; vl++)
    for (int key = 0; key < 12; key++) {
        int tonic = 60 + key + 12 * ((int)(mix(&r) % 3) - 2);
        struct rn_settings e = settings(sc, ge, sz, dv, bs, vl, tonic);
        eng_t f = {sc, ge, dv, bs, vl, sz, tonic};
        uint32_t seed = mix(&r) | 1, a = seed, b = seed;
        struct rn_chord x[16];
        eng_chord_t y[16];
        rn_row_chords(&e, &a, x);
        row_chords(&f, &b, y);
        const int8_t *scale = ENG_SCALE[sc];
        for (int i = 0; i < 16; i++, dealt_n++) {
            int first = bs != 0, root = eng_mod(tonic + scale[y[i].degree % 7], 12);
            unsigned mask = 0;
            for (int k = first; k < y[i].n; k++) mask |= 1u << eng_mod(y[i].midis[k] - root, 12);
            for (unsigned code = 0; code <= RN_CODES; code++) {
                struct rn_chord v;
                uint32_t outside;
                unsigned played = rn_version(&e, &x[i], code, &v, &outside);
                int ok = 1, fam = code ? (int)(code - 1) / VER_STEPS : 0, step = code ? (int)(code - 1) % VER_STEPS : 0;
                ver_shape_t shapes[VER_STEPS];
                int count = fam < VER_FAMILIES ? ver_family(scale, y[i].degree, mask, fam, shapes) : 0;
                if (code && fam < VER_FAMILIES) ok &= rn_offered(&e, &x[i], (unsigned)fam) == (unsigned)count;
                if (!code || step >= count) ok &= !played && !outside && !memcmp(&v, &x[i], sizeof v);
                else {
                    int notes[8], n;
                    char name[32], names[64], mine[64] = "";
                    n = ver_voice(&y[i], first, scale, tonic, y[i].degree, &shapes[step], notes, name, sizeof name);
                    ver_outside(notes, n, scale, tonic, root, names, sizeof names);
                    for (int k = 0; k < 12; k++) {
                        int pc = eng_mod(root + k, 12);
                        if (!(outside >> pc & 1)) continue;
                        if (mine[0]) strcat(mine, " ");
                        strcat(mine, ENG_NOTE[pc]);
                    }
                    ok &= played == code && v.n == n && !strcmp(v.letter, name) && !strcmp(mine, names) &&
                          v.cls == ver_class(&shapes[step]) && v.degree == y[i].degree;
                    for (int k = 0; k < n && k < v.n; k++) ok &= v.midis[k] == notes[k];
                    if (strlen(v.letter) > longest) { longest = strlen(v.letter); strcpy(longest_l, v.letter); }
                    versions++;
                }
                if (!ok && ++bad <= 5) printf("MISMATCH version %u of %s: setting %d %d %d %d %d %d tonic %d, got %s\n", code,
                                              x[i].letter, sc, ge, sz, dv, bs, vl, tonic, v.letter);
            }
        }
    }
    printf("versions: %ld of %ld chords against versions.h: %ld differ; the longest name %zu (%s)\n", versions, dealt_n, bad,
           longest, longest_l);
    return bad != 0;
}

static int time_mode(void)
{
    struct rn_settings e = settings(1, 4, 5, 1, 2, 0, 57);
    struct rn_chord g[16];
    uint32_t rng = 1;
    clock_t t0 = clock();
    long n = 200000;
    for (long i = 0; i < n; i++) rn_row_chords(&e, &rng, g);
    double us = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e6 / n;
    printf("time: one candidate grid takes %.2f us on this Mac\n", us);
    return 0;
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "";
    if (!strcmp(mode, "page")) return page_mode();
    if (!strcmp(mode, "engine")) return engine_mode(argc > 2 ? atol(argv[2]) : 200000);
    if (!strcmp(mode, "takes")) return takes_mode();
    if (!strcmp(mode, "lengths")) return lengths_mode();
    if (!strcmp(mode, "versions")) return versions_mode();
    if (!strcmp(mode, "time")) return time_mode();
    fprintf(stderr, "driver page | engine N | takes | lengths | versions | time\n");
    return 2;
}
