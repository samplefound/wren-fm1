/* Drives the browser engine (web/engine/Simulator.c) through Wren x FM-1 the way hands would on the
 * unit, writes each screen as a PNG at 1x and 3x, and checks what the firmware does along the way:
 * the MIDI it sends and when, the screens against the record, SAVE, and every string inside its box.
 * See run.sh. Exits 1 if any check fails. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "instrument.h"
#include "render/rn_engine.h"
#include "render/rn_play.h"
#include "arp_cases.h"
#include "cover_sum.h"

const float *sim_render(void);
const uint16_t *sim_pixels(void);
uint8_t *sim_flash(void);
uint8_t *sim_file(void);
uint32_t sim_flash_revision(void);
void sim_boot(unsigned clear);
void sim_control(unsigned kind, unsigned index, int value);
void sim_release(void);
void sim_midi_capture(unsigned enable);
void sim_midi_ports(unsigned ready, unsigned busy);
unsigned sim_midi_output(void);
int sim_midi_from(unsigned source, unsigned bytes);
int groove_screen_web_notice(unsigned i);
const char *groove_screen_web_notice_text(void);
unsigned groove_screen_web_fit(const char **last, unsigned i);
int groove_screen_open(unsigned target);
void groove_screen_web_line(unsigned line, const char *text);
/* screen.c's settings and state, as it lays them out (checked by size below). */
struct settings {
    uint8_t genre, size, dev, bass, hum, strum, dir, vl, scale, key, oct, zero;
    uint8_t rows[RN_ROWS];
    int8_t voicing[RN_PADS];
    uint8_t version[RN_PADS];
    struct rn_arp arp;
    uint8_t palette;
};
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
void groove_screen_state(struct rn_screen_state *s);

enum { OCT_DOWN, OCT_UP, FX = 2, ENV = 4, EDIT = 6, GLO = 7, HOME = 8, SAVE = 9, ARP = 10, SEQ = 11, PLAY = 12, REC = 13 };
enum { SELECT, ALGORITHM, K1, K2, K3, K4, PRESETS };
enum { ROWS, CHORD, FEEL, ARPS };
enum { L_GENRE, L_SIZE, L_DEV, L_BASS, L_SCALE, L_KEY, L_OCT, L_VOICING, L_HUM, L_STRUM, L_DIR, L_VL,
       L_ARP, L_PATTERN, L_RATE, L_OCTAVES, L_GATE, L_TEMPO, L_HOLD, NO_LINE };
enum { INK = 0xf79f, BG = 0x0842, ROW = 0x3148, DIM = 0x94b4, MAJ = 0xfbed, MIN = 0x56fd, DOM = 0xe4de,
       SUS = 0xfd8a, AUG = 0xa70d,       /* Neon's, the set a first boot shows */
       SF_GROUND = 0x3185, SF_PAPER = 0xef7c, SF_PAD = 0xfc36,
       SF_QUIET = 0xb5d6, SF_HAIR = 0x632c, USB = 1U << FM1_MIDI_USB, BLE = 1U << FM1_MIDI_BLE, BOTH = USB | BLE,
       RECORD_A = GROOVE_LIBRARY_OFFSET, RECORD_B = GROOVE_LIBRARY_OFFSET + 4096, RENDER_MAGIC = 0x524e5246U };
static const uint8_t white_keys[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};
static const uint8_t black_keys[11] = {1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25};
/* By their place in black_keys. */
enum { SUS_KEY, COLOR_KEY, FLIP_KEY, VOICE_DOWN, VOICE_UP, SUS_2, COLOR_2, FLIP_2, VOICE_DOWN_2, VOICE_UP_2, HOLD_KEY };
static const char *folder;
static int failures;

static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}

/* ---- What the firmware asks of the engine and the ports, counted on the way through ---- */
int sim_real_midi_post(const uint8_t *data, size_t bytes);
int sim_real_flash_write(uint32_t at, const void *data, size_t bytes);
int sim_real_flash_read(uint32_t at, void *data, size_t bytes);
int sim_real_flash_erase(uint32_t at);
static unsigned long note_posts, record_erases, record_writes;
static uint32_t read_busy_at = ~0U;
int fm1_midi_post(const uint8_t *m, size_t n)
{
    if (n == 3 && ((m[0] & 0xf0) == 0x90 || (m[0] & 0xf0) == 0x80)) ++note_posts;
    return sim_real_midi_post(m, n);
}
int fm1_flash_write(uint32_t at, const void *data, size_t bytes)
{
    if (at >= GROOVE_LIBRARY_OFFSET && at < GROOVE_TUNING_OFFSET) ++record_writes;
    return sim_real_flash_write(at, data, bytes);
}
int fm1_flash_read(uint32_t at, void *data, size_t bytes)
{
    if (at == read_busy_at) { read_busy_at = ~0U; return FM1_FLASH_BUSY; }
    return sim_real_flash_read(at, data, bytes);
}
int fm1_flash_erase(uint32_t at)
{
    if (at >= GROOVE_LIBRARY_OFFSET && at < GROOVE_TUNING_OFFSET) ++record_erases;
    return sim_real_flash_erase(at);
}

/* ---- The MIDI that leaves the FM-1, with the time each message went ---- */
struct sent { uint32_t at; uint8_t port, status, note, vel; };
enum { LOG = 1 << 17 };
static struct sent sent[LOG];
static unsigned nsent, other_sent, log_full;
static uint32_t now(void) { return fm1_millis(); }
static void drain(void)
{
    for (unsigned r; (r = sim_midi_output());) {
        const uint8_t *d = sim_file();
        if ((r & 255) == 3 && nsent == LOG) log_full = 1;
        else if ((r & 255) == 3) {
            sent[nsent].at = now(); sent[nsent].port = (uint8_t)(r >> 8);
            sent[nsent].status = d[0]; sent[nsent].note = d[1]; sent[nsent].vel = d[2]; ++nsent;
        } else ++other_sent;
    }
}
/* One block is 128 frames at 44.1 kHz; the engine runs a control pass every 10 ms of them. */
static void block(void) { sim_render(); drain(); }
static void wait_ms(unsigned ms) { for (unsigned i = 0; i < ms * 441U / 1280U + 1U; ++i) block(); }
static void clear_sent(void) { drain(); nsent = other_sent = 0; }
static void press(unsigned button) { sim_control(0, button, 1); drain(); sim_control(0, button, 0); drain(); wait_ms(30); }
static void key_down(unsigned k) { sim_control(1, white_keys[k], 1); drain(); }
static void key_up(unsigned k) { sim_control(1, white_keys[k], 0); drain(); }
static void tap(unsigned black) { sim_control(1, black_keys[black], 1); drain(); wait_ms(20); sim_control(1, black_keys[black], 0); drain(); wait_ms(20); }
static void turn(unsigned encoder, int detents) { sim_control(2, encoder, detents); drain(); wait_ms(30); }
static struct rn_screen_state state(void) { struct rn_screen_state s; groove_screen_state(&s); return s; }
static void settle(void) { for (int i = 0; i < 400 && (state().searching || !state().grid_ready); ++i) wait_ms(10); wait_ms(60); }
static void boot(unsigned clear)
{
    sim_boot(clear);
    sim_midi_capture(1);
    clear_sent();
    settle();
}
/* A first boot with Strum turned off, so a chord leaves whole in the pass its key goes down. */
static void boot_block(void)
{
    boot(1);
    press(FX);
    turn(K2, -1);
    press(HOME);
    wait_ms(1600);
}
/* Messages sent since `from` on `port`, of a status. */
static unsigned count(unsigned from, unsigned port, unsigned status)
{
    unsigned n = 0;
    for (unsigned i = from; i < nsent; ++i) n += sent[i].port == port && (sent[i].status & 0xf0) == status;
    return n;
}
/* What the Field holds on a port, from every message that port's link took since the last boot: a
 * note-on holds a note, a note-off lets it go. *doubled counts note-ons for a note already held, which
 * a stuck note-off before it would show. */
static unsigned field_holds(unsigned port, unsigned *doubled)
{
    uint8_t held[128] = {0};
    unsigned n = 0, twice = 0;
    for (unsigned i = 0; i < nsent; ++i) {
        if (sent[i].port != port) continue;
        unsigned type = sent[i].status & 0xf0, note = sent[i].note & 127;
        if (type == 0x90 && sent[i].vel) { twice += held[note]; held[note] = 1; }
        else if (type == 0x80 || type == 0x90) held[note] = 0;
    }
    for (unsigned k = 0; k < 128; ++k) n += held[k];
    if (doubled) *doubled = twice;
    return n;
}
/* The same from message `from` on, with nothing held then: each scenario below is judged on its own
 * messages, so one that leaves a note held can't make a later one fail (the critic's second pass). */
static unsigned held_since(unsigned from, unsigned port)
{
    uint8_t held[128] = {0};
    unsigned n = 0;
    for (unsigned i = from; i < nsent; ++i) {
        if (sent[i].port != port) continue;
        unsigned type = sent[i].status & 0xf0, note = sent[i].note & 127;
        if (type == 0x90 && sent[i].vel) held[note] = 1;
        else if (type == 0x80 || type == 0x90) held[note] = 0;
    }
    for (unsigned k = 0; k < 128; ++k) n += held[k];
    return n;
}
static unsigned chord_notes(unsigned k, uint8_t out[RN_NOTES]);
static unsigned shares_note(unsigned a, unsigned b)
{
    uint8_t na[RN_NOTES], nb[RN_NOTES];
    unsigned x = chord_notes(a, na), y = chord_notes(b, nb);
    for (unsigned i = 0; i < x; ++i) for (unsigned j = 0; j < y; ++j) if (na[i] == nb[j]) return 1;
    return 0;
}
static unsigned nothing_held(void)
{
    unsigned d1, d2, a = field_holds(FM1_MIDI_USB, &d1), b = field_holds(FM1_MIDI_BLE, &d2);
    if (a || b || d1 || d2) printf("     (the Field holds %u on USB and %u on Bluetooth; %u and %u notes struck while held)\n", a, b, d1, d2);
    return !a && !b && !d1 && !d2;
}
/* The notes a key's chord sends, voiced, sorted low to high, as the record says they are made. */
static unsigned chord_notes(unsigned k, uint8_t out[RN_NOTES])
{
    struct rn_screen_state s = state();
    const struct rn_chord *c = &s.plays[k];
    int m[RN_NOTES], n = c->n;
    for (int i = 0; i < n; ++i) m[i] = c->midis[i];
    for (int a = 1; a < n; ++a) for (int b = a; b > 0 && m[b] < m[b - 1]; --b) { int t = m[b]; m[b] = m[b - 1]; m[b - 1] = t; }
    for (int steps = s.settings.voicing[k];; steps += steps > 0 ? -1 : 1) {
        int t[RN_NOTES], oct = steps >= 0 ? steps / n : -((-steps + n - 1) / n), inv = steps - oct * n;
        for (int i = 0; i < n; ++i) t[i] = m[i] + 12 * oct;
        for (int i = 0; i < inv; ++i) {
            t[0] += 12;
            for (int a = 1; a < n; ++a) for (int b = a; b > 0 && t[b] < t[b - 1]; --b) { int x = t[b]; t[b] = t[b - 1]; t[b - 1] = x; }
        }
        if (!steps || (t[0] >= 12 && t[n - 1] <= 108)) { for (int i = 0; i < n; ++i) out[i] = (uint8_t)t[i]; return (unsigned)n; }
    }
}

/* ---- PNG ---- */
static uint32_t crc_table[256];
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    while (n--) c = crc_table[(c ^ *p++) & 255] ^ c >> 8;
    return c;
}
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    uint8_t head[8] = {n >> 24, n >> 16, n >> 8, n, type[0], type[1], type[2], type[3]};
    fwrite(head, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    uint32_t c = ~crc(crc(~0U, head + 4, 4), data, n);
    uint8_t tail[4] = {c >> 24, c >> 16, c >> 8, c};
    fwrite(tail, 1, 4, f);
}
/* An RGB PNG with stored (uncompressed) deflate blocks: no zlib needed. */
static void png(const char *name, unsigned scale)
{
    const uint16_t *pixels = sim_pixels();
    unsigned w = 240 * scale, row = 1 + 3 * w;
    size_t raw = (size_t)row * w, blocks = (raw + 65534) / 65535;
    uint8_t *image = malloc(raw), *z = malloc(raw + blocks * 5 + 6);
    for (unsigned y = 0; y < w; ++y) {
        image[(size_t)y * row] = 0;
        for (unsigned x = 0; x < w; ++x) {
            uint16_t c = pixels[(y / scale) * 240 + x / scale];
            uint8_t *p = image + (size_t)y * row + 1 + 3 * x;
            p[0] = (uint8_t)((c >> 11) * 255 / 31);
            p[1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
            p[2] = (uint8_t)((c & 31) * 255 / 31);
        }
    }
    size_t at = 0, done = 0;
    z[at++] = 0x78; z[at++] = 1;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw; ++i) { a = (a + image[i]) % 65521; b = (b + a) % 65521; }
    while (done < raw) {
        size_t n = raw - done > 65535 ? 65535 : raw - done;
        z[at++] = done + n == raw;
        z[at++] = (uint8_t)n; z[at++] = (uint8_t)(n >> 8);
        z[at++] = (uint8_t)~n; z[at++] = (uint8_t)(~n >> 8);
        memcpy(z + at, image + done, n);
        at += n; done += n;
    }
    uint32_t adler = b << 16 | a;
    z[at++] = adler >> 24; z[at++] = adler >> 16; z[at++] = adler >> 8; z[at++] = adler;
    char path[1024];
    snprintf(path, sizeof path, "%s/%s%s.png", folder, name, scale == 1 ? "" : "@3x");
    FILE *f = fopen(path, "wb");
    if (!f) { printf("FAIL cannot write %s\n", path); ++failures; free(image); free(z); return; }
    static const uint8_t magic[8] = {137, 'P', 'N', 'G', 13, 10, 26, 10};
    uint8_t header[13] = {0, 0, w >> 8, w & 255, 0, 0, w >> 8, w & 255, 8, 2, 0, 0, 0};
    fwrite(magic, 1, 8, f);
    chunk(f, "IHDR", header, 13);
    chunk(f, "IDAT", z, (uint32_t)at);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(image); free(z);
}
/* Each shot is also written raw, 240 x 240 RGB565, for tools/screens/mockup.py to hold to mockup 1. */
static void shot(const char *name)
{
    wait_ms(60);            /* a draw and the bands it damaged */
    png(name, 1);
    png(name, 3);
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.565", folder, name);
    FILE *f = fopen(path, "wb");
    if (f) { fwrite(sim_pixels(), 2, 240 * 240, f); fclose(f); }
    printf("     wrote %s/%s.png and @3x\n", folder, name);
}
/* Pixels of one color in a box. */
static unsigned pixels_of(uint16_t color, unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
    const uint16_t *p = sim_pixels();
    unsigned n = 0;
    for (unsigned y = y0; y < y1; ++y)
        for (unsigned x = x0; x < x1; ++x) n += p[y * 240 + x] == color;
    return n;
}
static unsigned only_colors(const uint16_t *colors, unsigned n)
{
    const uint16_t *p = sim_pixels();
    for (unsigned i = 0, k; i < 240 * 240; ++i) {
        for (k = 0; k < n && colors[k] != p[i]; ++k) {}
        if (k == n) return 0;
    }
    return 1;
}
/* Stale pixels: what the passes painted, compared with a full repaint of the same page once
 * notices are gone. A part whose box misses some of what it draws leaves pixels behind. */
static unsigned stale_after(const char *where)
{
    static uint16_t painted[240 * 240];
    wait_ms(3000);
    memcpy(painted, sim_pixels(), sizeof painted);
    struct rn_screen_state s = state();
    groove_screen_open(s.screen == ROWS ? 0 : s.screen == CHORD ? 5 : s.screen == FEEL ? 10 : 12);
    wait_ms(200);
    const uint16_t *p = sim_pixels();
    unsigned n = 0, x0 = 240, x1 = 0, y0 = 240, y1 = 0;
    for (unsigned y = 0; y < 240; ++y)
        for (unsigned x = 0; x < 240; ++x)
            if (p[y * 240 + x] != painted[y * 240 + x]) {
                ++n;
                if (x < x0) x0 = x;
                if (x > x1) x1 = x;
                if (y < y0) y0 = y;
                if (y > y1) y1 = y;
            }
    if (n && where) printf("     (%s: %u stale pixels in x %u..%u, y %u..%u)\n", where, n, x0, x1, y0, y1);
    return n;
}
static uint32_t word(uint32_t at) { uint32_t v; memcpy(&v, sim_flash() + at, 4); return v; }

/* ---- The checks ---- */
static uint32_t picture_sum(void)
{
    uint32_t sum = 0x811c9dc5U;
    for (unsigned p = 0; p < 240 * 240; ++p) {
        sum = (sum ^ (sim_pixels()[p] & 255U)) * 0x01000193U;
        sum = (sum ^ (unsigned)(sim_pixels()[p] >> 8)) * 0x01000193U;
    }
    return sum;
}
static void intro(void)
{
    sim_boot(3);    /* clear flash and show the startup animation */
    sim_midi_capture(1);
    clear_sent();
    static const struct { unsigned ms; const char *name; } stills[] = {
        {200, "intro-1-cover"}, {1000, "intro-1-cover-1000"}, {1980, "intro-1-cover-1980"}, {2100, "intro-2-credit"}};
    unsigned at = 60;     /* wait_ms() below stops 60 ms short of a still, for the paint */
    for (unsigned i = 0; i < 4; ++i) {
        wait_ms(stills[i].ms - at - 60);
        at = stills[i].ms;
        shot(stills[i].name);
        if (i < 3) {
            /* Wren's picture, pixel for pixel: cover_sum.h holds the sum of cover.png's own pixels. */
            check(picture_sum() == COVER_SUM, i ? "the startup picture holds still" : "the startup picture is up by 0.2 s, pixel for pixel");
        } else {
            /* Sample Found's screen: the site's colors and the steps from its dark to its paper, and the pad. */
            check(only_colors((const uint16_t[]){SF_GROUND, 0x736d, 0xad75, SF_PAPER, SF_PAD, SF_QUIET, SF_HAIR,
                                               0x6b8c, 0xad54, 0x5aea, 0x8450}, 11),
                  "the Sample Found screen is in the site's colors alone");
            check(pixels_of(SF_PAD, 0, 0, 240, 240) == 32 * 32 - 4 * 10, "the mark's pad is whole");
            check(pixels_of(SF_PAPER, 20, 22, 90, 110) == 13 * (32 + 72 + 28) - 3 * 4, "the mark's three bars are whole");
        }
    }
    wait_ms(3970 - at);
    check(state().intro, "the startup is still on just before 4 s");
    wait_ms(130);
    check(!state().intro && state().screen == ROWS, "the startup ends on its own at 4 s, on ROWS");
    check(state().grid_ready, "the first grid is ready by the time the intro ends");
    sim_boot(3);
    sim_midi_capture(1);
    clear_sent();
    wait_ms(1000);
    sim_control(1, white_keys[5], 1); drain(); wait_ms(30);
    check(!state().intro, "a key ends the intro");
    check(count(0, FM1_MIDI_USB, 0x90) == 0, "the key that ends the intro plays nothing");
    sim_control(1, white_keys[5], 0); drain(); wait_ms(30);
    key_down(5); wait_ms(30);
    check(count(0, FM1_MIDI_USB, 0x90) > 0, "pressed again, it plays");
    key_up(5); wait_ms(30);
    check(stale_after("after a key cut the picture short") == 0, "nothing of the picture is left behind");
    unsigned ends = 1;
    for (unsigned way = 0; way < 21; ++way) {     /* each of the 14 buttons, then each of the 7 knobs */
        struct rn_screen_state before, after;
        sim_boot(3);
        sim_midi_capture(1);
        clear_sent();
        wait_ms(500);
        before = state();
        if (way < 14) { sim_control(0, way, 1); drain(); wait_ms(30); sim_control(0, way, 0); drain(); wait_ms(30); }
        else turn(way - 14, 1);
        after = state();
        ends &= before.intro && !after.intro && after.screen == ROWS && count(0, FM1_MIDI_USB, 0x90) == 0 &&
                !memcmp(&before.settings, &after.settings, sizeof before.settings);
    }
    check(ends, "every button and knob ends the startup too, and does nothing else");
    sim_boot(3);
    sim_control(3, 0, 300); drain(); wait_ms(500);
    check(state().intro && picture_sum() == COVER_SUM, "MASTER leaves the startup running");
}
static void defaults_and_grid(void)
{
    boot(1);
    struct rn_screen_state s = state();
    check(s.settings.genre == 3 && s.settings.size == 1 && s.settings.dev == 1 && s.settings.bass == 1 &&
          s.settings.scale == 1 && s.settings.key == 9 && s.settings.oct == 1 && !s.settings.hum && s.settings.strum == 1,
          "a first boot starts on Wren for MPC's start: Lo-fi, 7th, Balanced, Root, A natural minor, Octave 0, Strum Tight");
    /* The grid the keys play is the takes' grid for these settings, found here independently. */
    struct rn_settings e = {1, 3, 1, 1, 0, 4, (uint8_t)(60 + 9 - 12), 0};
    static struct rn_takes t;
    rn_takes_start(&t, &e);
    while (!rn_takes_step(&t, 160)) {}
    uint8_t take[4] = {0, 0, 0, 0};
    struct rn_chord g[16];
    rn_takes_grid(&t, take, g);
    check(!memcmp(g, s.grid, sizeof g), "the keys' grid is the takes' grid for the settings, take 1 on every row");
    printf("     (key 1 plays %s, %s; the search took %u ms on the simulator's clock)\n", s.grid[0].letter, s.grid[0].roman, s.search_ms);
    shot("rows-start");
    key_down(5); wait_ms(30);
    shot("rows-held");
    key_up(5); wait_ms(30);
    shot("rows-after");
    check(state().last_key == 5 && !state().held_keys, "after a release ROWS keeps the last key's chord, dim");
    press(EDIT);
    wait_ms(1600);
    shot("chord-start");
    press(FX);
    wait_ms(1600);
    shot("feel-start");
}
static void midi_out(void)
{
    boot_block();
    unsigned from = nsent;
    uint8_t notes[RN_NOTES];
    unsigned n = chord_notes(5, notes);
    key_down(5); wait_ms(30);
    unsigned ons = 0, vel_ok = 1, ch_ok = 1, ports_ok = 1;
    for (unsigned i = from; i < nsent; ++i) {
        ons += (sent[i].status & 0xf0) == 0x90;
        vel_ok &= (sent[i].status & 0xf0) != 0x90 || sent[i].vel == 100;
        ch_ok &= (sent[i].status & 15) == 0;
    }
    for (unsigned p = 1; p <= 2; ++p) {
        unsigned found = 0;
        for (unsigned k = 0; k < n; ++k)
            for (unsigned i = from; i < nsent; ++i) found += sent[i].port == p && sent[i].status == 0x90 && sent[i].note == notes[k];
        ports_ok &= found == n;
    }
    check(ons == 2 * n, "a key sends its chord's notes once on each port");
    check(ports_ok, "on both USB and Bluetooth, the notes as voiced");
    check(vel_ok, "at velocity 100, Humanize at Mechanical and Strum off");
    check(ch_ok, "on channel 1");
    check(count(from, 1, 0x90) == n && sent[from].at == sent[nsent - 1].at, "a block chord leaves in one control pass");
    unsigned before_off = nsent;
    wait_ms(500);
    check(count(before_off, 1, 0x80) == 0, "the chord holds while the key is held");
    key_up(5); wait_ms(30);
    check(count(before_off, 1, 0x80) == n && count(before_off, 2, 0x80) == n, "a release ends each note on each port");
    check(note_posts == 0, "nothing goes to the FM-1's own sound engine");
    /* With no key held the black keys send nothing, and the unused buttons do nothing at all. */
    from = nsent;
    for (unsigned i = 0; i < 11; ++i) tap(i);
    tap(HOLD_KEY);
    static const unsigned unused[] = {3, ENV, 5, GLO, PLAY, REC};
    struct settings was = state().settings;
    for (unsigned i = 0; i < sizeof unused / sizeof *unused; ++i) press(unused[i]);
    struct rn_screen_state now_state = state();
    check(nsent == from && !memcmp(&was, &now_state.settings, sizeof was) && now_state.screen == ROWS,
          "the black keys send nothing with no key held, and SEL, ENV, LFO, GLO, PLAY and REC do nothing");
    /* Incoming MIDI is ignored: a note, a clock Start and a program change from each port. */
    static const uint8_t in[3][3] = {{0x90, 60, 100}, {0xfa}, {0xc0, 3}};
    static const unsigned bytes[3] = {3, 1, 2};
    unsigned posts = (unsigned)note_posts;
    for (unsigned src = 0; src < 3; ++src)
        for (unsigned m = 0; m < 3; ++m) { memcpy(sim_file(), in[m], 3); sim_midi_from(src, bytes[m]); wait_ms(20); }
    check(nsent == from && note_posts == posts && !other_sent, "incoming MIDI on USB, Bluetooth or the jack sends nothing and plays nothing");
}
static void two_keys(void)
{
    boot_block();
    /* Two keys held together both sound, and a note they share stops only when the last lets go. */
    struct rn_screen_state s = state();
    int a = -1, b = -1, shared = -1;
    uint8_t na[RN_NOTES], nb[RN_NOTES];
    for (int i = 0; i < 16 && shared < 0; ++i)
        for (int j = i + 1; j < 16 && shared < 0; ++j) {
            unsigned ni = chord_notes((unsigned)i, na), nj = chord_notes((unsigned)j, nb);
            for (unsigned x = 0; x < ni && shared < 0; ++x)
                for (unsigned y = 0; y < nj; ++y)
                    if (na[x] == nb[y]) { a = i; b = j; shared = na[x]; break; }
        }
    (void)s;
    check(shared >= 0, "two of the grid's chords share a note to test with");
    if (shared < 0) return;
    unsigned na_n = chord_notes((unsigned)a, na), nb_n = chord_notes((unsigned)b, nb);
    unsigned from = nsent;
    key_down((unsigned)a); wait_ms(30);
    key_down((unsigned)b); wait_ms(30);
    check(count(from, 1, 0x90) == na_n + nb_n, "two keys held together both sound");
    unsigned retrig = 0;
    for (unsigned i = from; i < nsent; ++i) retrig += sent[i].port == 1 && sent[i].note == shared && (sent[i].status & 0xf0) == 0x80;
    check(retrig == 1, "the shared note is struck again, not stacked: one note-off before the second note-on");
    check(state().held_keys == (1U << a | 1U << b), "both keys show as held");
    unsigned mid = nsent;
    key_up((unsigned)a); wait_ms(30);
    unsigned off_shared = 0;
    for (unsigned i = mid; i < nsent; ++i) off_shared += sent[i].port == 1 && sent[i].note == shared && (sent[i].status & 0xf0) == 0x80;
    check(off_shared == 0 && count(mid, 1, 0x80) == na_n - 1, "letting one go ends its notes but the shared one");
    mid = nsent;
    key_up((unsigned)b); wait_ms(30);
    check(count(mid, 1, 0x80) == nb_n, "letting the other go ends the rest, the shared note with them");
    shot("rows-two-keys-after");
}
static void strum_feel(void)
{
    boot_block();
    press(FX);
    /* The strum's sweep at each stop, its length within its 15 percent, the curve against pow. */
    static const unsigned sweep_ms[5] = {0, 25, 60, 120, 320};
    unsigned curve_ok = 1;
    for (unsigned n = 2; n <= 6; ++n)
        for (unsigned k = 0; k < n; ++k)
            curve_ok &= fabs(rn_play_curve(n)[k] - 65536.0 * pow((double)k / (n - 1), 0.85)) <= 1.0;
    check(curve_ok, "the player's strum curve is (k / (n - 1)) to the 0.85, to within 1 in 65536");
    for (unsigned stop = 1; stop < 5; ++stop) {
        turn(K2, 1);
        check(state().settings.strum == stop, "K2 on FEEL steps the strum");
        unsigned worst_lo = 1000, worst_hi = 0, order_ok = 1, vel_ok = 1, passes_ok = 1;
        for (unsigned trial = 0; trial < 40; ++trial) {
            unsigned k = trial % 16, from = nsent;
            uint8_t notes[RN_NOTES];
            unsigned n = chord_notes(k, notes);
            key_down(k);
            wait_ms(sweep_ms[stop] + 400);
            key_up(k);
            wait_ms(30);
            unsigned on_n = 0;
            uint32_t first = 0, last = 0, prev = 0;
            for (unsigned i = from; i < nsent; ++i) {
                if (sent[i].port != 1 || (sent[i].status & 0xf0) != 0x90) continue;
                if (!on_n) first = sent[i].at;
                order_ok &= sent[i].note == notes[on_n < n ? on_n : 0];   /* Up: lowest first */
                vel_ok &= sent[i].vel >= 70 && sent[i].vel <= 105;
                passes_ok &= !on_n || sent[i].at >= prev;
                prev = last = sent[i].at;
                ++on_n;
            }
            unsigned span = last - first;
            if (span < worst_lo) worst_lo = span;
            if (span > worst_hi) worst_hi = span;
        }
        /* Onsets land on control passes, so a sweep reads up to a pass long either way. */
        printf("     (strum %u: sweeps of %u to %u ms against %u ms named)\n", stop, worst_lo, worst_hi, sweep_ms[stop]);
        check(worst_lo + 10 >= sweep_ms[stop] * 85 / 100 && worst_hi <= sweep_ms[stop] * 115 / 100 + 12,
              "each sweep runs its named length, 15 percent either way, on 10 ms passes");
        check(order_ok, "Direction Up strikes the notes lowest first");
        check(vel_ok, "the strum's levels trail from 100 to 85 percent with the inner voices under, 5 percent either way");
        check(passes_ok, "the notes go out in order");
    }
    shot("feel-roll");
    /* Each Direction's order, on a chord of known notes. */
    static const char *const names[5] = {"Up", "Down", "Outside-in", "Inside-out", "Random"};
    static const unsigned expect[4][6] = {{0, 1, 2, 3, 4, 5}, {5, 4, 3, 2, 1, 0}, {0, 5, 1, 4, 2, 3}, {2, 1, 3, 0, 4, 5}};
    for (unsigned d = 0; d < 5; ++d) {
        if (d) turn(K3, 1);
        unsigned k = 0, n = 0;
        uint8_t notes[RN_NOTES];
        for (; k < 16 && (n = chord_notes(k, notes)) < 4; ++k) {}
        unsigned from = nsent, got = 0, ok = 1, seen = 0;
        key_down(k); wait_ms(800); key_up(k); wait_ms(30);
        for (unsigned i = from; i < nsent; ++i) {
            if (sent[i].port != 1 || (sent[i].status & 0xf0) != 0x90) continue;
            unsigned idx = 0;
            while (idx < n && notes[idx] != sent[i].note) ++idx;
            seen |= 1U << idx;
            if (d < 4) {
                /* Inside-out and Outside-in follow render_vst.c's strum_order for this n */
                unsigned want;
                if (d == 0) want = got;
                else if (d == 1) want = n - 1 - got;
                else if (d == 2) { unsigned lo = 0, hi = n - 1, flip = 1, o[6], c = 0; while (c < n) { o[c++] = flip ? lo++ : hi--; flip = !flip; } want = o[got]; }
                else { int mid = ((int)n - 1) / 2; unsigned o[6], c = 0; o[c++] = (unsigned)mid;
                       for (int off = 1; c < n; ++off) { if (mid - off >= 0) o[c++] = (unsigned)(mid - off); if (c < n && mid + off <= (int)n - 1) o[c++] = (unsigned)(mid + off); }
                       want = o[got]; }
                ok &= idx == want;
            }
            ++got;
        }
        (void)expect;
        char what[96];
        snprintf(what, sizeof what, "Direction %s strikes all %u notes in its order", names[d], n);
        check(ok && got == n && seen == (1U << n) - 1, what);
    }
    /* A tap rolls out in full: notes still waiting at the release play, held as long as the key
     * was, 40 ms at least. */
    while (state().settings.strum < 4) turn(K2, 1);
    {
        unsigned k = 0, n = 0;
        uint8_t notes[RN_NOTES];
        for (; k < 16 && (n = chord_notes(k, notes)) < 4; ++k) {}
        unsigned from = nsent;
        key_down(k);
        for (int i = 0; i < 4; ++i) block();    /* about 12 ms: one or two passes */
        uint32_t released = now();
        key_up(k);
        wait_ms(600);
        unsigned ons = count(from, 1, 0x90), offs = count(from, 1, 0x80), held_ok = 1, after_release = 0;
        for (unsigned i = from; i < nsent; ++i)
            if (sent[i].port == 1 && (sent[i].status & 0xf0) == 0x90 && sent[i].at > released && ++after_release)
                for (unsigned j = i + 1; j < nsent; ++j)
                    if (sent[j].port == 1 && sent[j].note == sent[i].note && (sent[j].status & 0xf0) == 0x80) {
                        held_ok &= sent[j].at - sent[i].at >= 30 && sent[j].at - sent[i].at <= 60;
                        break;
                    }
        check(ons == n && offs == n, "a quick tap on Roll plays every note of the strum and ends every one");
        check(held_ok && after_release >= 2, "each note struck after the release is held about as long as the key was, 40 ms at least");
    }
    /* Humanize: a delay of up to 55 ms times its amount, and a level 30 percent times it either way. */
    while (state().settings.strum) turn(K2, -1);
    while (state().settings.dir) turn(K3, -1);
    turn(K1, 4);
    check(state().settings.hum == 4, "K1 on FEEL steps Humanize to Drunk");
    unsigned lo = 127, hi = 0, late = 0, spread_ok = 1;
    for (unsigned trial = 0; trial < 60; ++trial) {
        unsigned from = nsent;
        uint32_t at = now();
        key_down(trial % 16); wait_ms(120); key_up(trial % 16); wait_ms(20);
        for (unsigned i = from; i < nsent; ++i) {
            if (sent[i].port != 1 || (sent[i].status & 0xf0) != 0x90) continue;
            if (sent[i].vel < lo) lo = sent[i].vel;
            if (sent[i].vel > hi) hi = sent[i].vel;
            if (sent[i].at - at > late) late = sent[i].at - at;
            spread_ok &= sent[i].vel >= 35 && sent[i].vel <= 125;
        }
    }
    printf("     (Drunk: velocities %u to %u, the latest note %u ms after its key)\n", lo, hi, late);
    check(spread_ok && lo < 80 && hi > 115, "Drunk spreads each level from 35 to 125 percent of 100");
    check(late <= 69 + 12 && late >= 30, "Drunk delays a note by up to 69 ms, on 10 ms passes");
    shot("feel-drunk");
    turn(K4, 1);
    check(state().settings.vl == 1, "K4 on FEEL turns Voice-lead on");
    settle();
    struct rn_settings e = {1, 3, 1, 1, 1, 4, 57, 0};
    static struct rn_takes t;
    rn_takes_start(&t, &e);
    while (!rn_takes_step(&t, 160)) {}
    struct rn_chord g[16];
    rn_takes_grid(&t, state().settings.rows, g);
    check(!memcmp(g, state().grid, sizeof g), "with Voice-lead on, the grid is the takes' grid for it");
}
static void ports(void)
{
    boot_block();
    uint8_t notes[RN_NOTES];
    unsigned n = chord_notes(2, notes);
    /* Bluetooth not connected: USB alone plays, and FEEL's OUT shows it. */
    sim_midi_ports(USB, 0);
    unsigned from = nsent;
    key_down(2); wait_ms(30); key_up(2); wait_ms(30);
    check(count(from, 1, 0x90) == n && count(from, 2, 0x90) == 0, "with Bluetooth gone, USB alone gets the chord");
    press(FX);
    check(pixels_of(DIM, 200, 104, 232, 124) > 0 && pixels_of(INK, 150, 104, 200, 124) > 0, "FEEL's OUT shows USB in ink and BT dim");
    shot("feel-usb-only");
    sim_midi_ports(BOTH, 0);
    wait_ms(30);
    shot("feel-both");
    /* A key held while Bluetooth drops: its release reaches USB, and Bluetooth, back, ends the note it held. */
    press(HOME);
    from = nsent;
    key_down(2); wait_ms(30);
    sim_midi_ports(USB, 0); wait_ms(30);
    key_up(2); wait_ms(30);
    check(count(from, 1, 0x80) == n && count(from, 2, 0x80) == 0, "a release while Bluetooth is gone reaches USB alone");
    unsigned back = nsent;
    sim_midi_ports(BOTH, 0); wait_ms(30);
    check(count(back, 2, 0x80) == n && count(back, 1, 0x80) == 0, "Bluetooth, back, first ends the notes it held when it went");
    /* A full Bluetooth queue holds its notes and sends them in order once it drains; USB never waits. */
    sim_midi_ports(BOTH, BLE);
    from = nsent;
    key_down(7); wait_ms(30);
    unsigned n7 = chord_notes(7, notes);
    check(count(from, 1, 0x90) == n7 && count(from, 2, 0x90) == 0, "a busy Bluetooth port never holds up USB");
    sim_midi_ports(BOTH, 0); wait_ms(30);
    unsigned in_order = 1, k = 0;
    for (unsigned i = from; i < nsent; ++i) if (sent[i].port == 2 && sent[i].status == 0x90) in_order &= sent[i].note == notes[k++];
    check(count(from, 2, 0x90) == n7 && in_order, "once it drains, Bluetooth gets the chord, in order");
    key_up(7); wait_ms(30);
    check(nothing_held(), "with every key up, the Field holds no note on either port");
}
/* Note-offs waiting in Bluetooth's queue when the queue is thrown away: the notes the link took are
 * still ended. Each scenario starts from a fresh boot and is judged on its own messages. */
static void stuck_overflow(void)
{
    /* A chord taken, the link stalls, the key lets go, and keys that share no note with it overflow the
     * queue; then it drains (the critic's scenario A). */
    boot_block();
    unsigned from = nsent, held_key = 4;
    key_down(held_key); wait_ms(30);
    check(count(from, 2, 0x90) > 0, "overflow: Bluetooth took the chord before it stalled");
    sim_midi_ports(BOTH, BLE);
    key_up(held_key); wait_ms(30);
    unsigned said = 0, presses = 0;
    for (unsigned round = 0; round < 6 && !said; ++round)
        for (unsigned k = 0; k < 16 && !said; ++k) {
            if (k == held_key || shares_note(k, held_key)) continue;
            key_down(k); block(); key_up(k); block();
            ++presses;
            said |= !strcmp(groove_screen_web_notice_text(), "MIDI OUT FULL: RESET");
        }
    check(said, "a Bluetooth queue that overflows says so: MIDI OUT FULL: RESET");
    shot("rows-midi-full");
    sim_midi_ports(BOTH, 0); wait_ms(80);
    printf("     (overflowed after %u presses of keys sharing no note with key %u)\n", presses, held_key + 1);
    check(!held_since(from, FM1_MIDI_BLE) && !held_since(from, FM1_MIDI_USB), "after the overflow every note Bluetooth took is ended, note by note");
}
static void stuck_flicker(void)
{
    /* A chord taken, the link stalls, the key lets go, the link drops for one pass and comes back
     * (the critic's scenario B). */
    boot_block();
    unsigned from = nsent;
    key_down(9); wait_ms(30);
    sim_midi_ports(BOTH, BLE);
    key_up(9); block(); block();
    sim_midi_ports(USB, 0); wait_ms(12);
    sim_midi_ports(BOTH, 0); wait_ms(60);
    check(!held_since(from, FM1_MIDI_BLE), "note-offs queued when the link drops for a pass are made good when it comes back");
}
static void stuck_mash(void)
{
    /* Fifty palm mashes of eight keys: Bluetooth takes the chords, stalls through the release with the
     * note-offs queued, then either overflows with more keys or flickers, then drains. */
    boot_block();
    unsigned mash_ok = 1;
    for (unsigned trial = 0; trial < 50; ++trial) {
        unsigned from = nsent;
        for (unsigned k = 0; k < 8; ++k) key_down((trial + 2 * k) % 16);
        wait_ms(30);
        sim_midi_ports(BOTH, BLE);
        for (unsigned k = 0; k < 8; ++k) key_up((trial + 2 * k) % 16);
        block();
        if (trial & 1) { sim_midi_ports(USB, 0); block(); block(); block(); block(); sim_midi_ports(BOTH, BLE); }
        else for (unsigned k = 0; k < 6; ++k) { unsigned key = (trial + 2 * k + 1) % 16; key_down(key); block(); key_up(key); block(); }
        for (unsigned b = 0; b < 30; ++b) { sim_midi_ports(BOTH, (b + trial) % 3 ? BLE : 0); block(); }
        sim_midi_ports(BOTH, 0); wait_ms(80);
        mash_ok &= !held_since(from, FM1_MIDI_BLE) && !held_since(from, FM1_MIDI_USB);
    }
    check(mash_ok, "fifty palm mashes, Bluetooth stalled through the release and then overflowing or flickering, leave no note held");
    check(nothing_held(), "and over all of them, the Field holds nothing on either port");
}
static void link_fall(void)
{
    /* A chord let go and its note-offs taken by the link, which falls within 100 ms: the link may have
     * taken them without the Field ever getting them, so they go again when it comes back. */
    boot_block();
    uint8_t notes[RN_NOTES];
    unsigned n = chord_notes(6, notes);
    key_down(6); wait_ms(30);
    unsigned released = nsent;
    key_up(6); block(); block();
    check(count(released, 2, 0x80) == n, "the release's note-offs were taken by Bluetooth");
    sim_midi_ports(USB, 0); wait_ms(30);
    unsigned back = nsent;
    sim_midi_ports(BOTH, 0); wait_ms(30);
    unsigned again = 1;
    for (unsigned i = 0; i < n; ++i) {
        unsigned f = 0;
        for (unsigned j = back; j < nsent; ++j) f |= sent[j].port == 2 && (sent[j].status & 0xf0) == 0x80 && sent[j].note == notes[i];
        again &= f;
    }
    check(again, "when the link falls, the note-offs it took in the last 100 ms go again when it's back");
    /* Long after, a fall sends nothing again. */
    key_down(6); wait_ms(30); key_up(6); wait_ms(400);
    sim_midi_ports(USB, 0); wait_ms(30);
    back = nsent;
    sim_midi_ports(BOTH, 0); wait_ms(30);
    check(count(back, 2, 0x80) == 0, "note-offs taken long before a fall don't go again");
    check(nothing_held(), "and nothing is held after either");
}
static void knobs_and_notices(void)
{
    boot_block();
    /* ROWS: K1 to K4 step each row's take; the notice sits under the chord's name. */
    turn(K1, 2);
    struct rn_screen_state s = state();
    check(s.settings.rows[0] == 2 && !strcmp(groove_screen_web_notice_text(), "ROW 1 TAKE 3"), "K1 on ROWS steps row 1's take: ROW 1 TAKE 3");
    wait_ms(30);
    uint8_t take[4] = {2, 0, 0, 0};
    struct rn_chord g[16];
    rn_takes_grid(s.takes, take, g);
    check(!memcmp(g, state().grid, sizeof g), "the grid follows row 1's take");
    shot("rows-take-notice");
    turn(K4, 40);
    s = state();
    check(s.settings.rows[3] == s.takes->count[3] - 1, "a row's takes stop at its last different row");
    /* SELECT with no key played. */
    turn(SELECT, 1);
    check(!strcmp(groove_screen_web_notice_text(), "PLAY A KEY FIRST"), "SELECT before a key says PLAY A KEY FIRST");
    press(EDIT);
    turn(SELECT, 1);
    check(state().notice_line == NO_LINE, "on CHORD it covers the header");
    shot("chord-play-first");
    /* SELECT voices the last key a click a detent, up to 50 and no further than it can take. */
    press(HOME);
    key_down(9); wait_ms(30); key_up(9); wait_ms(30);
    turn(SELECT, 2);
    check(state().settings.voicing[9] == 2 && !strcmp(groove_screen_web_notice_text(), "KEY 10 VOICING +2"), "SELECT voices key 10 two clicks up");
    uint8_t notes[RN_NOTES];
    unsigned n = chord_notes(9, notes), from = nsent;
    key_down(9); wait_ms(30);
    unsigned ok = count(from, 1, 0x90) == n;
    for (unsigned i = 0; i < n; ++i) { unsigned f = 0; for (unsigned j = from; j < nsent; ++j) f |= sent[j].port == 1 && sent[j].status == 0x90 && sent[j].note == notes[i]; ok &= f; }
    check(ok, "the key then plays its chord two inversions up");
    shot("rows-voiced");
    key_up(9); wait_ms(30);
    turn(SELECT, 100);
    s = state();
    check(s.settings.voicing[9] > 12 && s.settings.voicing[9] <= 50 && s.voicing_taken == (unsigned)s.settings.voicing[9], "SELECT stops at 50, or at the last voicing inside MIDI 12 to 108");
    printf("     (key 10 voices up to %+d)\n", s.settings.voicing[9]);
    turn(SELECT, -120);
    printf("     (and down to %+d)\n", state().settings.voicing[9]);
    check(state().settings.voicing[9] < -12 && state().settings.voicing[9] >= -50, "and down to -50 at most");
    while (state().settings.voicing[9] < 2) turn(SELECT, 1);
    /* CHORD: K1 the genre, which sets Size and Bass to its own until either is moved by hand. */
    press(EDIT);
    turn(K1, 1);
    s = state();
    check(s.settings.genre == 4 && s.settings.size == rn_genre_size(4) - 3 && s.settings.bass == rn_genre_bass(4),
          "K1 on CHORD steps the genre to Neo-Soul / R&B, with its own Size and Bass");
    check(s.notice_line == L_GENRE, "and lights the GENRE line");
    shot("chord-genre");
    turn(K2, -1);
    turn(K1, 1);
    s = state();
    check(s.settings.genre == 5 && s.settings.size == rn_genre_size(4) - 4 && s.settings.bass == rn_genre_bass(5),
          "a Size moved by hand stays through the next genre, and Bass still follows it");
    turn(K3, -1); turn(K4, 1);
    check(state().settings.dev == 0 && state().notice_line == L_BASS, "K3 steps Deviation and K4 Bass, each lighting its line");
    turn(PRESETS, -3);
    check(state().settings.key == 6 && state().notice_line == L_KEY, "PRESETS steps the key and lights KEY on CHORD");
    turn(ALGORITHM, 6);
    check(state().settings.scale == 7 && state().notice_line == L_SCALE, "ALGORITHM steps the scale and lights SCALE");
    shot("chord-scale");
    press(OCT_UP);
    check(state().settings.oct == 2 && state().notice_line == L_OCT, "OCT + steps the octave and lights OCTAVE");
    press(OCT_UP);
    check(state().settings.oct == 2, "the octave stops at +1");
    press(OCT_DOWN); press(OCT_DOWN); press(OCT_DOWN);
    check(state().settings.oct == 0, "and at -1");
    turn(PRESETS, 20);
    check(state().settings.key == 11, "the key stops at B");
    turn(SELECT, 1);
    check(state().notice_line == L_VOICING, "SELECT lights VOICING on CHORD");
    /* FEEL: Key and Octave have no line there, so their notices cover the header. */
    press(FX);
    turn(PRESETS, -1);
    check(state().notice_line == L_KEY && pixels_of(ROW, 0, 0, 240, 190) == 0, "on FEEL the key's notice lights no line");
    shot("feel-key-notice");
    press(SAVE);
    check(!strcmp(groove_screen_web_notice_text(), "SAVED"), "SAVE on FEEL says SAVED");
    shot("feel-saved");
    press(HOME);
    press(SAVE);
    shot("rows-saved");
    /* A setting changed while a key is held: the chord rings out as struck, the new one plays next. */
    press(EDIT);
    uint8_t before[RN_NOTES];
    unsigned nb = chord_notes(0, before);
    from = nsent;
    key_down(0); wait_ms(30);
    turn(K1, -2);
    settle();
    check(count(from, 1, 0x80) == 0, "a genre change while a key is held ends none of its notes");
    uint8_t after[RN_NOTES];
    unsigned na = chord_notes(0, after);
    key_up(0); wait_ms(30);
    unsigned offs_ok = count(from, 1, 0x80) == nb;
    for (unsigned i = 0; i < nb; ++i) { unsigned f = 0; for (unsigned j = from; j < nsent; ++j) f |= sent[j].port == 1 && sent[j].status == 0x80 && sent[j].note == before[i]; offs_ok &= f; }
    check(offs_ok, "its release ends exactly the notes it struck");
    from = nsent;
    key_down(0); wait_ms(30); key_up(0); wait_ms(30);
    unsigned new_ok = count(from, 1, 0x90) == na;
    for (unsigned i = 0; i < na; ++i) { unsigned f = 0; for (unsigned j = from; j < nsent; ++j) f |= sent[j].port == 1 && sent[j].status == 0x90 && sent[j].note == after[i]; new_ok &= f; }
    check(new_ok, "the next press plays the new chord");
    /* Each list line lights, and each notice fits. */
    for (unsigned line = 0; line < NO_LINE; ++line) {
        if (line < L_ARP) press(line < L_HUM ? EDIT : FX); else if (state().screen != ARPS) press(ARP);
        groove_screen_web_line(line, "LINE");
        wait_ms(60);
        unsigned i = line < L_HUM ? line : line < L_ARP ? line - L_HUM : line - L_ARP, top = 30 + 20 * i;
        char what[64];
        snprintf(what, sizeof what, "line %u lights its bar", line);
        check(pixels_of(ROW, 4, top - 3, 236, top + 17) > 3000, what);
    }
    for (unsigned scr = 0; scr < 4; ++scr) {
        press(scr == 0 ? HOME : scr == 1 ? EDIT : scr == 2 ? FX : ARP);
        for (unsigned i = 0; !groove_screen_web_notice(i); ++i) wait_ms(60);
    }
}
/* What the install page sends: F0 7D 'F' 'M' 02, command 24, a token, the byte, the sum, F7. */
static void send_color(unsigned set)
{
    uint8_t m[12] = {0xf0, 0x7d, 'F', 'M', 2, 24, 1, 0, (uint8_t)set, 0, 0, 0xf7};
    unsigned sum = 0;
    for (unsigned b = 1; b < 10; ++b) sum += m[b];
    m[10] = (uint8_t)((0U - sum) & 127U);
    fm1_app_sysex(m, sizeof m);
    wait_ms(300);
}
static void color_sets(void)
{
    enum { SETS = 5 };      /* app/palettes.h's PALETTES, which only app/screen.c can see */
    static const char *const sets[] = {"green", "neon", "phosphor", "candy", "paper"};
    static const uint16_t ground[] = {0x0924, BG, 0x0000, 0xff9b, 0xef7c};
    _Static_assert(sizeof sets / sizeof *sets == SETS && sizeof ground / sizeof *ground == SETS, "every set");
    char name[32];
    boot(1);
    check(groove_screen_palette(-1) == 1, "a first boot shows Neon");
    send_color(2);
    check(groove_screen_palette(-1) == 2 && word(RECORD_A) == RENDER_MAGIC, "a set chosen before any SAVE is kept");
    boot(0);
    struct settings first = state().settings;
    check(groove_screen_palette(-1) == 2 && first.strum == 1 && first.genre == 3 && first.key == 9 && !first.arp.on,
          "a power cycle brings it back, with everything else as a first boot has it");
    press(EDIT); turn(K1, 1); press(SAVE); turn(K1, 1); press(HOME); settle();
    unsigned saved = first.genre + 1U;
    key_down(5); wait_ms(1800);
    unsigned ok = 1;
    for (unsigned i = 0; i < SETS; ++i) {
        send_color(i);
        snprintf(name, sizeof name, "color-%s", sets[i]);
        shot(name);
        ok &= groove_screen_palette(-1) == (int)i && sim_pixels()[0] == ground[i];
        for (unsigned scr = 0; scr < 4; ++scr) {
            press(scr == 0 ? EDIT : scr == 1 ? FX : scr == 2 ? ARP : HOME);
            ok &= !stale_after(sets[i]) && sim_pixels()[0] == ground[i];
        }
    }
    check(ok, "each of the five repaints all four screens whole");
    key_up(5); wait_ms(60);
    unsigned long erases = record_erases;
    send_color(SETS - 1);
    check(record_erases == erases, "the set that already shows writes nothing");
    check(groove_screen_palette(SETS) == GROOVE_PROJECT_INVALID && groove_screen_palette(-1) == SETS - 1, "a set past the last is refused");
    check(state().settings.genre == saved + 1U, "a choice leaves what isn't saved as it was");
    boot(0);
    check(groove_screen_palette(-1) == SETS - 1 && state().settings.genre == saved, "and saves none of it: a power cycle has the choice and the last SAVE");
    press(EDIT); turn(K1, 1); press(SAVE);
    boot(0);
    check(groove_screen_palette(-1) == SETS - 1 && state().settings.genre == saved + 1U, "SAVE keeps the choice");
    ok = 1;
    for (unsigned i = 0; i < SETS; ++i) {
        send_color(i);
        sim_boot(2);    /* flash kept, with the startup */
        sim_midi_capture(1);
        clear_sent();
        wait_ms(500);
        ok &= state().intro && groove_screen_palette(-1) == (int)i && picture_sum() == COVER_SUM;
        send_color(SETS - 1U - i);     /* and a set that arrives while it shows leaves it as it is */
        ok &= state().intro && groove_screen_palette(-1) == (int)(SETS - 1U - i) && picture_sum() == COVER_SUM;
        send_color(i);
        wait_ms(3500);
        ok &= !state().intro && sim_pixels()[0] == ground[i];
    }
    check(ok, "the startup picture keeps its own colors in every set, and ROWS comes up in the set");
}
static void save_and_boot(void)
{
    boot(1);
    check(word(RECORD_A) == 0xffffffffU && word(RECORD_B) == 0xffffffffU, "a first boot writes nothing to the record sectors");
    press(EDIT);
    turn(K1, 2); turn(K3, 1); turn(PRESETS, -4); turn(ALGORITHM, 1);
    press(FX);
    turn(K1, 2); turn(K2, 3); turn(K3, 1); turn(K4, 1);
    press(HOME);
    turn(K2, 3);
    key_down(4); wait_ms(30); key_up(4); wait_ms(30);
    turn(SELECT, -2);
    key_down(4); wait_ms(30); tap(FLIP_KEY); tap(FLIP_KEY); key_up(4); wait_ms(30);
    press(ARP); turn(K1, 7); turn(K2, 2); turn(K3, 1); turn(K4, -3); turn(ALGORITHM, 9); press(ARP); tap(HOLD_KEY);
    press(HOME);
    settle();
    struct settings want = state().settings;
    unsigned long erases = record_erases;
    press(SAVE);
    check(word(RECORD_A) == RENDER_MAGIC && record_erases == erases + 1, "SAVE writes Wren's record into the first copy");
    press(SAVE);
    check(record_erases == erases + 1, "a second SAVE with nothing changed writes nothing");
    turn(K1, 1);
    press(SAVE);
    check(word(RECORD_B) == RENDER_MAGIC && record_erases == erases + 2, "the next SAVE writes the other copy");
    turn(K1, -1);
    press(SAVE);
    sim_boot(0);
    sim_midi_capture(1);
    settle();
    struct rn_screen_state booted = state();
    check(!memcmp(&want, &booted.settings, sizeof want) && want.version[4] && want.arp.on && want.arp.hold && want.arp.tempo == 101,
          "a power cycle brings back every setting, each row's take, each key's voicing and version, and the arp's");
    check(booted.playing[4] == want.version[4], "and the key plays its version again");
    shot("rows-after-boot");
    /* The newest copy corrupted: the older one, which differs from it in row 1's take, stands. */
    uint32_t newer = word(RECORD_A + 8) > word(RECORD_B + 8) ? RECORD_A : RECORD_B, older = newer == RECORD_A ? RECORD_B : RECORD_A;
    struct settings older_settings;
    memcpy(&older_settings, sim_flash() + older + 16, sizeof older_settings);
    check(memcmp(&older_settings, &want, sizeof want) != 0, "the older copy holds other settings than the newest");
    sim_flash()[newer + 16 + 9] ^= 1;     /* the key, to another key: still in range, so only the CRC sees it */
    sim_boot(0);
    settle();
    struct rn_screen_state fell_back = state();
    check(!memcmp(&fell_back.settings, &older_settings, sizeof older_settings), "a corrupted newest copy leaves the older copy standing, exactly");
    /* Busy flash at boot is tried again: the older copy still comes back, not the defaults. */
    read_busy_at = RECORD_A;
    sim_boot(0);
    settle();
    struct rn_screen_state retried = state();
    check(read_busy_at == ~0U && !memcmp(&retried.settings, &older_settings, sizeof older_settings), "busy flash at boot is tried again on the next pass, and the record comes back");
    /* A beta's record, version 1, which ends before the versions and the arp: its settings come back, the
     * new ones at their start. Its CRC covers its own 48 bytes. */
    {
        uint8_t old[48];
        uint32_t v = 1, sum = 0;
        memcpy(old, sim_flash() + older, 48);
        memcpy(old + 4, &v, 4);
        memcpy(old + 12, &sum, 4);
        for (unsigned good = 0; good < 2; ++good) {
            sum = ~crc(~0U, old, 48) ^ !good;
            memset(sim_flash() + RECORD_A, 0xff, 8192);
            memcpy(sim_flash() + RECORD_A, old, 48);
            memcpy(sim_flash() + RECORD_A + 12, &sum, 4);
            sim_boot(0);
            settle();
            struct settings got = state().settings;
            unsigned same = !memcmp(&got, &older_settings, offsetof(struct settings, version)), fresh = !got.arp.on && got.arp.rate == 4 &&
                got.arp.octaves == 1 && got.arp.gate == 12 && got.arp.tempo == 92 && !got.arp.hold && !got.arp.pattern && got.palette == 1;
            for (unsigned k = 0; k < 16; ++k) fresh &= !got.version[k];
            check(good ? same && fresh : !same, good ? "beta 1's record comes back, with every chord as dealt and the arp off" : "beta 1's record with a wrong CRC doesn't");
        }
    }
    /* Frank x FM-1's record in those sectors reads as none, and is left alone until SAVE. */
    memset(sim_flash() + RECORD_A, 0xff, 8192);
    static const uint32_t generate[4] = {0x52474d46U, 2, 7, 0};
    memcpy(sim_flash() + RECORD_A, generate, sizeof generate);
    sim_boot(0);
    settle();
    struct rn_screen_state s = state();
    check(s.settings.genre == 3 && s.settings.key == 9 && word(RECORD_A) == 0x52474d46U,
          "Frank's record reads as none: Wren starts from its defaults and leaves it there");
    /* The kits' values in the last two library sectors are never touched. */
    memset(sim_flash() + RECORD_A + 8192, 0x5a, 8192);
    press(EDIT); turn(K1, 1); press(SAVE); turn(K1, 1); press(SAVE);
    unsigned kept = 1;
    for (unsigned i = 0; i < 8192; ++i) kept &= sim_flash()[RECORD_A + 8192 + i] == 0x5a;
    check(kept, "SAVE never touches the last two library sectors, where Frank keeps its kits' values");
    /* A legacy bank that runs into the records refuses SAVE and says why. */
    uint32_t bank[3];
    memcpy(bank, sim_flash() + GROOVE_SAMPLE_OFFSET, sizeof bank);
    uint32_t big = GROOVE_SAMPLE_LIMIT + 4096, magic = 0x53314d46U;
    memcpy(sim_flash() + GROOVE_SAMPLE_OFFSET, &magic, 4);
    memcpy(sim_flash() + GROOVE_SAMPLE_OFFSET + 8, &big, 4);
    erases = record_erases;
    turn(K1, 1);
    press(SAVE);
    check(record_erases == erases && !strcmp(groove_screen_web_notice_text(), "REDUCE SAMPLE BANK"), "a bank reaching the records refuses SAVE: REDUCE SAMPLE BANK");
    shot("chord-reduce-bank");
    memcpy(sim_flash() + GROOVE_SAMPLE_OFFSET, bank, sizeof bank);
}
/* Every genre, take, key, scale and held key on all three screens, with each notice: every string
 * inside its box. */
static void fit_sweep(void)
{
    boot(1);
    sim_midi_capture(0);    /* about 21,000 key presses, and no MIDI to check here */
    const char *last;
    unsigned before = groove_screen_web_fit(&last, 0), screens = 0;
    for (unsigned g = 0; g < 7; ++g) {
        press(EDIT);
        while (state().settings.genre != g) turn(K1, g > state().settings.genre ? 1 : -1);
        for (unsigned sc = 0; sc < 9; sc += 1) {
            while (state().settings.scale != sc) turn(ALGORITHM, sc > state().settings.scale ? 1 : -1);
            for (unsigned key = 0; key < 12; key += 5) {
                while (state().settings.key != key) turn(PRESETS, key > state().settings.key ? 1 : -1);
                settle();
                press(HOME);
                for (unsigned t = 0; t < 20; t += 3) {
                    for (unsigned r = 0; r < 4; ++r) {
                        int d = (int)t - state().settings.rows[r];
                        if (d) turn(K1 + r, d);
                    }
                    for (unsigned k = 0; k < 16; ++k) {
                        key_down(k); block(); block(); block(); block();
                        /* A family a key a round, so every key meets all three over the takes. */
                        unsigned family = (k + t / 3) % 3;
                        for (unsigned i = 0; i < 1 + k / 4; ++i) {
                            sim_control(1, black_keys[family], 1); block(); block(); block(); block();
                            sim_control(1, black_keys[family], 0); block();
                        }
                        key_up(k); block();
                        screens += 1 + k / 4;
                    }
                    screens += 32;
                }
                press(EDIT);
                screens += 2;
            }
        }
    }
    press(ARP);
    for (unsigned i = 0; i < 25; ++i) { turn(K1, i ? 1 : -25); turn(K2, i % 8 ? 1 : -8); turn(K4, i < 20 ? 1 : -20); wait_ms(1600); ++screens; }
    turn(ALGORITHM, 120); turn(ALGORITHM, 120); wait_ms(1600);
    unsigned after = groove_screen_web_fit(&last, 0);
    printf("     (%u screens drawn, about)\n", screens);
    for (unsigned i = 0; i < 8 && i < after; ++i) { groove_screen_web_fit(&last, i); printf("     (runs past its box: \"%s\")\n", last); }
    check(after == before, "every string on every screen ends inside its box");
}
static void stale(void)
{
    boot(1);
    key_down(3); wait_ms(30); key_up(3);
    turn(K1, 3); turn(K2, 1);
    check(!stale_after("ROWS after a take"), "ROWS leaves no stale pixels after takes and a key");
    turn(SELECT, 3);
    key_down(3); wait_ms(30); key_up(3);
    check(!stale_after("ROWS after a voicing"), "nor after a voicing");
    press(EDIT);
    turn(K1, 2); turn(ALGORITHM, 3); press(OCT_UP);
    check(!stale_after("CHORD"), "CHORD leaves none after its lines light and go out");
    press(FX);
    turn(K1, 2); turn(K2, 2); press(SAVE);
    check(!stale_after("FEEL"), "FEEL leaves none after its lines and a SAVE");
    press(HOME);
    for (unsigned k = 0; k < 16; ++k) { key_down(k); wait_ms(20); }
    for (unsigned k = 0; k < 16; ++k) { key_up(k); wait_ms(20); }
    check(!stale_after("ROWS after all sixteen keys"), "ROWS leaves none after all sixteen keys");
    for (unsigned k = 0; k < 16; ++k) { key_down(k); wait_ms(20); for (unsigned i = 0; i <= k % 5; ++i) tap(k % 3); key_up(k); wait_ms(20); }
    check(!stale_after("ROWS after versions"), "nor after Sus, Color and Flip on every key");
    press(ARP);
    check(!stale_after("ARP opened"), "ARP leaves none as it opens");
    turn(K1, 9); turn(K2, 2); turn(K3, 2); turn(K4, 5); turn(ALGORITHM, 40); press(ARP); tap(HOLD_KEY); turn(PRESETS, 1);
    check(!stale_after("ARP"), "nor after its lines light and go out");
}
/* ---- Sus, Color, Flip and Voice, on the black keys ---- */
static unsigned led(unsigned bit) { return (unsigned)(state().leds >> bit & 1U); }
static unsigned black_led(unsigned i) { return led(14 + black_keys[i]); }
/* From message `from`, whether port 1 was sent exactly note-offs for the `n` notes of `was`, then
 * note-ons for what key k plays now. A note a voicing doubles ends once, and is ended before it's struck twice. */
static unsigned doubles(const uint8_t *notes, unsigned n) { unsigned d = 0; for (unsigned i = 1; i < n; ++i) d += notes[i] == notes[i - 1]; return d; }
static unsigned struck_again(unsigned from, const uint8_t *was, unsigned n, unsigned k)
{
    uint8_t now_notes[RN_NOTES];
    unsigned m = chord_notes(k, now_notes), ok = count(from, 1, 0x80) == n - doubles(was, n) + doubles(now_notes, m) && count(from, 1, 0x90) == m;
    for (unsigned i = 0; i < n + m; ++i) {
        unsigned f = 0, on = i >= n;
        for (unsigned j = from; j < nsent; ++j) f |= sent[j].port == 1 && sent[j].status == (on ? 0x90 : 0x80) && sent[j].note == (on ? now_notes[i - n] : was[i]);
        ok &= f;
    }
    return ok;
}
static void versions(void)
{
    boot_block();
    struct rn_settings e = {1, 3, 1, 1, 0, 4, (uint8_t)(60 + 9 - 12), 0};
    uint8_t was[RN_NOTES];
    unsigned from = nsent;
    tap(SUS_KEY);
    check(nsent == from && !strcmp(groove_screen_web_notice_text(), "HOLD A KEY FIRST"), "Sus with no key held says HOLD A KEY FIRST");
    wait_ms(1600);
    /* Every step of every family on every key: what the engine makes of the dealt chord, struck at once. */
    unsigned all = 1, heard = 1, lit = 1, back = 1, steps = 0;
    for (unsigned k = 0; k < 16; ++k)
        for (unsigned f = 0; f < 3; ++f) {
            key_down(k); wait_ms(30);
            unsigned offers = rn_offered(&e, &state().grid[k], f);
            for (unsigned i = 0; i <= offers; ++i) {
                unsigned n = chord_notes(k, was);
                from = nsent;
                tap(f + (i & 1 ? 5 : 0));       /* either group of three */
                struct rn_screen_state s = state();
                struct rn_chord want;
                uint32_t outside;
                unsigned code = i < offers ? 1 + f * RN_STEPS + i : 0;
                rn_version(&e, &s.grid[k], code, &want, &outside);
                all &= s.settings.version[k] == code && s.playing[k] == code && s.outside[k] == outside &&
                       s.plays[k].n == want.n && !memcmp(s.plays[k].midis, want.midis, want.n) && s.plays[k].cls == want.cls;
                heard &= struck_again(from, was, n, k);
                for (unsigned b = 0; b < 3; ++b) lit &= black_led(b) == (code && b == f) && black_led(5 + b) == (code && b == f);
                back &= i < offers || !memcmp(&s.plays[k], &s.grid[k], sizeof(struct rn_chord));
                ++steps;
            }
            key_up(k); wait_ms(30);
        }
    printf("     (%u taps)\n", steps);
    check(all, "each tap steps the held key through its family's versions, as the engine makes them");
    check(heard, "and is heard at once: the chord before ends and the new one is struck, nothing else");
    check(back, "past a family's last version the key is back as dealt");
    check(lit, "both of a family's keys light while its version is held, and no other");
    /* Another family starts at its first; the key keeps it, on ROWS, after release. */
    key_down(1); wait_ms(30);
    tap(SUS_KEY); tap(SUS_KEY); tap(FLIP_KEY);
    check(state().playing[1] == 1 + RN_FLIP_FAMILY * RN_STEPS, "a tap on another family goes to its first version");
    tap(FLIP_KEY); tap(FLIP_KEY);
    check(!strcmp(state().plays[1].letter, "D7"), "key 2's third Flip is D7, as in the approved picture");
    wait_ms(1600);
    shot("rows-flip");
    check(pixels_of(DOM, 0, 66, 130, 86) > 100, "ROWS says FLIP 3 OF 4 in the version's color");
    check(pixels_of(INK, 0, 86, 240, 110) > 20 && pixels_of(DIM, 0, 86, 240, 110) > 60, "and shows the F# outside the key in ink");
    key_up(1); wait_ms(30);
    check(!black_led(FLIP_KEY), "no black key is lit with no key held");
    from = nsent;
    uint8_t notes[RN_NOTES];
    unsigned n = chord_notes(1, notes);
    key_down(1); wait_ms(30); key_up(1); wait_ms(30);
    check(count(from, 1, 0x90) == n && state().playing[1] == 11, "the key keeps the version it was left on");
    shot("rows-flip-after");
    /* With several keys held: the last pressed while it's down, or else the lowest. */
    key_down(6); wait_ms(20); key_down(9); wait_ms(20); key_down(4); wait_ms(20);
    tap(COLOR_KEY);
    check(state().settings.version[4] && !state().settings.version[6] && !state().settings.version[9], "with three keys held a tap steps the last pressed");
    key_up(4); wait_ms(20);
    tap(COLOR_KEY);
    check(state().settings.version[6] && !state().settings.version[9], "and once that's let go, the lowest held");
    key_up(6); key_up(9); wait_ms(30);
    check(nothing_held(), "and nothing is left sounding");
    /* What puts a key back as dealt, and what doesn't. */
    struct settings kept = state().settings;
    press(EDIT);
    turn(PRESETS, -2); turn(ALGORITHM, 1); press(OCT_UP); turn(SELECT, 1);
    press(FX); turn(K1, 1); turn(K2, 1); turn(K3, 1); turn(K4, 1);
    settle();
    check(!memcmp(kept.version, state().settings.version, 16), "Key, Scale, Octave, Voice and FEEL's four keep the versions");
    press(HOME);
    turn(K1, -1);
    check(!memcmp(kept.version, state().settings.version, 16), "and so does a row's knob that can't turn further");
    turn(K1, 1); settle();
    check(!state().settings.version[1] && state().settings.version[4] && state().settings.version[6], "a new take puts its own row back as dealt, and no other");
    key_down(2); wait_ms(30); tap(VOICE_UP); key_up(2); key_down(5); wait_ms(30); tap(VOICE_UP); key_up(5); wait_ms(30);
    turn(K1, 1);
    check(!state().settings.voicing[2] && state().settings.voicing[5] == 1, "and its row's voicings back to 0, as on the Field");
    static const char *const names[4] = {"Genre", "Size", "Deviation", "Bass"};
    press(EDIT);
    for (unsigned knob = 0; knob < 4; ++knob) {
        key_down(12); wait_ms(30); tap(SUS_KEY); tap(VOICE_UP); key_up(12); wait_ms(30);
        unsigned had = state().settings.version[12] != 0;
        turn(K1 + knob, knob == 1 || knob == 3 ? -1 : 1); settle();
        unsigned left = 0;
        for (unsigned k = 0; k < 16; ++k) left |= state().settings.version[k];
        char what[80];
        snprintf(what, sizeof what, "%s puts every key back as dealt, and keeps the voicings", names[knob]);
        check(had && !left && state().settings.voicing[12] == (int)knob + 1, what);
    }
    /* Off ROWS a tap says what it did. */
    key_down(2); wait_ms(30); tap(SUS_KEY);
    check(!strncmp(groove_screen_web_notice_text(), "KEY 3 SUS 1 OF ", 15), "off ROWS a tap says KEY 3 SUS 1 OF 4");
    shot("chord-sus-notice");
    while (state().settings.version[2]) tap(SUS_KEY);
    check(!strcmp(groove_screen_web_notice_text(), "KEY 3 AS DEALT"), "and KEY 3 AS DEALT past the last");
    key_up(2); wait_ms(30);
}
static void voice_keys(void)
{
    boot_block();
    uint8_t was[RN_NOTES];
    unsigned n, from = nsent;
    tap(VOICE_UP);
    check(nsent == from && !strcmp(groove_screen_web_notice_text(), "PLAY A KEY FIRST"), "Voice + before a key says PLAY A KEY FIRST");
    key_down(9); wait_ms(30);
    unsigned ok = 1;
    for (unsigned i = 0; i < 4; ++i) {
        n = chord_notes(9, was);
        from = nsent;
        if (i == 3) turn(SELECT, -1);
        else tap(i == 0 ? VOICE_UP : i == 1 ? VOICE_UP_2 : VOICE_DOWN);
        ok &= struck_again(from, was, n, 9);
    }
    check(ok && !state().settings.voicing[9], "Voice -, Voice + and SELECT are heard at once while the chord is held");
    turn(SELECT, 40);
    from = nsent;
    tap(VOICE_UP);
    check(nsent == from, "at the last voicing a tap strikes nothing");
    key_up(9); wait_ms(30);
    from = nsent;
    tap(VOICE_DOWN_2);
    check(nsent == from, "with no key held it changes the last key's chord without a sound");
    check(nothing_held(), "and nothing is left sounding");
}

/* ---- The arp ---- */
static void patterns(void)
{
    /* Each pattern's first 32 notes against Found OS's own, As Played left to the test below, and Random
     * to its own. */
    unsigned bad = 0, tried = 0;
    for (unsigned c = 0; c < sizeof ARP_CASES / sizeof *ARP_CASES; ++c) {
        const struct arp_case *t = &ARP_CASES[c];
        int low[5], n = 0;
        for (; n < 5 && t->pressed[n]; ++n) {
            int j = n;
            for (; j && low[j - 1] > t->pressed[n]; --j) low[j] = low[j - 1];
            low[j] = t->pressed[n];
        }
        for (unsigned p = 0; p < RN_PATTERNS; ++p) {
            uint8_t round[256];
            unsigned len = rn_arp_round(p, (unsigned)(n * t->octaves), round);
            if (p == 6 || p >= 23) { bad += len != 0; continue; }
            ++tried;
            for (unsigned i = 0; i < 32; ++i) {
                unsigned at = round[i % len];
                bad += low[at % (unsigned)n] + 12 * (int)(at / (unsigned)n) != t->runs[p][i];
            }
        }
    }
    printf("     (%u runs of 32 notes)\n", tried);
    check(!bad && tried == 22 * sizeof ARP_CASES / sizeof *ARP_CASES, "the 22 patterns with a round play Found OS's own notes");
    unsigned longest = 0;
    for (unsigned p = 0; p < RN_PATTERNS; ++p)
        for (unsigned span = 1; span <= 64; ++span) {
            uint8_t round[256];
            unsigned len = rn_arp_round(p, span, round);
            if (len > longest) longest = len;
            for (unsigned i = 0; i < len; ++i) bad += round[i] >= span;
        }
    printf("     (the longest round is %u)\n", longest);
    check(!bad && longest <= 256, "and every round fits, with every place inside the notes held");
}
/* Port 1's note-ons from message `from`: their notes and times. */
static unsigned ons(unsigned from, uint8_t *notes, uint32_t *at, unsigned most)
{
    unsigned n = 0;
    for (unsigned i = from; i < nsent && n < most; ++i)
        if (sent[i].port == 1 && (sent[i].status & 0xf0) == 0x90) { notes[n] = sent[i].note; at[n++] = sent[i].at; }
    return n;
}
/* One at a time: port 1 never holds two notes at once from `from` on. */
static unsigned one_at_a_time(unsigned from)
{
    int held = 0, ok = 1;
    for (unsigned i = from; i < nsent; ++i)
        if (sent[i].port == 1) { held += (sent[i].status & 0xf0) == 0x90 ? 1 : -1; ok &= held == 0 || held == 1; }
    return (unsigned)ok;
}
/* The chord as the arp plays it: a note it doubles counts once. */
static unsigned arp_notes(unsigned k, uint8_t out[RN_NOTES])
{
    uint8_t all[RN_NOTES];
    unsigned n = chord_notes(k, all), to = 0;
    for (unsigned i = 0; i < n; ++i) if (!i || all[i] != all[i - 1]) out[to++] = all[i];
    return to;
}
static unsigned in(uint8_t note, const uint8_t *chord, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) if (chord[i] == note) return 1;
    return 0;
}
/* Every note since `from` sits on one count of `step` ms, within a control pass and rounding, with none missing. */
static unsigned even_from(unsigned from, double step)
{
    static uint8_t got[400];
    static uint32_t at[400];
    unsigned n = ons(from, got, at, 400), ok = n > 4;
    for (unsigned i = 1; i < n; ++i) ok &= fabs(at[i] - at[0] - step * i) <= 13;
    return ok;
}
/* The last note sent on port 1 is one of these. */
static unsigned last_on(const uint8_t *chord, unsigned n)
{
    for (unsigned i = nsent; i-- > 0;) if (sent[i].port == 1 && sent[i].status == 0x90) return in(sent[i].note, chord, n);
    return 0;
}
/* Key a, then key b after `held` ms, with a let go `gap` ms before b (0: still held), at 1/16 and 120 BPM. True
 * when b's notes go up from its lowest on the count a began, and no note of the old chord comes after. Leaves b down. */
static unsigned clean_changes(unsigned a, unsigned b, unsigned held, unsigned gap)
{
    static uint8_t got[400];
    static uint32_t at[400];
    uint8_t notes[RN_NOTES];
    unsigned n = arp_notes(b, notes), from;
    key_up(a); key_up(b); wait_ms(700);
    from = nsent;
    key_down(a); wait_ms(held);
    if (gap) { key_up(a); wait_ms(gap); }
    uint32_t when = now();
    key_down(b); wait_ms(1500);
    unsigned got_n = ons(from, got, at, 400), first = 0, ok = 1;
    while (first < got_n && at[first] < when) ++first;
    ok &= got_n - first >= 10 && at[first] - when <= 137;
    for (unsigned i = first; i < got_n; ++i) {
        int off = (int)((at[i] - at[0]) % 125U);
        ok &= got[i] == notes[(i - first) % n] && (off <= 12 || off >= 113);
    }
    ok &= one_at_a_time(from);
    return ok;
}
static void arp(void)
{
    enum { MOST = 400 };
    static uint8_t got[MOST];
    static uint32_t at[MOST];
    uint8_t notes[RN_NOTES], more[RN_NOTES];
    boot(1);
    press(ARP);
    struct rn_screen_state s = state();
    check(s.screen == ARPS && !s.settings.arp.on && !led(ARP) && !led(HOME), "ARP opens its page and leaves the arp off, and its light");
    shot("arp-start");
    press(ARP);
    check(state().settings.arp.on && led(ARP) && state().notice_line == L_ARP, "pressed again there it turns the arp on, and its light");
    press(HOME);
    check(state().screen == ROWS && state().settings.arp.on && led(ARP) && led(HOME), "HOME leaves the page with the arp still on");
    press(ARP);
    check(state().screen == ARPS && state().settings.arp.on, "and coming back doesn't turn it off");
    turn(K1, 3); turn(K3, 1);
    check(state().settings.arp.pattern == 3 && state().settings.arp.octaves == 2, "K1 steps the pattern and K3 the octaves");
    wait_ms(1600);
    shot("arp-on");
    turn(K1, 40); turn(K2, 40); turn(K3, 40); turn(K4, 40); turn(ALGORITHM, 120); turn(ALGORITHM, 120);
    s = state();
    check(s.settings.arp.pattern == 24 && s.settings.arp.rate == 7 && s.settings.arp.octaves == 4 && s.settings.arp.gate == 20 && s.settings.arp.tempo == 240,
          "the knobs stop at As Played Reverse, 1/32T, 4 octaves, 100% and 240 BPM");
    turn(K1, -40); turn(K2, -40); turn(K3, -40); turn(K4, -40); turn(ALGORITHM, -120); turn(ALGORITHM, -120);
    s = state();
    check(!s.settings.arp.pattern && !s.settings.arp.rate && s.settings.arp.octaves == 1 && s.settings.arp.gate == 1 && s.settings.arp.tempo == 40,
          "and at Up, 1/4, 1 octave, 5% and 40 BPM");
    check(s.settings.scale == 1, "ALGORITHM there leaves the scale alone");
    /* 120 BPM and 1/16: the first note at once, then one every 125 ms with no drift. */
    turn(ALGORITHM, 80); turn(K2, 4); turn(K4, 9);
    unsigned n = chord_notes(3, notes), from = nsent;
    uint32_t pressed = now();
    key_down(3); wait_ms(10000);
    unsigned got_n = ons(from, got, at, MOST), ok = got_n >= 80 && got_n <= 82, worst = 0;
    for (unsigned i = 0; i < got_n; ++i) {
        ok &= got[i] == notes[i % n];
        int off = (int)(at[i] - at[0]) - (int)(125 * i);
        if ((unsigned)abs(off) > worst) worst = (unsigned)abs(off);
    }
    printf("     (%u notes in 10 s; the first %u ms after its key, the furthest %u ms off the beat)\n", got_n, at[0] - pressed, worst);
    check(ok && at[0] - pressed <= 12, "a held chord plays its notes up, one a 1/16 at 120 BPM, the first at once");
    check(worst <= 12, "never more than a control pass off, and with no drift over 10 s");
    /* The gate: half a step, 62 ms. */
    unsigned gate_ok = 1;
    for (unsigned i = from; i < nsent; ++i)
        if (sent[i].port == 1 && sent[i].status == 0x90)
            for (unsigned j = i + 1; j < nsent; ++j)
                if (sent[j].port == 1) { gate_ok &= sent[j].status == 0x80 && sent[j].note == sent[i].note && sent[j].at - sent[i].at >= 50 && sent[j].at - sent[i].at <= 75; break; }
    check(gate_ok && one_at_a_time(from), "one note at a time, each held for its gate");
    check(count(from, 1, 0x90) == count(from, 2, 0x90), "on both ports alike");
    unsigned after = nsent;
    key_up(3); wait_ms(1000);
    check(count(after, 1, 0x90) == 0 && nothing_held(), "with the key up it stops, and nothing is left sounding");
    /* Every rate's step at 120 BPM, by the average over 4 s. */
    static const double step_ms[8] = {500, 1000 / 3.0, 250, 500 / 3.0, 125, 250 / 3.0, 62.5, 125 / 3.0};
    turn(K2, -8);
    ok = 1;
    for (unsigned r = 0; r < 8; ++r) {
        if (r) turn(K2, 1);
        from = nsent;
        key_down(3); wait_ms(4000); key_up(3); wait_ms(600);
        got_n = ons(from, got, at, MOST);
        double mean = got_n > 1 ? (double)(at[got_n - 1] - at[0]) / (got_n - 1) : 0;
        ok &= state().settings.arp.rate == r && fabs(mean - step_ms[r]) < 13.0 / (got_n - 1) + .01;
    }
    check(ok, "each of the eight rates keeps its own step");
    /* All 25 patterns on a chord, over two octaves. */
    turn(K3, 1); turn(K1, -25);
    unsigned order_ok = 1, random_seen = 0, random_all = 0;
    n = chord_notes(3, notes);
    for (unsigned i = 0; i < 2 * n; ++i) {      /* by the first place that plays a note, since two can play the same one */
        unsigned place = 0;
        while (notes[place % n] + 12 * (place / n) != notes[i % n] + 12 * (i / n)) ++place;
        random_all |= 1U << place;
    }
    for (unsigned p = 0; p < RN_PATTERNS; ++p) {
        if (p) turn(K1, 1);
        uint8_t round[256];
        unsigned len = rn_arp_round(p, 2 * n, round);
        from = nsent;
        key_down(3); wait_ms(p == 6 ? 6000 : 1500); key_up(3); wait_ms(100);
        got_n = ons(from, got, at, MOST);
        order_ok &= got_n > 30;
        for (unsigned i = 0; i < got_n; ++i) {
            unsigned place = 0;
            if (p == 6) { while (place < 2 * n && notes[place % n] + 12 * (place / n) != got[i]) ++place; order_ok &= place < 2 * n; random_seen |= 1U << place; continue; }
            if (len) place = round[i % len];
            else { place = i % (2 * n); if (p == 24) place = place / n * n + n - 1 - place % n; }   /* Direction Up: played low to high */
            order_ok &= got[i] == notes[place % n] + 12 * (place / n);
        }
    }
    check(order_ok, "each of the 25 patterns plays the chord's notes in its order over two octaves");
    check(random_seen == random_all, "and Random reaches every one of them");
    /* As Played keeps Direction's order; Strum and Humanize's delay rest. */
    turn(K1, -1); turn(K3, -1);
    press(FX); turn(K3, 1); turn(K2, 4); turn(K1, 4);
    from = nsent;
    key_down(3); wait_ms(1500); key_up(3); wait_ms(100);
    got_n = ons(from, got, at, MOST);
    ok = got_n > 30;
    unsigned soft = 127, hard = 0;
    for (unsigned i = 0; i < got_n; ++i) ok &= got[i] == notes[n - 1 - i % n];
    for (unsigned i = from; i < nsent; ++i) if (sent[i].status == 0x90) { if (sent[i].vel < soft) soft = sent[i].vel; if (sent[i].vel > hard) hard = sent[i].vel; }
    check(ok, "As Played follows Direction: Down, highest first, with Strum on Roll and Humanize on Drunk adding no delay");
    check(hard > soft, "and Humanize still scatters the levels");
    turn(K1, -4); turn(K2, -4); turn(K3, -1);
    /* One key at a time: a new key takes over, on the next step of the same count and from the pattern's start. */
    press(ARP); turn(K1, -30); turn(K2, -3);
    unsigned m = chord_notes(8, more);
    check(clean_changes(3, 8, 940, 0), "a new key takes over on the next step while the old one is still held, from the pattern's start");
    after = nsent;
    key_up(3); wait_ms(1000);
    got_n = ons(after, got, at, MOST);
    ok = got_n >= 7 && got_n <= 9;
    for (unsigned i = 1; i < got_n; ++i) ok &= in(got[i], more, m) && at[i] - at[i - 1] >= 113 && at[i] - at[i - 1] <= 137;
    check(ok, "and letting the old key go changes nothing");
    /* Nor when the two chords share a note: the new key's stays. */
    unsigned kin = 0;
    while (kin < RN_PADS && (kin == 8 || !shares_note(kin, 8))) ++kin;
    key_up(8); wait_ms(700);
    key_down(kin); wait_ms(300); key_down(8); wait_ms(100); key_up(kin); wait_ms(200);
    after = nsent;
    wait_ms(1500);
    m = arp_notes(8, more);
    got_n = ons(after, got, at, MOST);
    unsigned heard = 0;
    for (unsigned j = 0; j < m; ++j) heard += in(more[j], got, got_n);
    check(kin < RN_PADS && heard == m, "nor when the two share a note, which the new one keeps");
    after = nsent;
    key_down(3); wait_ms(1000);
    n = chord_notes(3, notes);
    key_up(3); wait_ms(1200);
    check(nothing_held() && last_on(notes, n) && count(nsent - 1, 1, 0x90) == 0, "a key that's let go doesn't hand back to one still held");
    from = nsent;
    tap(FLIP_KEY); turn(SELECT, 1); wait_ms(600);
    check(count(from, 1, 0x90) == 0 && nothing_held(), "and Sus, Color, Flip or Voice on that one is saved unheard");
    key_up(8); wait_ms(1500);
    check(clean_changes(3, 8, 940, 30), "a key let go just before the next one leaves the count alone");
    check(clean_changes(3, 8, 940, 450), "and so does a gap just short of a beat");
    key_up(8); key_down(3); wait_ms(940); key_up(3); wait_ms(860);      /* midway between two steps of the old count */
    from = after = nsent; pressed = now();
    key_down(8); wait_ms(300);
    got_n = ons(after, got, at, MOST);
    check(got_n && at[0] - pressed <= 12, "after a longer gap the next key plays at once");
    /* A roll across the keys in under a step, and a mash: only the last one plays. */
    key_down(1); wait_ms(10); key_down(2); wait_ms(10); key_down(4); wait_ms(10); key_down(6); wait_ms(140);
    after = nsent;
    wait_ms(1000);
    n = chord_notes(6, notes);
    got_n = ons(after, got, at, MOST);
    ok = got_n >= 7;
    for (unsigned i = 0; i < got_n; ++i) ok &= in(got[i], notes, n);
    check(ok && one_at_a_time(from), "keys rolled faster than a step leave only the last one playing");
    key_up(1); key_up(2); key_up(4); key_up(6);
    m = chord_notes(8, more);
    turn(K2, 3);
    key_up(8); wait_ms(30); key_down(8); wait_ms(300);
    /* A version or a voicing while it plays, on the next step. */
    after = nsent;
    tap(FLIP_KEY);
    m = chord_notes(8, more);
    wait_ms(1000);
    got_n = ons(after, got, at, MOST);
    ok = got_n > 10;
    for (unsigned i = 1; i < got_n; ++i) { unsigned f = 0; for (unsigned j = 0; j < m; ++j) f |= got[i] == more[j]; ok &= f; }
    check(ok, "a Flip on the held key moves the arp to its notes");
    key_up(8); wait_ms(300);
    check(nothing_held(), "and nothing is left sounding");
    /* On and off with a key held. */
    n = chord_notes(3, notes);
    key_down(3); wait_ms(500);
    from = nsent;
    press(ARP); wait_ms(600);
    check(count(from, 1, 0x90) == n && field_holds(1, NULL) == n && !led(ARP), "the arp turned off with a key held leaves its chord sounding whole");
    from = nsent;
    press(ARP); wait_ms(600);
    check(count(from, 1, 0x80) >= n && field_holds(1, NULL) <= 1 && count(from, 1, 0x90) > 4, "and turned on again the chord goes back to the arp");
    key_up(3); wait_ms(300);
    check(nothing_held(), "and nothing is left sounding after either");
    /* Off with two keys held, both chords sound; on again, the arp takes the last one pressed. */
    key_down(8); wait_ms(100); key_down(3); wait_ms(300);
    press(ARP); wait_ms(300);
    uint8_t two[RN_NOTES];
    unsigned eight = arp_notes(8, two), all = arp_notes(3, notes);
    n = all;
    for (unsigned i = 0; i < eight; ++i) all += !in(two[i], notes, n);
    check(field_holds(1, NULL) == all, "off with two keys held, both chords sound");
    press(ARP); wait_ms(100);
    from = nsent;
    wait_ms(1000);
    got_n = ons(from, got, at, MOST);
    ok = got_n > 6;
    for (unsigned i = 0; i < got_n; ++i) ok &= in(got[i], notes, n);
    check(ok, "and on again the arp plays the last one pressed");
    /* The same when the last one pressed has been let go: the last of those still held. */
    key_down(13); wait_ms(200); key_up(13); wait_ms(100);
    press(ARP); wait_ms(100); press(ARP); wait_ms(100);
    from = nsent;
    wait_ms(1000);
    got_n = ons(from, got, at, MOST);
    ok = got_n > 6;
    for (unsigned i = 0; i < got_n; ++i) ok &= in(got[i], notes, n);
    check(ok, "or the last one still held, when that one was let go");
    key_up(8); key_up(3); wait_ms(300);
    check(nothing_held(), "with nothing left over");
}
static void hold(void)
{
    static uint8_t got[400];
    static uint32_t at[400];
    uint8_t notes[RN_NOTES];
    boot_block();
    tap(HOLD_KEY);
    check(state().settings.arp.hold && black_led(HOLD_KEY) && !strcmp(groove_screen_web_notice_text(), "HOLD ON FOR THE ARP"),
          "HOLD lights, and with the arp off says HOLD ON FOR THE ARP");
    shot("rows-hold-notice");
    unsigned from = nsent, n = chord_notes(5, notes);
    key_down(5); wait_ms(30); key_up(5); wait_ms(30);
    check(count(from, 1, 0x80) == n, "with the arp off, a chord still ends with its key");
    press(ARP); press(ARP); press(HOME);
    key_down(5); wait_ms(200); key_up(5); wait_ms(1000);
    from = nsent;
    wait_ms(1000);
    unsigned got_n = ons(from, got, at, 400), ok = got_n >= 5;
    for (unsigned i = 0; i < got_n; ++i) { unsigned f = 0; for (unsigned j = 0; j < n; ++j) f |= got[i] == notes[j]; ok &= f; }
    check(ok, "with it on, the pattern goes on after the key is let go");
    /* A new key takes over. */
    n = chord_notes(10, notes);
    key_down(10); wait_ms(100); key_up(10);
    from = nsent;
    wait_ms(1500);
    got_n = ons(from, got, at, 400);
    ok = got_n >= 5;
    for (unsigned i = 0; i < got_n; ++i) { unsigned f = 0; for (unsigned j = 0; j < n; ++j) f |= got[i] == notes[j]; ok &= f; }
    check(ok, "the next chord takes over from the one it kept");
    /* With both keys down, the last one is what Hold keeps. */
    key_down(1); wait_ms(20); key_down(12); wait_ms(20); key_up(1); wait_ms(20); key_up(12);
    wait_ms(300);
    n = chord_notes(12, notes);
    from = nsent;
    wait_ms(1500);
    got_n = ons(from, got, at, 400);
    ok = got_n >= 9;      /* 163 ms a step at 92 BPM */
    for (unsigned i = 0; i < got_n; ++i) ok &= in(got[i], notes, n);
    check(ok, "of two keys held together, Hold keeps the last one");
    /* A chord kept by Hold hands over on the same count too. */
    key_down(5); wait_ms(60); key_up(5);
    wait_ms(1500);
    check(even_from(from, 60000. / 92 / 4), "and the count never moves as chords change under Hold");
    tap(HOLD_KEY);
    check(!state().settings.arp.hold && !black_led(HOLD_KEY), "HOLD again goes out");
    wait_ms(300);
    from = nsent;
    wait_ms(600);
    check(count(from, 1, 0x90) == 0 && nothing_held(), "and the notes it kept end");
    /* Kept by Hold, then the arp goes off: silence, and no chord comes back. */
    tap(HOLD_KEY);
    key_down(5); wait_ms(100); key_up(5); wait_ms(500);
    press(ARP); press(ARP); wait_ms(100);
    from = nsent;
    wait_ms(600);
    check(!state().settings.arp.on && nsent == from && nothing_held(), "turning the arp off ends what Hold kept");
}
static void tempo(void)
{
    boot(1);
    /* SEQ tapped at 400 ms, on ROWS: 150 BPM. */
    unsigned from = nsent;
    press(SEQ);
    check(state().settings.arp.tempo == 92 && !strcmp(groove_screen_web_notice_text(), "TEMPO 92 BPM"), "the first tap of SEQ only says the tempo");
    for (unsigned i = 0; i < 5; ++i) { wait_ms(370); press(SEQ); }
    unsigned bpm = state().settings.arp.tempo;
    printf("     (taps about 400 ms apart: %u BPM)\n", bpm);
    check(bpm >= 142 && bpm <= 152, "SEQ taps the tempo: the last four gaps' average");
    check(nsent == from, "and taps send nothing");
    shot("rows-tempo-notice");
    wait_ms(2500);
    press(SEQ);
    check(state().settings.arp.tempo == bpm, "a tap after a long gap starts a new count");
    wait_ms(770); press(SEQ);
    bpm = state().settings.arp.tempo;
    check(bpm >= 71 && bpm <= 77, "two taps 800 ms apart set 75 BPM");
    wait_ms(370); press(SEQ); wait_ms(370); press(SEQ);
    bpm = state().settings.arp.tempo;
    check(bpm >= 142 && bpm <= 156, "a much quicker tap starts over from the last one, not an average of both");
    for (unsigned i = 0; i < 8; ++i) press(SEQ);
    check(state().settings.arp.tempo == 240, "the fastest is 240 BPM");
    wait_ms(1900); press(SEQ); wait_ms(1900); press(SEQ);
    check(state().settings.arp.tempo == 40, "and the slowest 40");
}
/* Bluetooth stalling, overflowing and dropping under a fast arp, with keys, versions and Hold on top. */
static void arp_stuck(void)
{
    boot_block();
    press(ARP); press(ARP); turn(K2, 7); turn(ALGORITHM, 120); turn(ALGORITHM, 120); turn(K3, 3); turn(K1, 6);
    unsigned ok = 1, full = 0;
    for (unsigned trial = 0; trial < 60; ++trial) {
        unsigned from = nsent, k = trial * 5 % 16;
        key_down(k); wait_ms(60);
        sim_midi_ports(BOTH, BLE);
        tap(trial % 5);
        key_down((k + 3) % 16); wait_ms(trial % 7 * 300);
        full |= !strcmp(groove_screen_web_notice_text(), "MIDI OUT FULL: RESET");
        if (trial & 1) key_up(k);
        if (trial % 3 == 0) { sim_midi_ports(USB, 0); wait_ms(20); }
        if (trial % 4 == 0) { press(ARP); press(ARP); }
        sim_midi_ports(BOTH, 0);
        key_up(k); key_up((k + 3) % 16);
        wait_ms(300);
        ok &= !held_since(from, 1) && !held_since(from, 2);
    }
    check(full, "a fast arp overflows a stalled Bluetooth port, and it says so");
    check(ok, "sixty rounds of it leave no note held on either port");
    unsigned d1, d2;
    field_holds(1, &d1);
    field_holds(2, &d2);
    check(!d1 && !d2, "and no note was struck while it was held");
}
int main(int argc, char **argv)
{
    folder = argc > 1 ? argv[1] : ".";
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320U ^ c >> 1 : c >> 1;
        crc_table[i] = c;
    }
    _Static_assert(sizeof(struct settings) == 56, "screen.c's settings");
    intro();
    defaults_and_grid();
    midi_out();
    two_keys();
    strum_feel();
    ports();
    stuck_overflow();
    stuck_flicker();
    stuck_mash();
    link_fall();
    knobs_and_notices();
    versions();
    voice_keys();
    patterns();
    arp();
    hold();
    tempo();
    arp_stuck();
    save_and_boot();
    color_sets();
    stale();
    fit_sweep();
    check(!log_full, "the harness's log of MIDI sent never filled, so every check above saw every message");
    printf("%s: %d failed\n", failures ? "FAILED" : "passed", failures);
    return failures != 0;
}
