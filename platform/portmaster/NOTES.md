# The handheld version (PortMaster)

For Linux handhelds with buttons and a wide screen; the first one aimed at is the R36S (RK3326, 640 x 480). `main_sdl.c` is the whole front-end, on the phone's `app.c` (ROMs, saves, settings) and with its `ui.c`, `design.c` and `screen.c` for what they know of the games. SDL2 is the device's own, looked for as the program starts (`sdl_dyn.h`).

**Not yet run on a real device** (version 4.0, December 2026). Tested on a PC, and the ARM program in emulation (qemu).

## Building

`platform/portmaster/build.sh` makes `build/pinball-lounge.zip`, ready to unzip into `roms/ports`: `ZIG=/path/zig sh platform/portmaster/build.sh`. The program needs glibc 2.27 or later (`GLIBC` in `build.sh`). GitHub builds it at each push and publishes it beside the APK. On a PC, for tests: the same sources with gcc, `$(sdl2-config --cflags)` and `-lpthread -lm -ldl`.

## The picture

**Only whole sizes** (the user's rule, for this version alone; the phone's is as it was): each of the game's pixels is 1, 2, 3... of the screen's, never a size between, menus included. Two views, each game remembers its own; a stick pressed in, or the menu, changes it.

| Table | Size | First view of the two at 640 x 480 | The other |
|---|---|---|---|
| Pokémon Pinball | 192 x 290 | whole, 1x | close-up, 3x |
| Little Mermaid II | 176 x 320 | whole, 1x | close-up, 3x |
| Super Robot Pinball | 208 x 410 | whole, 1x | close-up, 3x |
| Kirby's Pinball Land | 160 x 432 | whole, 1x | close-up, 3x |
| Revenge of the 'Gator | 160 x 576 | close-up, 3x | wide view, 1x: 480 rows |
| Devil Crash MD | 256 x 708 | close-up, 2x | wide view, 1x: 480 rows |
| Battle Pinball | 256 x 704 | close-up, 2x | wide view, 1x: 480 rows |
| Psycho Pinball | 320 x 808 | close-up, 2x | wide view, 1x: 480 rows |

- WHOLE TABLE has the largest whole size that shows all of it. A table higher than the screen even at 1x is not made smaller: WIDE VIEW, as much as goes, following the ball.
- CLOSE-UP is as wide as goes with enough of the table in sight, and follows the ball too (FULL WIDTH's camera, `ui.view_rows`).
- With the picture turned (640 high), Pokémon and Mermaid are whole at 2x, and 'Gator whole at 1x.
- **WIDTH** in the menu, each game its own; the height stays a whole size. ORIGINAL (at first). STRETCHED: CLOSE-UP towards the sides of the screen, but never more than 8:7 (14%), so that the ball stays round to the eye (`OVAL_MOST`, the user's rule): at 640 x 480 Super Robot (3%) and Pokémon (11%) reach the sides, Mermaid, Kirby, 'Gator, Devil Crash and Battle Pinball are 14% wider, Psycho is already as wide as the screen; the whole table has the same shape. TV (`pb_pixel_aspect`): the pixels of a television of the time, American or Japanese as the machines here are: Super Nintendo 8:7, 14% wider; Mega Drive in 320 columns 32:35, 9% narrower (in Europe they were 1.39 and 1.11). None for the Game Boy: its own pixels are square. The balls are as wide as high in all eight (Pokémon and Super Robot 16 pixels, Kirby and Psycho 15, Devil Crash and Battle 14, Mermaid 11, 'Gator 9), so ORIGINAL is where they are quite round.
- A width between two whole sizes is made larger in whole pixels, then brought down (`put_wide`): the columns look alike, their edges a little soft.
- The size of the screen is asked for: 480 x 320, 720 x 720, 1280 x 720 and 640 x 480 turned a quarter were looked at.
- No map of the table beside the close-up, in any game (the user's choice).
- **The sides** (the user's wish: the pattern goes on where there is one, else a blur): `continued` in `main_sdl.c`. Kirby's and 'Gator's walls, of the whole table, then cut to the rows shown (chosen in the part shown, the bricks changed as it moved); off the tables, `pb_backdrop_beside`; lines that reach the edge go on. The rest is a hole (`ND_HOLE`), and the game's own light, 16 x 12 pixels made large by the graphics chip, is seen through it. SIDES: BLACK turns it all off.

- **SIDES: CONSOLE** for the Game Boy games: the phone's (`shell.h`), around the picture, whatever its size.
- **SCREEN** in the menu: the phone's looks. DOT and LCD are masks (a picture multiplied, one added). The television's and the two Game Boys' are the phone's shaders, drawn in SDL's own OpenGL ES 2 (`crt_gl.h`), what SDL had set put back after; where SDL draws without it, masks again, and the Game Boys' colours made on the processor. At 1x a dot or a line has no room: only colours and noise are left, and the menu says so.

## Controls

L1, L2, left: left flipper. R1, R2, A: right flipper. Right stick down and let go: plunger (`pb_set_plunger`; Super Robot and Kirby have none). Left stick: one nudge a push, not held, which would tilt; 'Gator has none. SELECT: menu, SELECT and START: save and quit. A key pressed in a menu does nothing in the game until it is let go. It saves on SIGTERM too.

## Speed

Psycho Pinball was slow on an R36S (the user, 4.0). In 4.1, for the Mega Drive tables, with the same pictures, memory and sound (sums over 36,000 frames):

- only the rows of the table that are shown are drawn (`pb_set_rows`, `screen_rows`): it was all 832 of Psycho's for a view of 240. A view that jumps asks for its rows afterwards (`pb_more_rows`);
- of the console's own picture, the lines of the score alone (`md_run_unseen`): the table never came from it;
- the echoes that are not in the view run once in four frames and are not brought up to date (`in_view` in `mdecho.c`). A machine too slow for them three times stays without;
- the lines are recorded and drawn by three threads (`share` in `mdtall.c`), 16 colours looked up at once (NEON);
- late, it does two frames of the game and shows the second: the first is not drawn. Psycho only (`pb_may_skip`): Devil Crash has things that are in every second picture.

The main thread's work for a frame of Psycho in CLOSE-UP: 11.4 million instructions before, about 4.7 now (counted with callgrind on a PC; not measured on a device yet). WIDE VIEW shows 480 rows and gains less.

Pokémon Ruby & Sapphire (4.2) is the heaviest: in CLOSE-UP three Game Boy Advances and the drawing, about 22 million instructions a frame over four cores, 6 of them in the longest thread; WHOLE TABLE has a fourth. So it starts in CLOSE-UP (`CLOSE` in `main_sdl.c`), and late it shows every second picture. Not measured on a device yet.

A line every 10 seconds in `log.txt`: pictures and frames a second, the work of each in ms and the game's part of it, gaps in the sound, the look chosen.

## Tests on a PC

`-size WxH -script FILE`: orders by the frame, listed above `script_run` (buttons, sticks, pictures, snapshots; `trace 1` prints what the game gets). Under Xvfb with `SDL_AUDIODRIVER=dummy`; the ARM program under `qemu-aarch64-static` with an ARM SDL2 and `SDL_VIDEODRIVER=dummy`.

## Before PortMaster's catalogue

- Neither Pinball NS nor this fork has a licence for its own code: ReiniShari's permission is needed. Genesis Plus GX is not for commercial use; LakeSnes is MIT.
- A picture of 640 x 480 for the catalogue, with nothing of a game that is not allowed.
