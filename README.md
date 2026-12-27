# Retro Console Pinball Lounge

**Console pinball games on your phone, with the whole table on one screen.**

On the original consoles you saw a small window that scrolled after the ball. Here you see the full table, top to bottom, on a tall phone screen. The games themselves are unchanged: physics, rules and scoring are the originals'.

**[Download the latest Android APK](../../releases/tag/latest)** (Android 8.0 or later, 64-bit ARM). On the same page: `pinball-lounge.zip`, a test version for PortMaster handhelds such as the R36S ([how to install it](#portmaster-handhelds)).

> **You need your own ROMs.** No game is included here or in the app. Please don't add ROMs to this repository, its issues or its releases.

## The games

| Console | Game | On screen |
|---|---|---|
| Game Boy | Super Robot Pinball (English patch) | The whole table |
| | Pokémon Pinball (US) | Both halves of each table together |
| | Pokémon Pinball Generations 1.6 | Both halves of each table together. Add your Pokémon Pinball ROM and the patch, in any order; it then takes the original's place in the list |
| | Kirby's Pinball Land, original or DX | Three floors in one table |
| | Revenge of the 'Gator, original or Gator Gold | Four floors in one table |
| | Little Mermaid II: Pinball Frenzy | The whole table |
| Mega Drive | Psycho Pinball | The whole table, the score display above it |
| | Devil Crash MD (Japan) | The whole table, the score above it |
| Game Boy Advance | Pokémon Pinball: Ruby & Sapphire (US) | Each table whole, the score, timer, coins and balls in a bar under it |
| Super Nintendo | Battle Pinball (Japan) | each stage's three boards stacked as one table, all alive; the enemy's board alone, at full width |

Lights, creatures and flippers keep going on the parts of the table away from the ball. Bonus stages, boss floors and menus are the game's own screens, centred.

## Getting started

1. Download `Retro-Console-Pinball-Lounge.apk` from the [Releases page](../../releases/tag/latest) and install it. Android may ask you to allow apps from this source.
2. Add your games:
   - **+ ADD GAMES** takes one or several ROMs, patches or zips.
   - **+ ADD FOLDER** adds every game in a folder. The app looks there again each time it starts.
3. Pick a game and play.

Files can be `.gb`, `.gbc`, `.md`, `.bin`, `.gen`, `.sfc`, `.smc`, `.gba` or `.zip`. Games are recognised by what is in the file, not by its name.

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

Set **CONTROLS** to **FLIPPAD** and the game stays in the part of the screen above the pad, at full width, scrolling up and down with the ball. The app works out where the pad ends from its size and your phone's. If the edge is off, for example because of a thick case, **PAD EDGE** moves it by up to 6 mm.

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
- The PortMaster version: measured and tuned on a real device, then perhaps offered to PortMaster's catalogue

## PortMaster handhelds

A test version for handhelds with buttons, made for 640 × 480 screens such as the R36S's; other sizes work too. It has not been tried on a real device yet: if you try it, open an issue saying how it goes, with the `log.txt` it writes.

1. Download `pinball-lounge.zip` from the [Releases page](../../releases/tag/latest) and unzip it into `roms/ports` on the card with your games. PortMaster must be installed; this port is not in its catalogue.
2. Copy your ROMs into `roms/ports/pinball-lounge/roms`.
3. Refresh the list of games and start it from Ports.

The buttons are in [its own README](platform/portmaster/port/pinball-lounge/README.md), how it is made in its [notes](platform/portmaster/NOTES.md).

## Computers

There is code for Windows, macOS and Linux too. Those builds play the Game Boy games only, and are less tested than Android.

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

Start with [AGENTS.md](AGENTS.md). It leads to:

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): how a frame goes from the ROM to the screen;
- [docs/GAMES.md](docs/GAMES.md): what was found out about each game (addresses, tables, flippers);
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

Super Robot Pinball © 1999 Banpresto, developed by Jupiter. Psycho Pinball © 1994 Codemasters Software Co. Ltd. Devil Crash MD © 1990 Naxat Soft, 1991 Technosoft. Dragon's Revenge © 1993 Tengen, Inc. Crüe Ball © 1992 NuFX, Electronic Arts. Battle Pinball © 1995 Banpresto and the owners of its characters. Jaki Crush © 1992 Naxat Soft. Pinball Dreams and Pinball Fantasies © 21st Century Entertainment, Digital Illusions; Spidersoft, GameTek. Super Nintendo is a trademark of Nintendo. Mega Drive and Genesis are trademarks of Sega. Pokémon Pinball © 1995-1999 Nintendo, Creatures Inc., GAME FREAK inc. © 1999 HAL Laboratory, Inc., Jupiter Corp. Pokémon Pinball: Ruby & Sapphire © 2003 Nintendo, Creatures Inc., GAME FREAK inc., Jupiter Corp. Game Boy, Game Boy Color and Game Boy Advance are trademarks of Nintendo. This project contains no part of any game.
