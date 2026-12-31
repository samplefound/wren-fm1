/* SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception */
/* The keys' chords out as MIDI: rn_play.h. Wren for MPC's press, release, due, voice_on and
 * voice_off (render_vst.c), in whole milliseconds and integers, since the FM-1's control pass comes
 * every 10 ms and its libc has no floating point to spare. What differs from Wren for MPC, and why:
 *   - Notes go out at velocity 100, since the keys send no velocity, and the strum takes no force
 *     scaling, so each sweep runs its named length, 25, 60, 120 or 320 ms (Worn PK, 2026-11-22, pick
 *     4). Its other variation stays Wren for MPC's: the sweep by 15 percent either way, each gap by
 *     25, each note's level by 5, the first note strongest and trailing to 85 percent, the inner
 *     voices at 88 under the bass and the top note, and Humanize's scatter on top.
 *   - A note leaves only from a control pass, so a strum's notes land on 10 ms steps (12 at worst).
 *   - No echo guard and no burst guard: Wren x FM-1 ignores incoming MIDI, so its chords never
 *     come back to it.
 * Two keys share a note as two pads do: it stops when the last of them lets go, and one struck again
 * is retriggered rather than stacked. Each port keeps its own queue, so a port that is gone or full
 * never holds up the other, and two records of its notes: the notes it has been asked to hold, which
 * only says whether a note-off is owed, and the notes its link has taken a note-on for and no note-off
 * since, which is what the Field holds. A queue thrown away (full, a send refused, the link gone) loses
 * the note-offs in it, so the port then ends every note its link took, from that second record, before
 * it sends anything else; a port that comes back does the same first. The first beta kept one record,
 * cleared as a note-off was queued, and the harsh critic proved notes stuck on the Field that way
 * (2026-11-22). When the link itself falls, the note-offs it took in the last 100 to 200 ms are sent
 * again too, since a link can take a message and go before the Field has it; an extra note-off for a
 * note the Field doesn't hold does nothing (the critic's second pass). */
#include "rn_play.h"
#include "fm1.h"
#include <string.h>

enum { KEYS = RN_PADS, MIN_HOLD_MS = 40, QUEUE = 64, NOTE_ON = 0x90, NOTE_OFF = 0x80 };
static const uint16_t SWEEP_MS[RN_STRUMS] = {0, 25, 60, 120, 320};
static const uint8_t HUM_AMT[RN_HUMANIZES] = {0, 22, 50, 80, 125};      /* percent, the Feel stops */
/* The sweep's onsets: (k / (n - 1)) to the power 0.85, Wren for MPC's SWEEP_CURVE, as a fraction of
 * 65536 for chords of 2 to 6 notes (tools/screens checks it against pow). */
static const uint16_t CURVE[RN_NOTES - 1][RN_NOTES] = {
    {0, 65535}, {0, 36358, 65535}, {0, 25759, 46430, 65535}, {0, 20171, 36358, 51319, 65535},
    {0, 16686, 30077, 42453, 54213, 65535}};
enum { IDLE, WAITING, SOUNDING };
struct voice { uint8_t note, vel, state, off_set; uint32_t on, off; };
struct key { uint8_t n, down; uint32_t pressed_at; struct voice v[RN_NOTES]; };
static struct key keys[KEYS];
static uint8_t sounding[128];
static uint32_t rng, resets;
static struct rn_arp arp;
static unsigned arp_key;        /* the key the arp plays: the last one struck */
static unsigned truly;          /* a note ended now is let go even with the arp's Hold on */
/* asked: notes owed a note-off; taken: notes the link took a note-on for, and no note-off since */
/* ending: what recovery still has to end; recent: note-offs the link took lately, in two 100 ms halves */
struct port {
    uint8_t id, ready, recover, read, write, asked[16], taken[16], ending[16], recent[2][16], q[QUEUE][3];
};
enum { RECENT_MS = 100 };
static uint32_t rotated_at;
static struct port ports[2];                /* USB, then Bluetooth: rn_play_init */
#ifdef FM1_HOST_TEST
static unsigned last_n;
static uint32_t last_onset[RN_NOTES];
static uint8_t last_vel[RN_NOTES], last_notes[RN_NOTES];
#endif

/* rand01's 24 bits, from the player's own generator, as Wren for MPC keeps one apart from the engine. */
static uint32_t draw(void) { return rn_next(&rng) >> 8; }
/* (rand01 * 2 - 1) * amount: from -amount to just under it. */
static int32_t spread(int32_t amount) { return (int32_t)(((int64_t)(2 * (int32_t)draw() - (1 << 24)) * amount) >> 24); }
static unsigned after(uint32_t now, uint32_t t) { return (int32_t)(now - t) >= 0; }

static unsigned has(const uint8_t *bits, unsigned note) { return bits[note >> 3] >> (note & 7U) & 1U; }
static void mark(uint8_t *bits, unsigned note, unsigned on)
{
    if (on) bits[note >> 3] |= (uint8_t)(1U << (note & 7U));
    else bits[note >> 3] &= (uint8_t)~(1U << (note & 7U));
}
/* The queue is thrown away, and with it the note-offs it held: end every note the link took, and when
 * the link itself fell, every note-off it took lately again. */
static void drop(struct port *p, unsigned fell)
{
    p->read = p->write = 0;
    memset(p->asked, 0, sizeof p->asked);
    unsigned any = 0;
    for (unsigned b = 0; b < sizeof p->taken; ++b) {
        p->ending[b] |= p->taken[b] | (fell ? p->recent[0][b] | p->recent[1][b] : 0);
        any |= p->ending[b];
    }
    p->recover = any != 0;
}
static void port_send(struct port *p, uint8_t status, uint8_t note, uint8_t vel)
{
    if (!p->ready || p->recover) return;   /* recovery ends every note this port holds, this one too */
    if (status == NOTE_OFF && !has(p->asked, note)) return;    /* this port was never asked for the note */
    mark(p->asked, note, status == NOTE_ON);
    if ((uint8_t)(p->write - p->read) == QUEUE) { drop(p, 0); ++resets; return; }
    uint8_t *m = p->q[p->write++ % QUEUE];
    m[0] = status; m[1] = note; m[2] = vel;
}
static void send(uint8_t status, uint8_t note, uint8_t vel)
{
    for (unsigned i = 0; i < 2; ++i) port_send(&ports[i], status, note, vel);
}
/* A send the link refused outright (-1, invalid or offline): the queue goes, and the port waits to be
 * ready again, when its taken notes are ended first. */
static void refused(struct port *p)
{
    drop(p, 1);
    p->ready = 0;
}
static void flush(struct port *p)
{
    if (!p->ready) return;
    if (p->recover) {
        for (unsigned note = 0; note < 128; ++note) {
            if (!has(p->ending, note)) continue;
            const uint8_t off[3] = {NOTE_OFF, (uint8_t)note, 0};
            int r = fm1_midi_send_port(p->id, off, 3);
            if (r == -2) return;            /* full: the rest go on the next pass */
            if (r) { refused(p); return; }
            mark(p->ending, note, 0);
            mark(p->taken, note, 0);
            mark(p->recent[0], note, 1);
        }
        p->recover = 0;
    }
    while (p->read != p->write) {
        const uint8_t *m = p->q[p->read % QUEUE];
        int r = fm1_midi_send_port(p->id, m, 3);
        if (r == -2) return;
        if (r) { refused(p); return; }
        mark(p->taken, m[1], m[0] == NOTE_ON);
        if (m[0] == NOTE_OFF) mark(p->recent[0], m[1], 1);
        ++p->read;
    }
}
/* The arp's notes go out as the player's do, so a port that loses its queue ends them the same way. */
void rn_arp_out(uint8_t note, uint8_t vel) { send(vel ? NOTE_ON : NOTE_OFF, note, vel); }
/* The player's notes: to the ports, or while the arp is on, to the arp as its keys. */
static void strike(uint8_t status, uint8_t note, uint8_t vel)
{
    if (arp.on) rn_arp_key(status == NOTE_ON, note, vel, truly);
    else send(status, note, vel);
}
static void voice_on(struct voice *v)
{
    uint8_t m = v->note;
    if (sounding[m]) strike(NOTE_OFF, m, 0);
    if (sounding[m] < 255) sounding[m]++;
    strike(NOTE_ON, m, v->vel);
    v->state = SOUNDING;
}
static void voice_off(struct voice *v)
{
    uint8_t m = v->note;
    if (v->state == SOUNDING && sounding[m] && --sounding[m] == 0) strike(NOTE_OFF, m, 0);
    v->state = IDLE;
}
/* Everything due by `now`: notes whose strum time has come, and notes whose held time has run out. */
static void due(uint32_t now)
{
    for (unsigned p = 0; p < KEYS; ++p)
        for (unsigned k = 0; k < keys[p].n; ++k) {
            struct voice *v = &keys[p].v[k];
            if (v->state == WAITING && after(now, v->on)) voice_on(v);
            if (v->state == SOUNDING && v->off_set && after(now, v->off)) voice_off(v);
        }
}
/* Striking a key again ends everything its last strike started, waiting notes included. */
static void silence(unsigned key)
{
    struct key *k = &keys[key];
    truly = 1;
    for (unsigned i = 0; i < k->n; ++i) voice_off(&k->v[i]);
    truly = 0;
    k->n = 0;
    k->down = 0;
}
/* strum_order: the notes in Direction's order, lowest first; Random shuffles them. */
static void strum_order(unsigned n, unsigned dir, unsigned order[RN_NOTES])
{
    unsigned k = 0;
    if (dir == RN_DIR_DOWN) for (unsigned i = n; i-- > 0;) order[k++] = i;
    else if (dir == RN_DIR_OUTIN) {
        int lo = 0, hi = (int)n - 1, flip = 1;
        while (lo <= hi) { order[k++] = (unsigned)(flip ? lo++ : hi--); flip = !flip; }
    } else if (dir == RN_DIR_INOUT) {
        int mid = ((int)n - 1) / 2;
        order[k++] = (unsigned)mid;
        for (int off = 1; k < n; ++off) {
            if (mid - off >= 0) order[k++] = (unsigned)(mid - off);
            if (k < n && mid + off <= (int)n - 1) order[k++] = (unsigned)(mid + off);
        }
    } else {
        for (unsigned i = 0; i < n; ++i) order[k++] = i;
        if (dir == RN_DIR_RANDOM)
            for (unsigned i = n - 1; i > 0; --i) {
                unsigned j = (unsigned)(((uint64_t)draw() * (i + 1)) >> 24), t;
                if (j > i) j = i;
                t = order[i]; order[i] = order[j]; order[j] = t;
            }
    }
}
void rn_play_press(unsigned key, const uint8_t *notes, unsigned n, unsigned humanize, unsigned strum, unsigned dir,
                   uint32_t now)
{
    if (key >= KEYS || !n || n > RN_NOTES || humanize >= RN_HUMANIZES || strum >= RN_STRUMS || dir >= RN_DIRECTIONS) return;
    /* One key at a time under the arp (Worn PK, 2026-12-29, on the web: "Clean changes only"). A new key takes over
     * from the one before, held or not, and a key that isn't the arp's any more changes its chord unheard. */
    if (arp.on && keys[key].down) {
        if (key != arp_key) return;
    } else if (arp.on) {
        for (unsigned i = 0; i < KEYS; ++i) keys[i].n = 0;
        memset(sounding, 0, sizeof sounding);
        rn_arp_take_over();
        arp_key = key;
    }
    silence(key);
    if (arp.on) strum = 0;
    struct key *k = &keys[key];
    unsigned order[RN_NOTES];
    strum_order(n, dir, order);
    k->n = (uint8_t)n;
    k->down = 1;
    k->pressed_at = now;
    /* the strum: onsets in microseconds along one sweep, and each note's weight in thousandths */
    int64_t onset[RN_NOTES] = {0};
    int32_t weight[RN_NOTES];
    for (unsigned i = 0; i < n; ++i) weight[i] = 1000;
    if (strum && n > 1) {
        int64_t sweep = (int64_t)SWEEP_MS[strum] * (1000 + spread(150));          /* RNG: the sweep */
        int64_t cum[RN_NOTES] = {0};
        for (unsigned i = 1; i < n; ++i)                                           /* RNG: each gap */
            cum[i] = cum[i - 1] + (int64_t)(CURVE[n - 2][i] - CURVE[n - 2][i - 1]) * (1000 + spread(250));
        for (unsigned i = 1; i < n; ++i) onset[i] = cum[i] * sweep / cum[n - 1];
        for (unsigned i = 0; i < n; ++i) {                                         /* RNG: each level */
            unsigned idx = order[i];   /* 0 is the bass and n - 1 the top, since the notes are sorted */
            int32_t w = 1000 - (int32_t)(150 * i / (n - 1));
            if (idx != 0 && idx != n - 1) w = w * 880 / 1000;
            weight[i] = w * (1000 + spread(50)) / 1000;
        }
    }
    unsigned amount = HUM_AMT[humanize];
    for (unsigned i = 0; i < n; ++i) {
        struct voice *v = &k->v[order[i]];
        int64_t dt = onset[i], gm = weight[i];
        if (amount) {
            dt += ((int64_t)draw() * 550 * amount) >> 24;                          /* RNG: up to 55 ms times its amount */
            int32_t h = 1000 + spread(3 * (int32_t)amount);                        /* RNG: 30 percent times it */
            gm = gm * (h < 350 ? 350 : h > 1250 ? 1250 : h) / 1000;
        }
        int64_t vel = (RN_VELOCITY * gm + 500) / 1000;
        v->note = notes[order[i]];
        v->vel = (uint8_t)(vel < 1 ? 1 : vel > 127 ? 127 : vel);
        v->on = now + (uint32_t)((dt + 500) / 1000);
        v->off_set = 0;
        v->state = WAITING;
#ifdef FM1_HOST_TEST
        last_onset[i] = v->on - now;
        last_vel[i] = v->vel;
        last_notes[i] = v->note;
#endif
    }
#ifdef FM1_HOST_TEST
    last_n = n;
#endif
    if (arp.on) for (unsigned i = 0; i < n; ++i) voice_on(&k->v[order[i]]);
    due(now);   /* whatever is due now goes out now, not a pass late */
}
unsigned rn_play_arp(const struct rn_arp *a)
{
    unsigned change = arp.on != a->on;
    if (change) {
        for (unsigned k = 0; k < KEYS; ++k) silence(k);
        rn_arp_stop();
    }
    arp = *a;
    rn_arp_set(a);
    return change;
}
void rn_play_release(unsigned key, uint32_t now)
{
    if (key >= KEYS) return;
    struct key *k = &keys[key];
    if (!k->down) return;
    k->down = 0;
    uint32_t hold = now - k->pressed_at;
    if (hold < MIN_HOLD_MS) hold = MIN_HOLD_MS;
    for (unsigned i = 0; i < k->n; ++i) {
        struct voice *v = &k->v[i];
        if (v->state == SOUNDING) voice_off(v);
        else if (v->state == WAITING) { v->off = v->on + hold; v->off_set = 1; }
    }
}
void rn_play_poll(uint32_t now)
{
    unsigned ready = fm1_midi_ready_ports();
    for (unsigned i = 0; i < 2; ++i) {
        struct port *p = &ports[i];
        unsigned up = (ready >> p->id) & 1U;
        if (p->ready != up) drop(p, !up);   /* gone, or back: either way the notes its link took are ended first */
        p->ready = (uint8_t)up;
    }
    if (now - rotated_at >= RECENT_MS) {
        for (unsigned i = 0; i < 2; ++i) {
            memcpy(ports[i].recent[1], ports[i].recent[0], sizeof ports[i].recent[0]);
            memset(ports[i].recent[0], 0, sizeof ports[i].recent[0]);
        }
        rotated_at = now;
    }
    due(now);
    if (arp.on) rn_arp_poll(now);
    for (unsigned i = 0; i < 2; ++i) flush(&ports[i]);
}
void rn_play_init(uint32_t seed)
{
    memset(keys, 0, sizeof keys);
    memset(sounding, 0, sizeof sounding);
    memset(ports, 0, sizeof ports);
    rotated_at = 0;
    ports[0].id = FM1_MIDI_USB;
    ports[1].id = FM1_MIDI_BLE;
    rng = seed ? seed : 1;
    resets = arp_key = 0;
    memset(&arp, 0, sizeof arp);
    rn_arp_init(rng ^ 0x61727069U);
}
unsigned rn_play_ready(void)
{
    return (ports[0].ready ? 1U << FM1_MIDI_USB : 0) | (ports[1].ready ? 1U << FM1_MIDI_BLE : 0);
}
uint32_t rn_play_resets(void) { return resets; }
#ifdef FM1_HOST_TEST
void rn_play_last(unsigned *n, uint32_t onset_ms[RN_NOTES], uint8_t vel[RN_NOTES], uint8_t notes[RN_NOTES])
{
    *n = last_n;
    memcpy(onset_ms, last_onset, sizeof last_onset);
    memcpy(vel, last_vel, sizeof last_vel);
    memcpy(notes, last_notes, sizeof last_notes);
}
const uint16_t *rn_play_curve(unsigned n) { return n >= 2 && n <= RN_NOTES ? CURVE[n - 2] : NULL; }
#endif
