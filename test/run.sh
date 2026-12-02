#!/bin/sh
# test/run.sh -- everything about the kit that a Mac can check.
#
#   test/run.sh [example ...]      default: the template's plugin and every example
#
# For each plugin:
#   1. its own main.c is built for the Mac and run against models of the
#      console, the card, the pads and the PSRAM (test/host/host.c), with a
#      script of inputs; what it showed, played, sent and wrote is checked
#   2. the lists it sent the console are played to the SDK's real Z80
#      kernel in headless MAME (tools/mame-replay.sh), and MAME's picture
#      must be the model's, pixel for pixel
# and for the card examples, on FAT16, FAT32 and exFAT images made by
# tools/mkcard.sh (hdiutil on a Mac), macOS's own fsck and a mount afterwards.
# On Linux, with dosfstools and mtools, the FAT16 and FAT32 cards in an MBR
# (the ones tools/new-plugin.py's tests make) work too: fsck.fat checks
# them and mtools reads the save. exFAT and GPT images need a Mac, and are
# skipped elsewhere. NO_HDIUTIL=1 takes the Linux way on a Mac.
#
# Output in $TMPDIR/parrotcart-test (pictures: */screen.png).
# NO_MAME=1 skips step 2. Step 2 needs mame, sjasmplus and the ColecoVision
# BIOS, coleco.zip (MAME's name for it), which the kit doesn't have. Put
# coleco.zip in a folder of your own and name that folder in MAME_ROMPATH:
#   MAME_ROMPATH=$HOME/mame/roms test/run.sh
# or put it where MAME already looks: the rompath in its mame.ini, or with
# no mame.ini, a roms folder in the folder you run this from. Without it,
# step 2 is skipped and the script says why.
# What this can't check is the cart itself: USB, the real card, the PSRAM
# chip, timing on the bus. docs/testing.md has the console test plan.
set -e
kit=$(cd "$(dirname "$0")/.." && pwd)
out=${TMPDIR:-/tmp}/parrotcart-test
mkdir -p "$out"
# a name that isn't a test here would run nothing and pass: say so instead
names=$(sed -n 's/^if wanted \([A-Za-z0-9_-]*\);.*/\1/p' "$0" | sort -u)
for want in "$@"; do
    printf '%s\n' "$names" | grep -qx -- "$want" || {
        echo "test/run.sh: no test called \"$want\". The tests:" $names >&2
        exit 2
    }
done
nl='
'
status=0
have_mame=1
[ -n "$NO_MAME" ] && have_mame=0
command -v mame >/dev/null 2>&1 && command -v sjasmplus >/dev/null 2>&1 || have_mame=0
[ $have_mame = 1 ] || echo "(no MAME step: NO_MAME is set, or mame or sjasmplus isn't installed)"
# is the BIOS where MAME looks? (asked headless, as tools/mame-replay.sh runs MAME)
. "$kit/tools/mame/bios.sh"
if [ $have_mame = 1 ] && ! bios_check; then
    have_mame=0
    echo "(no MAME step, so the lists aren't played to the real kernel:"
    printf '%s\n' "$bios_why" | sed 's/^/  /'
    echo "  docs/testing.md has more.)"
fi

# run NAME DIR [build options] [patterns] -- with PC_* in the environment;
# then the log must match each pattern (grep -E). The build options come
# first, as test/host/build.sh and sim/run.sh take them, for a plugin with
# sources outside DIR: --src PATTERN, --vendor PATTERN (someone else's
# code: no UBSan, no warnings), --include DIR, --define NAME[=V]. (sh keeps
# a function's PC_*=... after it returns: they are cleared, so one run's
# script isn't the next's.)
# A frame plugin whose lists run back to back says so in its CMakeLists.txt
# (parrotcart_frames(TARGET BACK_TO_BACK)), or PC_BACK_TO_BACK=1 here: the
# model and the MAME step then check that the console goes straight from
# one list into the next, instead of failing lists longer than a frame.
run() {
    run_one "$@"
    unset PC_SCRIPT PC_END PC_CARD PC_OPEN PC_ID PC_NO_PSRAM PC_NO_LAUNCH PC_BACK_TO_BACK PC_B2B_T PC_B2B_PSG PC_NEED0 PC_NEED1 PC_NEED2 PC_NEED3
}
run_one() {
    name=$1; dir=$2; shift 2
    o=$out/$name
    rm -rf "$o"; mkdir -p "$o"
    printf '%s\n' "$name"
    # the build's options, a line each (so a value keeps its spaces), and no globbing until build.sh
    bopts=
    while [ $# -gt 1 ]; do
        case "$1" in --src|--vendor|--include|--define) bopts="$bopts$1$nl$2$nl"; shift 2 ;; *) break ;; esac
    done
    [ -d "$dir" ] || { echo "  (not here: $dir)"; return 0; }
    set -f; IFS=$nl
    # shellcheck disable=SC2086
    if ! "$kit/test/host/build.sh" "$dir" "$o/run" $bopts 2>"$o/build.log"; then built=0; else built=1; fi
    set +f; IFS=' 	'"$nl"
    if [ $built = 0 ]; then
        echo "  the Mac build FAILED:"; sed 's/^/    /' "$o/build.log" | head -20; status=1
        unset PC_SCRIPT PC_OPEN PC_CARD PC_NO_PSRAM PC_END PC_BACK_TO_BACK PC_B2B_T PC_B2B_PSG PC_NEED0 PC_NEED1 PC_NEED2 PC_NEED3; return 0
    fi
    if grep -v '^ld: warning' "$o/build.log" | grep -q 'warning:'; then echo "  FAIL: warnings:"; grep 'warning:' "$o/build.log" | sed 's/^/    /' | head; status=1; fi
    PC_OUT=$o "$o/run" || status=1
    # (sh keeps a function's VAR=value prefixes set after it: not into the next run)
    unset PC_SCRIPT PC_OPEN PC_CARD PC_NO_PSRAM PC_END PC_BACK_TO_BACK PC_B2B_T PC_B2B_PSG PC_NEED0 PC_NEED1 PC_NEED2 PC_NEED3
    for want in "$@"; do
        grep -Eq -- "$want" "$o/log.txt" || { echo "  FAIL: nothing in $o/log.txt matches: $want"; status=1; }
    done
    python3 -I "$kit/tools/png256.py" check "$o/screen.png" >/dev/null || { echo "  FAIL: screen.png isn't a 256x192 screenshot"; status=1; }
    if [ $have_mame = 1 ]; then
        if "$kit/tools/mame-replay.sh" "$o/lists.bin" "$o" 120 >"$o/mame.log" 2>&1 &&
           python3 -I "$kit/tools/png256.py" same "$o/screen.png" "$o/mame-256x192.png" >>"$o/mame.log" 2>&1; then
            echo "  MAME: the real kernel shows the same picture ($(grep -o '[0-9]* of [0-9]* lists run' "$o/mame.log"))"
            if grep -q 'longer than their TV frame' "$o/mame.log" && ! grep -q 'replay: 0 lists took longer' "$o/mame.log"; then
                echo "  FAIL in MAME: $(grep 'longer than' "$o/mame.log")"; status=1
            fi
            if grep -q 'lists back to back' "$o/mame.log"; then
                if grep -q ' 0 of them followed by a wait' "$o/mame.log"; then
                    echo "  MAME: $(grep -o '[0-9]* lists back to back' "$o/mame.log"), none followed by a wait"
                else echo "  FAIL in MAME: $(grep 'back to back' "$o/mame.log" | sed 's/^replay: //')"; status=1; fi
            fi
        else
            echo "  FAIL in MAME:"; tail -3 "$o/mame.log" | sed 's/^/    /'; status=1
        fi
    fi
}

wanted() { [ -z "$ONLY" ] && return 0; case " $ONLY " in *" $1 "*) return 0 ;; esac; return 1; }
ONLY="$*"

# The card helpers leave the caller's variables alone: each runs in a
# subshell, ( ... ), so the names it uses are its own, and a check that
# fails sets status=1 through its exit code.

# a card image: FILESYSTEM:LAYOUT:NAME -> $out/card-NAME.cdr, from a small
# tree, with more folders if asked (card SPEC /FOLDER ...). FILESYSTEM and
# LAYOUT are hdiutil's names; tools/mkcard.sh makes it (a plugin's own
# cards too: it gives the volume a name, which hdiutil needs when the
# folder's name is longer than 11 characters)
card() (
    fsname=${1%%:*}; rest=${1#*:}; layout=${rest%%:*}; cname=${rest#*:}
    shift
    tree=$out/tree
    rm -rf "$tree" "$out/card-$cname.cdr"
    mkdir -p "$tree/NOTES" "$tree/PLUGINS"
    for d in "$@"; do mkdir -p "$tree$d"; done
    printf 'Hello from the card.\nThis is the first file.\n' > "$tree/A first file.txt"
    i=1; : > "$tree/NOTES/Long story.txt"
    while [ $i -le 60 ]; do echo "Line $i of a story long enough to scroll, and to wrap around the screen's 30 columns." >> "$tree/NOTES/Long story.txt"; i=$((i + 1)); done
    case $fsname in "MS-DOS FAT16") fs=fat16 ;; "MS-DOS FAT32") fs=fat32 ;; *) fs=exfat ;; esac
    case $layout in GPT*) lay=gpt ;; *) lay=mbr ;; esac
    "$kit/tools/mkcard.sh" "$tree" "$out/card-$cname.cdr" $fs $lay
)

# hdiutil detach, again with -force if the disk is busy (Spotlight, or
# another test's attach at the same moment)
detach() { hdiutil detach -quiet "$1" 2>/dev/null || { sleep 1; hdiutil detach -quiet -force "$1"; }; }

# without hdiutil (Linux): the first partition's byte offset in an MBR image
part_offset() { python3 -I -c 'import struct,sys; d=open(sys.argv[1],"rb").read(512); print(struct.unpack_from("<I", d, 454)[0] * 512 if d[510:512] == b"\x55\xaa" else 0)' "$1"; }
# (NO_HDIUTIL=1: the Linux way on a Mac too, with Homebrew's dosfstools
# and mtools)
have_hdiutil=0
[ -n "${NO_HDIUTIL:-}" ] || ! command -v hdiutil >/dev/null 2>&1 || have_hdiutil=1
# a card spec only a Mac can make (exFAT, or GPT): say so, and skip it
mac_only() {
    [ $have_hdiutil = 0 ] || return 1
    case $1 in ExFAT:*|*:GPT*) echo "  (skipped on this computer: $1 needs a Mac's hdiutil)"; return 0 ;; esac
    return 1
}

# macOS's opinion of an image the plugin wrote to: fsck (card_fsck NAME FS,
# FS as hdiutil names it: "MS-DOS FAT32", ExFAT)
card_fsck() { fsck_card "$@" || status=1; }
fsck_card() (
    cname=$1; fs=$2
    img=$out/card-$cname.cdr
    if [ $have_hdiutil = 0 ]; then
        # (Linux: fsck.fat on a copy of the partition, as it takes no offset)
        case $fs in ExFAT) echo "  FAIL: an exFAT card needs a Mac's hdiutil"; exit 1 ;; esac
        command -v fsck.fat >/dev/null 2>&1 || { echo "  FAIL: no fsck.fat: install dosfstools (and mtools)"; exit 1; }
        off=$(part_offset "$img")
        dd if="$img" of="$out/fsck-$cname.part" bs=512 skip=$((off / 512)) 2>/dev/null
        fsck_ok=1
        fsck.fat -n "$out/fsck-$cname.part" >"$out/fsck-$cname.log" 2>&1 || { echo "  FAIL: fsck.fat"; fsck_ok=0; }
        rm -f "$out/fsck-$cname.part"
        [ $fsck_ok = 1 ] && [ $# = 2 ] && echo "  fsck.fat: clean"
        [ $fsck_ok = 1 ]
        exit
    fi
    dev=$(hdiutil attach -nomount -readonly "$img" | awk '$1 ~ /s[0-9]+$/ {d = $1} END {print d}')
    whole=${dev%s*}
    fsck_ok=1
    case $fs in ExFAT) fsck_exfat -n "$dev" >"$out/fsck-$cname.log" 2>&1 || { echo "  FAIL: fsck_exfat"; fsck_ok=0; } ;;
                *) fsck_msdos -n "$dev" >"$out/fsck-$cname.log" 2>&1 || { echo "  FAIL: fsck_msdos"; fsck_ok=0; } ;; esac
    detach "$whole"
    [ $fsck_ok = 1 ] && [ $# = 2 ] && echo "  macOS: fsck clean"
    [ $fsck_ok = 1 ]
)

# card_fsck, then the save file's bytes: 512 of them, starting with MAGIC,
# a run count at byte 8 (card_check NAME FS RUNS [/PATH/OF.SAV MAGIC]:
# /SDCARD.SAV and PCSAVE1)
card_check() { check_card "$@" || status=1; }
check_card() (
    cname=$1; fs=$2; runs=$3; save=${4:-/SDCARD.SAV}; magic=${5:-PCSAVE1}
    ok=1
    fsck_card "$cname" "$fs" quiet || ok=0
    img=$out/card-$cname.cdr
    mnt=$out/mnt-$cname
    mkdir -p "$mnt"
    if [ $have_hdiutil = 1 ]; then
        hdiutil attach -quiet -readonly -nobrowse -mountpoint "$mnt" "$img"
        file=$mnt$save
    else
        # (Linux: mtools copies the save out, the partition at its byte offset)
        file=$out/save-$cname.bin
        rm -f "$file"
        MTOOLS_SKIP_CHECK=1 mcopy -n -i "$img@@$(part_offset "$img")" "::$save" "$file" 2>/dev/null || true
    fi
    got=$(python3 -I -c 'import struct,sys; d=open(sys.argv[1],"rb").read(); print(len(d), d[:len(sys.argv[2])].decode(), struct.unpack_from("<I", d, 8)[0])' "$file" "$magic" 2>&1) || true
    [ $have_hdiutil = 0 ] || detach "$mnt"
    if [ "$got" = "512 $magic $runs" ]; then echo "  $([ $have_hdiutil = 1 ] && echo macOS || echo fsck.fat): fsck clean, $save is 512 bytes, run $runs"
    else echo "  FAIL: $save on the card: $got (wanted run $runs)"; ok=0; fi
    [ $ok = 1 ]
)

# test/b2b, made wrong on purpose: the model must fail it with PATTERN
# (b2b_fails NAME LIST_T BLANK_WRITES PATTERN [K]: K, its sound as 100
# writes of K bytes), and MAME see the gaps
b2b_fails() {
    o=$out/$1
    rm -rf "$o"; mkdir -p "$o"
    printf '%s\n' "$1"
    "$kit/test/host/build.sh" "$kit/test/b2b" "$o/run" 2>"$o/build.log" || { echo "  the Mac build FAILED"; status=1; return 0; }
    if PC_OUT=$o PC_END=500 PC_BACK_TO_BACK=1 PC_B2B_T=$2 PC_B2B_VB=$3 PC_B2B_PSG=${5:-0} "$o/run" >"$o/out.txt"; then
        echo "  FAIL: the model passed it"; status=1
    elif grep -q "$4" "$o/out.txt"; then
        echo "  the model fails it, as it should: $(grep -o "$4" "$o/out.txt" | head -1)"
    else
        echo "  FAIL: the model failed it for something else:"; head -3 "$o/out.txt" | sed 's/^/    /'; status=1
    fi
    if [ $have_mame = 1 ] && [ "$3" = 0 ]; then
        "$kit/tools/mame-replay.sh" "$o/lists.bin" "$o" 60 >"$o/mame.log" 2>&1 || true
        if grep -q ' [1-9][0-9]* of them followed by a wait' "$o/mame.log"; then
            echo "  MAME: $(grep -o '[0-9]* of them followed by a wait' "$o/mame.log")"
        else echo "  FAIL in MAME: no wait seen"; tail -3 "$o/mame.log" | sed 's/^/    /'; status=1; fi
    fi
}

# ---- the plugin in src/ (tools/new-plugin.py rewrites this part) ----
# Each run fails on any rule the models see (test/host/host.c). After a
# run's folder, add what your plugin's log must show, as grep -E patterns:
# its note ('note "Saved"'), PSG bytes ('psg 9F'), MIDI ('midi 90 3C').
# Asteroids Deluxe builds lib/'s chips with it. The game itself needs MAME's
# astdelux.zip (rev 3), which never goes in the repo: AD_ZIP=PATH/astdelux.zip
# test/run.sh puts it on a card image for the runs that play the game, and
# deletes the image after. Without AD_ZIP those runs are skipped.
ad="--src ../lib/pokey/pokey.c --src ../lib/avgdvg/avgdvg.c --src ../lib/avgdvg/vgdraw.c --src ../lib/arcade/arc*.c --src ../lib/dips/dips.c --src ../lib/dips/dipscard.c --define AVGDVG_MAXVECT=1200"
# ad_card NAME [ZIP]: a FAT32 card with /ASTDELUX, and the zip in it if given
ad_card() (
    tree=$out/tree-ad
    rm -rf "$tree" "$out/card-$1.cdr"
    mkdir -p "$tree/ASTDELUX"
    [ -z "$2" ] || cp "$2" "$tree/ASTDELUX/astdelux.zip"
    "$kit/tools/mkcard.sh" "$tree" "$out/card-$1.cdr" fat32 mbr >/dev/null
    rm -rf "$tree"
)
# ad_earom NAME [scores] [PATH]: the EAROM file the plugin keeps next to
# the set (PATH, /ASTDELUX/astdelux.nv if not given), as the Mac sees it:
# 64 bytes, and with scores, not all zeros (MAME's start)
ad_earom() (
    fsck_card "$1" "MS-DOS FAT32" quiet || exit 1
    save=${3:-/ASTDELUX/astdelux.nv}
    mnt=$out/mnt-$1
    mkdir -p "$mnt"
    hdiutil attach -quiet -readonly -nobrowse -mountpoint "$mnt" "$out/card-$1.cdr"
    beside=$(cd "$mnt${save%/*}" 2>/dev/null && ls | tr '\n' ' ')
    size=$(wc -c < "$mnt$save" 2>/dev/null | tr -d ' ')
    set=$(python3 -I -c 'import sys; print(sum(b != 0 for b in open(sys.argv[1], "rb").read()))' "$mnt$save" 2>/dev/null)
    detach "$mnt"
    if [ "$size" != 64 ]; then echo "  FAIL: $save on the Mac: ${size:-not there} (its folder: $beside)"; exit 1; fi
    if [ -n "$2" ] && [ "${set:-0}" = 0 ]; then echo "  FAIL: $save is all zeros: no scores kept"; exit 1; fi
    echo "  macOS: fsck clean, $save is 64 bytes, $set of them set (its folder: $beside)"
)
if wanted astdelux-nocard; then
    # set -f: the --src pattern goes to build.sh as it is
    set -f
    # shellcheck disable=SC2086
    PC_END=1500 run astdelux-nocard "$kit/src" $ad 'note "ASTDELUX: no card"' 'back to the menu'
    set +f
fi
if wanted astdelux-noroms; then
    ad_card noroms
    set -f
    # shellcheck disable=SC2086
    PC_CARD=$out/card-noroms.cdr PC_END=2000 run astdelux-noroms "$kit/src" $ad 'note "ASTDELUX 7 missing 036430-02.d1"' 'back to the menu'
    set +f
fi
if wanted astdelux; then
    if [ -z "$AD_ZIP" ]; then echo "astdelux: (skipped: AD_ZIP is MAME's astdelux.zip)"
    else
        ad_card roms "$AD_ZIP"
        set -f
        # a coin, a start, then a turn, thrust, fire, the shield and the
        # second fire button's thrust
        # shellcheck disable=SC2086
        PC_CARD=$out/card-roms.cdr PC_END=9000 PC_SCRIPT="2000:key=* 2150:key= 2500:key=1 2650:key= 3500:joy=left+fire 4000:joy=fire 4300:joy= 4600:joy=up 5000:joy=fire 5200:joy= 5600:joy=down 5700:joy= 6000:joy=fire2 6400:joy=right+fire 7000:joy=" \
            run astdelux "$kit/src" $ad 'note "ASTDELUX [0-9]+/s 0L' 'back to the menu'
        set +f
        ad_earom roms || status=1
        rm -f "$out/card-roms.cdr"
    fi
fi
if wanted astdelux-usb; then
    if [ -z "$AD_ZIP" ]; then echo "astdelux-usb: (skipped: AD_ZIP is MAME's astdelux.zip)"
    else
        ad_card usb "$AD_ZIP"
        set -f
        # a pad's - (coin) and + (start), its d-pad and B (fire), A (thrust), X
        # (shield), then a second pad's B and d-pad
        # shellcheck disable=SC2086
        PC_CARD=$out/card-usb.cdr PC_END=7000 PC_SCRIPT="2000:pad=minus 2150:pad= 2500:pad=plus 2650:pad= 3500:pad=left+south 4200:pad=east 4600:pad=north 4700:pad= 5000:pad=south 5200:pad= 5400:pad2=south+left 5700:pad2= 6800:snap=usb" \
            run astdelux-usb "$kit/src" $ad 'usb: the port is a host' 'note "ASTDELUX [0-9]+/s 0L' 'back to the menu'
        set +f
        rm -f "$out/card-usb.cdr"
    fi
fi
if wanted astdelux-earom; then
    if [ -z "$AD_ZIP" ]; then echo "astdelux-earom: (skipped: AD_ZIP is MAME's astdelux.zip)"
    else
        # the MAME compare's play (test/ad/script.txt), for nearly three
        # minutes: the game ends and writes its high scores to the EAROM,
        # which the plugin keeps on the card a second after the last write.
        # No MAME step: tools/mame-replay.sh plays 120 s of the console here.
        ad_card earom "$AD_ZIP"
        mame_was=$have_mame; have_mame=0
        set -f
        # shellcheck disable=SC2086
        PC_CARD=$out/card-earom.cdr PC_END=170000 PC_SCRIPT="$(python3 -I "$kit/test/ad/script2pc.py" "$kit/test/ad/script.txt")" \
            run astdelux-earom "$kit/src" $ad 'note "ASTDELUX [0-9]+/s 0L' 'back to the menu'
        have_mame=$mame_was
        ad_earom earom scores || status=1
        # and again with those scores: read back, and kept as they are
        # shellcheck disable=SC2086
        PC_CARD=$out/card-earom.cdr PC_END=6000 run astdelux-earom-2 "$kit/src" $ad 'note "ASTDELUX [0-9]+/s 0L' 'back to the menu'
        set +f
        ad_earom earom scores || status=1
        rm -f "$out/card-earom.cdr"
    fi
fi
# The set the menu found (firmware 1.11, PC_NEED0) when it isn't Asteroids
# Deluxe's: the screen says which files are missing, and the menu is told
# it was the wrong one (cvsd_need_bad), so it asks for another next time
if wanted astdelux-wrong; then
    tree=$out/tree-ad-wrong
    rm -rf "$tree"; mkdir -p "$tree/MAME"
    python3 -I -c 'import sys, zipfile; zipfile.ZipFile(sys.argv[1], "w").writestr("readme.txt", "not a ROM")' "$tree/MAME/astdelux.zip"
    "$kit/tools/mkcard.sh" "$tree" "$out/card-wrong.cdr" fat32 mbr >/dev/null
    set -f
    # shellcheck disable=SC2086
    PC_CARD=$out/card-wrong.cdr PC_NEED0=/MAME/astdelux.zip PC_END=2000 run astdelux-wrong "$kit/src" $ad \
        'note "ASTDELUX 7 missing 036430-02.d1"' 'cvsd_need_bad\(0\): /MAME/astdelux.zip'
    set +f
    rm -f "$out/card-wrong.cdr"
fi
# With ASTDELUX_ZIP=astdelux.zip (the user's own set; AD_ZIP does too): the
# set where the menu found it, in a folder of the user's own, and the
# EAROM made next to it
if wanted astdelux-need; then
    need_zip=${ASTDELUX_ZIP:-$AD_ZIP}
    if [ -z "$need_zip" ]; then echo "astdelux-need: (skipped: ASTDELUX_ZIP is MAME's astdelux.zip)"
    else
        tree=$out/tree-ad-need
        rm -rf "$tree"; mkdir -p "$tree/MAME/roms"
        cp "$need_zip" "$tree/MAME/roms/astdelux.zip"
        "$kit/tools/mkcard.sh" "$tree" "$out/card-need.cdr" fat32 mbr >/dev/null
        rm -rf "$tree"
        set -f
        # shellcheck disable=SC2086
        PC_CARD=$out/card-need.cdr PC_NEED0=/MAME/roms/astdelux.zip PC_END=4000 \
            run astdelux-need "$kit/src" $ad 'note "ASTDELUX [0-9]+/s'
        set +f
        ad_earom need "" /MAME/roms/astdelux.nv || status=1
        rm -f "$out/card-need.cdr"
    fi
fi
# With AD_ZIP: the settings page (keypad 3, lib/dips). The game reads its
# switches as it runs (DIPS_LIVE): a change goes into the board, which
# carries on, with no restart. The ships left are counted under player 1's
# score (ad_ships): 2 for MAME's Lives 2-4, 5 for 5-7.
#   astdelux-dips       the page opened in the attract mode, Lives set to
#                       5-7, closed with 3: astdelux.dip made next to the
#                       set (16 bytes), fsck is clean, and the next game has
#                       5 ships
#   astdelux-dips-kept  the same card again, the page left shut: 5 ships
#   astdelux-dips-none  a card whose page is never opened: no file, 2 ships
#   astdelux-dips-menu  the file as firmware 1.14's menu makes it (16
#                       zeros): the page opens at MAME's defaults (the same
#                       page as with no file), the language set to German,
#                       closed with fire: written into it, and the attract
#                       mode in German at once
ad_ships() {        # the ships left under player 1's score, in a snapshot
    python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1]); import png256
w, h, rows = png256.read(sys.argv[2])
row = [rows[14][x] != (0, 0, 0) for x in range(24, 128)]
print(sum(1 for i, on in enumerate(row) if on and (i == 0 or not row[i - 1])))' "$kit/tools" "$1"
}
ad_dip() {          # ad_dip CARD: astdelux.dip's size and bytes in /ARCADE ("none": not there)
    mnt=$out/mnt-ad-dips; mkdir -p "$mnt"
    hdiutil attach -quiet -readonly -nobrowse -mountpoint "$mnt" "$1"
    if [ -e "$mnt/ARCADE/astdelux.dip" ]; then echo "$(wc -c < "$mnt/ARCADE/astdelux.dip" | tr -d ' ') $(od -An -tx1 "$mnt/ARCADE/astdelux.dip" | tr -d ' \n')"
    else echo none; fi
    detach "$mnt"
}
want_dip() {        # want_dip CARD WHAT BYTES
    got=$(ad_dip "$1")
    if [ "$got" = "$3" ]; then echo "  macOS: astdelux.dip $2: $got"; else echo "  FAIL: astdelux.dip is $got, not $3 ($2)"; status=1; fi
}
want_ships() {      # want_ships RUN SNAP N
    got=$(ad_ships "$out/$1/$2.png")
    if [ "$got" = "$3" ]; then echo "  the game: $3 ships ($2.png)"; else echo "  FAIL: $got ships in $out/$1/$2.png, not $3"; status=1; fi
}
if wanted astdelux-dips; then
    if [ -z "$AD_ZIP" ]; then echo "astdelux-dips: (skipped: AD_ZIP is MAME's astdelux.zip)"
    else
        for t in dips menu; do
            tree=$out/tree-ad-$t
            rm -rf "$tree"; mkdir -p "$tree/ARCADE" "$tree/PLUGINS/ARCADE"
            cp "$AD_ZIP" "$tree/ARCADE/astdelux.zip"
        done
        head -c 16 /dev/zero > "$out/tree-ad-menu/ARCADE/astdelux.dip"
        "$kit/tools/mkcard.sh" "$out/tree-ad-dips" "$out/card-ad-dips.cdr" fat32 mbr >/dev/null
        cp "$out/card-ad-dips.cdr" "$out/card-ad-nodips.cdr"
        "$kit/tools/mkcard.sh" "$out/tree-ad-menu" "$out/card-ad-menu.cdr" fat32 mbr >/dev/null
        rm -rf "$out/tree-ad-dips" "$out/tree-ad-menu"
        five="16 4449505301020cfd0000000000000078"      # DIPS, 1, 2 ports, DSW1 0c (Lives 5-7), DSW2 fd, the check
        german="16 44495053010201fd0000000000000075"    # DSW1 01 (German)
        set -f
        # shellcheck disable=SC2086
        PC_CARD=$out/card-ad-dips.cdr PC_NEED0=/ARCADE/astdelux.zip PC_END=9000 PC_SCRIPT="2000:key=3 2100:key= 2500:snap=page 2600:joy=down 2700:joy= 2800:joy=right 2900:joy= 3000:joy=right 3100:joy= 3200:joy=right 3300:joy= 3500:snap=changed 3600:key=3 3700:key= 4000:snap=back 6000:key=* 6150:key= 6500:key=1 6650:key= 8000:snap=ships" \
            run astdelux-dips "$kit/src" $ad 'note "ASTDELUX [0-9]+/s 0L'
        want_dip "$out/card-ad-dips.cdr" "has Lives 5-7" "$five"
        card_fsck ad-dips "MS-DOS FAT32"
        want_ships astdelux-dips ships 5
        # shellcheck disable=SC2086
        PC_CARD=$out/card-ad-dips.cdr PC_NEED0=/ARCADE/astdelux.zip PC_END=6000 PC_SCRIPT="2000:key=* 2150:key= 2500:key=1 2650:key= 4500:snap=ships" \
            run astdelux-dips-kept "$kit/src" $ad 'note "ASTDELUX [0-9]+/s 0L'
        want_ships astdelux-dips-kept ships 5
        # shellcheck disable=SC2086
        PC_CARD=$out/card-ad-nodips.cdr PC_NEED0=/ARCADE/astdelux.zip PC_END=6000 PC_SCRIPT="2000:key=* 2150:key= 2500:key=1 2650:key= 4500:snap=ships" \
            run astdelux-dips-none "$kit/src" $ad 'note "ASTDELUX [0-9]+/s 0L'
        want_ships astdelux-dips-none ships 2
        want_dip "$out/card-ad-nodips.cdr" "not made" none
        # shellcheck disable=SC2086
        PC_CARD=$out/card-ad-menu.cdr PC_NEED0=/ARCADE/astdelux.zip PC_END=6000 PC_SCRIPT="2000:key=3 2100:key= 2500:snap=page 2600:joy=right 2700:joy= 3000:snap=changed 3100:joy=fire 3200:joy= 5800:snap=back" \
            run astdelux-dips-menu "$kit/src" $ad 'note "ASTDELUX [0-9]+/s 0L'
        set +f
        want_dip "$out/card-ad-menu.cdr" "the menu's, now German" "$german"
        card_fsck ad-menu "MS-DOS FAT32"
        if python3 -I "$kit/tools/png256.py" same "$out/astdelux-dips/page.png" "$out/astdelux-dips-menu/page.png" >/dev/null 2>&1
        then echo "  astdelux-dips-menu: the menu's file opens the page at MAME's defaults, as no file does"
        else echo "  FAIL: astdelux-dips-menu/page.png isn't astdelux-dips/page.png"; status=1; fi
        rm -f "$out/card-ad-dips.cdr" "$out/card-ad-nodips.cdr" "$out/card-ad-menu.cdr"
    fi
fi
# ---- the examples ----
# (left out with examples/: tools/new-plugin.py --examples keeps them)

[ $status = 0 ] && if [ $have_mame = 1 ]; then echo "all checks passed (pictures: $out/*/screen.png)"
else echo "all checks passed on the models, with no MAME step (above: why) (pictures: $out/*/screen.png)"; fi
exit $status
