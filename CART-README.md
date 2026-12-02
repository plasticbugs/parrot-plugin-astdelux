# Asteroids Deluxe

Atari's Asteroids Deluxe (1980) on the ColecoVision. It runs the arcade game's own program from your MAME set, with its sound, and draws its vector picture on the TV in cyan, like the arcade's screen.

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

BSD 3-Clause. Source: <https://github.com/plasticbugs/parrot-plugin-astdelux>
