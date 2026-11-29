The first release.

- Asteroids Deluxe from your own MAME set. Put `astdelux.zip` (rev 3) in `/ASTDELUX` on the card and the plugin in `/PLUGINS/ARCADE`.
- It runs the arcade game's program with its sound, and draws the vector picture on the TV in cyan.
- One or two players take turns, with the console's controllers or USB pads on a powered hub.
- The high scores are kept on the card, in the same file MAME uses.
- It runs the cart at 200 MHz.

It's made with MAME 0.288's Asteroids Deluxe driver and chips (BSD 3-Clause), the Parrot Cart plugin template and SDK (MIT), TinyUSB (MIT) and the Raspberry Pi Pico SDK (BSD 3-Clause). The README and THIRD-PARTY.md have the full credits. The plugin has no ROMs in it.

Source: https://github.com/plasticbugs/parrot-plugin-astdelux/tree/v0.1.1
