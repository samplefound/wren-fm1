# Wren × FM-1

![Twelve small birds in blue, purple, red and orange stand on three wires, four to a wire.](listing.png)

Finds a voice for every chord.

Sample Found's [Wren](https://samplefound.com/wren) chord generator, as its own firmware for the M-VAVE FM-1. The sixteen white keys hold four chord progressions, four keys to a row. Hold a key and its chord goes out as MIDI, over Bluetooth to a synth, or over USB to a computer. It was made to play an OP-1 Field.

**Wren makes no sound of its own.** It replaces the FM-1's firmware, so while Wren is on it the FM-1 has no synths, drums, sequencer or samples. M-VAVE's stock firmware goes back on from the same page that installs Wren.

## Before you start

- **Expect to lose everything a stock FM-1 keeps,** its sounds and settings included. None of it can be saved from the page.
- **Installing firmware can go wrong.** M-VAVE warns that a force flash, which a first install uses, can also stop the FM-1 from starting and need a recovery tool to fix. The way back, on the install page, names one.
- **Newer FM-1s haven't been tried.** Many sold from autumn 2026, with the M-VAVE logo on the front, have another memory chip (0xB36014, where earlier ones have 0x856014). Wren has run on one FM-1, with the earlier chip.
- **Wren installs over stock V15.** An FM-1 on M-VAVE's newer stock firmware, V16, hasn't been tried here, and neither has going from V16 to V15. The install page says which one yours runs, and it can put V15 back but not V16.
- **Back up first** if the FM-1 runs M-VAVE's Open firmware or Frank, since the way back to stock V15 erases every project and every kit.
- **Not affiliated with, endorsed by or supported by M-VAVE or teenage engineering.** It comes as is, with no warranty, as the license says.

## What it needs

- An M-VAVE FM-1 and a USB cable that carries data.
- Chrome on a Mac or PC, to install. Firefox, Safari, phones and tablets can't. It has been installed from a Mac only, not yet from a PC.
- A synth that takes MIDI. Tested with the OP-1 Field and an iPad over Bluetooth, and Logic on a Mac over USB. **The Field lists the FM-1 over USB but shows it as disconnected,** so use Bluetooth with it. Recording Wren into another device or app hasn't been tried.

## Install

1. Open [samplefound.com/apps/wren-fm1](https://samplefound.com/apps/wren-fm1) in Chrome. Plug the FM-1 in, switch it on, press **Connect FM-1**, and allow MIDI if Chrome asks.
2. **01 Welcome** says what changes and what you need, and **02 Back up** saves the kits and the project of an FM-1 on M-VAVE's Open firmware or Frank.
3. **03 Install** writes Wren. Pick a screen color first: Neon, Green, Phosphor, Candy or Paper. You can change it later on the same page, with nothing to install. Keep the page open and the FM-1 plugged in until it says Wren is installed.
4. **04 Play** plays every move on a drawing of the FM-1, one press or turn at a time, with the screen you should see. It starts with connecting a synth and ends with recording Wren, which nobody has tried on a real device yet.
5. **The way back,** at the foot of the page, puts M-VAVE's stock V15 back.

The [latest release](https://github.com/samplefound/wren-fm1/releases/latest) has the same page in a zip, to keep on your own disk and open in Chrome.

Coming from Frank, M-VAVE's Open firmware or any other custom firmware, put stock V15 back first (from M-VAVE's own V16, read the note above) and install Wren over that.

## Playing the OP-1 Field

1. On the Field, open COM and pair **FM1 Community B**, the Bluetooth one.
2. Choose a synth on the Field.
3. Hold a white key on the FM-1. The chord plays while the key is down, or on after it with the arp's Hold.

Notes go out on MIDI channel 1 at a fixed velocity, with a little variation if you turn Humanize up. Wren ignores MIDI coming in.

**If the notes arrive and the Field stays silent, it's on another MIDI channel.** Set it to 1 under COM, then T1, on the MIDI page.

## Playing an iPad

Over Bluetooth the FM-1 is two devices. **Pair FM1 Community_BLE inside your music app.** It carries the MIDI, and the iPad's own Bluetooth settings don't list it. In GarageBand it's under Settings, Advanced, Bluetooth MIDI Devices.

Leave **FM1 Community** disconnected in those Bluetooth settings. It's the FM-1's audio side, and with it connected the iPad sends its sound to the FM-1.

## Keys, knobs and buttons

The white keys, left to right, are rows 1 to 4, four keys to a row. Left to right, the black keys come in groups of three, two, three, two and one:

| Black keys | Do |
| --- | --- |
| Each group of three | SUS, COLOR and FLIP: other versions of the chord you're holding |
| Each group of two | Voicing down and up, one inversion a tap |
| The last one | HOLD: with the arp on, the chord plays on after you let go |

**Hold a chord and tap SUS, COLOR or FLIP** to step through that family's versions, three or four of them. You hear each one at once, and one more tap after the last goes back to the chord as dealt. The key keeps the version you leave it on. A note outside the key shows brighter on the ROWS screen.

**On every screen**

| Control | Does |
| --- | --- |
| PRESETS knob | Key |
| ALGORITHM knob | The arp's tempo on the ARP screen. Elsewhere, scale: Major, Natural minor, Dorian, Phrygian, Lydian, Mixolydian, Locrian, Harmonic minor, Melodic minor |
| SELECT knob | Voicing of the last key played, one inversion a click |
| OCT - and OCT + | Octave, one down to one up |
| HOME, EDIT, FX | The ROWS, CHORD and FEEL screens |
| ARP | The ARP screen, then the arp on and off |
| SEQ | Tap the arp's tempo |
| SAVE | Keeps every setting, and each key's version and voicing |

**K1 to K4, by screen**

| Screen | K1 | K2 | K3 | K4 |
| --- | --- | --- | --- | --- |
| ROWS | Row 1 | Row 2 | Row 3 | Row 4 |
| CHORD | Genre | Size | Deviation | Bass |
| FEEL | Humanize | Strum | Direction | Voice-lead |
| ARP | Pattern | Rate | Octaves | Gate |

- **On ROWS, each knob picks another progression for its row,** up to 20. A narrow setting has fewer, and the knob stops at the last. A new progression clears that row's versions and voicings.
- **Genre, Size, Deviation and Bass put every key back as dealt,** and keep the voicings.
- **Genre sets Size and Bass to its own** until you turn either one yourself.
- **SUS, COLOR, FLIP and the voicing change the chord you're holding.** Anything else you change while a key is down is heard at its next press.
- **The arp has 25 patterns** at rates from 1/4 to 1/32T, over one to four octaves, and keeps its own tempo, 40 to 240 BPM. It plays one key at a time: a new key takes over on its next step, even while you still hold the old one. It can't follow another device's clock yet. Strum rests while it's on, and Direction sets the order of the As Played patterns.
- **Nothing is kept until you press SAVE.**

Each chord's color is its kind: red for major, teal for minor, orange for sus, plum for dominant, green for augmented.

## If something isn't right

- **No sound:** Wren only sends MIDI. FEEL's OUT line lights BT or USB when that link is up.
- **MIDI OUT FULL: RESET** means the link couldn't keep up. Wren lets go of every note it was holding there and carries on.
- **The screen stays dark during an update:** that's M-VAVE's updater. Leave the page open and connect again. If it stays dark, switch the FM-1 off and on.

For a bug you can make happen again, open an [issue](https://github.com/samplefound/wren-fm1/issues) with the version from the bottom of the FEEL screen. Reports are read, and a reply isn't promised.

## What changed from M-VAVE's firmware

This is a modified version of [M-VAVE's FM1 Open V14](https://github.com/m-vave/fm1_open), at commit `4c7496d`, changed by Sample Found between 2026-11-22 and 2027-01-02.

- `app/screen.c` is new: Wren's four screens, the startup and the controls. `app/cover.h`, `app/splash.h` and `app/packed.h` are new too: the startup picture, Sample Found's screen, and what unpacks and draws both. So are `app/letters.h` and `app/palettes.h`, the screens' lettering and five color sets.
- `app/transfer.c` answers one more command, 24, which asks for or sets the screen's color set.
- `app/render/` is Wren's chord engine, arp and player.
- `app/midi_router.c` sends only Wren's chords and answers no MIDI coming in.
- `app/project.c`, `app/samples.c`, `app/transfer.c`, `app/instrument.h`, `app/fm_library.c`, `app/fm_patch.h` and `web/engine/Simulator.c` are changed to match. The preset and factory voice files are gone.
- `sdk/` is M-VAVE's, unchanged.

Some files keep the names the project had before release: Wren was Render, and its screens and install page began as those of Frank, Sample Found's drummer, once called Generate.

## Build it

The firmware builds on Windows x64 with PowerShell, `curl.exe`, `tar.exe` and the **JieLi Windows toolchain 2.5.3** ([installer](https://jl-update.oss-cn-shenzhen.aliyuncs.com/2.5.3.exe), [guide](https://doc.zh-jieli.com/Tools/zh-cn/dev_tools/dev_env/jl_toolchain.html)). The build checks the toolchain and `sdk/` against `sdk/manifest.json`.

~~~powershell
$env:FM1_PI32_TOOLCHAIN = 'C:\JL\pi32'
$env:FM1_SOURCE_URL = 'https://github.com/samplefound/wren-fm1/archive/refs/tags/v1.2.zip'
.\build.bat --package
~~~

If you change anything, `FM1_SOURCE_URL` has to be the HTTPS address of your own source, since the page hands it to everyone who installs. For a local build with no page, run `./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'`.

It writes `build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc` and M-VAVE's own workbench page, `build/official-web/FM1-Official-Open-Source.html`. Copy that page into `firmware/`, then build Wren's install page on any machine with Python 3 and git. Use a `git clone` checked out at `v1.2`, since the build checks `app/` against that tag, which a zip of the source doesn't have:

    python3 -I page/build.py

**Checks,** on a Mac or Linux: `tools/screens/run.sh` runs the real `app/` against M-VAVE's open engine and reads the MIDI it sends, `tools/rnparity/rnparity.py` holds the chords to the web version's and the MPC version's, and `page/test/run.sh` runs the install page against a pretend FM-1. Each says at its top what it needs.

## License

[GPL-3.0 with M-VAVE's FM1 SDK linking exception](LICENSE.md). M-VAVE's engine comes as a compiled library under its own terms, for FM-1 devices only. [THIRD_PARTY.md](THIRD_PARTY.md) has those terms and every other notice, and both files go with any copy you share. The Sample Found and Wren names and marks aren't covered by the license.

Wren was built with the help of Claude, Anthropic's AI. Art direction by Worn PK, drawn with Claude.
