0.1.6-dips (a test build, not a release):

- Keypad 3, or a USB pad's Home button, opens the game's settings: the language, lives, difficulty, the bonus ship and the price of a game, as the arcade's DIP switches. They're kept in `astdelux.dip` next to the set. A change takes as the game runs, with no restart: the language at once, the lives and the bonus from the next game.
- lib/dips from the kit's 8e28ceb.

Changes since 0.1.2:

- Your MAME set can go anywhere on the card now. With cart firmware 1.11 or later, the cart looks for `/ARCADE/astdelux.zip`, and if it isn't there it asks you to pick the set once and remembers where it is. With older firmware it looks only in `/ARCADE` and `/ASTDELUX`.
- High scores are now kept in `astdelux.nv` next to the set. Earlier versions kept them in `/ASTDELUX/EAROM`. To keep your scores, copy that file next to the set as `astdelux.nv`.
- More USB pads work: Xbox 360, Xbox One and Series pads, and the Logitech F310 in either mode. Pads that showed up but never sent their buttons work now too. The Xbox pad support is ported from OGX-Mini (MIT).
- Fixes the full-screen flashes and most of the stray lines on consoles without the Super Game Module.

Source: https://github.com/plasticbugs/parrot-plugin-astdelux/tree/v0.1.5
