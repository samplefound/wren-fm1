#!/bin/bash
# Draws Wren x FM-1's screens on the Mac and checks how it behaves: the real app/screen.c and
# app/render, running in M-VAVE's open browser engine (web/engine) built natively with the browser
# build's flags, driven by tools/screens/screens.c through the simulator's own entry points. Writes
# each screen as a PNG, at 1x and 3x, and checks the MIDI that leaves the FM-1 on each port.
#   tools/screens/run.sh [output folder]      default: build/screens
# To watch what the firmware asks of the engine, a few of the simulator's functions are renamed when
# they are compiled here, and screens.c stands in front of them: the MIDI input queue, and flash
# reads, writes and erases. Nothing else changes.
#   tools/screens/run.sh --break NAME [folder]  the same on a copy of app/ with one fault planted by
#                                               breaks.py, which should fail the check it names
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
app="$root/app"
if [ "${1:-}" = "--break" ]; then
    tree="$(mktemp -d)"
    cp -R "$root/app" "$tree/app"
    # third_party/synth reaches app/synth by a relative path, so the copy shares the real one.
    rm -rf "$tree/app/synth" && ln -s "$root/app/synth" "$tree/app/synth"
    python3 -I "$here/breaks.py" "${2:?--break needs a name}" "$tree/app"
    app="$tree/app"
    shift 2
fi
dest="${1:-$root/build/screens}"
mkdir -p "$dest"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
inc=(-I"$root/web/engine" -I"$root/web/synth" -I"$root/third_party/synth" -I"$root/sdk/include" -I"$app/synth" -I"$app")
cf=(-std=c11 -O2 -fwrapv -fno-fast-math -ffp-contract=off -DFM1_HOST_TEST -DFM1_OPEN_WEB
    -Wall -Wextra -Werror -Wno-unused-function -Wno-array-parameter)
objects=()
cd "$root"
for source in $(find "$app" web third_party/synth -name '*.c' -not -path "$app/board/*" | sort); do
    object="$out/$(echo "$source" | tr / _).o"
    extra=()
    case "$source" in
        web/engine/Simulator.c) extra=(-Dfm1_midi_post=sim_real_midi_post -Dfm1_flash_write=sim_real_flash_write
                                       -Dfm1_flash_read=sim_real_flash_read -Dfm1_flash_erase=sim_real_flash_erase) ;;
    esac
    clang "${cf[@]}" "${inc[@]}" ${extra[@]+"${extra[@]}"} -c "$source" -o "$object"
    objects+=("$object")
done
# SCREENS_DRIVER swaps in another driver over the same build: play.sh's play.c, which borrows screens.c's helpers.
clang "${cf[@]}" "${inc[@]}" -I"$here" -c "${SCREENS_DRIVER:-$here/screens.c}" -o "$out/screens.o"
# midi_router.c refers weakly to two panel hooks no build defines; Apple's linker wants that said.
weak=()
[ "$(uname)" = Darwin ] && weak=(-Wl,-U,_groove_midi_panel_reset -Wl,-U,_groove_midi_panel_track_reset)
clang -o "$out/screens" "$out/screens.o" "${objects[@]}" -lm ${weak[@]+"${weak[@]}"}
"$out/screens" "$dest"
