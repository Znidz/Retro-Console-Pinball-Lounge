# Adding a game

The work is mostly finding out how the game keeps its table. Do that first, with small programs, before touching the app.

## 1. Know the screen

Play the ROM without the app and write down which values are the same on the table's screen and different everywhere else.

- Mega Drive: `build/mdprobe ROM regs` prints each new set of video registers with a picture of the screen. `ROM scroll` gives the camera's range, and so the table's height: the last camera + 224.
- Super Nintendo: the map and tile addresses of the backgrounds (`Ppu.bgLayer`), and the layers on each screen: `on_table` in `sntall.c` compares them. Two tables of one game can differ (Speed Devils has its two backgrounds' tiles the other way round).
- Game Boy: `LCDC`, `WX` / `WY`, `SCX` / `SCY` in `g.s.io[]`, then a byte of work RAM naming the screen. Compare memory dumps between a menu and a table, and between two heights of the ball.

Then decide the kind of table with the list in [ARCHITECTURE.md](ARCHITECTURE.md#how-each-kind-of-table-is-drawn). The question is: when the ball is at the bottom, is the top of the table still in memory? If the background plane is as tall as the table, draw it from there. If it is 256 lines tall, it is streamed.

## 2. Find the camera

Look for a word in RAM that follows the scroll and is one frame ahead of it. Write to it on a **copy** of the machine:

- the picture moves and the new rows are drawn: a sweep is possible;
- the picture moves but the new rows are old tiles: another word leads the drawing; keep looking;
- nothing happens: the value is a result, not the source. On the Game Boy, hook the routine that computes it.

**The ball is often the better handle** (3.4). Find the words that hold its place (they follow its sprite; write to each, one at a time, and see which one moves the sprite and the camera), and its speed. Held still somewhere, it makes the game bring its camera, its rows and its creatures there by itself: that is a sweep without a camera to write, and it is what an *echo* is made of. Hold it at several columns, and compare the score after a few seconds: a place that scores is a bad one.

## 3. Draw the table

- Mega Drive: add a line to `PROFILES` and an `MDT_*` number in `mdtall.h`, then one to `DEFS` in `mdecho.c` (its ball: the words that hold it, its tiles, where the camera shows each part) for the parts out of view to live.
- Super Nintendo: a line in `PROFILES` of `sntall.c` (its table, its displays, its ball's sprites, where to hold the ball for each part), the words of its ball in `ball_x`, `ball_y` and `hold`, and an `SNT_*` number.
- Game Boy: a module like `mermaid.c` (recorded) or `kirby.c` (stops), called from `srp.c`.

Rules that cost time to learn:

- Record a line only once the camera has been steady or slow for a few frames, and not the rows at its moving edge.
- When the camera jumps, forget what was recorded in the last moments: it was another picture.
- Count some frames before leaving the table mode: games blink their screen off.
- Fixed displays are copied from the console's own screen.

## 4. Flippers and other sprites

Out of view the game does not draw them. Find them with `build/mdprobe ROM sprites` (tiles that go with a key), then:

- their tiles stay loaded: draw them yourself, as `draw_flippers` of `kirby.c` does; better still, find the game's table of objects (Devil Crash: `draw_objects`);
- they are part of a streamed plane, or their tiles are unloaded: `uisim flipheat:N:SEED:NAME` prints the box of each flipper; add them to `FK_DEFS`.

## 5. Tell the app

| Where | What |
|---|---|
| `pb_md_rom`, `mdt_profile` or `srp_plain_game` | recognise the ROM from its header, never from its file name |
| `md_buttons` in `pinball.c` | flippers, plunger, tilts |
| `APP_GAME_*` in `app.h`, `game_path` in `app.c` | a slot at the **end** of the list (the numbers are in the players' settings) and a file prefix |
| `UI_PICK_GAMES` in `ui.h` and the picker in `ui.c` | its name in the list |
| `APP_WIDE_DEFAULT` | FULL WIDTH at first, if the whole table is too small on a phone |
| About texts, `README.md`, `docs/GAMES.md` | credits, and what you found |

A new console needs its emulator behind a small header like `src/md/md.h` (open, run a frame, screen, audio, memory, state), and its licence checked. The Super Nintendo is planned in the README.

## 6. Prove it

Compare the tall picture with the console's screen, in the camera's view, over thousands of frames of random play: they must be the same but for what was changed on purpose. Then follow [TESTING.md](TESTING.md).
