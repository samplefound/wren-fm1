/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* Modified 2026-11-22 for Wren x FM-1: the FM-1 boots into Wren, Sample Found's chord generator,
 * and makes no sound of its own. Its sixteen white keys play Wren's 4 by 4 grid of chords as MIDI on
 * channel 1, over USB and Bluetooth at once, to the OP-1 Field (app/render/rn_play.c), only while a
 * key is held, or while the arp's Hold keeps it. Three screens, ROWS, CHORD and FEEL, and the intro,
 * drawn as mockup 1 has them (mockups/render-fm1, approved by Worn PK that day: ROWS is layout A). The
 * ARP screen, the black keys' Sus, Color, Flip, Voice and Hold, and the arp came 2026-12-28, as
 * mockups/wren-arp draws them, approved by Worn PK that day too. This file was Frank x FM-1's
 * (samplefound/FM-1 at 4c9bce1); what stays of it is the band painter, the
 * intro's machinery and the SAVE record's two copies. Frank's engine, kits and effects are gone.
 *
 * All drawing and edits run on app_control, the 10 ms control pass, so drawing stays small: the
 * marking pass marks a part of the page only when what it shows changed, and a band's pass composes
 * just that band from the page's background up. */
#include "instrument.h"
#include "fm1_engine_control.h"
#include "render/rn_engine.h"
#include "render/rn_play.h"
#include <stddef.h>
#include <string.h>
/* Frank's screen, the player palette of samplefound.com, with web Wren's five chord colors
 * lifted for the dark screen as Frank's drum colors were: major red (Frank's kick), dominant
 * plum (its ghosts) and augmented green (its hats), and two new ones, minor teal and sus orange.
 * A dim7 chord, the one class without a band, is drawn in ink. The page sets one of four
 * such sets (palettes.h; Worn PK, 2026-12-28), and this is the first. The startup keeps its own. */
#include "palettes.h"
static const uint8_t class_colors[6] = {MAJ, MIN, DOM, SUS, AUG, INK};
/* Compose the final pixels before touching the LCD. Sixteen rows cost 7,680
 * bytes; unchanged bands and unchanged horizontal margins are not transferred.
 * A page change never exposes the temporary background clear on the panel. */
enum { PAINT_ROWS = 16, PAINT_BANDS = FM1_SCREEN_HEIGHT / PAINT_ROWS };
_Static_assert(FM1_SCREEN_WIDTH * PAINT_ROWS <= FM1_SCREEN_DMA_PIXELS, "LCD band capacity");
static uint16_t paint_pixels[FM1_SCREEN_WIDTH * PAINT_ROWS];
static uint8_t paint_left[PAINT_BANDS], paint_right[PAINT_BANDS];
static unsigned paint_rendering, paint_top, paint_next, paint_x, paint_end;
static uint32_t paint_priority;
static void paint_mark(unsigned x, unsigned y, unsigned w, unsigned h)
{
    for (unsigned b = y / PAINT_ROWS; b <= (y + h - 1) / PAINT_ROWS && b < PAINT_BANDS; ++b) {
        paint_priority |= 1U << b;
        if (x < paint_left[b]) paint_left[b] = (uint8_t)x;
        if (x + w > paint_right[b]) paint_right[b] = (uint8_t)(x + w);
    }
}
/* Many LCD pages share this bounded fill; keep a single native copy. */
static __attribute__((noinline)) void paint_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    if (!w || !h || x >= FM1_SCREEN_WIDTH || y >= FM1_SCREEN_HEIGHT) return;
    if (w > FM1_SCREEN_WIDTH - x) w = FM1_SCREEN_WIDTH - x;
    if (h > FM1_SCREEN_HEIGHT - y) h = FM1_SCREEN_HEIGHT - y;
    if (!paint_rendering) { paint_mark(x, y, w, h); return; }
    if (x >= paint_end || x + w <= paint_x) return;
    unsigned right = x + w < paint_end ? x + w : paint_end;
    if (x < paint_x) x = paint_x;
    color = shade(color);
    unsigned first = y < paint_top ? paint_top : y;
    unsigned end = y + h < paint_top + PAINT_ROWS ? y + h : paint_top + PAINT_ROWS;
    for (unsigned row = first; row < end; ++row)
        for (unsigned col = x; col < right; ++col)
            paint_pixels[(row - paint_top) * (paint_end - paint_x) + col - paint_x] = color;
}
/* The MPC plugin's lettering (tools/genfont): the text is IBM Plex Mono, 10 px to a letter, so the
 * line from x 8 to 232 holds 22, and the chord's name is Oswald. Text is placed by the top of its
 * capitals, 12 px tall in the text and 25 in the name. */
#include "letters.h"
#ifdef FM1_HOST_TEST
/* tools/screens: every string drawn must end inside the box its caller gives it. */
static unsigned fit_failures;
static char fit_last[8][32];
static void fit_failed(const char *s)
{
    for (unsigned i = 0; i < 8 && i < fit_failures; ++i)
        if (!strncmp(fit_last[i], s, sizeof fit_last[i] - 1)) return;
    if (fit_failures < 8) strncpy(fit_last[fit_failures], s, sizeof fit_last[0] - 1);
    ++fit_failures;
}
#define FIT(ok, s) do { if (!(ok)) fit_failed(s); } while (0)
#else
#define FIT(ok, s) do { (void)sizeof(ok); (void)(s); } while (0)     /* sizeof: nothing is worked out */
#endif
/* Draws s with its capitals' top at `top` and returns its width; `right` is the edge of the box
 * it must fit. Band passes only: the marking pass marks a whole part of the page instead. */
static __attribute__((noinline)) unsigned vt(unsigned x, unsigned top, const char *s, uint16_t ink, unsigned right)
{
    unsigned w = lt_width(s);
    FIT(x + w <= right && right <= FM1_SCREEN_WIDTH, s);
    lt_draw(x, top, s, shade(ink));
    return w;
}
/* Right-aligned at `right`, kept clear of whatever ends at `left`; returns where it starts. */
static unsigned vt_right(unsigned right, unsigned top, const char *s, uint16_t ink, unsigned left)
{
    unsigned w = lt_width(s), x = w > right ? 0 : right - w;
    FIT(x >= left, s);
    vt(x, top, s, ink, right);
    return x;
}
/* A part of the page. The marking pass marks its box when its signature changed; a band's pass
 * answers whether the box meets the band, that is, whether to draw it now. */
enum { SIG_HEAD, SIG_NAME, SIG_LINE, SIG_NOTES, SIG_GRID, SIG_LIST = SIG_GRID + 4, SIG_OUT = SIG_LIST + 8,
       SIG_CHANNEL, SIG_VERSION, SIG_STRIP, SIG_INTRO = SIG_STRIP + 4, SIGS };
struct draw_cache { unsigned shown_page; uint32_t sig[SIGS]; };
static struct draw_cache saved_cache, band_cache, *cache = &saved_cache;
static unsigned element(unsigned id, uint32_t sig, unsigned x, unsigned y, unsigned w, unsigned h)
{
    if (paint_rendering)
        return y < paint_top + PAINT_ROWS && y + h > paint_top && x < paint_end && x + w > paint_x;
    if (cache->sig[id] != sig) { cache->sig[id] = sig; paint_mark(x, y, w, h); }
    return 0;
}
static uint32_t signature(uint32_t seed, const void *bytes, unsigned n)
{
    const uint8_t *p = bytes;
    for (unsigned i = 0; i < n; ++i)
        seed = seed * 33U + p[i];
    return seed;
}
static uint32_t text_signature(uint32_t seed, const char *s) { return signature(seed, s, (unsigned)strlen(s)); }
static char *put(char *at, const char *s)
{
    while (*s) *at++ = *s++;
    *at = 0;
    return at;
}
/* A whole number, with its sign when `sign` asks for one ("+2", "0" stays "+0"). */
static char *put_number(char *at, int value, unsigned sign)
{
    char digits[12];
    unsigned n = value < 0 ? (unsigned)-value : (unsigned)value, k = 0;
    if (value < 0) *at++ = '-';
    else if (sign) *at++ = '+';
    do { digits[k++] = (char)('0' + n % 10); n /= 10; } while (n);
    while (k) *at++ = digits[--k];
    *at = 0;
    return at;
}
static __attribute__((noinline)) int clamp(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

/* ---- Wren's settings, their words, and the grid ---- */
/* The words are the mockup's, which are Wren for MPC's in capitals; the short ones fit the knob
 * strip's columns. */
static const char *const NOTE[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const SCALE_NAME[RN_SCALES] = {"MAJOR", "NATURAL MINOR", "DORIAN", "PHRYGIAN", "LYDIAN",
    "MIXOLYDIAN", "LOCRIAN", "HARMONIC MINOR", "MELODIC MINOR"};
static const char *const SCALE_CODE[RN_SCALES] = {"MAJ", "MIN", "DOR", "PHR", "LYD", "MIX", "LOC", "HMIN", "MMIN"};
static const char *const GENRE_NAME[RN_GENRES] = {"AMBIENT", "GOSPEL", "HOUSE", "LO-FI / BOOM BAP", "NEO-SOUL / R&B",
    "POP / ROCK", "TRAP"};
static const char *const GENRE_SHORT[RN_GENRES] = {"AMBI", "GOSP", "HOUSE", "LO-FI", "NEO", "POP", "TRAP"};
static const char *const SIZE_NAME[3] = {"TRIAD", "7TH", "9TH"};
static const char *const DEV_NAME[3] = {"TIGHT", "BALANCED", "LOOSE"}, *const DEV_SHORT[3] = {"TIGHT", "BAL", "LOOSE"};
static const char *const BASS_NAME[3] = {"OFF", "ROOT", "CHORD TONE"}, *const BASS_SHORT[3] = {"OFF", "ROOT", "TONE"};
static const char *const HUM_NAME[RN_HUMANIZES] = {"MECHANICAL", "RIGID", "LOOSE", "SLOPPY", "DRUNK"},
                  *const HUM_SHORT[RN_HUMANIZES] = {"MECH", "RIGID", "LOOSE", "SLOP", "DRUNK"};
static const char *const STRUM_NAME[RN_STRUMS] = {"OFF", "TIGHT", "MEDIUM", "WIDE", "ROLL"},
                  *const STRUM_SHORT[RN_STRUMS] = {"OFF", "TIGHT", "MED", "WIDE", "ROLL"};
static const char *const DIR_NAME[RN_DIRECTIONS] = {"UP", "DOWN", "OUTSIDE-IN", "INSIDE-OUT", "RANDOM"},
                  *const DIR_SHORT[RN_DIRECTIONS] = {"UP", "DOWN", "OUT", "IN", "RAND"};
static const char *const VL_NAME[2] = {"OFF", "ON"}, *const OCT_NAME[3] = {"-1", "0", "+1"};
/* Found OS's names, which the Field's Wren uses too. */
static const char *const PATTERN_NAME[RN_PATTERNS] = {"UP", "DOWN", "UP DOWN", "DOWN UP", "UP DOWN RPT", "DOWN UP RPT",
    "RANDOM", "THUMB UP", "THUMB DOWN", "THUMB UP DOWN", "THUMB DOWN UP", "PINKY UP", "PINKY DOWN", "PINKY UP DOWN",
    "PINKY DOWN UP", "SKIP UP", "SKIP DOWN", "SKIP UP DOWN", "SKIP DOWN UP", "CONVERGE", "DIVERGE", "CONVERGE DIVERGE",
    "DIVERGE CONVERGE", "AS PLAYED", "AS PLAYED REVERSE"};
static const char *const RATE_NAME[RN_RATES] = {"1/4", "1/4T", "1/8", "1/8T", "1/16", "1/16T", "1/32", "1/32T"};
static const char *const FAMILY_NAME[RN_FAMILIES] = {"SUS", "COLOR", "FLIP"};
/* Every setting SAVE keeps. Size is 0 to 2 for 3 to 5 notes; Octave 0 to 2 for -1, 0 and +1. Each
 * white key keeps its own voicing, in clicks: one click is one inversion and a chord's note count of
 * them an octave, as on Wren for MPC, held to 50 either way. */
enum { VOICING_MOST = 50 };
struct settings {
    uint8_t genre, size, dev, bass, hum, strum, dir, vl, scale, key, oct, zero;
    uint8_t rows[RN_ROWS];
    int8_t voicing[RN_PADS];
    /* Since 1.0: each key's Sus, Color or Flip version (rn_version's code), and the arp. A record from
     * before ends above this line, and takes DEFAULTS from here on. */
    uint8_t version[RN_PADS];
    struct rn_arp arp;
    uint8_t palette;            /* the color set, copied from palettes.h's own when it's saved */
};
/* Wren for MPC's start: Lo-fi in A natural minor, Size and Bass at Lo-fi's own, Strum at Tight. The arp is off, at Up,
 * 1/16, one octave, a 60 percent gate and 92 BPM. The colors start on Neon, the MPC plugin's look (Worn PK, 2026-12-28). */
enum { START_SET = 1 };
static const struct settings DEFAULTS = {3, 1, RN_DEV_BALANCED, RN_BASS_ROOT, 0, 1, RN_DIR_UP, 0, 1, 9, 1, 0, {0}, {0},
                                         {0}, {0, 0, 4, 1, 12, 0, 92}, START_SET};
static struct settings set;
/* The web's genre picker sets Size and Bass to the genre's own, which is how it teaches what a genre
 * is, and stops doing it to either once that one is moved by hand (render_vst.c, setParameter). As
 * on the web and the MPC, the hand's move is forgotten at power off. */
static unsigned size_touched, bass_touched;
static struct rn_settings engine_settings(void)
{
    /* Wren for MPC's build(): the page's root of 60, plus the key, plus the octave, its 0 an
     * octave under the page's (Worn PK's call for the MPC, 2026-09-29). */
    struct rn_settings e = {set.scale, set.genre, set.dev, set.bass, set.vl, (uint8_t)(set.size + 3),
                            (uint8_t)(60 + set.key + 12 * (set.oct - 2)), 0};
    return e;
}
/* The Rows takes for the settings, searched a few candidates a pass, and the grid the keys play. A
 * search under way leaves the last grid playing; the new one takes its place when the search ends. */
static struct rn_takes takes;
static struct rn_chord grid[RN_PADS];
/* What each key plays: its chord of the grid, or the Sus, Color or Flip version of it the key keeps,
 * with the code played (0 as dealt, also where the chord offers no such version, and then the key keeps
 * its code) and the notes out of the key. The settings are the grid's own, since a search may be on. */
static struct rn_settings grid_settings;
static struct rn_chord plays[RN_PADS];
static uint8_t playing[RN_PADS];
static uint32_t outside[RN_PADS];
static uint8_t grid_scale, grid_rows[RN_ROWS];
static unsigned grid_ready, search_begun;
static uint32_t search_started, search_ms, grid_revision;
static void version_apply(unsigned k)
{
    playing[k] = (uint8_t)rn_version(&grid_settings, &grid[k], set.version[k], &plays[k], &outside[k]);
    ++grid_revision;
}
static void grid_build(void)
{
    for (unsigned h = 0; h < RN_ROWS; ++h)
        if (set.rows[h] >= takes.count[h]) set.rows[h] = (uint8_t)(takes.count[h] ? takes.count[h] - 1 : 0);
    rn_takes_grid(&takes, set.rows, grid);
    memcpy(grid_rows, set.rows, sizeof grid_rows);
    grid_settings = takes.settings;
    grid_scale = takes.settings.scale;
    grid_ready = 1;
    for (unsigned k = 0; k < RN_PADS; ++k) version_apply(k);
}
static void search_poll(uint32_t now)
{
    struct rn_settings e = engine_settings();
    if (!search_begun || memcmp(&e, &takes.settings, sizeof e)) {
        rn_takes_start(&takes, &e);
        search_begun = 1;
        search_started = now;
    }
    if (!rn_takes_done(&takes)) {
        /* About 2 ms of search a pass. The Mac's simulator holds its clock still through a pass, so
         * the count stops it there. */
        uint32_t start = fm1_millis();
        for (unsigned n = 0; n < 40 && !rn_takes_step(&takes, 1); ++n)
            if (fm1_millis() - start >= 2U) break;
        if (!rn_takes_done(&takes)) return;
        search_ms = fm1_millis() - search_started;
        grid_build();
        return;
    }
    if (memcmp(grid_rows, set.rows, sizeof grid_rows)) grid_build();
}
static void sort_notes(int *m, unsigned n)
{
    for (unsigned a = 1; a < n; ++a)
        for (unsigned b = a; b > 0 && m[b] < m[b - 1]; --b) { int t = m[b]; m[b] = m[b - 1]; m[b - 1] = t; }
}
/* Key `key`'s chord voiced `steps` clicks from the chord as made (render_vst.c, apply_voicing and
 * voice): every n clicks an octave, the clicks between it inversions, the lowest note up an octave
 * a click. A voicing that would leave MIDI 12 to 108 isn't taken; the nearest one toward the chord
 * as made that fits is. Returns the note count; *taken is the clicks taken. */
static unsigned voiced(unsigned key, int steps, uint8_t out[RN_NOTES], int *taken)
{
    const struct rn_chord *c = &plays[key];
    unsigned n = c->n;
    *taken = 0;
    if (!n || n > RN_NOTES) return 0;
    int m[RN_NOTES];
    for (unsigned k = 0; k < n; ++k) m[k] = c->midis[k];
    sort_notes(m, n);
    for (int k = steps;; k += k > 0 ? -1 : 1) {
        int t[RN_NOTES], oct = k >= 0 ? k / (int)n : -((-k + (int)n - 1) / (int)n), inv = k - oct * (int)n;
        for (unsigned i = 0; i < n; ++i) t[i] = m[i] + 12 * oct;
        for (int i = 0; i < inv; ++i) { t[0] += 12; sort_notes(t, n); }
        if (!k || (t[0] >= 12 && t[n - 1] <= 108)) {
            for (unsigned i = 0; i < n; ++i) out[i] = (uint8_t)clamp(t[i], 0, 127);
            *taken = k;
            return n;
        }
    }
}

/* ---- The screens and their keys ---- */
/* HOME opens ROWS, EDIT CHORD and FX FEEL (Worn PK, 2026-11-22: the FX button's screen is FEEL,
 * since the FM-1 has a PLAY button). ARP opens the arp's, and pressed again there turns it on or off. */
enum { ROWS, CHORD, FEEL, ARPS, INTRO_TITLE, INTRO_CREDIT };    /* the intro's are pages only */
enum { OCT_DOWN, OCT_UP, FX_KEY, SCL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC };
enum { E_SELECT, E_ALGORITHM, E_K1, E_PRESETS = 6 };      /* fm1_controls' encoders */
#define BUTTON(b) (1U << (b))
/* The 16 white keys, F3 to G5, as bits of fm1_controls.keys: key 1 is F3, the left of row 1. */
static const uint8_t white_keys[RN_PADS] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
/* The 11 black keys, F#3 to F#5: Sus, Color and Flip on each group of three, Voice - and + on each
 * group of two, so a set is near either hand, and Hold on the last. */
enum { DO_SUS, DO_COLOR, DO_FLIP, DO_VOICE_DOWN, DO_VOICE_UP, DO_HOLD, BLACK_KEYS = 11 };
static const uint8_t black_keys[BLACK_KEYS] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
static const uint8_t black_does[BLACK_KEYS] = {DO_SUS, DO_COLOR, DO_FLIP, DO_VOICE_DOWN, DO_VOICE_UP,
                                               DO_SUS, DO_COLOR, DO_FLIP, DO_VOICE_DOWN, DO_VOICE_UP, DO_HOLD};
/* The lines a notice can light: CHORD's eight, FEEL's four and ARP's seven. NO_LINE notices are SAVE's, the flash's
 * and PLAY A KEY FIRST, which on every screen but ROWS cover the header for their time (Worn PK's pick,
 * 2026-11-22) and on ROWS sit on the line under the chord's name, as the mockup draws them. */
enum { L_GENRE, L_SIZE, L_DEV, L_BASS, L_SCALE, L_KEY, L_OCT, L_VOICING, L_HUM, L_STRUM, L_DIR, L_VL,
       L_ARP, L_PATTERN, L_RATE, L_OCTAVES, L_GATE, L_TEMPO, L_HOLD, NO_LINE };
enum { N_SAVING, N_SAVED, N_PLAY_FIRST, N_HOLD_FIRST, N_MIDI_OUT_FULL, N_SAMPLE_SPACE, N_FLASH_BUSY, N_FLASH_NOT_READY,
       N_FLASH_ERROR, NOTICES };
static const char *const notices[NOTICES] = {"SAVING", "SAVED", "PLAY A KEY FIRST", "HOLD A KEY FIRST", "MIDI OUT FULL: RESET",
    "REDUCE SAMPLE BANK", "FLASH BUSY - RETRY", "FLASH NOT READY", "FLASH ERROR - RETRY"};

static unsigned screen, booted, intro, quiet;
static int last_key = -1;
static uint32_t intro_at, quiet_at, frame_ms, frame_time, held_keys, resets_seen;
static uint64_t led_cache;
static uint32_t previous_buttons, previous_keys, blocked_keys;
static char notice_text[32];
static unsigned notice_line_id, notice_on;
static uint32_t notice_until;
static void set_notice(const char *text, unsigned line, uint32_t now, uint32_t ms)
{
    strncpy(notice_text, text, sizeof notice_text - 1);
    notice_text[sizeof notice_text - 1] = 0;
    notice_line_id = line;
    notice_on = 1;
    notice_until = now + ms;
}

/* Wren's own record, in the two 4 KB sectors Frank x FM-1 keeps its record in (the first two of
 * the DX7 library's, which this firmware leaves free: instrument.h, GROOVE_LIBRARY_OFFSET). SAVE
 * writes the copy that isn't the newest, so a power cut or a failed write mid-save leaves the last
 * one whole, and writes nothing when the newest already holds what would be saved. Boot reads the
 * newest valid copy. Its magic isn't Frank's, so each firmware reads the other's record as none:
 * a return to Frank finds its settings gone, as settled 2026-11-22. The sample bank and the kits'
 * values in the last two sectors are left alone. */
enum { RECORD_MAGIC = 0x524e5246U, RECORD_VERSION = 2, RECORD_COPIES = 2, SAMPLE_BANK_MAGIC = 0x53314d46U };
_Static_assert(GROOVE_SAMPLE_OFFSET + GROOVE_SAMPLE_LIMIT <= GROOVE_LIBRARY_OFFSET,
               "no bank the workbench can write reaches the records");
_Static_assert(GROOVE_LIBRARY_OFFSET + RECORD_COPIES * FM1_FLASH_SECTOR_BYTES <= GROOVE_TUNING_OFFSET,
               "the records stay inside the DX7 library's sectors");
struct record {
    uint32_t magic, version, sequence, crc;
    struct settings settings;
};
_Static_assert(sizeof(struct record) == 16 + 56, "the record has no padding");
/* The betas' record, version 1, ends before the keys' versions and the arp. */
enum { RECORD_1_BYTES = offsetof(struct record, settings) + offsetof(struct settings, version) };
_Static_assert(RECORD_1_BYTES == 16 + 32, "version 1's record is as the betas wrote it");
static struct record saved_record;          /* what the newest copy in flash holds, or zero */
static uint32_t record_crc(const struct record *r)
{
    struct record copy = *r;
    copy.crc = 0;
    return ~groove_crc32(~0U, &copy, r->version == 1 ? RECORD_1_BYTES : sizeof copy);
}
static unsigned settings_valid(const struct settings *s)
{
    unsigned ok = s->genre < RN_GENRES && s->size < 3 && s->dev < 3 && s->bass < 3 && s->hum < RN_HUMANIZES &&
                  s->strum < RN_STRUMS && s->dir < RN_DIRECTIONS && s->vl < 2 && s->scale < RN_SCALES &&
                  s->key < RN_KEYS && s->oct < 3 && !s->zero && s->palette < PALETTES && s->arp.on < 2 &&
                  s->arp.pattern < RN_PATTERNS && s->arp.rate < RN_RATES && s->arp.octaves - 1U < RN_ARP_OCTAVES &&
                  s->arp.gate - 1U < RN_GATES && s->arp.hold < 2 && s->arp.tempo >= RN_TEMPO_LOW &&
                  s->arp.tempo <= RN_TEMPO_HIGH;
    for (unsigned h = 0; h < RN_ROWS; ++h) ok &= s->rows[h] < RN_ROW_TAKES;
    for (unsigned k = 0; k < RN_PADS; ++k) ok &= s->voicing[k] >= -VOICING_MOST && s->voicing[k] <= VOICING_MOST && s->version[k] < RN_CODES;
    return ok;
}
/* Positive when a legacy sample bank runs into either copy's sector, as project.c guards the
 * tuning sector; negative on a read error, or when the user flash isn't there or is smaller than the
 * instrument's layout (FLASH NOT READY, where Frank said REDUCE SAMPLE BANK: the critic). */
static int bank_overlaps(void)
{
    uint32_t bank[3];
    if (fm1_flash_size() < GROOVE_FLASH_BYTES) return FM1_FLASH_UNAVAILABLE;
    int r = fm1_flash_read(GROOVE_SAMPLE_OFFSET, bank, sizeof bank);
    return r ? r : bank[0] == SAMPLE_BANK_MAGIC && bank[2] > GROOVE_SAMPLE_LIMIT;
}
/* Reads both copies into r; *newest is the index of the newest valid one, or -1. A copy that
 * can't be read counts as invalid and leaves the other standing; busy flash is tried again
 * later, and the error is returned only when neither copy could be read. */
static int records(struct record r[RECORD_COPIES], int *newest)
{
    int error = 0;
    unsigned unread = 0;
    *newest = -1;
    for (unsigned i = 0; i < RECORD_COPIES; ++i) {
        int e = fm1_flash_read(GROOVE_LIBRARY_OFFSET + i * FM1_FLASH_SECTOR_BYTES, &r[i], sizeof r[i]);
        if (e == FM1_FLASH_BUSY) return e;
        if (e) {
            error = e;
            ++unread;
            memset(&r[i], 0, sizeof r[i]);
            continue;
        }
        unsigned valid = r[i].magic == RECORD_MAGIC && (r[i].version == RECORD_VERSION || r[i].version == 1) &&
                         r[i].crc == record_crc(&r[i]);
        if (valid && r[i].version == 1)
            memcpy(r[i].settings.version, DEFAULTS.version, sizeof(struct settings) - offsetof(struct settings, version));
        valid = valid && settings_valid(&r[i].settings);
        if (valid && (*newest < 0 || (int32_t)(r[i].sequence - r[*newest].sequence) > 0)) *newest = (int)i;
    }
    return unread == RECORD_COPIES ? error : 0;
}
/* SAVE's write, or with color_only the color set alone, over whatever else is saved. */
static int record_write(unsigned color_only)
{
    int r = bank_overlaps(), newest;
    if (r) return r < 0 ? r : GROOVE_PROJECT_TUNING_SPACE;
    struct record stored[RECORD_COPIES], next;
    r = records(stored, &newest);
    if (r) return r;
    memset(&next, 0, sizeof next);
    next.magic = RECORD_MAGIC;
    next.version = RECORD_VERSION;
    next.settings = !color_only ? set : newest >= 0 ? stored[newest].settings : DEFAULTS;
    next.settings.palette = palette;
    if (newest >= 0 && !memcmp(&next.settings, &stored[newest].settings, sizeof next.settings)) {
        saved_record = stored[newest];
        return 0;
    }
    unsigned target = newest == 0;
    next.sequence = newest >= 0 ? stored[newest].sequence + 1U : 1U;
    next.crc = record_crc(&next);
    uint32_t address = GROOVE_LIBRARY_OFFSET + target * FM1_FLASH_SECTOR_BYTES;
    r = fm1_flash_erase(address);
    if (!r) r = fm1_flash_write(address, &next, sizeof next);
    if (r) memset(&saved_record, 0, sizeof saved_record);
    else saved_record = next;
    return r;
}

/* ---- Drawing ---- */
/* The header: the key and scale at the left, the three screens' tabs at the right, the open one on
 * a chip; on ARP, its chip alone. On CHORD, FEEL and ARP a notice with no line of its own covers it for its time. */
static unsigned header_notice(void)
{
    if (!notice_on || screen == ROWS) return 0;
    if (notice_line_id == NO_LINE) return 1;
    unsigned of = notice_line_id < L_HUM ? CHORD : notice_line_id < L_ARP ? FEEL : ARPS;
    return of != screen;
}
static void header(void)
{
    unsigned over = header_notice();
    uint32_t sig = over ? text_signature(0x6e6f74U, notice_text) : (uint32_t)(screen | set.key << 4 | set.scale << 8);
    if (!element(SIG_HEAD, sig, 0, 0, 240, 24)) return;
    if (over) { vt(8, 7, notice_text, INK, 232); return; }
    char code[12];
    put(put(put(code, NOTE[set.key]), " "), SCALE_CODE[set.scale]);
    unsigned key_end = 8 + vt(8, 7, code, INK, 84);
    if (screen == ARPS) { paint_fill(199, 1, 36, 22, INK); vt(202, 7, "ARP", BG, 232); return; }
    static const char *const tabs[3] = {"ROWS", "CHORD", "FEEL"};
    unsigned x = 232;
    for (unsigned i = 3; i-- > 0;) {
        unsigned w = lt_width(tabs[i]);
        x -= w;
        FIT(x >= key_end + 4, tabs[i]);
        if (i == screen) { paint_fill(x - 3, 1, w + 6, 22, INK); vt(x, 7, tabs[i], BG, x + w); }
        else vt(x, 7, tabs[i], DIM, x + w);
        x -= 10;
    }
}
/* The knob strip: four columns 58 px apart from x 6, each a label, a rule and a value. */
static void strip(const char *const labels[4], const char *const values[4])
{
    for (unsigned i = 0; i < 4; ++i) {
        unsigned x = 6 + 58 * i;
        uint32_t sig = text_signature(text_signature(i, labels[i]), values[i]);
        if (!element(SIG_STRIP + i, sig, x, 188, 58, 52)) continue;
        vt(x, 195, labels[i], DIM, x + 56);
        paint_fill(x, 211, 52, 2, HEAD);
        vt(x, 220, values[i], INK, x + 56);
    }
}
static unsigned held(unsigned key) { return (held_keys >> key) & 1U; }
/* "FLIP 3 OF 4": the family key k plays, which of its versions, and how many it offers. */
static char *put_version(char *at, unsigned k)
{
    unsigned family = (playing[k] - 1U) / RN_STEPS, step = (playing[k] - 1U) % RN_STEPS;
    at = put_number(put(put(at, FAMILY_NAME[family]), " "), (int)step + 1, 0);
    return put_number(put(at, " OF "), (int)rn_offered(&grid_settings, &grid[k], family), 0);
}
static char *put_note(char *at, unsigned midi) { return put_number(put(at, NOTE[midi % 12]), (int)(midi / 12) - 1, 0); }
/* ROWS, layout A (Worn PK's pick, 2026-11-22): the last key's chord named large, then its
 * numeral and key, its notes, and the 4 by 4 grid of numerals in their chords' colors, a row of keys
 * to a line. The name and numeral are in the chord's color while its key is held, dim after. While a
 * key keeps a Sus, Color or Flip version, that takes the numeral's place, and the notes out of the key
 * are in ink. The grid's numerals stay the dealt chords', each in the color of what its key plays. */
static void rows_page(void)
{
    const struct rn_chord *c = last_key >= 0 ? &plays[last_key] : NULL;
    unsigned lit = c && held((unsigned)last_key);
    uint16_t color = c && lit ? class_colors[c->cls] : DIM;
    uint32_t name_sig = c ? text_signature(color, c->letter) : 1;
    if (element(SIG_NAME, name_sig, 0, 20, 240, 52)) {
        if (!c) vt(8, 43, "PLAY A KEY", DIM, 232);
        else {
            lt = &lt_heading;
            vt(8, 36, c->letter, color, 232);
            lt = &lt_text;
        }
    }
    char line[40], what[16] = "";
    if (c && playing[last_key]) put_version(what, (unsigned)last_key);
    else if (c) put(what, c->roman);
    uint32_t line_sig = notice_on ? text_signature(0x6e6f74U, notice_text)
                                  : c ? text_signature(color ^ (uint32_t)last_key << 16, what) : 2;
    if (element(SIG_LINE, line_sig, 0, 66, 240, 24)) {
        if (notice_on) vt(8, 73, notice_text, INK, 232);
        else if (c) {
            unsigned end = 8 + vt(8, 73, what, color, 180);
            put_number(put(line, "KEY "), last_key + 1, 0);
            vt_right(232, 73, line, DIM, end + 10);
        }
    }
    uint8_t notes[RN_NOTES];
    int taken;
    unsigned n = c ? voiced((unsigned)last_key, set.voicing[last_key], notes, &taken) : 0;
    char *at = line;
    *at = 0;
    for (unsigned i = 0; i < n; ++i) at = put_note(i ? put(at, " ") : at, notes[i]);
    /* Spaced, or without spaces when six notes with sharps run past the line, since each note's
     * octave digit already ends it. */
    unsigned gap = lt_width(line) > 224 ? 0 : 10;
    uint32_t out = c ? outside[last_key] : 0;
    if (element(SIG_NOTES, text_signature(3 + out * 8U, line), 0, 86, 240, 24))
        for (unsigned i = 0, x = 8; i < n; ++i) {
            put_note(line, notes[i]);
            x += vt(x, 93, line, out >> notes[i] % 12U & 1U ? INK : DIM, 232) + gap;
        }
    for (unsigned r = 0; r < RN_ROWS; ++r) {
        unsigned top = 115 + 19 * r;
        uint32_t sig = grid_revision * 131U + (held_keys >> (4 * r) & 15U) + grid_ready * 16U;
        if (!element(SIG_GRID + r, sig, 0, top - 7, 240, 25)) continue;
        char digit[2] = {(char)('1' + r), 0};
        vt(8, top, digit, DIM, 20);
        for (unsigned j = 0; j < 4 && grid_ready; ++j) {
            unsigned i = r * 4 + j, x = 28 + 51 * j;
            char numeral[4];
            rn_numeral(grid_scale, grid[i].degree, numeral);
            uint16_t ink = class_colors[plays[i].cls];
            if (held(i)) { paint_fill(x - 3, top - 4, 47, 20, ink); vt(x, top, numeral, BG, x + 44); }
            else vt(x, top, numeral, ink, x + 44);
        }
    }
    const char *labels[4] = {"ROW 1", "ROW 2", "ROW 3", "ROW 4"}, *values[4];
    char takes_text[4][4];
    for (unsigned h = 0; h < RN_ROWS; ++h) { put_number(put(takes_text[h], "T"), set.rows[h] + 1, 0); values[h] = takes_text[h]; }
    strip(labels, values);
}
/* A line of CHORD's or FEEL's list: its name dim, its value in ink at the right, on a lit bar while a
 * knob's notice names it. */
static void list_line(unsigned i, unsigned id, const char *label, const char *value)
{
    unsigned top = 31 + 20 * i, hot = notice_on && notice_line_id == id;
    if (!element(SIG_LIST + i, text_signature(text_signature(hot, label), value), 0, top - 7, 240, 26)) return;
    if (hot) paint_fill(4, top - 4, 232, 20, ROW);
    unsigned end = 8 + vt(8, top, label, DIM, 232);
    vt_right(232, top, value, INK, end + 10);
}
static void chord_page(void)
{
    char voicing[16] = "NO KEY YET";
    if (last_key >= 0 && grid_ready) {
        uint8_t notes[RN_NOTES];
        int taken;
        voiced((unsigned)last_key, set.voicing[last_key], notes, &taken);
        put_number(put(put_number(put(voicing, "KEY "), last_key + 1, 0), " "), taken, 1);
    }
    list_line(0, L_GENRE, "GENRE", GENRE_NAME[set.genre]);
    list_line(1, L_SIZE, "SIZE", SIZE_NAME[set.size]);
    list_line(2, L_DEV, "DEVIATION", DEV_NAME[set.dev]);
    list_line(3, L_BASS, "BASS", BASS_NAME[set.bass]);
    list_line(4, L_SCALE, "SCALE", SCALE_NAME[set.scale]);
    list_line(5, L_KEY, "KEY", NOTE[set.key]);
    list_line(6, L_OCT, "OCTAVE", OCT_NAME[set.oct]);
    list_line(7, L_VOICING, "VOICING", voicing);
    const char *labels[4] = {"GENRE", "SIZE", "DEV", "BASS"},
               *values[4] = {GENRE_SHORT[set.genre], SIZE_NAME[set.size], DEV_SHORT[set.dev], BASS_SHORT[set.bass]};
    strip(labels, values);
}
/* The release, which page/build.py reads (RENDER_RELEASE must stay digits and dots), and a beta's
 * letters after it, empty for a release. Claude's call, 2026-11-22, after Frank's "1.1B1". */
#define RENDER_RELEASE "1.0"
#define RENDER_BETA ""
static void feel_page(void)
{
    list_line(0, L_HUM, "HUMANIZE", HUM_NAME[set.hum]);
    list_line(1, L_STRUM, "STRUM", STRUM_NAME[set.strum]);
    list_line(2, L_DIR, "DIRECTION", DIR_NAME[set.dir]);
    list_line(3, L_VL, "VOICE-LEAD", VL_NAME[set.vl]);
    /* OUT names the two ports the chords go out on, each in ink while it's connected. */
    unsigned ready = rn_play_ready();
    if (element(SIG_OUT, ready, 0, 104, 240, 24)) {
        unsigned end = 8 + vt(8, 111, "OUT", DIM, 232);
        unsigned x = vt_right(232, 111, "BT", ready & 1U << FM1_MIDI_BLE ? INK : DIM, end + 10);
        vt_right(x - 10, 111, "USB", ready & 1U << FM1_MIDI_USB ? INK : DIM, end + 10);
    }
    if (element(SIG_CHANNEL, 1, 0, 124, 240, 24)) { vt(8, 131, "CHANNEL", DIM, 232); vt_right(232, 131, "1", INK, 90); }
    /* The release, then, for the beta, how long the last Rows takes search ran. */
    char line[40];
    char *at = put(put(put(line, "WREN "), RENDER_RELEASE), RENDER_BETA);
    if (RENDER_BETA[0]) put(put_number(put(at, " SEARCH "), (int)(search_ms > 9999 ? 9999 : search_ms), 0), " MS");
    if (element(SIG_VERSION, text_signature(4, line), 0, 164, 240, 24)) vt(8, 171, line, DIM, 232);
    const char *labels[4] = {"HUMAN", "STRUM", "DIR", "VLEAD"},
               *values[4] = {HUM_SHORT[set.hum], STRUM_SHORT[set.strum], DIR_SHORT[set.dir], VL_NAME[set.vl]};
    strip(labels, values);
}

/* ARP (mockups/wren-arp, 2026-12-28): the arp's seven settings, K1 to K4's four on the strip. */
static void arp_page(void)
{
    const struct rn_arp *a = &set.arp;
    char place[8], octaves[4], gate[8], tempo[12];
    put(put_number(place, a->pattern + 1, 0), "/25");
    put_number(octaves, a->octaves, 0);
    put(put_number(gate, a->gate * 5, 0), "%");
    put(put_number(tempo, a->tempo, 0), " BPM");
    list_line(0, L_ARP, "ARP", VL_NAME[a->on]);
    list_line(1, L_PATTERN, "PATT", PATTERN_NAME[a->pattern]);
    list_line(2, L_RATE, "RATE", RATE_NAME[a->rate]);
    list_line(3, L_OCTAVES, "OCTAVES", octaves);
    list_line(4, L_GATE, "GATE", gate);
    list_line(5, L_TEMPO, "TEMPO", tempo);
    list_line(6, L_HOLD, "HOLD", VL_NAME[a->hold]);
    const char *labels[4] = {"PATT", "RATE", "OCT", "GATE"}, *values[4] = {place, RATE_NAME[a->rate], octaves, gate};
    strip(labels, values);
}

/* ---- The intro (mockup 1's [07], 2026-11-22; Wren's name and colors 2026-12-28) ----
 * Frank's, with Wren typed: an underscore cursor blinks, then types Wren in the lettering of its
 * MPC plugin (title.h). The cursor returns to the start of the line, blinks, and pops into Wren's singing bird. All of it
 * is in the two blues of Wren's icon. Then Sample Found's screen (splash.h), the same on every
 * firmware, and ROWS. It ends at 5,460 ms. Wren and the bird are centered as a pair, with 10 px
 * between them. */
#include "splash.h"
#include "title.h"
#include "render/bird.h"
enum { INTRO_CURSOR = 400, INTRO_BLINK_OFF = 800, INTRO_BLINK_ON = 1100, INTRO_TYPE = 1300, INTRO_LETTER = 110,
       INTRO_RETURN = 1740, INTRO_RETURN_OFF = 2040, INTRO_POP = 2240, INTRO_POP_FRAME = 40,
       INTRO_CREDIT_AT = 3460, INTRO_END = 5460,
       TITLE_X = 111, TITLE_TOP = 106, CURSOR_W = 14, MARK_X = 84, MARK_Y = TITLE_TOP + 14 };
static void intro_title(uint32_t t)
{
    unsigned typed = t < INTRO_TYPE ? 0 : (t - INTRO_TYPE) / INTRO_LETTER + 1, cursor = 0, frame = 0;
    if (typed > TITLE_LETTERS) typed = TITLE_LETTERS;
    /* The cursor: 0 none, 1 to 4 where that letter goes, 9 returned to the start of the line. */
    if (t >= INTRO_CURSOR && t < INTRO_TYPE) cursor = t < INTRO_BLINK_OFF || t >= INTRO_BLINK_ON;
    else if (t >= INTRO_TYPE && typed < TITLE_LETTERS) cursor = typed + 1;
    else if (t >= INTRO_RETURN && t < INTRO_RETURN_OFF) cursor = 9;
    if (t >= INTRO_POP) frame = t < INTRO_POP + INTRO_POP_FRAME ? 1 : t < INTRO_POP + 2 * INTRO_POP_FRAME ? 2 : 3;
    if (!element(SIG_INTRO, typed | cursor << 4 | frame << 8, 0, TITLE_TOP - 6, 240, 40)) return;
    unsigned end = typed ? title_ends[typed - 1] : 0;
    title_draw(TITLE_X, TITLE_TOP, end);
    if (cursor) paint_fill(cursor == 9 ? MARK_X - CURSOR_W / 2 : TITLE_X + end + (typed ? 3 : 0), TITLE_TOP + TITLE_H - 4, CURSOR_W, 4, WREN_INK);
    if (frame--) splash_mask(MARK_X - birds[frame].w / 2U, MARK_Y - birds[frame].h / 2U, birds[frame].w, birds[frame].h,
                             birds[frame].bits, bird_ramp);
}
static void draw_page(void)
{
    uint32_t t = frame_time - intro_at;
    unsigned page = !intro ? screen : t < INTRO_CREDIT_AT ? INTRO_TITLE : INTRO_CREDIT;
    if (page != cache->shown_page) {
        cache->shown_page = page;
        paint_fill(0, 0, 240, 240, page == INTRO_TITLE ? WREN_GROUND : page == INTRO_CREDIT ? SPLASH_GROUND : BG);
        memset(cache->sig, 0xff, sizeof cache->sig);
    }
    if (page == INTRO_TITLE) { intro_title(t); return; }
    if (page == INTRO_CREDIT) { if (element(SIG_INTRO, 1, 0, 0, 240, 240)) splash(); return; }
    header();
    if (screen == ROWS) rows_page();
    else if (screen == CHORD) chord_page();
    else if (screen == FEEL) feel_page();
    else arp_page();
}
/* The open screen's button, or for the ARP button, the arp's being on; every white key while it's held;
 * and of the black keys, the family the chord a tap would step is playing, and Hold while it's on. */
static void leds(void)
{
    uint64_t bits = screen == ROWS ? BUTTON(HOME) : screen == CHORD ? BUTTON(EDIT) : screen == FEEL ? BUTTON(FX_KEY) : 0;
    if (set.arp.on) bits |= BUTTON(ARP);
    int at = rn_version_key(held_keys, last_key);
    unsigned family = at >= 0 && playing[at] ? (playing[at] - 1U) / RN_STEPS : ~0U;
    for (unsigned k = 0; k < BLACK_KEYS; ++k)
        if (black_does[k] == family || (black_does[k] == DO_HOLD && set.arp.hold)) bits |= 1ULL << (14 + black_keys[k]);
    for (unsigned k = 0; k < RN_PADS; ++k)
        if (held(k)) bits |= 1ULL << (14 + white_keys[k]);     /* 14 to 40 are the keys' LEDs */
    if (intro) bits = 0;
    uint64_t changed = bits ^ led_cache;
    for (unsigned led = 0; led < 41; ++led)
        if (changed >> led & 1U) fm1_led_set(led, (int)(bits >> led & 1U));
    led_cache = bits;
}
static void draw(void)
{
    frame_time = fm1_millis();
    if (notice_on && (int32_t)(frame_time - notice_until) >= 0) notice_on = 0;
    /* Merge new damage with unfinished bands. Input can replace a pending
     * frame; no stale queue of old encoder positions needs to be displayed. */
    paint_priority = 0;
    cache = &saved_cache;
    draw_page();
    leds();
}
static void paint_flush(void)
{
    uint32_t started = fm1_millis();
    paint_rendering = 1;
    cache = &band_cache;
    for (unsigned visited = 0; visited < PAINT_BANDS; ++visited) {
        int pending = fm1_screen_pending();
        if (pending) {
            if (pending < 0) saved_cache.shown_page = ~0U;
            break;
        }
        unsigned band = paint_next;
        /* Fresh knob/key feedback goes ahead of the rest of a page repaint.
         * Rotate within that set so continuous motion cannot starve its text. */
        if (paint_priority)
            for (unsigned i = 0; i < PAINT_BANDS; ++i) {
                unsigned candidate = (paint_next + i) % PAINT_BANDS;
                if (paint_priority & (1U << candidate)) { band = candidate; break; }
            }
        paint_next = (band + 1U) % PAINT_BANDS;
        unsigned left = paint_left[band], w = paint_right[band] - left;
        if (left >= paint_right[band]) continue;
        paint_top = band * PAINT_ROWS;
        paint_x = left;
        paint_end = left + w;
        memset(cache, 0xff, sizeof *cache);
        draw_page();
        /* Rasterize directly into the tightly packed DMA rectangle. */
        if (fm1_screen_submit(left, paint_top, w, PAINT_ROWS, paint_pixels, w * PAINT_ROWS)) {
            saved_cache.shown_page = ~0U; /* Retry the whole page after a transport error. */
            break;
        }
        paint_left[band] = FM1_SCREEN_WIDTH;
        paint_right[band] = 0;
        paint_priority &= ~(1U << band);
        /* The DMA borrows paint_pixels. The next iteration/poll must observe
         * completion before composing another band into that same buffer. */
        if (fm1_millis() - started >= 4U) break;
    }
    paint_rendering = 0;
    cache = &saved_cache;
}

/* ---- Controls ---- */
static const char *flash_error(int r)
{
    return notices[r == GROOVE_PROJECT_TUNING_SPACE ? N_SAMPLE_SPACE
                 : r == FM1_FLASH_BUSY              ? N_FLASH_BUSY
                 : r == FM1_FLASH_UNAVAILABLE       ? N_FLASH_NOT_READY
                                                    : N_FLASH_ERROR];
}
/* SAVE keeps every setting and each key's voicing in Wren's record. Writing flash can hold the
 * control task for a moment, so SAVING reaches the panel first: its two bands go out, each DMA
 * waited for, within 40 ms at most. */
static void save(void)
{
    set_notice(notices[N_SAVING], NO_LINE, fm1_millis(), 60000U);
    draw();
    uint32_t start = fm1_millis();
    unsigned band = (screen == ROWS ? 66U : 0U) / PAINT_ROWS;
    paint_next = band;
    while ((paint_priority & 3U << band) && fm1_millis() - start < 30U) paint_flush();
    while (fm1_screen_pending() > 0 && fm1_millis() - start < 40U) {}
    int r = record_write(0);
    set_notice(r ? flash_error(r) : notices[N_SAVED], NO_LINE, fm1_millis(), r ? 2500U : 2000U);
}
/* The install page's color set, by its number, or -1 to ask which one shows. It shows at once and is saved
 * by itself: nothing unsaved is saved with it. */
int groove_screen_palette(int number)
{
    if (!booted) return FM1_FLASH_BUSY;
    if (number >= 0) {
        if (number >= PALETTES) return GROOVE_PROJECT_INVALID;
        palette = (uint8_t)number;
        cache->shown_page = ~0U;
        int r = record_write(1);
        if (r) return r;
    }
    return palette;
}
/* A setting a knob or button moved, and the notice that names it. */
static void named(unsigned line, const char *label, const char *value, uint32_t now)
{
    char text[32];
    put(put(put(text, label), " "), value);
    set_notice(text, line, now, 1500U);
}
static void step(uint8_t *value, int delta, unsigned count) { *value = (uint8_t)clamp(*value + delta, 0, (int)count - 1); }
/* Strikes key k's chord as it plays now. A key still held is struck again when Voice, Sus, Color or
 * Flip changes its chord, so the change is heard at once (Worn PK, 2026-12-27, after playing the Field's
 * Wren: "when I hold a chord and change the voicing, I don't hear the change"). */
static void strike(unsigned k, uint32_t now)
{
    uint8_t notes[RN_NOTES];
    int taken;
    unsigned n = voiced(k, set.voicing[k], notes, &taken);
    rn_play_press(k, notes, n, set.hum, set.strum, set.dir, now);
}
/* SELECT and the Voice keys: the last key's voicing, a click a detent, from what it takes now, and no further than a
 * voicing it can take. */
static void voicing_turn(int delta, uint32_t now)
{
    if (last_key < 0 || !grid_ready) { set_notice(notices[N_PLAY_FIRST], NO_LINE, now, 1500U); return; }
    uint8_t notes[RN_NOTES];
    int base, taken;
    voiced((unsigned)last_key, set.voicing[last_key], notes, &base);
    int want = clamp(base + delta, -VOICING_MOST, VOICING_MOST);
    voiced((unsigned)last_key, want, notes, &taken);
    set.voicing[last_key] = (int8_t)taken;
    if (taken != base && held((unsigned)last_key)) strike((unsigned)last_key, now);
    char text[32], *at = put_number(put(text, "KEY "), last_key + 1, 0);
    put_number(put(at, " VOICING "), taken, 1);
    set_notice(text, L_VOICING, now, 1500U);
}
/* Sus, Color or Flip: the held chord's next version of that family. */
static void version_tap(unsigned family, uint32_t now)
{
    int k = rn_version_key(held_keys, last_key);
    if (k < 0) { set_notice(notices[N_HOLD_FIRST], NO_LINE, now, 1500U); return; }
    set.version[k] = (uint8_t)rn_version_step(set.version[k], family, rn_offered(&grid_settings, &grid[k], family));
    version_apply((unsigned)k);
    last_key = k;
    strike((unsigned)k, now);
    if (screen == ROWS) return;         /* which shows the version itself */
    char text[32], *at = put(put_number(put(text, "KEY "), k + 1, 0), " ");
    if (playing[k]) put_version(at, (unsigned)k);
    else put(at, "AS DEALT");
    set_notice(text, NO_LINE, now, 1500U);
}
/* A change that deals a row, or every row, again puts its keys back as dealt. A new take puts its row's
 * voicings back to 0 too, as on the Field; Genre, Size, Deviation and Bass keep them. */
static void versions_clear(unsigned first, unsigned count) { memset(set.version + first, 0, count); }
static void hold_toggle(uint32_t now)
{
    set.arp.hold ^= 1;
    if (set.arp.on || !set.arp.hold) named(L_HOLD, "HOLD", VL_NAME[set.arp.hold], now);
    else set_notice("HOLD ON FOR THE ARP", L_HOLD, now, 1500U);
}
static void black_key(unsigned does, uint32_t now)
{
    if (does <= DO_FLIP) version_tap(does, now);
    else if (does == DO_HOLD) hold_toggle(now);
    else voicing_turn(does == DO_VOICE_UP ? 1 : -1, now);
}
static void tempo_notice(uint32_t now)
{
    char value[12];
    put(put_number(value, set.arp.tempo, 0), " BPM");
    named(L_TEMPO, "TEMPO", value, now);
}
/* SEQ taps the arp's tempo: the average of up to the last four gaps between taps. A gap over 2 s, or
 * one half again as long or as short as the last, starts a new count. */
static uint32_t tap_at[5];
static unsigned taps;
static void tempo_tap(uint32_t now)
{
    uint32_t gap = taps ? now - tap_at[taps - 1] : 0;
    if (taps && gap > 2000U) taps = 0;
    if (taps > 1) {
        uint32_t last = tap_at[taps - 1] - tap_at[taps - 2];
        if (gap * 2U > last * 3U || gap * 3U < last * 2U) { tap_at[0] = tap_at[taps - 1]; taps = 1; }
    }
    if (taps == 5) { memmove(tap_at, tap_at + 1, 4 * sizeof *tap_at); taps = 4; }
    tap_at[taps++] = now;
    uint32_t span = now - tap_at[0];
    if (taps > 1 && span) {
        uint32_t bpm = (60000U * (taps - 1) + span / 2U) / span;
        set.arp.tempo = (uint8_t)(bpm < RN_TEMPO_LOW ? RN_TEMPO_LOW : bpm > RN_TEMPO_HIGH ? RN_TEMPO_HIGH : bpm);
    }
    tempo_notice(now);
}
/* K1 to K4 on ARP. */
static void arp_knob(unsigned k, int d, uint32_t now)
{
    struct rn_arp *a = &set.arp;
    char value[8];
    if (k == 0) { step(&a->pattern, d, RN_PATTERNS); set_notice(PATTERN_NAME[a->pattern], L_PATTERN, now, 1500U); }
    else if (k == 1) { step(&a->rate, d, RN_RATES); named(L_RATE, "RATE", RATE_NAME[a->rate], now); }
    else if (k == 2) {
        a->octaves = (uint8_t)clamp(a->octaves + d, 1, RN_ARP_OCTAVES);
        put_number(value, a->octaves, 0);
        named(L_OCTAVES, "OCTAVES", value, now);
    } else {
        a->gate = (uint8_t)clamp(a->gate + d, 1, RN_GATES);
        put(put_number(value, a->gate * 5, 0), "%");
        named(L_GATE, "GATE", value, now);
    }
}
static void knobs(const struct fm1_controls *c, uint32_t pressed, uint32_t now)
{
    const int16_t *e = c->encoders;
    struct settings was = set;
    /* On every screen: PRESETS the Key, ALGORITHM the Scale (on ARP, the arp's tempo), SELECT the last key's voicing, OCT- and
     * OCT+ the Octave (the knob map Worn PK took for v1.0, 2026-11-22). Key and Scale stop at their
     * ends, as the mockup's do. */
    if (e[E_PRESETS]) { step(&set.key, e[E_PRESETS], RN_KEYS); named(L_KEY, "KEY", NOTE[set.key], now); }
    if (e[E_ALGORITHM] && screen == ARPS) {
        set.arp.tempo = (uint8_t)clamp(set.arp.tempo + e[E_ALGORITHM], RN_TEMPO_LOW, RN_TEMPO_HIGH);
        tempo_notice(now);
    } else if (e[E_ALGORITHM]) { step(&set.scale, e[E_ALGORITHM], RN_SCALES); named(L_SCALE, "SCALE", SCALE_NAME[set.scale], now); }
    if (e[E_SELECT]) voicing_turn(e[E_SELECT], now);
    if (pressed & (BUTTON(OCT_DOWN) | BUTTON(OCT_UP))) {
        step(&set.oct, pressed & BUTTON(OCT_UP) ? 1 : -1, 3);
        named(L_OCT, "OCTAVE", OCT_NAME[set.oct], now);
    }
    for (unsigned k = 0; k < 4; ++k) {
        int d = e[E_K1 + k];
        if (!d) continue;
        if (screen == ROWS) {
            /* A row's takes stop at the last different row its settings make; while a search runs
             * that isn't known yet, so they stop at 20 and come back to the last when it ends. */
            unsigned most = rn_takes_done(&takes) && takes.count[k] ? takes.count[k] : RN_ROW_TAKES;
            step(&set.rows[k], d, most);
            if (set.rows[k] != was.rows[k]) { versions_clear(k * 4, 4); memset(set.voicing + k * 4, 0, 4); }
            char text[32], *at = put_number(put(text, "ROW "), (int)k + 1, 0);
            put_number(put(at, " TAKE "), set.rows[k] + 1, 0);
            set_notice(text, NO_LINE, now, 1500U);
        } else if (screen == CHORD) {
            if (k == 0) {
                step(&set.genre, d, RN_GENRES);
                if (!size_touched) set.size = (uint8_t)(rn_genre_size(set.genre) - 3);
                if (!bass_touched) set.bass = (uint8_t)rn_genre_bass(set.genre);
                named(L_GENRE, "GENRE", GENRE_SHORT[set.genre], now);
            } else if (k == 1) { step(&set.size, d, 3); size_touched = 1; named(L_SIZE, "SIZE", SIZE_NAME[set.size], now); }
            else if (k == 2) { step(&set.dev, d, 3); named(L_DEV, "DEVIATION", DEV_NAME[set.dev], now); }
            else { step(&set.bass, d, 3); bass_touched = 1; named(L_BASS, "BASS", BASS_NAME[set.bass], now); }
        } else if (screen == ARPS) arp_knob(k, d, now);
        else {
            if (k == 0) { step(&set.hum, d, RN_HUMANIZES); named(L_HUM, "HUMANIZE", HUM_NAME[set.hum], now); }
            else if (k == 1) { step(&set.strum, d, RN_STRUMS); named(L_STRUM, "STRUM", STRUM_NAME[set.strum], now); }
            else if (k == 2) { step(&set.dir, d, RN_DIRECTIONS); named(L_DIR, "DIRECTION", DIR_NAME[set.dir], now); }
            else { step(&set.vl, d, 2); named(L_VL, "VOICE-LEAD", VL_NAME[set.vl], now); }
        }
    }
    if (set.genre != was.genre || set.size != was.size || set.dev != was.dev || set.bass != was.bass) versions_clear(0, RN_PADS);
}
/* A white key strikes its chord as voiced and holds it while it's held. A chord that a setting changes
 * while it sounds rings out as struck, and the new one plays at the next press (Worn PK's pick,
 * 2026-11-22, Wren for MPC's rule); only Voice, Sus, Color and Flip are heard at once. Two keys held together both sound. Before the first grid is ready a key
 * plays nothing. */
static void play_keys(uint32_t down, uint32_t up, uint32_t now)
{
    for (unsigned k = 0; k < RN_PADS; ++k) {
        uint32_t bit = 1U << white_keys[k];
        if (up & bit) { rn_play_release(k, now); held_keys &= ~(1U << k); }
        if (!(down & bit) || !grid_ready) continue;
        strike(k, now);
        held_keys |= 1U << k;
        last_key = (int)k;
    }
}
static unsigned encoder_active(const int16_t values[7])
{
    for (unsigned i = 0; i < 7; ++i)
        if (values[i]) return 1;
    return 0;
}
static void apply_controls(struct fm1_controls *c, uint32_t now)
{
    uint32_t pressed = c->buttons & ~previous_buttons;
    uint32_t key_down = c->keys & ~previous_keys & ~blocked_keys, key_up = ~c->keys & previous_keys;
    previous_buttons = c->buttons;
    previous_keys = c->keys;
    blocked_keys &= c->keys;
    /* Any press, key or turn ends a notice, so the next one's is the one that shows, and a struck
     * chord's numeral shows at once. */
    if (pressed || key_down || encoder_active(c->encoders)) notice_on = 0;
    if (pressed & BUTTON(HOME)) screen = ROWS;
    else if (pressed & BUTTON(EDIT)) screen = CHORD;
    else if (pressed & BUTTON(FX_KEY)) screen = FEEL;
    else if (pressed & BUTTON(ARP)) {
        if (screen == ARPS) { set.arp.on ^= 1; named(L_ARP, "ARP", VL_NAME[set.arp.on], now); }
        screen = ARPS;
    }
    knobs(c, pressed, now);
    if (pressed & BUTTON(SEQ)) tempo_tap(now);
    /* The arp going on or off ends what sounds; the keys still down are struck again, the new way. */
    if (rn_play_arp(&set.arp) && grid_ready)
        for (unsigned k = 0; k < RN_PADS; ++k)
            if (held(k)) strike(k, now);
    play_keys(key_down, key_up, now);
    for (unsigned k = 0; k < BLACK_KEYS; ++k)
        if (key_down & 1U << black_keys[k]) black_key(black_does[k], now);
    if (pressed & BUTTON(SAVE)) {
        rn_play_poll(now);      /* a chord struck in this pass goes out before the flash holds the pass */
        save();
    }
}
void groove_screen_tap(uint32_t now) { (void)now; }   /* M-VAVE's own tap; the arp's is tempo_tap() */
/* sdk/Build.ps1's required list (lines 79-85) needs these six Bluetooth functions linked. Only M-VAVE's
 * Bluetooth page called the first five, and only Frank's check for a dropped link the sixth, so
 * --gc-sections would drop them (the laptop's first Wren build stopped on fm1_ble_get_status,
 * 2026-11-22). Reading this table keeps them in; nothing calls through it. */
static const volatile struct {
    int (*scan)(void), (*connect)(unsigned), (*disconnect)(void);
    int (*device)(unsigned, struct fm1_ble_device *);
    void (*radio)(struct fm1_bluetooth_status *);
    void (*link)(struct fm1_ble_status *);
} bluetooth_kept = {fm1_ble_scan, fm1_ble_connect, fm1_ble_disconnect, fm1_ble_get_device, fm1_bluetooth_get_status,
                    fm1_ble_get_status};
void groove_screen_init(void)
{
    (void)bluetooth_kept.scan; /* not dead code: the build fails without it */
    lt = &lt_text;
    screen = ROWS;
    booted = grid_ready = search_begun = size_touched = bass_touched = 0;
    last_key = -1;
    held_keys = taps = 0;
    notice_on = 0;
    memset(playing, 0, sizeof playing);
    previous_buttons = previous_keys = blocked_keys = 0;
    search_ms = 0;
    cache->shown_page = ~0U;
    led_cache = 0;
    memset(paint_left, FM1_SCREEN_WIDTH, sizeof paint_left);
    memset(paint_right, 0, sizeof paint_right);
    paint_next = paint_rendering = paint_priority = 0;
    fm1_controls_init();
    for (unsigned key = 0; key < 41; ++key) fm1_led_set(key, 0);
    fm1_screen_init();
    frame_ms = intro_at = fm1_millis();
    intro = 1;
    quiet = 0;
}
/* The first passes: Wren starts from its newest record, or without one from Wren for MPC's
 * start. The player's own generator is seeded from the clock and the panel's analog inputs. */
static void boot(const struct fm1_controls *c, uint32_t now)
{
    struct record stored[RECORD_COPIES];
    int newest = -1, e = bank_overlaps();
    if (!e) e = records(stored, &newest);
    if (e == FM1_FLASH_BUSY) return;
    booted = 1;
    uint32_t seed = now ^ (uint32_t)c->knob << 10 ^ (uint32_t)c->battery << 20;
    seed ^= seed >> 15; seed *= 0x2c1b3c6dU; seed ^= seed >> 12;
    rn_play_init(seed);
    resets_seen = 0;
    if (!e && newest >= 0) {
        saved_record = stored[newest];
        set = stored[newest].settings;
        palette = set.palette;
        return;
    }
    memset(&saved_record, 0, sizeof saved_record);
    set = DEFAULTS;
    palette = set.palette;
}
void groove_screen_control(void)
{
    struct fm1_controls controls;
    fm1_controls_read(&controls);
    uint32_t now = fm1_millis();
    if (!booted) boot(&controls, now);
    if (!booted) return;
    search_poll(now);
    /* A knob turned to end the intro keeps turning over the next passes. Those detents are spent
     * too, until the knobs have rested 150 ms. */
    if (quiet) {
        if (encoder_active(controls.encoders)) {
            quiet_at = now;
            memset(controls.encoders, 0, sizeof controls.encoders);
        } else if (now - quiet_at >= 150U) quiet = 0;
    }
    unsigned input_changed = controls.buttons != previous_buttons || controls.keys != previous_keys ||
                             encoder_active(controls.encoders);
    /* The intro gives way to ROWS at its end, or at once to a button, key or knob, which does
     * nothing else. The master knob leaves it running. It draws on every pass, so each beat shows
     * when it falls. */
    unsigned intro_shown = intro, skipped = 0;
    if (intro) {
        skipped = controls.buttons || controls.keys || encoder_active(controls.encoders);
        if (encoder_active(controls.encoders)) { quiet = 1; quiet_at = now; }
        if (skipped || now - intro_at >= INTRO_END) intro = 0;
    }
    unsigned old_screen = screen;
    if (skipped) {      /* the skipping press is spent: buttons and keys held then act only when pressed again */
        previous_buttons = controls.buttons;
        previous_keys = blocked_keys = controls.keys;
    } else apply_controls(&controls, now);
    rn_play_poll(now);
    if (rn_play_resets() != resets_seen) {
        resets_seen = rn_play_resets();
        set_notice(notices[N_MIDI_OUT_FULL], NO_LINE, now, 2500U);
    }
    /* Input changes do not wait for the animation timer. LCD work is bounded
     * separately and continues on later polls, even between animation frames. */
    if (intro_shown || now - frame_ms >= 33U || screen != old_screen || input_changed || saved_cache.shown_page == ~0U) {
        frame_ms = now;
        draw();
    }
    paint_flush();
}
/* Wren has no transport, so MMC does nothing. */
void groove_screen_mmc(unsigned command) { (void)command; }
#ifdef FM1_HOST_TEST
/* The browser simulator (web/engine/Simulator.c, sdk/Simulator.js) still links M-VAVE's page
 * shortcuts. ROWS, CHORD, FEEL and ARP answer to the old numbers of the home, sound edit, FX and
 * arp pages;
 * the rest are small stubs. */
static const uint8_t web_pages[4] = {0, 5, 10, 12};
unsigned groove_screen_preset_position(void) { return groove_project_slot(); }
int groove_screen_open(unsigned target)
{
    for (unsigned s = 0; s < 4; ++s)
        if (target == web_pages[s]) {
            screen = s;
            intro = 0;
            cache->shown_page = ~0U;
            return 0;
        }
    return -1;
}
void groove_screen_web_fine(unsigned fine) { (void)fine; }
unsigned groove_screen_web_context(void) { return screen; }
unsigned groove_screen_web_mask(void) { return 0; }
static const int32_t web_none[1];
const void *groove_screen_web_targets(void) { return web_none; }
unsigned groove_screen_web_target_count(void) { return 0; }
int groove_screen_web_adjust(unsigned context, unsigned action, unsigned index, unsigned owner, int delta)
{
    (void)context; (void)action; (void)index; (void)owner; (void)delta;
    return -1;
}
const char *groove_screen_web_knobs(void) { return ""; }
unsigned groove_screen_web_first(void) { return 0; }
int groove_screen_web_step(unsigned step, unsigned toggle) { (void)step; (void)toggle; return -1; }
/* Read-only panel state for the browser simulator. */
void groove_screen_snapshot(uint8_t state[8])
{
    memset(state, 0, 8);
    state[1] = web_pages[screen];
    state[7] = 24;          /* octave 0 */
}
/* tools/screens: shows fixed notice i (-1 past the last), and counts strings drawn past their box. */
int groove_screen_web_notice(unsigned i)
{
    if (i >= NOTICES) return -1;
    set_notice(notices[i], NO_LINE, fm1_millis(), 60000U);
    return 0;
}
/* tools/screens: the notice's text and the line it lights, or "" with none showing. */
const char *groove_screen_web_notice_text(void) { return notice_on ? notice_text : ""; }
unsigned groove_screen_web_fit(const char **last, unsigned i)
{
    *last = i < 8 && i < fit_failures ? fit_last[i] : "";
    return fit_failures;
}
/* tools/screens: Wren's state as the harness reads it back. */
struct rn_screen_state {
    unsigned screen, intro, grid_ready, searching, last_key, held_keys, notice_line, voicing_taken;
    uint32_t search_ms;
    struct settings settings;
    const struct rn_chord *grid, *plays;
    const uint8_t *playing;
    const uint32_t *outside;
    const struct rn_takes *takes;
    uint64_t leds;
};
void groove_screen_state(struct rn_screen_state *s)
{
    s->screen = screen;
    s->intro = intro;
    s->grid_ready = grid_ready;
    s->searching = !rn_takes_done(&takes);
    s->last_key = (unsigned)last_key;
    s->held_keys = held_keys;
    s->notice_line = notice_on ? notice_line_id : ~0U;
    s->search_ms = search_ms;
    s->settings = set;
    s->grid = grid;
    s->plays = plays;
    s->playing = playing;
    s->outside = outside;
    s->leds = led_cache;
    s->takes = &takes;
    s->voicing_taken = 0;
    if (last_key >= 0 && grid_ready) {
        uint8_t notes[RN_NOTES];
        int taken;
        voiced((unsigned)last_key, set.voicing[last_key], notes, &taken);
        s->voicing_taken = (unsigned)taken;
    }
}
/* tools/screens: forces a fixed notice onto a list line, to check each line's lit bar. */
void groove_screen_web_line(unsigned line, const char *text)
{
    set_notice(text, line, fm1_millis(), 60000U);
}
#endif
