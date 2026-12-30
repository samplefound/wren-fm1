/* Draws the FM-1's screens before and after every move on Wren x FM-1's Play step (STEPS in
 * page/generate.js), with the real app/screen.c, through the same engine and hands as screens.c, whose
 * helpers it borrows, as Frank x FM-1's play.c does. It checks that each move did what the step says;
 * run.sh checks the firmware.
 *   tools/screens/play.sh [output folder]      default: build/screens/play
 * It's one sitting, from a first boot (A natural minor, Lo-fi, the arp off, nothing held) straight down the page's
 * list, so each step starts on what the one before it leaves. The three ways to connect are the exception: a reader
 * takes one of them, so each starts from the first boot. */
#define main screens_main
#include "screens.c"
#undef main

/* moves.txt: each step by its name on the page, the screen it starts on, then the control and the way it went for every
 * move and the screen after it, written as the hands below do it. page/test/play/script.js holds the page to it line by line,
 * so a step can't name a control that isn't the one that drew its screen, or start where the one before it didn't end. */
static FILE *moves;
static char hand[32] = "-";
static const char *const button_names[] = {[HOME] = "home", [EDIT] = "edit", [FX] = "fx", [ARP] = "arp", [SAVE] = "save", [OCT_UP] = "octp", [OCT_DOWN] = "octm", [SEQ] = "seq"};
static const char *const knob_names[] = {[SELECT] = "select", [ALGORITHM] = "algorithm", [K1] = "k1", [K2] = "k2", [K3] = "k3", [K4] = "k4", [PRESETS] = "presets"};
static void did_press(unsigned b) { snprintf(hand, sizeof hand, "%s press", button_names[b]); press(b); }
static void did_turn(unsigned k, int n) { snprintf(hand, sizeof hand, "%s %s", knob_names[k], n > 0 ? "turn" : "left"); turn(k, n); }
static void did_down(unsigned k) { snprintf(hand, sizeof hand, "w%u hold", k + 1); key_down(k); }
static void did_up(unsigned k) { snprintf(hand, sizeof hand, "w%u press", k + 1); key_up(k); }
static void did_tap(unsigned b) { snprintf(hand, sizeof hand, "b%u press", b + 1); tap(b); }
/* A name used twice has to be the same picture both times. */
static size_t picture(const char *name, char *into, size_t most)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.565", folder, name);
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(into, 1, most, f) : 0;
    if (f) fclose(f);
    return n;
}
static void did_shot(const char *name)
{
    static char was[120000], now[120000];
    static char seen[200][24];
    static unsigned n;
    unsigned i = 0;
    while (i < n && strcmp(seen[i], name)) ++i;
    size_t a = i < n ? picture(name, was, sizeof was) : 0;
    if (moves) fprintf(moves, "%s %s\n", name, hand);
    shot(name);
    if (i < n) { char say[80]; snprintf(say, sizeof say, "%s is the same picture again", name); check(a && picture(name, now, sizeof now) == a && !memcmp(was, now, a), say); }
    else if (n < 200) snprintf(seen[n++], sizeof seen[0], "%s", name);
}
static void sim_down(unsigned k) { key_down(k); }
static void sim_up(unsigned k) { key_up(k); }                             /* let go with nothing to show for it */
#define press did_press
#define turn did_turn
#define key_down did_down
#define key_up did_up
#define tap did_tap
#define shot did_shot

static void snap(const char *name) { wait_ms(300); shot(name); }
static void rest(void) { wait_ms(1700); }                                  /* notices gone */
static unsigned version(unsigned k) { return state().settings.version[k]; }
#define set_now (state().settings)

/* A step on the page: its name, and the screen it starts on, with every notice gone and nothing held. */
static void step_named(const char *name, const char *start)
{
    rest();
    check(!state().held_keys, "nothing is held as a step starts");
    if (moves) fprintf(moves, "== %s\n", name);
    snprintf(hand, sizeof hand, "start");
    shot(start);
}
/* A key held, its screen, and let go. */
static void play_key(unsigned k, const char *name)
{
    key_down(k); snap(name);
    check(state().held_keys == 1U << k, "the key is held");
    sim_up(k); wait_ms(500);
}
/* A family on key 1: held, then every version it offers, then the tap that goes back as dealt. */
static void family(unsigned black, const char *name)
{
    char file[32];
    key_down(0); snap("chord-held");
    unsigned n = 0;
    for (;;) {
        tap(black);
        if (!version(0) || n > 6) break;
        snprintf(file, sizeof file, "%s%u", name, ++n);
        snap(file);
    }
    snprintf(file, sizeof file, "%s-back", name);
    snap(file);
    printf("     %s: %u versions\n", name, n);
    check(n >= 3 && n <= 4 && !version(0), "the family steps through its versions, then back as dealt");
    sim_up(0);
}
static void connect(const char *name)
{
    boot(1); wait_ms(200);
    step_named(name, "rows");
    clear_sent();
    play_key(0, "key1");
    check(count(0, 1, 0x90) >= 3, "and its chord goes out");
}

int main(int argc, char **argv)
{
    static const unsigned knobs[4] = {K1, K2, K3, K4};
    char name[32];
    folder = argc > 1 ? argv[1] : ".";
    { char path[1024]; snprintf(path, sizeof path, "%s/moves.txt", folder); moves = fopen(path, "w"); }
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320U ^ c >> 1 : c >> 1;
        crc_table[i] = c;
    }

    /* ---- Start here ---- */
    connect("Connect an OP-1 Field");
    connect("Connect a computer");
    connect("Connect an iPad");

    /* ---- the keys ---- */
    step_named("Play a chord", "played");
    for (unsigned i = 0; i < 4; ++i) { snprintf(name, sizeof name, "key%u", i + 1); play_key(i, name); }
    step_named("Move to another row", "played4");
    for (unsigned i = 0; i < 16; i += 4) { snprintf(name, sizeof name, "key%u", i + 1); play_key(i, name); }
    step_named("Suspend a chord", "played13"); family(SUS_KEY, "sus");
    step_named("Color a chord", "played"); family(COLOR_KEY, "color");
    step_named("Flip a chord", "played"); family(FLIP_KEY, "flip");
    step_named("Change its voicing", "played");
    key_down(0); snap("key1");
    tap(VOICE_UP); snap("voice1"); tap(VOICE_UP); snap("voice2");
    check(set_now.voicing[0] == 2, "VOICE + twice");
    tap(VOICE_DOWN); snap("voice3"); tap(VOICE_DOWN); snap("voice4");
    check(!set_now.voicing[0], "VOICE - twice, back as dealt");
    sim_up(0);
    step_named("Change it by knob", "played");
    key_down(0); snap("key1");
    turn(SELECT, 1); snap("select1"); check(set_now.voicing[0] == 1, "SELECT turns it too");
    turn(SELECT, -1); snap("select2"); check(!set_now.voicing[0], "and back");
    sim_up(0);

    /* ---- ROWS ---- */
    step_named("Deal new chords", "played");
    press(HOME); snap("played");
    for (unsigned k = 0; k < 4; ++k) { turn(knobs[k], 1); settle(); snprintf(name, sizeof name, "row%u", k + 1); snap(name); }
    check(set_now.rows[0] == 1 && set_now.rows[3] == 1, "every row on its second take");
    step_named("Set the key", "dealt");
    press(HOME); snap("dealt"); turn(PRESETS, 1); settle(); snap("key-up"); check(set_now.key == 10, "the key is A#");
    step_named("Set the scale", "keyed");
    press(HOME); snap("keyed"); turn(ALGORITHM, 1); settle(); snap("scale-up"); check(set_now.scale == 2, "the scale is Dorian");
    step_named("Move an octave", "scaled");
    press(HOME); snap("scaled"); press(OCT_UP); settle(); snap("oct-up"); press(OCT_DOWN); settle(); snap("oct-down");
    check(set_now.oct == 1, "the octave is back at 0");

    /* ---- CHORD ---- */
    step_named("Choose the kind of chords", "scaled");
    press(EDIT); snap("chord");
    static const char *const chord_shots[4] = {"chord-genre", "chord-size", "chord-dev", "chord-bass"};
    static const int ways[4] = {1, -1, 1, -1};     /* Neo-soul sets Size and Bass to their last stops */
    for (unsigned k = 0; k < 4; ++k) { turn(knobs[k], ways[k]); settle(); snap(chord_shots[k]); }
    check(set_now.genre == 4 && set_now.size == 1 && set_now.dev == 2 && set_now.bass == 1, "one stop each");

    /* ---- FEEL ---- */
    step_named("Loosen the chords up", "chord-set");
    press(FX); snap("feel");
    static const char *const feel_shots[4] = {"feel-hum", "feel-strum", "feel-dir", "feel-vl"};
    for (unsigned k = 0; k < 4; ++k) { turn(knobs[k], 1); settle(); snap(feel_shots[k]); }
    check(set_now.hum == 1 && set_now.strum == 2 && set_now.dir == 1 && set_now.vl == 1, "one stop each");

    /* ---- ARP ---- */
    step_named("Turn the arp on", "feel-set");
    press(ARP); snap("arp"); check(!set_now.arp.on, "ARP opens its screen");
    press(ARP); snap("arp-on"); check(set_now.arp.on, "and turns it on");
    clear_sent();
    key_down(0); wait_ms(1700); shot("arp-key");
    check(count(0, 1, 0x90) >= 6, "a held key plays as an arp");
    sim_up(0);
    step_named("Shape the arp", "arp-key");
    static const char *const arp_shots[4] = {"arp-pattern", "arp-rate", "arp-octaves", "arp-gate"};
    for (unsigned k = 0; k < 4; ++k) { turn(knobs[k], 1); snap(arp_shots[k]); }
    step_named("Set the tempo", "arp-shaped");
    turn(ALGORITHM, 1); snap("arp-tempo");
    step_named("Tap the tempo", "arp-timed");
    for (unsigned i = 0; i < 4; ++i) { sim_control(0, SEQ, 1); sim_control(0, SEQ, 0); wait_ms(500); }
    snprintf(hand, sizeof hand, "seq tap"); shot("arp-tap");
    printf("     tapped to %u BPM\n", set_now.arp.tempo);
    step_named("Keep the arp going", "arp-tapped");
    tap(HOLD_KEY); snap("hold-on"); check(set_now.arp.hold, "HOLD is on");
    key_down(0); wait_ms(300); key_up(0); rest();
    clear_sent(); wait_ms(1000); shot("hold-key");
    check(count(0, 1, 0x90) >= 4, "the chord plays on after its key is up");
    tap(HOLD_KEY); snap("hold-off"); wait_ms(500);
    clear_sent(); wait_ms(800);
    check(!set_now.arp.hold && !count(0, 1, 0x90), "HOLD off stops it");
    step_named("Turn the arp off", "arp-tapped");
    press(ARP); snap("arp-off"); check(!set_now.arp.on, "ARP on its own screen turns it off");

    /* ---- Record: what's done in the music app or on the Field isn't here ---- */
    static const char *const takes[2] = {"Record on a computer or iPad", "Record on an OP-1 Field"};
    static const char *const took[4] = {"take1", "take2", "take3", "take4"};
    for (unsigned t = 0; t < 2; ++t) {
        if (t) { sim_down(0); wait_ms(400); sim_up(0); press(ARP); }   /* a reader takes one: both start where the arp was turned off, key 1 the last played */
        step_named(takes[t], "arp-stopped");
        press(HOME); snap("unplayed");
        for (unsigned i = 0; i < 4; ++i) { clear_sent(); play_key(i, took[i]); check(count(0, 1, 0x90) >= 3 && count(0, 1, 0x90) == count(0, 1, 0x80), "a chord goes out, and ends with its key"); }
    }
    step_named("Play the take without Wren", "taken");
    clear_sent(); wait_ms(3000);
    check(!count(0, 1, 0x90) && !count(0, 1, 0x80), "with no key held and the arp off, nothing goes out");
    play_key(8, "over1");
    step_named("Record the arp in an app", "over-done");
    press(ARP); snap("arp-again"); check(!set_now.arp.on, "ARP opens its screen");
    press(ARP); snap("arp-on-again"); check(set_now.arp.on, "and turns it on");
    clear_sent(); key_down(0); wait_ms(1700); shot("arp-tapped"); check(count(0, 1, 0x90) >= 6, "a held key plays as an arp"); sim_up(0); wait_ms(500);
    press(ARP); snap("arp-off"); check(!set_now.arp.on, "and off again");

    /* ---- SAVE ---- */
    step_named("Save", "arp-stopped");
    press(SAVE); snap("saved");
    if (moves) fclose(moves);
    printf("%s\n", failures ? "FAILED" : "all drawn");
    return failures != 0;
}
