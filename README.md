# Asteroids Deluxe

Atari's Asteroids Deluxe (1980) on the ColecoVision. It runs the arcade game's program from your MAME set, with its sound, and draws its vector picture on the TV in cyan, like the arcade's screen.

## Controls

- Stick left and right: turn
- Stick up, or the right fire button: thrust
- Left fire button: fire
- Stick down, or 0 on the keypad: shield
- \* or #: coin
- 1 or 2: start a game for one or two players
- 3 (or a USB pad's Home button): the game's settings, its DIP switches. The stick picks one and changes it, fire or 3 goes back, and 0 puts back the factory's settings. A change takes as the game runs, with no restart: the language at once, the lives and the bonus from the next game.
- RESET, or both fire buttons and \* held for 2 seconds: back to the cart's menu

Two players take turns, as on the arcade machine.

A USB game pad works too: the d-pad or left stick turns, thrusts (up) and shields (down), B fires, A thrusts, X, Y and the shoulder buttons shield, - is a coin and + starts a game. Two pads can be plugged in at once, so each player can have one. Pads need a powered USB hub between them and the cart.

## What it needs

- MAME's `astdelux.zip` (Asteroids Deluxe, rev 3). It can go anywhere on the card, as `astdelux.zip` or as its loose files. The cart looks for `/ARCADE/astdelux.zip` first. If it isn't there, the cart asks you to pick it the first time and remembers where it is. For loose files, pick any one of them. If any are missing, the plugin says which. Cart firmware older than 1.11 looks only in `/ARCADE` and `/ASTDELUX`.
- The high scores are kept in `astdelux.nv` next to the set. It's the same file as MAME's `nvram/astdelux/earom`, so you can copy it between the two. Older versions kept them in `/ASTDELUX/EAROM`. To keep those scores, copy that file next to the set as `astdelux.nv`.
- The settings are kept in `astdelux.dip` next to the set, made the first time you change one. Until then the DIP switches are MAME's defaults: English, lives 2-4, 1 coin 1 credit, easy, a bonus ship at 10000.

## Next to the arcade

- The picture is 240 by 181 pixels in one colour, so the lines are stepped, and the dim and bright lines look the same.
- The small text (the high score at the top, BONUS AT and the copyright) is drawn twice its size, so it can be read on a TV.
- The shots are 2 by 2 pixels.

## Credits

- Asteroids Deluxe's machine, from MAME 0.288's `asteroid.cpp` (Brad Oliver, Bernd Wiebelt, Allard van der Bas), its sound from `asteroid_a.cpp` (K.Wilkins) and its EAROM from `er2055.cpp` (Aaron Giles), BSD 3-Clause: <https://github.com/mamedev/mame>
- The 6502 (Olivier Galibert), POKEY (Brad Oliver, Eric Smith, Juergen Buchmueller), vector generator (Mathis Rosenhauer), discrete sound (K.Wilkins, Couriersud, Derrick Renaud, Frank Palazzolo) and scheduler (Aaron Giles), from MAME 0.288, BSD 3-Clause: <https://github.com/mamedev/mame>
- Parrot Cart plugin template and SDK, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-template>
- TinyUSB, by Ha Thach and contributors, MIT: <https://github.com/hathach/tinyusb>
- OGX-Mini's Xbox pad drivers, by wiredOpposite, OpenStickCommunity, Jason Skuby and Ryan Wendland, MIT: <https://github.com/wiredopposite/OGX-Mini>
- Raspberry Pi Pico SDK, BSD 3-Clause: <https://github.com/raspberrypi/pico-sdk>

Asteroids Deluxe is a trademark of its owner. This plugin isn't made or approved by them. It has none of the game's ROMs, so you need your own.

## License

BSD 3-Clause. See LICENSE. THIRD-PARTY.md lists the parts that came from other projects. Source: <https://github.com/plasticbugs/parrot-plugin-astdelux>

## Building

`CART-README.md` is the part of this file the cart shows. To build `build/ASTDELUX.CVP`:

```sh
cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
ninja -C build
```

The plugin runs at 200 MHz (`CLOCK 200`).

## Testing

- `test/run.sh astdelux-nocard astdelux-noroms` runs it on the kit's model of the console, and in MAME with the real kernel if MAME has the ColecoVision BIOS.
- `AD_ZIP=PATH/astdelux.zip test/run.sh astdelux astdelux-usb astdelux-earom` plays the game on the model too, from a card image with the zip on it, and checks that the high scores are kept on the card and read back. The image is deleted after.
- `ASTDELUX_ZIP=PATH/astdelux.zip test/run.sh astdelux-need astdelux-wrong` reads the set where the menu found it, in a folder of its own, with the high scores made next to it, and gives the plugin a zip that isn't Asteroids Deluxe's set. `astdelux-wrong` needs no ROMs.
- `AD_ZIP=PATH/astdelux.zip test/run.sh astdelux-dips` tries the settings page on the console's model: Lives 5-7 set and kept in `astdelux.dip`, 5 ships in the next game, the same card again with the page left shut, a card whose page was never opened, and the file as cart firmware 1.14 makes it, changed to German.
- `test/ad/adcompare.sh PATH/astdelux.zip 3000` checks the board against MAME 0.288's astdelux, headless: every instruction, the RAM, the writes to the sound chips and the vector generator with their times, the sound and the pictures. With `AD_DSW="6d fe"` it does the same with the DIP switches set (German, lives 5-7, hard, a bonus at 12000, 1 coin 2 credits), MAME given them through a cfg file. The board is MAME's there too, every instruction and write, but the sound falls under the 0.97 line (0.75): with more ships the game lasts the whole run, and MAME's recording clips its loud parts (5% of its samples). Lives 5-7 alone (`AD_DSW="0c fd"`) gives 0.94.
- `tools/loudness.sh src 30 "$(cat test/ad/loud.script)"`, with the `--src` and `--define` options in `test/run.sh`'s `ad=` and `PC_CARD` set to a card image with the zip, measures how loud it is next to a cartridge.
- `test/bench.c` is the work of each list for `tools/armcount`, to count it on a model of the cart's processor:

```sh
tools/armcount/build.sh /tmp/bench.elf test/bench.c src/adcv.c lib/avgdvg/vgdraw.c \
    lib/arcade/arclist.c lib/arcade/arcdac.c lib/arcade/arcscreen.c lib/arcade/arcroms.c \
    sdk/firmware/revc/sdk/swzip.c --hot src/adboard.c lib/pokey/pokey.c lib/avgdvg/avgdvg.c \
    -- -Isrc -DAVGDVG_MAXVECT=1200
python3 tools/armcount/armcount.py /tmp/bench.elf --load bench_data=PATH/astdelux.zip --lists 1950 --mhz 150,200
```

(armcount needs its Python packages: `tools/armcount/requirements.txt`.)
