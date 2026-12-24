# The handheld version (PortMaster)

For Linux handhelds with buttons and a wide screen; the first one aimed at is the R36S (RK3326, 640 x 480). `main_sdl.c` is the whole front-end, on the phone's `app.c` (ROMs, saves, settings) and with its `ui.c`, `design.c` and `screen.c` for what they know of the games. SDL2 is the device's own, looked for as the program starts (`sdl_dyn.h`).

**Not yet run on a real device** (version 4.0, December 2026). Tested on a PC, and the ARM program in emulation (qemu).

## Building

`platform/portmaster/build.sh` makes `build/pinball-lounge.zip`, ready to unzip into `roms/ports`: `ZIG=/path/zig sh platform/portmaster/build.sh`. The program needs glibc 2.17 or later. On a PC, for tests: the same sources with gcc, `$(sdl2-config --cflags)` and `-lpthread -lm -ldl`.

## The picture

Two views, each game remembers its own; a stick pressed in, or the menu, changes it.

| Table | Size | WHOLE TABLE at 640 x 480 | First view |
|---|---|---|---|
| Pokémon Pinball | 192 x 290 | 1.66 | whole |
| Little Mermaid II | 176 x 320 | 1.5 | whole |
| Super Robot Pinball | 208 x 410 | 1.17 | whole |
| Kirby's Pinball Land | 160 x 432 | 1.11 | whole |
| Revenge of the 'Gator | 160 x 576 | 0.83 | close-up |
| Devil Crash MD | 256 x 708 | 0.68 | close-up |
| Battle Pinball | 256 x 704 | 0.68 | close-up |
| Psycho Pinball | 320 x 808 | 0.59 | close-up |

- CLOSE-UP is a whole number of screen pixels for each of the game's (3 for the Game Boy, 2 for the others at 640 x 480), and follows the ball (FULL WIDTH's camera, `ui.view_rows`).
- WHOLE TABLE is as high as the screen. Between two whole sizes the picture is first enlarged in whole pixels, then brought down: even pixels, crisp edges.
- The size of the screen is asked for: 480 x 320, 720 x 720, 1280 x 720 and 640 x 480 turned a quarter were looked at.
- No map of the table beside the close-up, in any game (the user's choice).
- **The sides** (the user's wish: the pattern goes on where there is one, else a blur): `continued` in `main_sdl.c`. Kirby's and 'Gator's walls, of the whole table, then cut to the rows shown (chosen in the part shown, the bricks changed as it moved); off the tables, `pb_backdrop_beside`; lines that reach the edge go on. The rest is a hole (`ND_HOLE`), and the game's own light, 16 x 12 pixels made large by the graphics chip, is seen through it. SIDES: BLACK turns it all off.

## Controls

L1, L2, left: left flipper. R1, R2, A: right flipper. Right stick down and let go: plunger (`pb_set_plunger`; Super Robot and Kirby have none). Left stick: one nudge a push, not held, which would tilt; 'Gator has none. SELECT: menu, SELECT and START: save and quit. A key pressed in a menu does nothing in the game until it is let go. It saves on SIGTERM too.

## Speed

A line every 10 seconds in `log.txt`: pictures and frames a second, the work of each in ms, gaps in the sound. On this project's PC a frame is 0.2 to 4.8 ms of processor, Battle Pinball the most; a Cortex-A35 may need 5 to 8 times that (a guess). To be measured on the R36S before anything is cut down.

## Tests on a PC

`-size WxH -script FILE`: orders by the frame, listed above `script_run` (buttons, sticks, pictures, snapshots; `trace 1` prints what the game gets). Under Xvfb with `SDL_AUDIODRIVER=dummy`; the ARM program under `qemu-aarch64-static` with an ARM SDL2 and `SDL_VIDEODRIVER=dummy`.

## Before PortMaster's catalogue

- Neither Pinball NS nor this fork has a licence for its own code: ReiniShari's permission is needed. Genesis Plus GX is not for commercial use; LakeSnes is MIT.
- A picture of 640 x 480 for the catalogue, with nothing of a game that is not allowed.
