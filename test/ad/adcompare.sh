#!/bin/sh
# test/ad/adcompare.sh ZIP [FRAMES] -- the plugin's board (src/adboard.c) and
# picture (src/adcv.c) against MAME 0.288's astdelux, headless, with the
# kit's tools/mame-compare (the way the kit's lib/m6502/proof/prove.sh
# proves its board):
#   1. every instruction: MAME's debugger trace (A X Y P SP and total cycles
#      at each instruction, and each frame's end) through a FIFO, against
#      the board built without its idle skip
#   2. the frames' RAM, vector RAM and registers, and every write to the
#      POKEY, the DVG, the EAROM and the sound latches with its time
#      (compare.py --strict), the board as the cart runs it (idle skip on,
#      a list at a time)
#   3. the cart's samples (100 a list, as the lists carry them) against
#      MAME's -wavwrite (tools/samplecmp.py)
#   4. the pictures: MAME's snapshots (snap.lua) against the plugin's, every
#      PIXEVERY frames (60), on the console's grid (piccmp.py)
# ZIP is MAME's astdelux.zip (rev 3), read and never kept. FRAMES default
# 3000. SCRIPT (default script.txt here) is the input script. KEEP=DIR keeps
# the pictures and sounds there. Uses its own TMPDIR folder; MAME runs
# headless (SDL dummy, -video none, -window -nomaximize, -seconds_to_run).
# AD_DSW="6d fe" sets the DIP switches (DSW1 DSW2 in hex, as MAME's ports
# read them; MAME's defaults are 00 fd): the model gets them with -dsw,
# MAME through a cfg file (mame-dump.sh -cfg), as if set in its menu.
set -e
here=$(cd "$(dirname "$0")" && pwd)
kit=$(cd "$here/../.." && pwd)
mc=$kit/tools/mame-compare
zip=${1:?usage: test/ad/adcompare.sh astdelux.zip [frames]}
frames=${2:-3000}
script=${SCRIPT:-$here/script.txt}
pixevery=${PIXEVERY:-60}
case $zip in /*) ;; *) zip=$(pwd)/$zip ;; esac
case $script in /*) ;; *) script=$(pwd)/$script ;; esac
work=$(mktemp -d "${TMPDIR:-/tmp}/adcompare.XXXXXX")
mame=
trap '[ -z "$mame" ] || kill $mame 2>/dev/null; rm -rf "$work"' EXIT

flags="-std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -DAVGDVG_MAXVECT=1200 -I$kit/lib -I$kit -I$kit/src -I$mc"
libs="$kit/lib/pokey/pokey.c $kit/lib/avgdvg/avgdvg.c $kit/lib/avgdvg/vgdraw.c"
# shellcheck disable=SC2086
cc $flags "$here/adhost.c" $libs -lm -o "$work/adhost"
# shellcheck disable=SC2086
cc $flags -DAD_NO_IDLE "$here/adhost.c" $libs -lm -o "$work/adhost-trace"
status=0
cfg= dsw=
if [ -n "${AD_DSW:-}" ]; then
    # shellcheck disable=SC2086
    set -- $AD_DSW
    a=$((0x$1)) b=$((0x$2))
    # each switch as MAME's cfg keeps a change made in its menu: mask, MAME's default, the value
    cfg=$work/astdelux.cfg
    {
        echo '<?xml version="1.0"?>'
        echo '<mameconfig version="10"><system name="astdelux"><input>'
        for f in "DSW1 3 0" "DSW1 12 0" "DSW1 16 0" "DSW1 32 0" "DSW1 192 0" "DSW2 3 1" "DSW2 12 12" "DSW2 16 16" "DSW2 224 224"; do
            # shellcheck disable=SC2086
            set -- $f
            v=$a; [ "$1" = DSW2 ] && v=$b
            echo "<port tag=\":$1\" type=\"DIPSWITCH\" mask=\"$2\" defvalue=\"$3\" value=\"$((v & $2))\" />"
        done
        echo '</input></system></mameconfig>'
    } > "$cfg"
    dsw="-dsw $AD_DSW"
fi

# 1. the trace, through a FIFO: nothing is kept
mkdir "$work/trace"
mkfifo "$work/trace/trace-maincpu.txt"
(cd "$work/trace" && MC_TRACE="$mc/trace.lua" MC_TRACE_CPUS=":maincpu=A:1,X:1,Y:1,P:1,SP:2,totalcycles:4" MC_TRACE_FROM=0 \
    "$mc/mame-dump.sh" "$here/astdelux.desc" "$work/trace/dump" -roms "$zip" -frames "$frames" \
    -script "$script" -debug ${cfg:+-cfg "$cfg"} > "$work/trace.log" 2>&1) &
mame=$!
echo "1. every instruction, against MAME's trace:"
# shellcheck disable=SC2086
"$work/adhost-trace" -roms "$zip" -frames "$frames" -script "$script" -trace "$work/trace/trace-maincpu.txt" $dsw || status=1
wait $mame || { [ $status = 1 ] || { echo "adcompare.sh: MAME's trace run failed:"; cat "$work/trace.log"; status=1; }; }
mame=

# 2-4. the frames, the writes, the sound and the pictures
mkdir "$work/m" "$work/m/snap"
MC_SNAP_DIR="$work/m/snap" MC_SNAP_EVERY=$pixevery MC_TRACE="$here/snap.lua" \
    "$mc/mame-dump.sh" "$here/astdelux.desc" "$work/m" -roms "$zip" -frames "$frames" -script "$script" \
    -wav "$work/m/mame.wav" ${cfg:+-cfg "$cfg"} > /dev/null
# shellcheck disable=SC2086
"$work/adhost" -roms "$zip" -frames "$frames" -script "$script" -dump "$work/m/model.dump" -taps "$work/m/model.taps" \
    -pcm "$work/m/cart.s16" -pix "$work/m/model.pix" -pixevery "$pixevery" -stats $dsw || status=1
echo "2. the frames and the writes (the board as the cart runs it):"
python3 "$mc/compare.py" "$here/astdelux.desc" "$work/m/mame.dump" "$work/m/model.dump" \
    --taps "$work/m/mame.taps" "$work/m/model.taps" --strict || status=1
echo "3. the cart's samples against MAME's -wavwrite:"
python3 -I "$kit/tools/samplecmp.py" "$work/m/mame.wav" "$work/m/cart.s16" --min-corr 0.97 || status=1
python3 -I "$kit/tools/wavlevel.py" "$work/m/mame.wav" || true
echo "4. the pictures, on the console's grid:"
python3 "$here/piccmp.py" "$work/m/snap" "$work/m/model.pix" ${KEEP:+--out "$KEEP/pictures"} | tail -n 12
if [ -n "$KEEP" ]; then
    mkdir -p "$KEEP"
    cp "$work/m/mame.wav" "$work/m/cart.s16" "$work/m/model.pix" "$KEEP/"
    cp -R "$work/m/snap" "$KEEP/"
fi
[ $status = 0 ] && echo "adcompare.sh: passed, $frames frames" || echo "adcompare.sh: FAILED"
exit $status
