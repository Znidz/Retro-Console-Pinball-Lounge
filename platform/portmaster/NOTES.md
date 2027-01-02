# The handheld version (PortMaster)

For Linux handhelds with buttons and a wide screen; the first one aimed at is the R36S (RK3326, 640 x 480). `main_sdl.c` is the whole front-end, on the phone's `app.c` (ROMs, saves, settings) and with its `ui.c`, `design.c` and `screen.c` for what they know of the games. SDL2 is the device's own, looked for as the program starts (`sdl_dyn.h`).

**Run on an R36S by the user in 4.0**, where Psycho Pinball was slow; not measured on a device since the work on speed of 4.1, 4.3 and 4.8 (version 4.9, December 2026), but Devil Crash was still slow in 4.7, most of all with a filter (the user). Tested on a PC, and the ARM program in emulation (qemu).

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

- **LOW PASS FILTER** in the menu (4.9): the sound of every game softened, for a small speaker (`low_pass` in `app.c`, for the phone too since 5.7). The same one-pole filter as the Mega Drive core's own, which is off; LIGHT is that one's usual 60%. Measured on Devil Crash: LIGHT -4.6 dB from 4 to 8 kHz, STRONG -10.2 dB, nothing under 300 Hz. LIGHT at first since 5.7 (an older `handheld.txt` with OFF, which nobody had to choose, too).

- **LEADERBOARD** (5.0): no network is used. `qr.h` makes a QR code of the address that sends the best score not sent yet, or of the boards. A phone scans it. NAME is chosen letter by letter.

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

### 4.3: every game, for 60 pictures a second

**Not measured on a device.** The numbers are the main thread's work for a frame at 640x480, in millions of cycles, of a model: the ARM program in qemu with a plugin that counts its instructions and the misses of an R36S's caches (0.72 an instruction, 9 an L1 miss, 45 or 150 an L2 one). Psycho Pinball in 4.0, slow on the user's R36S, is 15 to 16 on that scale. Average of 300 frames of play, and the 95th in a hundred:

| Game | First view, 4.2 | 4.3 | Other view, 4.2 | 4.3 |
|---|---|---|---|---|
| Pokémon Pinball | 4.3 / 4.5 | 4.0 / 4.2 | 4.6 / 4.7 | 4.2 / 4.4 |
| Super Robot | 5.2 / 5.3 | 4.2 / 4.7 | 5.4 / 5.5 | 4.4 / 4.9 |
| Little Mermaid II | 10.4 / 11.7 | 4.5 / 5.6 | 10.6 / 11.9 | 4.7 / 6.0 |
| Kirby | 2.9 / 3.4 | 2.8 / 3.3 | 2.9 / 3.4 | 2.7 / 3.3 |
| Revenge of the 'Gator | 8.8 / 12.5 | 4.8 / 6.3 | 11.3 / 25.0 | 5.6 / 7.8 |
| Psycho Pinball | 7.5 / 9.9 | 6.5 / 9.2 | 10.3 / 13.4 | 7.7 / 10.2 |
| Devil Crash | 10.6 / 11.3 | 6.4 / 8.0 | 15.7 / 17.2 | 7.7 / 9.3 |
| Battle Pinball | 22.1 / 22.6 | 8.2 / 8.6 | 22.6 / 23.0 | 9.8 / 10.8 |
| Pokémon Ruby & Sapphire | 7.5 / 8.6 | 6.6 / 8.0 | 8.5 / 10.4 | 7.1 / 9.0 |

- **Super Nintendo**: a loop that only waits is jumped over, to the cycle (`cpu_loop`); reads through a table of pages (`fast.h`); one ROM for all the machines; lines drawn 16 pixels at once (`snline.c`); only the rows shown, and a line whose sources did not change is not drawn again (`battle.c`); boards out of the view once in four frames.
- **Mega Drive**: Devil Crash's table goes through the same lines, three threads, as Psycho's; of the console's own picture only the lines used are made; smaller tables for the sound chip.
- **Game Boy**: Kirby's and the Little Mermaid's echoes run on other threads.
- **All**: the flicker filter leaves out rows that have not changed for a while, and shares a tall table between three threads (`filtered` in `screen.c`); four walls beside the table are kept, and one is not made again for a light that blinks (`WALLS_WAIT`).

**Translating the ROMs to C or ARM beforehand (a recompilation, a decompilation) was looked at and not done**: running the games' own code is the small part of a frame, about 3 million ARM instructions for a whole Game Boy Advance. The rest is drawing, sound, waiting and copies, which would all stay.

**The light beside the picture** (4.4, the user's wish) is in the picture's own pixels and in few colours (`light`, `nd_coarse`), and the filters go over it as over the picture: one part more for the shaders, and in the light added by SDL's own drawing. At 1x, where no filter is drawn, its pixels are as large as the console's own screen would have them. An eighth of its rows are made in a frame.

**The graphics chip** (4.8). Devil Crash was slow with a filter and its processor work was not the reason (5 to 6 ms of the 16.7 by the model above). Counted with the Mali-G31's own compiler (Mesa 24.0.5, `panfrost` on its `drm-shim`, `BIFROST_MESA_DEBUG=shaderdb`), in steps for a pixel:

| | up to 4.7 | 4.8 |
|---|---|---|
| SCANLINES | 249 | 69 |
| CRT S-VIDEO | 249 | 115 |
| CRT RF | 249 | 135 |
| GAME BOY COLOR | 126 | 72 |
| GAME BOY GREEN | 126 | 43 |

- `CRT_LEAN_GLSL` (`crt_look.h`): the same look for a small chip, each kind compiled with only what it needs; the phone keeps the full one. Its pictures are within 4 of 255 (SCANLINES), 11 (S-VIDEO, the noise) and, for RF, another draw of the same noise.
- A game narrower than the screen had the light beside it drawn three times under it: by SDL, by the shaders over the whole screen, then the picture on top. For Devil Crash 1.75 screens of shader a frame, where Psycho has 1. Now only what is seen (`crt_gl_around`).
- Together about 134 million steps a frame before, and 21 (SCANLINES), 35 (S-VIDEO), 41 (RF) now. The chip does 4 to 8 thousand million a second (one core or two, 520 MHz: not checked on the device), so 16 to 32 ms before, 5 to 10 at the most now.
- **On the user's R36S** (4.8): Devil Crash at 60 with SCANLINES, still slow with CRT S-VIDEO and CRT RF. Left so, the user's choice.
- A picture just sent is not written over while the chip may still read it: three by turns (`CG_RING`, `tex`).

**Devil Crash's bonus stages** (5.4; the user, in 5.3: slow, "especially on the boss and special screens"). By the model above a frame there took 14.3 to 14.9 Mcycles on the main thread, the table 6.5; now 5.5 to 6.8. Nothing on the screen is different, with any filter (compared over 100,000 frames, and through OpenGL ES).

- The floor around a stage was made again from nothing for each frame (7.3 Mcycles). Now only when its piece of 96 x 40 has changed: one frame in five over long games, mostly fades. The same for the bricks of its title.
- What was made from it (`continued`) is kept too, and not sent to the graphics chip again.
- The light behind that floor was made, sent and drawn through the filter, and nobody could see it. Not any more; when it is needed again it starts from the picture as it is (`glow_old`).
- The console's screen is copied in rows, not with four tests for each pixel.
- `-O3` for the whole program was tried: nothing gained on the table. Left at `-O2` but for mGBA.

**Pokémon Ruby & Sapphire** (5.3; slow on the user's R36S in 5.2). Half of the 50,000 instructions of a frame of each of its machines were the game's sound mixer, in the twins too, which nobody hears. In millions of host instructions a frame, in CLOSE-UP, counted on a PC:

| | 5.2 | 5.3 |
|---|---|---|
| each machine | 5.4 | 3.1 |
| all, with the drawing | 22.5 | 15.9 |

- The mixer's three inner loops are native (`src/ag/agmix.c`), with the same registers, memory and cycles.
- Copies of the console (DMA) are made as whole pieces.
- The twins' noise channel stood still while muted, then made up for it all in one frame: ten times the usual work, every 3 to 6 seconds, in both twins at once. Gone.
- By the model above: main thread 6.4 to about 5.1, twins 2.2 to 1.2, worst frame of a twin 16 to 2.5. Checked: the game's whole state, the twins' memories, the sound and the picture are the same over 40,000 frames. Not measured on a device yet.

A line every 10 seconds in `log.txt`: pictures and frames a second, the work of each in ms and the game's part of it, the time the screen was waited for (long, with fewer than 60 pictures: the graphics chip is late), gaps in the sound, the look chosen, and the speed the system runs the processor and the graphics chip at.

## Tests on a PC

`-size WxH -script FILE`: orders by the frame, listed above `script_run` (buttons, sticks, pictures, snapshots; `trace 1` prints what the game gets; `step N`: N frames for each picture whatever the clock says; `mark`: calls `bench_mark`, for a counter to start and stop at). Under Xvfb with `SDL_AUDIODRIVER=dummy`; the ARM program under `qemu-aarch64-static` with an ARM SDL2 and `SDL_VIDEODRIVER=dummy`.

## Before PortMaster's catalogue

- Neither Pinball NS nor this fork has a licence for its own code: ReiniShari's permission is needed. Genesis Plus GX is not for commercial use; LakeSnes is MIT.
- A picture of 640 x 480 for the catalogue, with nothing of a game that is not allowed.
