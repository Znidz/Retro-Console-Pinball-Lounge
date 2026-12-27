# Retro Console Pinball Lounge

**Console pinball games on your phone, with the whole table on one screen.**

On the original consoles you saw a small window that scrolled after the ball. Here you see the full table, top to bottom, on a tall phone screen. The games themselves are unchanged: physics, rules and scoring are the originals'.

**[Download the latest Android APK](../../releases/tag/latest)** (Android 8.0 or later, 64-bit ARM). On the same page: `pinball-lounge.zip`, a test version for PortMaster handhelds such as the R36S ([how to install it](#portmaster-handhelds)).

> **You need your own ROMs.** No game is included here or in the app. Please don't add ROMs to this repository, its issues or its releases.

## Screenshots

**VIEW: WHOLE TABLE** shows everything at once. **VIEW: FULL WIDTH** fills the width of the phone and follows the ball. The same moment in both:

<table>
<tr>
<th></th>
<th>Kirby's Pinball Land DX</th>
<th>Revenge of the 'Gator Gold</th>
<th>Psycho Pinball</th>
<th>Devil Crash MD</th>
<th>Battle Pinball</th>
</tr>
<tr>
<th>Whole table</th>
<td><a href="docs/images/kirby-whole.png"><img src="docs/images/kirby-whole.png" width="150" alt="Kirby's Pinball Land DX, the whole table"></a></td>
<td><a href="docs/images/gator-whole.png"><img src="docs/images/gator-whole.png" width="150" alt="Revenge of the 'Gator Gold, the whole table"></a></td>
<td><a href="docs/images/psycho-whole.png"><img src="docs/images/psycho-whole.png" width="150" alt="Psycho Pinball, the whole table"></a></td>
<td><a href="docs/images/devil-crash-whole.png"><img src="docs/images/devil-crash-whole.png" width="150" alt="Devil Crash MD, the whole table"></a></td>
<td><a href="docs/images/battle-whole.png"><img src="docs/images/battle-whole.png" width="150" alt="Battle Pinball, the whole table"></a></td>
</tr>
<tr>
<th>Full width</th>
<td><a href="docs/images/kirby-full.png"><img src="docs/images/kirby-full.png" width="150" alt="Kirby's Pinball Land DX, at full width"></a></td>
<td><a href="docs/images/gator-full.png"><img src="docs/images/gator-full.png" width="150" alt="Revenge of the 'Gator Gold, at full width"></a></td>
<td><a href="docs/images/psycho-full.png"><img src="docs/images/psycho-full.png" width="150" alt="Psycho Pinball, at full width"></a></td>
<td><a href="docs/images/devil-crash-full.png"><img src="docs/images/devil-crash-full.png" width="150" alt="Devil Crash MD, at full width"></a></td>
<td><a href="docs/images/battle-full.png"><img src="docs/images/battle-full.png" width="150" alt="Battle Pinball, at full width"></a></td>
</tr>
</table>

The other five tables are close to the shape of a phone, so the two views are nearly the same:

<table>
<tr>
<th>Pokémon Pinball</th>
<th>Pokémon Pinball Generations</th>
<th>Super Robot Pinball</th>
<th>Little Mermaid II</th>
<th>Pokémon Ruby &amp; Sapphire</th>
</tr>
<tr>
<td><a href="docs/images/pokemon.png"><img src="docs/images/pokemon.png" width="150" alt="Pokémon Pinball"></a></td>
<td><a href="docs/images/generations.png"><img src="docs/images/generations.png" width="150" alt="Pokémon Pinball Generations"></a></td>
<td><a href="docs/images/super-robot.png"><img src="docs/images/super-robot.png" width="150" alt="Super Robot Pinball"></a></td>
<td><a href="docs/images/little-mermaid.png"><img src="docs/images/little-mermaid.png" width="150" alt="Little Mermaid II"></a></td>
<td><a href="docs/images/ruby-sapphire.png"><img src="docs/images/ruby-sapphire.png" width="150" alt="Pokémon Ruby &amp; Sapphire"></a></td>
</tr>
</table>

The app's own pictures, from a simulated phone. The dots on the Game Boy games are the DOT screen filter, which can be turned off.

## What it does

- **The whole table at once**, and alive: lights, creatures and flippers keep going on the parts away from the ball, which the console did not even draw.
- **Ten games from five consoles**: Game Boy, Game Boy Color, Mega Drive, Super Nintendo, Game Boy Advance.
- **Or full width**, following the ball up and down.
- **Vibration that tells what was hit**: walls, flippers, bumpers, holes, and how hard.
- **Buttons in the style of each console**, in the game's colours; or none on the screen, with taps for the flippers, swipes or the phone's own movement for the nudge; or a gamepad.
- **Screen filters**: dots and Game Boy screens, scanlines, S-Video and RF televisions.
- **Colour patches** (IPS, BPS) applied for you, in any order.
- **Each game goes on where you left it**, with a quick save of its own.
- **A version for handhelds** such as the R36S, and code for Windows, macOS and Linux.

## Compatible games and ROMs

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

**[docs/ROMS.md](docs/ROMS.md)** has the size and the checksum of each, to compare with yours, and says what happens with other versions.

Bonus stages, boss floors and menus are the game's own screens, centred.

## What's new

- **4.7** Pokémon Ruby & Sapphire has its sound (it was silent before).
- **4.6** Generations takes the original Pokémon Pinball's place in the list; its patch can be added before or after the ROM.
- **4.5** Vibration in every game, different for a wall, a flipper, a bumper, a hole. FULL, LIGHT or OFF.
- **4.4** Buttons in the style of each console; the blur beside a table in the console's own pixels; taps, swipes and motion with the controls hidden.
- **4.3** Faster on handhelds; a game you come back to is shown at once.
- **4.2** Pokémon Pinball: Ruby & Sapphire.
- **4.0** Screen filters, the CONSOLE surround, and the version for handhelds.

Each version's details are in the [commits](../../commits/main).

## Getting started

1. Download `Retro-Console-Pinball-Lounge.apk` from the [Releases page](../../releases/tag/latest) and install it. Android may ask you to allow apps from this source.
2. Add your games:
   - **+ ADD GAMES** takes one or several ROMs, patches or zips.
   - **+ ADD FOLDER** adds every game in a folder. The app looks there again each time it starts.
3. Pick a game and play.

Files can be `.gb`, `.gbc`, `.md`, `.bin`, `.gen`, `.sfc`, `.smc`, `.gba`, `.ips`, `.bps` or `.zip`. Games are recognised by what is in the file, not by its name.

### Colour patches

Kirby's Pinball Land DX (kkzero) and Revenge of the 'Gator Gold (IPS patches) are not included. Add the patch file with + ADD GAMES like a ROM: it is kept in the app and applied to the original ROM of its game, now or whenever that ROM is added (a .zip holding both works too). IPS and BPS patches are supported; a BPS patch checks that it fits the ROM. An IPS patch has no check, so put the game's name in the file name (kirby, gator, mermaid) when you add it before the ROM. The patched game replaces the original in its slot; the original is kept inside the app.

## Playing

| On the table | Touch | Gamepad |
|---|---|---|
| Left flipper | Bottom left of the screen | LB, LT, d-pad left |
| Right flipper | Bottom right of the screen | RB, RT, A |
| Bump the table | The TILT pad | B, X, Y, d-pad down |
| Plunger, on the Mega Drive and Super Nintendo | Hold the right flipper, let go | The same |

In Pokémon Ruby & Sapphire the TILT pad's left and right are the console's L and R; up tilts with both.

Revenge of the 'Gator has no tilt, so the TILT pad does nothing there.

**In the menu:**

- **VIEW:** WHOLE TABLE shows everything at once. FULL WIDTH fills the width of the screen and scrolls up and down with the ball. Each game remembers its own.
- **SIDES:** what is beside a table narrower than the screen: BLUR, FRAME, WALLS, CONSOLE or BLANK. WALLS is for Kirby and 'Gator, FRAME for the others. CONSOLE, for the Game Boy games, puts the table in the screen of a made-up handheld.
- **CONTROLS:** SHOWN, HIDDEN or FLIPPAD. The buttons look like those of the console played, in the game's colours. HIDDEN leaves MENU and START: tap the bottom left and right of the screen for the flippers, swipe above them to nudge the table that way, or move the phone (MOTION TILT, which comes on with it).
- **VIBRATION:** FULL, LIGHT or OFF. In every game you feel what the ball hits: walls, flippers, bumpers, harder or softer. It depends on the phone's motor.
- **QUICK SAVE** and **LOAD QUICK SAVE**, sound and motion tilt.
- **SCREEN FILTER:** the look of an old screen. The Game Boy games and the television ones each remember their own.
  - Game Boy games: DOT (at first), LCD, GAME BOY COLOR, and for Kirby and 'Gator GAME BOY GREEN, which plays the game **without its colour patch**, on a pea green screen. It needs the original ROM as well as the patched one; each has its own saves.
  - Mega Drive and Super Nintendo games: SCANLINES, CRT S-VIDEO (with bloom, soft colours and a little noise), CRT RF (more of all of them). NONE at first.

### 8BitDo FlipPad

<a href="docs/images/flippad.png"><img src="docs/images/flippad.png" width="180" align="right" alt="FLIPPAD mode: the game in the upper part of the phone, a sketch of the pad over the lower part"></a>

The [8BitDo FlipPad](https://www.8bitdo.com/flippad) is a small gamepad that plugs into the phone's USB-C port and folds over the lower part of the screen. (The pad in the picture is only a sketch of where it lies.)

Set **CONTROLS** to **FLIPPAD** and the game stays in the part of the screen above the pad, at full width, scrolling up and down with the ball. The app works out where the pad ends from its size and your phone's. If the edge is off, for example because of a thick case, **PAD EDGE** moves it by up to 6 mm.

<br clear="right">

## What has been tested

Every game is tested in a simulated phone with scripted and random play, and the pictures are checked. What to know:

- The Mega Drive, Super Nintendo and Game Boy Advance games run several copies of the console at once to keep the whole table alive. On a phone too slow for that, the far parts of a table show as they were last seen, so that the game keeps its speed. How this runs on real phones has not been measured yet.
- Pokémon Ruby & Sapphire is new (4.2) and the heaviest game here: four consoles at once. Its bonus stages and menus are the console's own screen, centred.
- FLIPPAD's position was worked out for a Pixel 7a from its measurements, not with a pad on the phone.
- Super Robot Pinball's cartridge save, its key mapping screen and some of its boss and bonus details have not been checked.

If something looks wrong, open an issue with the game's name and what was happening. Please don't attach ROMs.

## Next

- The ten games above, made as good as they can be. Dragon's Revenge, Crüe Ball, Jaki Crush, Pinball Dreams and Pinball Fantasies were in version 3.7 and are put aside for now: their code is kept ([what is wrong with them](docs/GAMES.md#put-aside)).
- Later, perhaps: Sonic Spinball (Mega Drive)
- The PortMaster version: measured on a real device, then perhaps offered to PortMaster's catalogue

## PortMaster handhelds

A test version for handhelds with buttons, made for 640 × 480 screens such as the R36S's; other sizes work too. It has run on an R36S, where Psycho Pinball was slow; it has been made much faster since (4.1, 4.3), but not measured there again. If you try it, open an issue saying how it goes, with the `log.txt` it writes.

1. Download `pinball-lounge.zip` from the [Releases page](../../releases/tag/latest) and unzip it into `roms/ports` on the card with your games. PortMaster must be installed; this port is not in its catalogue.
2. Copy your ROMs into `roms/ports/pinball-lounge/roms`.
3. Refresh the list of games and start it from Ports.

The buttons are in [its own README](platform/portmaster/port/pinball-lounge/README.md), how it is made in its [notes](platform/portmaster/NOTES.md).

## Computers

There is code for Windows, macOS and Linux too. Those builds play the Game Boy and Game Boy Color games only, and are less tested than Android. There is code for the iPhone as well, not tried on one with recent versions.

| Action | Keyboard | Gamepad |
|---|---|---|
| Left flipper | Left Shift, Z, W, Left arrow | LB, LT, d-pad left |
| Right flipper, confirm | Right Shift, X, Space | RB, RT, A |
| Bump the table | Up arrow | Y |
| Menu | Enter | Start |

## How it works

This is a fork of [Pinball NS](https://github.com/ReiniShari/Pinball-NS) by Reinhard Sharapov, which put the two halves of Pokémon Pinball's tables together. It is written in C, with four emulators inside:

- **Game Boy:** Pinball NS's own.
- **Mega Drive:** [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX), in `src/md/gpgx`. Its changes: `cart_hw/yx5200.c` is an empty one, the Mega CD's processor is left out of the builds, and `sound/ym2612.c` has a silent mode.
- **Super Nintendo:** [LakeSnes](https://github.com/dinkc64/LakeSnes), in `src/sn/lakesnes`. Its changes are in [`README-changes.md`](src/sn/lakesnes/README-changes.md).
- **Game Boy Advance:** [mGBA](https://github.com/mgba-emu/mgba), in `src/ag/mgba`. Its changes are in [`README-changes.md`](src/ag/mgba/README-changes.md).

To show the parts of a table the console is not drawing, the app runs silent copies of the game beside yours, each looking at another part. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains it.

## Forking it, or working on it with an AI assistant

The source is commented throughout: each file says at its top what it is for, and the functions say what they do and why. Start with [AGENTS.md](AGENTS.md): the rules, the commands, a map of the files and the mistakes already made. It leads to:

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): how a frame goes from the ROM to the screen;
- [docs/GAMES.md](docs/GAMES.md): what was found out about each game (addresses, tables, flippers);
- [docs/ROMS.md](docs/ROMS.md): the exact version of each ROM;
- [docs/ADDING-A-GAME.md](docs/ADDING-A-GAME.md): adding a table, step by step;
- [docs/TESTING.md](docs/TESTING.md): the simulated phone and its commands;
- [docs/DECISIONS.md](docs/DECISIONS.md): what the app must feel like, and what was tried and dropped;
- [docs/AI-PROMPTS.md](docs/AI-PROMPTS.md): prompts ready to paste, one of them to write the project again from nothing.

If you publish a fork:

- **Licences.** Genesis Plus GX is under its own licence, which does not allow selling it or using it commercially, and asks that a modified version comes with its complete source (`src/md/gpgx/LICENSE.txt`). mGBA is under the Mozilla Public License 2.0: its files keep that licence, and their source must be available with your changes (`src/ag/mgba/LICENSE.txt`). Neither Pinball NS nor this fork has a licence file for the rest of the code: ask their authors before using it beyond what GitHub's terms allow.
- **Your own identity.** Change the package name (`com.znidz.srpns`, in `platform/android/AndroidManifest.xml`, the folder and first line of `MainActivity.java`, `main_android.c` and `build_apk.sh`) so that both apps can be installed together, and use your own signing key: a base64 keystore in the secret `ANDROID_KEYSTORE_B64`, its password in `ANDROID_KEYSTORE_PASS`. Without them each build gets a throwaway key and does not install over the one before.
- **No ROMs**, in the repository or in its releases.

## Building

GitHub builds the APK and the PortMaster zip at each push to `main` (`.github/workflows/android.yml`, `platform/android/build_apk.sh`, `platform/portmaster/build.sh`). For the other systems, see [README-Pinball-NS.md](README-Pinball-NS.md).

## Credits

Pinball NS by Reinhard Sharapov (2026), the project this is forked from: its emulator core, hooks, interface and phone controls. The control layout of the phone versions follows a design by Gianchy3000. Pokémon Pinball Generations by RainbowDevs.

Genesis Plus GX: Copyright 1998-2003 Charles MacDonald, Copyright 2007-2026 Eke-Eke, some portions copyright Nicola Salmoria and the MAME team; all rights reserved under its licence (`src/md/gpgx/LICENSE.txt`).

The screen filters come from public domain shaders of RetroArch's collection: the television from Timothy Lottes' CRTS (as adapted by hunterk), the Game Boy Color from Gigaherz's lcd3x and from gbc-color by hunterk and Pokefan531. All were changed for this.

LakeSnes: Copyright 2021-2023 angelo_wf, 2024-2025 dinkc64 and contributors, MIT licence (`src/sn/lakesnes/LICENSE.txt`).

mGBA: Copyright 2013-2025 Jeffrey Pfau and contributors, Mozilla Public License 2.0 (`src/ag/mgba/LICENSE.txt`).

Where Pokémon Ruby & Sapphire keeps its camera, ball and score was learnt from [pret's decompilation](https://github.com/pret/pokepinballrs) of the game and from JVPPBPort, a port made from it. None of their code is here.

Super Robot Pinball © 1999 Banpresto, developed by Jupiter. Psycho Pinball © 1994 Codemasters Software Co. Ltd. Devil Crash MD © 1990 Naxat Soft, 1991 Technosoft. Dragon's Revenge © 1993 Tengen, Inc. Crüe Ball © 1992 NuFX, Electronic Arts. Battle Pinball © 1995 Banpresto and the owners of its characters. Jaki Crush © 1992 Naxat Soft. Pinball Dreams and Pinball Fantasies © 21st Century Entertainment, Digital Illusions; Spidersoft, GameTek. Super Nintendo is a trademark of Nintendo. Mega Drive and Genesis are trademarks of Sega. Pokémon Pinball © 1995-1999 Nintendo, Creatures Inc., GAME FREAK inc. © 1999 HAL Laboratory, Inc., Jupiter Corp. Pokémon Pinball: Ruby & Sapphire © 2003 Nintendo, Creatures Inc., GAME FREAK inc., Jupiter Corp. Game Boy, Game Boy Color and Game Boy Advance are trademarks of Nintendo. This project contains no part of any game; the screenshots above are of the app playing them, and belong to the owners of the games.
