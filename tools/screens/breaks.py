#!/usr/bin/env python3
"""Plants one fault in a copy of app/ for tools/screens/run.sh --break NAME, so each check is shown
to fail. Each break names the check it is aimed at.

    python3 -I tools/screens/breaks.py NAME APP_COPY
"""
import os
import sys

BREAKS = {
    # name: (file, text, replacement, the check it should fail)
    "velocity": ("render/rn_play.h", "RN_VELOCITY = 100", "RN_VELOCITY = 90", "at velocity 100"),
    "port": ("render/rn_play.c", "for (unsigned i = 0; i < 2; ++i) port_send(", "for (unsigned i = 0; i < 1; ++i) port_send(",
             "on both USB and Bluetooth"),
    "strum": ("render/rn_play.c", "{0, 25, 60, 120, 320}", "{0, 25, 60, 120, 200}", "each sweep runs its named length"),
    "shared": ("render/rn_play.c", "if (v->state == SOUNDING && sounding[m] && --sounding[m] == 0) strike(NOTE_OFF, m, 0);",
               "if (v->state == SOUNDING) { if (sounding[m]) --sounding[m]; strike(NOTE_OFF, m, 0); }",
               "letting one go ends its notes but the shared one"),
    "hold": ("render/rn_play.c", "MIN_HOLD_MS = 40", "MIN_HOLD_MS = 0", "each note struck after the release is held"),
    "record": ("screen.c", "RECORD_MAGIC = 0x524e5246U", "RECORD_MAGIC = 0x52474d46U", "SAVE writes Wren's record"),
    "fit": ("screen.c", '"LOC", "HMIN", "MMIN"', '"LOC", "HARMIN", "MMIN"', "every string on every screen ends inside its box"),
    # The stale check catches a part whose signature misses something it draws; a box drawn too small
    # under-draws the full repaint alike, which the mockup's pixel diff catches instead ("cell").
    "stale": ("screen.c", "uint32_t sig = grid_revision * 131U + (held_keys", "uint32_t sig = (held_keys",
              "ROWS leaves no stale pixels"),
    "cell": ("screen.c", "if (!element(SIG_GRID + r, sig, 0, top - 7, 240, 25)) continue;",
             "if (!element(SIG_GRID + r, sig, 0, top, 240, 4)) continue;", "tools/screens/mockup.py: rows-held matches mockup 1"),
    "incoming": ("midi_router.c", "    (void)source; (void)m; (void)n;\n}", "    (void)source; (void)fm1_midi_post(m, n);\n}",
                 "incoming MIDI ... sends nothing and plays nothing"),
    "voicing": ("screen.c", "set.voicing[last_key] = (int8_t)taken;\n", "set.voicing[last_key] = (int8_t)want;\n", "SELECT stops at 50, or at the last voicing inside"),
    # beta 1's own mistake, which the harsh critic proved: a note marked ended when its note-off is queued
    "queued": ("render/rn_play.c", [("    mark(p->asked, note, status == NOTE_ON);\n",
                                     "    mark(p->asked, note, status == NOTE_ON);\n    mark(p->taken, note, status == NOTE_ON);\n"),
                                    ("        mark(p->taken, m[1], m[0] == NOTE_ON);\n", "")],
               "after the overflow every note Bluetooth took is ended"),
    "recent": ("render/rn_play.c", "p->ending[b] |= p->taken[b] | (fell ? p->recent[0][b] | p->recent[1][b] : 0);",
               "p->ending[b] |= p->taken[b] | (fell & 0);", "when the link falls, the note-offs it took in the last 100 ms go again"),
    "taken": ("render/rn_play.c", "    p->recover = any != 0;\n}", "    p->recover = 0;\n    (void)any;\n}",
              "after the overflow every note Bluetooth took is ended"),
    "retry": ("screen.c", "    if (e == FM1_FLASH_BUSY) return;\n    booted = 1;", "    booted = 1;",
              "busy flash at boot is tried again"),
    "crc": ("screen.c", "                         r[i].crc == record_crc(&r[i]);", "                         1;",
            "a corrupted newest copy leaves the older copy standing"),
    # Sus, Color, Flip, Voice and the arp, 2026-12-28.
    "version": ("screen.c", "    version_apply((unsigned)k);\n    last_key = k;", "    last_key = k;", "each tap steps the held key"),
    "again": ("screen.c", "    last_key = k;\n    strike((unsigned)k, now);", "    last_key = k;", "and is heard at once"),
    "dealt": ("screen.c", "{ versions_clear(k * 4, 4); memset(set.voicing + k * 4, 0, 4); }", "{ versions_clear(0, 16); memset(set.voicing + k * 4, 0, 4); }",
              "a new take puts its own row back as dealt, and no other"),
    "row": ("screen.c", "{ versions_clear(k * 4, 4); memset(set.voicing + k * 4, 0, 4); }", "versions_clear(k * 4, 4);",
                    "and its row's voicings back to 0"),
    "bass": ("screen.c", " || set.bass != was.bass) versions_clear", ") versions_clear", "Bass puts every key back as dealt"),
    "held": ("screen.c", "    if (taken != base && held((unsigned)last_key)) strike((unsigned)last_key, now);\n", "    (void)now;\n",
                   "Voice -, Voice + and SELECT are heard at once"),
    "outside": ("screen.c", "out >> notes[i] % 12U & 1U ? INK : DIM", "DIM", "and shows the F# outside the key in ink"),
    "round": ("render/rn_arp.c", "        if (two[from] == one[m - 1]) ++from;\n", "", "the 22 patterns with a round play Found OS's own notes"),
    "drift": ("render/rn_arp.c", "for (part += passed * set.tempo;", "for (part = passed * set.tempo;", "never more than a control pass off"),
    "gate": ("render/rn_arp.c", "RATE[set.rate] * set.gate + 10", "RATE[set.rate] * 20 + 10", "each held for its gate"),
    "late": ("render/rn_play.c", "    if (arp.on) for (unsigned i = 0; i < n; ++i) voice_on(&k->v[order[i]]);\n", "", "As Played follows Direction"),
    "takeover": ("render/rn_play.c", "        rn_arp_take_over();\n", "", "the next chord takes over"),
    "count": ("render/rn_arp.c", "    if (!nkeys) start = !rolling;\n", "    if (!nkeys) start = 1;\n", "takes over on the next step"),
    "runs-on": ("render/rn_arp.c", "++idle > QUARTER", "++idle > 0", "just short of a beat"),
    "forever": ("render/rn_arp.c", "else if (rolling && ++idle > QUARTER) rolling = 0;", "", "after a longer gap"),
    "old-key": ("render/rn_play.c", "        for (unsigned i = 0; i < KEYS; ++i) keys[i].n = 0;\n", "", "which the new one keeps"),
    "unheard": ("render/rn_play.c", "        if (key != arp_key) return;\n", "", "saved unheard"),
    "last": ("screen.c", "pressed_as[k] > pressed_as[newest]", "k > newest", "plays the last one pressed"),
    "unhold": ("render/rn_arp.c", "    if (set.hold && !a->hold) rn_arp_let_go();\n", "", "and the notes it kept end"),
    "off": ("render/rn_play.c", "        rn_arp_stop();\n    }\n    arp = *a;", "    }\n    arp = *a;", "turning the arp off ends what Hold kept"),
    "on": ("screen.c", "    if (rn_play_arp(&set.arp) && grid_ready) {", "    if (rn_play_arp(&set.arp) && 0) {", "leaves its chord sounding whole"),
    "tap": ("screen.c", "gap * 2U > last * 3U || gap * 3U < last * 2U", "0U * last", "a much quicker tap starts over"),
    "beta": ("screen.c", "r->version == 1 ? RECORD_1_BYTES : sizeof copy", "sizeof copy", "beta 1's record comes back"),
    "cover": ("render/cover.h", "if (color) paint_fill(x,", "if (color > 1) paint_fill(x,", "the startup picture is up by 0.2 s, pixel for pixel"),
    "credit": ("screen.c", "INTRO_CREDIT_AT = 2000", "INTRO_CREDIT_AT = 2300", "the Sample Found screen is in the site's colors alone"),
    "long": ("screen.c", "INTRO_END = 4000", "INTRO_END = 4300", "the startup ends on its own at 4 s"),
    "skip": ("screen.c", "skipped = controls.buttons || controls.keys || encoder_active(controls.encoders);", "skipped = controls.keys != 0;",
             "every button and knob ends the startup too"),
    "color": ("screen.c", "    color = shade(color);\n", "", "each of the four repaints all four screens whole"),
    "alone": ("screen.c", "!color_only ? set :", "color_only != 2 ? set :", "and saves none of it"),
    "layout": ("screen.c", "x = 28 + 51 * j", "x = 28 + 52 * j", "tools/screens/mockup.py: rows-held matches mockup 1"),
}


def main():
    if len(sys.argv) != 3 or sys.argv[1] not in BREAKS:
        sys.exit("breaks.py NAME APP_COPY; NAME is one of " + ", ".join(BREAKS))
    name, app = sys.argv[1], sys.argv[2]
    entry = BREAKS[name]
    path, aimed = os.path.join(app, entry[0]), entry[-1]
    pairs = entry[1] if isinstance(entry[1], list) else [(entry[1], entry[2])]
    text = open(path, encoding="utf-8").read()
    for old, new in pairs:
        if text.count(old) != 1:
            sys.exit("break %s: its text isn't in %s once" % (name, path))
        text = text.replace(old, new)
    open(path, "w", encoding="utf-8").write(text)
    print("break %s planted, aimed at: %s" % (name, aimed))


if __name__ == "__main__":
    main()
