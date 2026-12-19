# GBCPB Lounge

**Super Robot Pinball on one tall screen.** This is a fork of [Pinball NS](https://github.com/ReiniShari/Pinball-NS) (by Reinhard Sharapov) that adds the Game Boy Color game *Super Robot Pinball* (Banpresto, 1999), so that you see the whole table at once instead of a small window that scrolls after the ball.

The game is played from your own ROM. Nothing of it is included here, and the ROM must never be added to this repository.

## What it does

- **The whole table on one screen.** The game keeps the table as one big map and shows a 160 × 144 window of it. GBCPB Lounge draws all of it: 208 × 400 pixels, with the game's status bar (balls, score, messages) under the table.
- **Flippers and objects drawn wherever they are.** In the original they exist only while they are in the window. Here the ball, the flippers and the other objects are always drawn, so the flippers move even when the ball is at the top.
- **Everything else is the game's own screen.** Menus, the end-of-ball bonus, the corridor bonus stage, results, the enemy screen and game over stay 160 × 144, exactly as the game draws them. The slot machine is shown on the table where the game puts it.
- **The game itself is not changed.** The program is a Game Boy Color emulator; it reads the game's own tables and hooks two of its routines (the visibility test and the sprite writer). Physics, rules and timing are the original's.
- **Pokémon Pinball still works.** The phone app keeps one ROM in its main slot, so installing Super Robot Pinball replaces an installed Pokémon US ROM (Generations needs that US ROM). Everything else Pinball NS did is still there (see [README-Pinball-NS.md](README-Pinball-NS.md) for its documentation, controls and screens).

## What you need

The English patch of *Super Robot Pinball* (title `S.PINBALL`, code `BSUJ`, with the Library menu), dumped or patched from your own cartridge. Any copy of that version is recognised from its header.

## Android

The app is called **GBCPB Lounge** (it installs next to Pinball NS, with its own saves). The APK is built by GitHub from this repository, and the latest build is on the [Releases page](../../releases/tag/latest):

1. Open the **Actions** tab, choose **Android APK** and press **Run workflow** (pick the `super-robot-pinball` branch). Enable Actions first if GitHub asks.
2. When the run is finished, open it and download the **GBCPB-Lounge-apk** artifact. Unzip it to get `GBCPB-Lounge.apk`.
3. Install the APK on the phone (allow apps from unknown sources if asked).
4. Open your Super Robot Pinball `.gbc` file with **GBCPB Lounge** ("Open with" or "Share" in the file manager). The app keeps it from then on.

Android 8.0 or later, 64-bit ARM.

**Controls on a phone:** the two flipper keys play the left and right flippers; the tilt pad bumps the table; MENU and START are under it. Bluetooth and USB gamepads and keyboards work too.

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

- the **Android APK has not been built or run on a real phone yet** (the GitHub workflow was written without being run);
- the cartridge save (SRAM), the key mapping screen, and the boss and bonus details beyond what random play reached;
- the optimised assembly interpreter with this game (the plain C core is what was tested);
- a build for handhelds (PortMaster, 640 × 480): planned, notes are in [`platform/portmaster/NOTES.md`](platform/portmaster/NOTES.md).

## How it works

- `src/game/srp.c` and `srp.h`: the Super Robot Pinball support. The table is a tile map in the game's work RAM; the screen position on it is found from the game's camera and the rows of the video map; objects are taken in table coordinates from the two hooked routines; lines the game draws over the table with scroll changes (the slot) are copied in.
- `src/core/gbc.c`: the emulator core, with the video-memory DMA (HDMA) that this game uses to load its graphics, which Pokémon Pinball does not.
- `src/game/pinball.c`: Pinball NS's interface, which now picks the Super Robot Pinball support from the ROM's header.
- Test tools (`tools/srpplay.c`, `srpscan.c`, `srptall.c`) run the game without a screen and compare the tall picture with the real one.

## Building

All the code is in C. See [README-Pinball-NS.md](README-Pinball-NS.md) for the build commands of each system. The APK is built by `.github/workflows/android.yml` (`platform/android/build_apk.sh`).

## Credits

Pinball NS by Reinhard Sharapov (2026), the project this is forked from: its emulator core, hooks, interface and phone controls. The control layout of the phone versions follows a design by Gianchy3000. Pokémon Pinball Generations by RainbowDevs.

Super Robot Pinball © 1999 Banpresto, developed by Jupiter. Pokémon Pinball © 1995-1999 Nintendo, Creatures Inc., GAME FREAK inc. © 1999 HAL Laboratory, Inc., Jupiter Corp. Game Boy and Game Boy Color are trademarks of Nintendo. This project contains no part of any game.
