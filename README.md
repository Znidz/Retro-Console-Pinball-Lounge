<p align="center"><img src="docs/images/logo.png" width="260" alt="A wizard in glowing orange dots, a pinball above his hand and a flipper on each arm, over the letters RCPL"></p>

# Retro Console Pinball Lounge

**Console pinball games on your phone, with the whole table on one screen.**

On the original consoles a small window scrolled after the ball. Here you see the full table, top to bottom.

**[Download](../../releases/tag/latest)** the Android APK (Android 8.0 or later, 64-bit ARM), or `pinball-lounge.zip` for [PortMaster handhelds](#portmaster-handhelds) such as the R36S.

> **You need your own ROMs.** No game is included here or in the app. Please don't add ROMs to this repository, its issues or its releases.

## What it does

1. Shows the whole table at once, or a closer view that follows the ball.
2. Plays ten games:
   - **Game Boy:** Kirby's Pinball Land, Revenge of the 'Gator
   - **Game Boy Color:** Pokémon Pinball, Pokémon Pinball Generations, Super Robot Pinball, Little Mermaid II: Pinball Frenzy
   - **Game Boy Advance:** Pokémon Pinball: Ruby & Sapphire
   - **Mega Drive:** Psycho Pinball, Devil Crash MD
   - **Super Nintendo:** Battle Pinball
3. Keeps the rest of the table moving while the ball is elsewhere, which the consoles didn't.
4. Leaves the physics, rules and scoring as they were.
5. Vibrates according to what the ball hit, and how hard.
6. Has buttons styled after each console. You can also hide them and tap the screen, or use a gamepad.
7. Includes a few screen filters: Game Boy dots and LCDs, scanlines, and televisions on S-Video or RF.
8. Has [online leaderboards](https://pinball-scores-7hz.pages.dev) for the day, week, month and all time, if you want them. There's no account, just a nickname.
9. Finds the games in your ROM folder, applies colour patches, and picks up each game where you left off.
10. Also runs on the R36S and similar handhelds through PortMaster, upright if you like. This one is still a test version.

## Screenshots

Each game as **WHOLE TABLE**, and at **FULL WIDTH**, which follows the ball:

<p>
<a href="docs/images/kirby.png"><img src="docs/images/kirby.png" width="280" alt="Kirby's Pinball Land DX: the whole table, and full width"></a>
<a href="docs/images/gator.png"><img src="docs/images/gator.png" width="280" alt="Revenge of the 'Gator Gold: the whole table, and full width"></a>
<a href="docs/images/psycho.png"><img src="docs/images/psycho.png" width="280" alt="Psycho Pinball: the whole table, and full width"></a>
<a href="docs/images/devil-crash.png"><img src="docs/images/devil-crash.png" width="280" alt="Devil Crash MD: the whole table, and full width"></a>
<a href="docs/images/battle.png"><img src="docs/images/battle.png" width="280" alt="Battle Pinball: the whole table, and full width"></a>
</p>

These tables are close to the shape of a phone, so the two views are nearly the same:

<p>
<a href="docs/images/pokemon.png"><img src="docs/images/pokemon.png" width="160" alt="Pokémon Pinball"></a>
<a href="docs/images/generations.png"><img src="docs/images/generations.png" width="160" alt="Pokémon Pinball Generations, the Gold table"></a>
<a href="docs/images/super-robot.png"><img src="docs/images/super-robot.png" width="160" alt="Super Robot Pinball"></a>
<a href="docs/images/little-mermaid.png"><img src="docs/images/little-mermaid.png" width="160" alt="Little Mermaid II"></a>
<a href="docs/images/ruby-sapphire.png"><img src="docs/images/ruby-sapphire.png" width="160" alt="Pokémon Pinball: Ruby &amp; Sapphire"></a>
</p>

## Compatible games

| Console | Game | Version of the ROM | On screen |
|---|---|---|---|
| Game Boy Color | Pokémon Pinball | USA, Australia: exactly this one | Both halves of each table together |
| | Pokémon Pinball Generations 1.6 | The one above and the 1.6 patch: exactly this one | The same. It takes the original's place in the list |
| | Super Robot Pinball | Japan, with the English patch | The whole table |
| | Little Mermaid II: Pinball Frenzy | USA | The whole table |
| Game Boy | Kirby's Pinball Land | USA, Europe; or with the DX colour patch | Three floors in one table |
| | Revenge of the 'Gator | USA, Europe; or with the Gator Gold colour patch | Four floors in one table |
| Mega Drive | Psycho Pinball | Europe | The whole table, the score display above it |
| | Devil Crash MD | Japan | The whole table, the score above it |
| Super Nintendo | Battle Pinball | Japan | Each stage's three boards stacked as one table; the enemy's board alone, at full width |
| Game Boy Advance | Pokémon Pinball: Ruby & Sapphire | USA | Each table whole, the score, timer, coins and balls in a bar under it |

**[docs/ROMS.md](docs/ROMS.md)** has the size and checksum of each, and says what happens with other versions. Bonus stages, boss floors and menus are the game's own screens, centred.

## Getting started

1. Install the APK from the [Releases page](../../releases/tag/latest). Android may ask you to allow apps from this source.
2. **+ ADD GAMES** takes ROMs, patches or zips. **+ ADD FOLDER** adds every game in a folder, and looks there again at each start.
3. Pick a game and play.

Games are recognised by what is in the file, not by its name. A **colour patch** (Kirby's Pinball Land DX, Revenge of the 'Gator Gold) is added like a ROM, before or after its game; your original ROM is kept. An IPS patch added before its ROM needs the game's name in its file name (kirby, gator, mermaid).

## Playing

| On the table | Touch | Gamepad |
|---|---|---|
| Left flipper | Bottom left of the screen | LB, LT, d-pad left |
| Right flipper | Bottom right of the screen | RB, RT, A |
| Bump the table | The TILT pad (nothing in 'Gator, which has no tilt) | B, X, Y, d-pad down |
| Plunger, on the Mega Drive and Super Nintendo | Hold the right flipper, let go | The same |

**In the menu:**

- **VIEW:** WHOLE TABLE or FULL WIDTH, remembered for each game.
- **SIDES:** what is beside a narrow table: BLUR, FRAME or WALLS, CONSOLE (Game Boy games), BLANK.
- **CONTROLS:** SHOWN, HIDDEN (tap the bottom corners for the flippers, swipe above them or move the phone to nudge) or FLIPPAD.
- **VIBRATION:** FULL, LIGHT or OFF.
- **SCREEN FILTER:** DOT, LCD, GAME BOY COLOR or GAME BOY GREEN for the Game Boy games; SCANLINES, CRT S-VIDEO or CRT RF for the Mega Drive and Super Nintendo. GAME BOY GREEN (Kirby, 'Gator) plays the game without its colour patch, with its own save, and needs the original ROM.
- **QUICK SAVE**, sound and motion tilt.

### Leaderboard

Set a **NAME** in the menu and your scores are sent as each game ends; **LEADERBOARD** shows the ten best of today, this week, this month and all time. Without a name nothing is sent. Only the name, the game and the score are, and everyone can see them, so a nickname is best. A game continued from a quick save does not count.

On a handheld, **LEADERBOARD** shows a QR code: scan it with a phone to send your best score.

### 8BitDo FlipPad

<a href="docs/images/flippad.png"><img src="docs/images/flippad.png" width="140" align="right" alt="FLIPPAD mode: the game in the upper part of the phone, a sketch of the pad over the lower part"></a>

With **CONTROLS: FLIPPAD** the game stays above the [8BitDo FlipPad](https://www.8bitdo.com/flippad), a gamepad that folds over the lower part of the screen. If the edge is off, **PAD EDGE** moves it by up to 6 mm. Worked out from measurements for a Pixel 7a, not tried with a pad yet. (The pad in the picture is a sketch.)

<br clear="right">

## PortMaster handhelds

A test version, made for 640 × 480 screens such as the R36S's; other sizes work too. It is not in PortMaster's catalogue.

1. Unzip `pinball-lounge.zip` from the [Releases page](../../releases/tag/latest) into `roms/ports`. PortMaster must be installed.
2. Copy your ROMs into `roms/ports/pinball-lounge/roms`.
3. Refresh the list of games and start it from Ports.

To hold the handheld upright, press SELECT and set **TURN THE PICTURE** to RIGHT or LEFT. The buttons are in [its own README](platform/portmaster/port/pinball-lounge/README.md).

## Good to know

- The Mega Drive, Super Nintendo and Game Boy Advance games run several copies of the console at once. On a device too slow for that, the far parts of a table show as they were last seen, so that the game keeps its speed.
- Tested in a simulated phone, and little on real ones. If something looks wrong, open an issue with the game's name and what was happening (on a handheld, with `log.txt`). Please don't attach ROMs.
- There is code for Windows, macOS and Linux (Game Boy and Game Boy Color games only, less tested) and for the iPhone (untried): see [README-Pinball-NS.md](README-Pinball-NS.md).

What changed in each version is in the [commits](../../commits/main).

## Support

The app is free, and nothing in it is held back. If you'd like to support me in making things like this, you can [buy me a coffee](https://buymeacoffee.com/znidz). It's appreciated, never expected.

## For developers

Written in C, a fork of [Pinball NS](https://github.com/ReiniShari/Pinball-NS). Start with [AGENTS.md](AGENTS.md): the rules, the commands, a map of the files. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) says how it works, [docs/FORKING.md](docs/FORKING.md) what to change and which licences to follow if you publish a fork. **Neither Pinball NS nor this fork has a licence for its own code**, and Genesis Plus GX does not allow commercial use.

## Credits

Pinball NS by Reinhard Sharapov (2026): its emulator core, hooks, interface and phone controls. The control layout of the phone versions follows a design by Gianchy3000. Pokémon Pinball Generations by RainbowDevs.

Genesis Plus GX: Copyright 1998-2003 Charles MacDonald, Copyright 2007-2026 Eke-Eke, some portions copyright Nicola Salmoria and the MAME team; all rights reserved under its licence (`src/md/gpgx/LICENSE.txt`).

The screen filters come from public domain shaders of RetroArch's collection: the television from Timothy Lottes' CRTS (as adapted by hunterk), the Game Boy Color from Gigaherz's lcd3x and from gbc-color by hunterk and Pokefan531. All were changed for this.

LakeSnes: Copyright 2021-2023 angelo_wf, 2024-2025 dinkc64 and contributors, MIT licence (`src/sn/lakesnes/LICENSE.txt`).

mGBA: Copyright 2013-2025 Jeffrey Pfau and contributors, Mozilla Public License 2.0 (`src/ag/mgba/LICENSE.txt`).

Where Pokémon Ruby & Sapphire keeps its camera, ball and score was learnt from [pret's decompilation](https://github.com/pret/pokepinballrs) of the game and from JVPPBPort, a port made from it. None of their code is here.

Super Robot Pinball © 1999 Banpresto, developed by Jupiter. Psycho Pinball © 1994 Codemasters Software Co. Ltd. Devil Crash MD © 1990 Naxat Soft, 1991 Technosoft. Battle Pinball © 1995 Banpresto and the owners of its characters. Pokémon Pinball © 1995-1999 Nintendo, Creatures Inc., GAME FREAK inc. © 1999 HAL Laboratory, Inc., Jupiter Corp. Pokémon Pinball: Ruby & Sapphire © 2003 Nintendo, Creatures Inc., GAME FREAK inc., Jupiter Corp. Super Nintendo, Game Boy, Game Boy Color and Game Boy Advance are trademarks of Nintendo. Mega Drive and Genesis are trademarks of Sega. This project contains no part of any game; the screenshots above are of the app playing them, and belong to the owners of the games.
