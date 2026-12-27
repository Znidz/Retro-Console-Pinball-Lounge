# Retro Console Pinball Lounge

Console pinball games from your own ROMs, with the whole table on the screen at once, or a close-up that follows the ball. **No game is
included.** Test version: not in PortMaster's catalogue.

## Installing

1. Unzip `pinball-lounge.zip` into the `ports` folder of the card with your games: `roms/ports/Retro Console Pinball Lounge.sh` and the
   folder `roms/ports/pinball-lounge`. PortMaster must be installed.
2. Copy your ROMs into `roms/ports/pinball-lounge/roms`, with any names. Games already in the `gb`, `gbc`, `megadrive`, `genesis`,
   `snes` or `gba` folders are found if their file's name says pinball, gator, devil, psycho or frenzy.
3. Refresh the list of games, and start it from Ports.

Games: Pokemon Pinball, Super Robot Pinball, The Little Mermaid II: Pinball Frenzy, Kirby's Pinball Land, Revenge of the 'Gator, Psycho
Pinball, Devil Crash MD, Battle Pinball, Pokemon Pinball Ruby & Sapphire (it starts in CLOSE-UP: WHOLE TABLE asks more of the handheld).

## Controls

| Button | On a table |
|--|--|
| L1, L2, left arrow | left flipper |
| R1, R2, A | right flipper |
| Right stick, pulled down and let go | plunger |
| Left stick, pushed | nudge the table |
| Down arrow, A, B, START | what they do in the game |
| Y | the console's SELECT |
| A stick pressed in | WHOLE TABLE (WIDE VIEW for the tables higher than the screen) or CLOSE-UP |
| SELECT | menu: view, width (original, TV, stretched), screen (Game Boy, Game Boy Color, television...), quick save, change game, turn the picture, sides, swap A and B, low pass filter (a softer sound: off, light, strong), speed counter, leaderboard (a QR code to scan with a phone), your name for it; the version is on its last row |
| SELECT + START | save and quit |

SCREEN: GAME BOY GREEN, for Kirby and 'Gator, plays the original ROM: put it in the folder beside the colour one.

Each game remembers its view, and goes on where it was left. `log.txt` has the speed of the last run.

## Thanks

A fork of [Pinball NS](https://github.com/ReiniShari/Pinball-NS) by ReiniShari. With Genesis Plus GX (Charles MacDonald, Eke-Eke; not for
commercial use) and LakeSnes (elzo_d, MIT) and mGBA (Jeffrey Pfau, MPL 2.0): see `licenses`. Source: https://github.com/Znidz/Retro-Console-Pinball-Lounge
