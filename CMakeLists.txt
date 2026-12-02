# Asteroids Deluxe: Atari's Asteroids Deluxe (1981) on the ColecoVision, from your own MAME set.
#
#   cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
#   ninja -C build                     -> build/ASTDELUX.CVP
#
# and copy the .CVP into the card's /PLUGINS folder (docs/getting-started.md).
# Made by tools/new-plugin.py.
cmake_minimum_required(VERSION 3.13)
include(cmake/parrotcart.cmake)
project(asteroids_deluxe C CXX ASM)
parrotcart_init()

# The same source makes the same file, whenever and wherever it's built (your
# Mac today, GitHub's release build tomorrow): __DATE__ and __TIME__ come from
# SOURCE_DATE_EPOCH, fixed here (2026-11-29).
set(BUILD_EPOCH 1795910400)
set(CMAKE_C_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})
set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})

add_executable(asteroids_deluxe src/main.c src/adboard.c src/adcv.c
    lib/pokey/pokey.c lib/avgdvg/avgdvg.c lib/avgdvg/vgdraw.c
    lib/arcade/arclist.c lib/arcade/arcdac.c lib/arcade/arcscreen.c lib/arcade/arcroms.c
    lib/dips/dips.c lib/dips/dipscard.c
    ${PARROTCART_SDK}/sdk/swzip.c)
# lists with samples, back to back (lib/arcade/README.md)
parrotcart_frames(asteroids_deluxe BACK_TO_BACK)
# the DVG's points held between pictures: Asteroids Deluxe holds at most
# 799 (lib/avgdvg/README.md); every file that includes avgdvg.h sees this
target_compile_definitions(asteroids_deluxe PRIVATE AVGDVG_MAXVECT=1200)
# the board and its chips at -O3, each file's variables from one base
# (references/porting.md, "Memory and the build")
set_source_files_properties(src/adboard.c lib/pokey/pokey.c lib/avgdvg/avgdvg.c
    PROPERTIES COMPILE_OPTIONS "-O3;-fno-data-sections")

# The features (docs/features.md). Each one links its code, sets up the
# USB port with only what it needs, and puts its flag in the .CVP's USES:
#   PADS KEYBOARD MOUSE MIDI_IN   the USB port as a host, through a powered hub
#   MIDI_OUT                      the USB port as a MIDI device, on a computer
#   PSRAM                         the 8 MB PSRAM
#   CARD                          the card: files and saves (a plugin with
#                                 OPENS needs it to read its file)
# To add one later, add its word here and its code to src/main.c.
cvcart_features(asteroids_deluxe PADS CARD)

# The plugin (docs/plugin-rules.md): the ID is yours for good; the version
# is the release's tag without its v.
cvcart_plugin(asteroids_deluxe ID parrotcart.astdelux NAME "Asteroids Deluxe" VERSION 0.1.6 BY "Parrot Cart"
              ICON src/icon.txt README CART-README.md FILE ASTDELUX.CVP
              NEEDS /ARCADE/astdelux.zip USES dips CLOCK 200)
