# Retro Console Pinball Lounge

**Console pinball games on your phone, with the whole table on one screen.** A fork of [Pinball NS](https://github.com/ReiniShari/Pinball-NS) (by Reinhard Sharapov) that keeps several pinball games in one app: on the Game Boy Super Robot Pinball, Pokémon Pinball and Generations, Kirby's Pinball Land, Revenge of the 'Gator and Little Mermaid II; on the Mega Drive Psycho Pinball, Devil Crash MD, Dragon's Revenge and Crüe Ball; on the Super Nintendo Battle Pinball, Jaki Crush, Pinball Dreams and Pinball Fantasies; with the tall tables shown whole instead of in a small window that scrolls after the ball.

The game is played from your own ROM. Nothing of it is included here, and the ROM must never be added to this repository.

## What it does

Retro Console Pinball Lounge keeps several Game Boy, Mega Drive and Super Nintendo pinball games in one app, with a game picker. You add each game's ROM yourself with **+ ADD A GAME**; nothing of any game is included here, and a ROM must never be added to this repository.

| Game | How it plays here |
|---|---|
| Super Robot Pinball (English patch) | The whole table on one tall screen, flippers and ball drawn wherever they are (the game itself is unchanged: physics, rules and timing are the original's). Menus and bonus screens are the game's own 160 × 144 screen |
| Pokémon Pinball (US) and Pokémon Pinball Generations 1.6 | As in Pinball NS (see [README-Pinball-NS.md](README-Pinball-NS.md)) |
| Kirby's Pinball Land (original or the DX colour patch) | The whole table on one tall screen (three floors, 160 × 432), the flippers moving on every floor. The hub, bonus games and menus are the game's own screen |
| Revenge of the 'Gator (original or the Gator Gold colour patch) | The whole table on one tall screen (four floors, 160 × 576), the flippers moving on every floor. The game has no tilt: the TILT pad does nothing |
| Little Mermaid II Pinball Frenzy | Whole table (176 × 320, recorded as the game scrolls over it both ways), the pinball controls (d-pad and A flippers) |
| Psycho Pinball (Mega Drive) | The whole table on one tall screen (320 × 784, the dot-matrix display above it), at 60 frames a second (the game runs as on an American console). The table fills in as the game pans down it at the start; its top 24 rows when the ball first goes up there. Right flipper key: also the plunger (hold, let go). TILT: the game's tilts (B with left or right) |
| Devil Crash MD (Mega Drive) | The whole table on one tall screen (320 × 696, the score bar above, the game's panel beside it), at 60 frames a second. Right flipper key: also the plunger. TILT: the game's tilt |
| Dragon's Revenge (Mega Drive) | The whole table on one tall screen (424 × 712: all of its width, the balls and score above), at 60 frames a second. Right flipper key: also the plunger. TILT: the game's nudges |
| Crüe Ball (Mega Drive) | The whole table on one tall screen (370 × 810, the display under it), all six flippers live wherever the ball is. Right flipper key: also the plunger, held and let go |
| Pinball Dreams, Pinball Fantasies (Super Nintendo) | All eight tables whole and at their full width (320 pixels; the console showed 256 and scrolled sideways as well), the display under them. Nothing scrolls. Right flipper key: also the plunger, held and let go. The tables' lamps, flippers and creatures out of the ball's part stay live. In the menus the right key is START |
| Jaki Crush (Super Nintendo) | The whole table on one tall screen (256 × 760, the score above it, always there), everything on it alive wherever the ball is. Right flipper key: also the plunger |
| Battle Pinball (Super Nintendo) | Gundam's board of two screens shown whole, the score under it; the boards of one screen (Ultraman, Kamen Rider, the others and their special boards) as wide as the phone. Right flipper key: also the plunger |

On the tall tables of every game, the walls at the sides of the table are continued to the edges of the screen.

**VIEW** (in the menu, remembered for each game): WHOLE TABLE shows all the table at once; FULL WIDTH shows it as wide as the screen and scrolls with the ball, the score display staying in place. Devil Crash (its table alone, the score bar fitted to it, its side panel in a row under the score: B.P, B.T, B.M and the bonus stages entered) Psycho Pinball, Dragon's Revenge, Crüe Ball and Jaki Crush start in FULL WIDTH; the others in WHOLE TABLE.

**Mega Drive.** The Mega Drive is [Genesis Plus GX](https://github.com/ekeeke/Genesis-Plus-GX) (`src/md/gpgx`), under its own licence (`src/md/gpgx/LICENSE.txt`: free, not for sale). Only `src/md/md.c` (its front end), `src/md/mdtall.c` (the whole tables) and `src/md/md_none.c` are this project's; `cart_hw/yx5200.c` is replaced by an empty one (an MP3 cartridge module no pinball game uses). The bonus screens and menus of these games are their own 320 × 224 screen. A table that is streamed into the video memory as the camera moves (Psycho Pinball, Dragon's Revenge) is shown whole by copies of the machine that run beside the game, silent (docs/ARCHITECTURE.md, *Echoes*): the lamps, the creatures and the flippers far from the ball go on. `mdecho.c`, `mdcopy.c`, `copies.sh` and `s68k_none.c` (in place of the Mega CD's processor) are this project's too, and `sound/ym2612.c` has one addition, a silent mode.

**Super Nintendo.** The Super Nintendo is [LakeSnes](https://github.com/dinkc64/LakeSnes) (`src/sn/lakesnes`, MIT licence), its changes listed in `README-changes.md` there. `src/sn/sn.c` (its front end), `snline.c` (a line of the picture, of any width) and `sntall.c` (the whole tables) are this project's. The parts of a table out of the console's view are shown by other machines that run beside the game, silent (docs/ARCHITECTURE.md, *Echoes*).

**Colour patches.** Kirby's Pinball Land DX (kkzero) and Revenge of the 'Gator Gold (IPS patches) are not included. Add the patch file with + ADD GAMES like a ROM: it is kept in the app and applied to the original ROM of its game, now or whenever that ROM is added (a .zip holding both works too). IPS and BPS patches are supported; a BPS patch checks that it fits the ROM. An IPS patch has no check, so put the game's name in the file name (kirby, gator, mermaid) when you add it before the ROM. The patched game replaces the original in its slot; the original is kept inside the app.

## What you need

Your own ROMs: Super Robot Pinball (English patch, title `S.PINBALL`, code `BSUJ`), Pokémon Pinball (US), Pokémon Pinball Generations 1.6, Little Mermaid II Pinball Frenzy, Kirby's Pinball Land, Revenge of the 'Gator; on the Mega Drive Psycho Pinball, Devil Crash MD (Japan), Dragon's Revenge and Crüe Ball (.md, .bin or .gen files); on the Super Nintendo Battle Pinball (Japan), Jaki Crush (Japan), Pinball Dreams (USA) and Pinball Fantasies (USA) (.sfc or .smc files). Games are recognised from their headers. A .zip with the ROM inside is fine.

## Android

The app is called **Retro Console Pinball Lounge**. The APK is built by GitHub from this repository, and the latest build is on the [Releases page](../../releases/tag/latest):

1. Download `Retro-Console-Pinball-Lounge.apk` from the Releases page and install it (allow apps from unknown sources if asked).
   To add your games, use **+ ADD GAMES** (choose one or several ROM files or zips) or **+ ADD FOLDER** (choose the folder where you keep your ROMs: every game in it, and in its folders, is added in one go; patches in it are applied; and the folder is looked at again each time the app starts, so a ROM copied there later appears by itself). Games installed already are kept as they are.
2. On the game picker, press **+ ADD A GAME** and choose a ROM, a patch, or a zip of them. You can choose several files at once.

Android 8.0 or later, 64-bit ARM. To keep updates installing over each other, builds are signed with a fixed key when the repository has the secrets `ANDROID_KEYSTORE_B64` and `ANDROID_KEYSTORE_PASS` (the key itself is never in the repository).

**8BitDo FlipPad:** in the menu, set **CONTROLS : FLIPPAD**. The app works out how much of the screen the pad covers from the size of the pad (its top edge is 57 mm above the bottom edge of the phone) and of the screen: on a Pixel 7a the pad covers the bottom 37%, and the game has the 62% above it. **PAD EDGE** in the menu moves that line by up to 6 mm, for a thick case. Everything goes above the pad, with no touch controls (the pad's buttons play: left is the left flipper, A the right one) and MENU and START just above the pad. A table fills the width (as FULL WIDTH) and scrolls up and down with the ball, its score and status bar kept in sight; nothing of it goes under the pad. Screens that fit whole (menus, the Game Boy-sized screens) are shown whole.

**Controls on a phone:** in Super Robot Pinball the two flipper keys play the left and right flippers and the tilt pad bumps the table. The other games show the Game Boy's own D-pad, A, B and START. Bluetooth and USB gamepads and keyboards work too.

## Computers

Windows, macOS and Linux builds exist in the code (see Building); the desktop window is sized for the tall table. They are less tested than Android.

| Action | Keyboard | Gamepad |
|---|---|---|
| Left flipper | Left Shift, Z, W, Left arrow | LB, LT, d-pad left |
| Right flipper, confirm | Right Shift, X, Space | RB, RT, A |
| Bump the table | Up arrow | Y |
| Menu | Enter | Start |

(The flippers are the game's own LEFT and A buttons; UP is its bump.)

## Status

Works and tested on a PC with scripted play:

- table detection, the whole-table picture, the flippers and ball, the slot overlay, the status bar;
- 150,000 frames of random play, with and without memory-checking builds, with every non-table screen coming out as the game's own screen;
- quick save and load (snapshots) and the phone screen (checked in the simulator).

Not tested, or not done:

- FLIPPAD's place on the screen comes from the sizes of the pad and of the phone: only the Pixel 7a's were measured, and not with a pad on it;
- Kirby's boss floors, its bonus games and Gator's bonus games are the game's own screen;
- the cartridge save (SRAM), the key mapping screen, and the boss and bonus details beyond what random play reached;
- the optimised assembly interpreter with this game (the plain C core is what was tested);
- a build for handhelds (PortMaster, 640 × 480): planned, notes are in [`platform/portmaster/NOTES.md`](platform/portmaster/NOTES.md).

## Roadmap

The games to add next. Each console needs its emulator built into the app first; the ROMs stay the player's own.

**Mega Drive** (Psycho Pinball, Devil Crash MD, Dragon's Revenge and Crüe Ball: in)

- Sonic Spinball

**Super Nintendo / Super Famicom**

- Battle Pinball (Banpresto, 1995; Japan only)
- Jaki Crush (Compile / Naxat, 1992; Japan only)
- Pinball Dreams (the Super Nintendo version: all four tables; the Game Boy and Game Gear ones have three)
- Pinball Fantasies (the Super Nintendo version: all four tables and the Amiga music)

**Also**: a PortMaster build for 640 × 480 handhelds (R36S, knulli) once the Android app is complete. The Game Boy Advance Pokémon pinball games are left out on purpose (another project covers them).

## Forking it, or working on it with an AI assistant

Start with [AGENTS.md](AGENTS.md). It leads to:

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): how a frame goes from the ROM to the screen;
- [docs/GAMES.md](docs/GAMES.md): what was found out about each game (addresses, tables, flippers);
- [docs/ADDING-A-GAME.md](docs/ADDING-A-GAME.md): adding a table, step by step;
- [docs/TESTING.md](docs/TESTING.md): the simulated phone and its commands;
- [docs/DECISIONS.md](docs/DECISIONS.md): what the app must feel like, and what was tried and dropped;
- [docs/AI-PROMPTS.md](docs/AI-PROMPTS.md): prompts ready to paste, one of them to write the project again from nothing.

If you publish a fork:

- **Licences.** Genesis Plus GX is under its own licence, which does not allow selling it or using it commercially, and asks that a modified version comes with its complete source (`src/md/gpgx/LICENSE.txt`). Neither Pinball NS nor this fork has a licence file for the rest of the code: ask their authors before using it beyond what GitHub's terms allow.
- **Your own identity.** Change the package name (`com.znidz.srpns`, in `platform/android/AndroidManifest.xml`, the folder and first line of `MainActivity.java`, `main_android.c` and `build_apk.sh`) so that both apps can be installed together, and use your own signing key: a base64 keystore in the secret `ANDROID_KEYSTORE_B64`, its password in `ANDROID_KEYSTORE_PASS`. Without them each build gets a throwaway key and does not install over the one before.
- **No ROMs**, in the repository or in its releases.

## Building

All the code is in C. See [README-Pinball-NS.md](README-Pinball-NS.md) for the build commands of each system. The APK is built by `.github/workflows/android.yml` (`platform/android/build_apk.sh`).

## Credits

Pinball NS by Reinhard Sharapov (2026), the project this is forked from: its emulator core, hooks, interface and phone controls. The control layout of the phone versions follows a design by Gianchy3000. Pokémon Pinball Generations by RainbowDevs.

Genesis Plus GX: Copyright 1998-2003 Charles MacDonald, Copyright 2007-2026 Eke-Eke, some portions copyright Nicola Salmoria and the MAME team; all rights reserved under its licence (`src/md/gpgx/LICENSE.txt`).

LakeSnes: Copyright 2021-2023 angelo_wf, 2024-2025 dinkc64 and contributors, MIT licence (`src/sn/lakesnes/LICENSE.txt`).

Super Robot Pinball © 1999 Banpresto, developed by Jupiter. Psycho Pinball © 1994 Codemasters Software Co. Ltd. Devil Crash MD © 1990 Naxat Soft, 1991 Technosoft. Dragon's Revenge © 1993 Tengen, Inc. Crüe Ball © 1992 NuFX, Electronic Arts. Battle Pinball © 1995 Banpresto and the owners of its characters. Jaki Crush © 1992 Naxat Soft. Pinball Dreams and Pinball Fantasies © 21st Century Entertainment, Digital Illusions; Spidersoft, GameTek. Super Nintendo is a trademark of Nintendo. Mega Drive and Genesis are trademarks of Sega. Pokémon Pinball © 1995-1999 Nintendo, Creatures Inc., GAME FREAK inc. © 1999 HAL Laboratory, Inc., Jupiter Corp. Game Boy and Game Boy Color are trademarks of Nintendo. This project contains no part of any game.
