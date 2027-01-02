# What is known about each game

Found by watching the games run; all of it is used in the code named. Addresses are the console's. A ROM of another region or version can differ: each module checks what it can and falls back to the game's own screen.

## How a game is recognised

| Game | Header | App slot (`APP_GAME_*`), file prefix |
|---|---|---|
| Pokémon Pinball (US) | checksums and routines: `pinball_rom.h` | 0, none |
| Pokémon Pinball Generations 1.6 | the same | 1, `gen_` |
| Super Robot Pinball (English patch) | title `S.PINBALL`, code `BSUJ` | 2, `srp_` |
| Little Mermaid II Pinball Frenzy | title `PNBALFRENZY` | 3, `mer_` |
| Kirby's Pinball Land (also DX) | title `KIRBY'S PINBALL` | 4, `kir_` |
| Revenge of the 'Gator (also Gold) | title `PINBALL` or `GATOR GOLD` | 5, `gat_` |
| Psycho Pinball (Europe) | name `PSYCHO PINBALL` | 6, `psy_` |
| Devil Crash MD (Japan) | name `DEVIL CRASH MD` | 7, `dev_` |
| Dragon's Revenge (USA, Europe) | name `DRAGON'S REVENGE` | 8, `drg_` |
| Crue Ball (USA, Europe) | name `CRUE BALL` | 9, `cru_` |
| Battle Pinball (Japan) | name `BATTLE PINBALL` | 10, `bat_` |
| Jaki Crush (Japan) | name `JAKI CRUSH` | 11, `jak_` |
| Pinball Dreams (USA) | name `PINBALL DREAMS` | 12, `drm_` |
| Pinball Fantasies (USA) | name `PINBALL FANTASIES` | 13, `fan_` |

## Put aside

Since 3.8 the app does not list these: 8, 9, 11, 12, 13 (`APP_ASIDE`; `make ALL_GAMES=1` for the tools with them). Seen on a phone or in tests, and not mended:

- **Crue Ball**: after some minutes, torn lines in the upper table (about 130 to 290): lines of the plane that the game had not drawn yet for an echo's camera, those of 256 lines away, recorded as good, and then kept in `table.map`. Black at the top until the ball has been there. A flipper more above the lower left one after about 1,000 points: the game's own, or not, is not known.
- **Pinball Dreams, Pinball Fantasies**: flippers that did not follow quick keys while the ball waited or was far away (a cause was found in 3.8: an echo kept the plunger's key for up to 80 frames after it came; not checked on a phone); a thin line across the lower table in some frames; tables that start black.
- **Jaki Crush, Dragon's Revenge**: not finished to the standard of the others.

## Where the scores are

Read by `pb_score` (5.0). Found by comparing the score on the screen with the memory, then followed over whole games of all ten, the patched versions too: in each, it goes back to 0 as the next game starts or at the title, and at no other time. In Psycho Pinball it is the score of the player whose turn it is. Pokémon Ruby & Sapphire's is in the block described below, at +$44 and +$48.

| Game | Address | How it is written |
|---|---|---|
| Pokémon Pinball | `W_Score` (`$D46A`) | two digits a byte, the lowest first, without the last 0 |
| Super Robot Pinball | `$C531` | a number, 32 bits, the lowest byte first |
| Little Mermaid II | `$D642` | ten bytes, a digit each |
| Kirby | `$C0BB` | two digits a byte, the highest first, without the last 0 |
| 'Gator | `$C0DD` | the same |
| Psycho Pinball | `$FF0510` | text, a digit a byte (player 1) |
| Battle Pinball | `$7E043A` | ten bytes, a digit each, the lowest first |
| Devil Crash | `$FFF632` | a number, 32 bits, the highest byte first, in hundreds |

## Pokémon Pinball, Generations

The top of `src/game/pinball.c` explains it; the addresses are in `pinball_rom.h`. The picture is 192 x 290: a top half of 136 rows, a bottom half of 144, a status bar of 10.

## Super Robot Pinball (`srp.c`)

- The table: tile numbers in work RAM bank 2, attributes in bank 3, 32 tiles a row, 26 x 50 used (208 x 400).
- Camera `$C50F` / `$C511` (16 bits, table pixels), its limits `$C51F` / `$C521`. `$CBAD`: 0 on the table, `$FF` on the corridor bonus stage, which uses the same map buffer.
- Hooks: `$2332` is the visibility test (made to accept the whole table), `$2226` the sprite writer (its sprites are taken in table coordinates).
- **The animated objects** (the robots of a battle, their shots, the explosions) have a routine of their own, `$1F5F`: bit 5 of the object's first byte says it is on the table (it calls `$2332`, back at `$1F89`) and not on the screen; it writes its sprites itself, `$2091` to `$20D1`, not with `$2226`. Hooked since 3.12: they were taken for the screen's, and the player's robot stood on the flippers.
- A sprite belongs to the last visibility test **only if the same routine made both** (same stack, a return address close by): then its place on the table is exactly the test's. The opening of a battle (bank `$0A`, `$4BC0` to `$4F62`: WARNING, the halves of the capsule, the sparks) works out x itself, as the screen's place, so the scroll (`$FFC3`) is added back.
- `$07A7` closes the sprite list. A list may take two frames to write: it is shown only once closed.
- **The map in work RAM changes a frame before its patterns reach the screen**: the table is drawn with the map as it was when the frame began, and with the palettes of now. Otherwise the enemy is scrambled for a frame at each change of pose.
- The game's sprite list reaches the screen one frame late. Lines drawn with scroll changes in mid-screen (the slot) are copied from the real screen, from the first column that differs to the last; the places of the sprites do not count as differing.
- It loads graphics by HDMA, which Pokémon Pinball never does.
- Some scenes write sprites with `$2226` but **without** `$2332` (the finishing move of a battle, the slot's symbols, the time left): they stay in the game's own list, and are drawn at the screen's place on the table. The time (tiles `$22` to `$36` at 128, 10 of the screen) and the enemy's bar under it are drawn in the status bar instead, or they would run about with the camera.
- Enemy's strength in a battle: `$C6C3` (set it to 1 to see the end of one). In a battle the screen shakes up to 8 rows past the table's ends.
- Between two screens the map and the tiles are changed one after the other: the last picture is kept while the table drawn does not look like the console's screen (`srp_compose`).

## Kirby's Pinball Land, Revenge of the 'Gator (`kirby.c`, two profiles)

- The same engine by HAL. The camera has stops every 72 rows: `$FFCD` (Kirby, 2 to 6), `$FFCE` (Gator, 0 to 6). The screen is off while it moves (5 to 14 frames: the next part is unpacked, the ball waits, the timer's interrupt keeps the music going).
- **That wait is taken out** (3.13): on a table, `gbc_run_frame` runs what is done with the screen off out of time (`quick_off`, `run_screen_off` in `gbc.c`), so the ball does not stop between floors. The first picture then still has the sprites placed for the view before, and not yet its numbers and score; Gator's ball comes one picture later than the rest, two when the game is late. They are drawn where they belong (`stale`, `draw_stale`). The ball's row (`$FF8D`) changes a frame before the stop.
- **Kirby's flight** (3.16): A pressed at the very end of the spring's travel (3 frames), or a star, sends him up through every floor: `$C32E` is 1, and he is an object in the slot at `$DE70` (column `$DE75`, row `$DE77`). The ball's own place means nothing meanwhile. His trail: up to four stars, which in the bits of `$C44C`, places from `$C452` and `$C45A`, speeds from `$C462` and `$C46A` (8.8), frames left from `$C472`; the game drops them at each change of floor.
- **Is it a table?** Kirby: `$C2ED`, read as the screen comes on: 0, 1 and 12 are the tables, 5 the hub, 2 and 9 bosses, 6 the ranking, 255 the title and the score. Gator: `$FFD7` is 0 **and** the stop is 6 or less; stop 8 is the first bonus stage, 16 the gator that eats the lost ball, 18 the title, 20 the score, 22 the best scores.
- **Shadows** (5.7): the game's sprite list has every creature before the ball, and a creature's shadow is in its own sprites: the console shows it on the ball. `ball_over_shadows` draws the ball again there. A shadow is told by its look (one colour, wide, low, nothing of the creature under it): the birds, their eggs, the snow creatures, the robot, in both the original and DX.
- `$DE11` (Kirby) is the music asked for last, not the screen: it keeps the number of the screen before.
- Tables: Kirby's world rows 144 to 567 (three floors), Gator's 0 to 567 (four). At the even stops the last 8 rows of the view are the score bar; at the odd ones they are table.
- The ball: Kirby `$C47B` x, `$C47D` y, `$C480` speed; both work on `$FF8A` and after. Its tiles: `00`, `02`, and Kirby's `20`, `22`, `28`; others when he is hurt or on his star. An echo's is held at x 200, beside the screen (3.10): nothing meets it there.
- The floors are first seen on a *ride*, a copy of the game whose ball is pushed up through every stop. Gator's view does not follow a ball that waits on the plunger: the ride presses A first.
- **Flippers**: three sprites each, tiles `04 06 08` at rest, `0A 0C 0E`, `10 12 14` up; the right one turned over, 38 columns after the left one. Left column 49, but 41 on Gator's two lower floors. Rows in the floor: 116 116 120, 116 119 119, 116 113 105.
- **What the game drops when the ball leaves a floor** (3.14): the other creatures wait and go on, but table 1's Scarfies and table 0's Mr. Frosty, in the middle of the bottom floor, go for good, their letters unlit; new ones come about a second after the ball is back, in a puff of stars. Table 1's red ball is off (bit 4 of `$C3F6`) when the ball comes to its floor from another. The creatures are 10 slots of 16 bytes from `$DE00`: `+0` the address of a script, `+2` frames waited, `+4` x and `+6` y (8.8). The wait before the first is the script `$68AF` in slot `$DE10` (table 0), `$6833` in `$DE20` (table 1): an echo has it held at 0.
- **The Maxim Tomato that closes the drain** (3.15) is background, 16 rows of it, the last 8 beside the score bar: the bar is in two halves (x 0 to 63 and 96 to 159) and the floor's rows 136 to 143 are seen between them. They belong to the floor (`KB_GAP`), not to the bar. Its time left is `$C324` + floor (`$C327` the bottom's; `$3C`, about 16 frames each, blinking at the end): the bottom's waits while the ball is away, the others are gone when it falls past them; the echoes follow the game's.
- The balls left are written into the corner of the background: that corner is taken from another view.

- **Kirby's opening and title** are one picture of 160 x 256 in the background map, the name at the top, the meadow under it: SCY 112, then up to 0. `bd_kirby` (`backdrop.c`) shows the rest of it. The stage select keeps the map's last lines, and `$C2ED` is 255 in a pause there too: the name's own tiles are the test.

## Little Mermaid II Pinball Frenzy (`mermaid.c`)

- Table 176 x 312, shown through 160 x 136, scrolled both ways (SCX 8 to 23, SCY 0 to 176); status bar in the window at line 136.
- The camera routine is at `00:1A32` (DE: x, HL: y, in tiles and 256ths). The sweep hooks it.
- A row at the moving edge is not recorded: its tiles are not loaded yet.

**Its camera only draws** (3.6): moved by the hook on `00:1A32`, the game goes on the same. So its echoes are copies that get the same keys, and stay in step: three heights, 0, 88 and 176.

**The balls** (3.16): two, 12 bytes each from `$D600`: bit 7 of the first, in play (`$81`: on the plunger); x at `+1`, y at `+5`, 1/32 of a pixel. The sprite is there one frame later, 5 pixels up and to the left; it is the only thing in sprite palette 0. At rest with `$80`: held in a hole, not drawn. Echoes do drift from the game after a random event, so their own ball is never shown.

## The Mega Drive tables (`PROFILES` in `mdtall.c`)

A profile says which video registers mean "this is a table", which planes the table is in, where the fixed displays are, and the table's lines.

### Psycho Pinball

- Four tables; `$FF0509` names it: 0 Wild West, 1 The Abyss (taller: lines 144 to 1119), 2 Psycho, 3 Trick or Treat (lines 24 to 783). Planes A and B, 64 x 32 cells, patterns streamed.
- The dot-matrix display is the window: 48 lines in a game, 24 in the demo (register 18).
- No sweep: each game opens by scrolling over its whole table. The camera word `$FFE180` moves the scroll without drawing the rows, so it cannot be used.
- **The ball**: `$FFEE52` x and `$FFEE56` y, 24.8, 25 and 8 from its sprite's corner (tile `$5B1`); the two frames before at `$FFEE4A` and `$FFEE5A` are its speed. Its camera comes to it slowly, about 97 lines above.
- Under the display the planes hold the table too, from the screen's line 16.
- Keys: LEFT, C; DOWN pulls the plunger; the tilts are LEFT, RIGHT or UP with B held.
- **Its screens' backgrounds** (`mdwall.c`, told apart by registers 16 and 11 and the palette line): the lightning is 320 x 224, on plane B (CHOOSE LANGUAGE, SELECT GAME) or A (the title), with holes where the flags and the name are; the opening is the name (plane B, repeats every 224 lines) under the blots (plane A).
- SELECT GAME: an arrow changes between MULTI and SINGLE, A chooses; for SINGLE, UP, RIGHT, DOWN, LEFT are the tables 0 to 3, then A.

### Devil Crash MD

- The whole table is always in planes A and B (32 x 128 cells, lines 24 to 695). Registers 16, 17, 18 = `$30`, `$90`, `$03`.
- Score bar: the window's first 24 lines. Panel: the window's columns 32 to 39. Beside the whole table it is drawn from its cells, and its frame goes on down to the last line (`panel_column`; the wall's bricks are tiles `$13D` and `$14D` in turn). In FULL WIDTH it is one row under the score (`panel_row`), from these cells: `B.P` label row 4, number row 5; `B.T` 7 and 8; `B.M` 10 and 11; the six bonus stages, rows 16 to 26, every other one, their number in cell 5.
- **Its objects** (creatures, flippers, lamps, the ball first) are a table of `$60` bytes each from `$FFB9A0`, kept up to date wherever the camera is: `+$03` the kind, `+$02` the parts of the table where it moves (bits; `$F`: everywhere), `+$20` y and `+$26` x on the screen (as in the sprite list), `+$22` size, `+$24` tile and colours (0: not shown). They are the sprites of the next frame, to the pixel. The whole table's sprites are drawn from it (`draw_objects`): the skeletons (kinds 7, 8) and the flippers (`$36`, `$37`) are always awake; the crawlers at the bottom (6) wait where they are while the ball is in the upper half.
- **Its patterns from `$2F0` change with the part of the table where the ball is**, four parts: at camera 190, 365, 25 going up, 230, 405, 55 going down; some move every 8 frames (the skeletons walk by them), some show a state (the gate at the left wears away). Each part's are kept and used for its lines (`bank_of`, `banks_keep`), and saved in `table.map`. Where they change depends on the ball's speed too (390 after a shot), and they are loaded some 68 a frame: between two parts, which one is loaded is told by the patterns themselves (`bank_like`, 5.5).
- The table of objects has 150 of them; what follows is something else. The plunger's side door (kind `$35`) is size 15 while it is not made yet: never on the console's screen so.
- **The ball** is kept on the screen, not on the table: `$FFB9B4` x and `$FFB9B6` y, 1/32 of a pixel and 128 more. The camera follows it when it is near the top or the bottom.
- **The bonus stages have the same registers**, for one screen at the bottom of the planes: told by the planes being empty above.
- 3.16: that was not enough: what was loaded before can still be above. The table is told by its floor, plane B, made of tiles `$101` to `$105` from top to bottom. In a bonus stage both planes stand at line 480. Its points after it ("YOU GET BONUS POINTS") are all in the window (registers 17 and 18 `$80`).
- Keys: LEFT, B (also the plunger); A tilts.

### Dragon's Revenge

- The table is plane B, streamed; plane A holds the balls and score. `$FF1A79` is `$55` on a table. Camera 0 to 464, table lines 0 to 687.
- **It scrolls sideways too**, by 8 to 112: the table is the plane's columns 8 to 431, 424 pixels. Recorded by screen column, as up to 3.3, its lines were torn. The picture is the whole width, always: `wx0`, `wx1` in the profile.
- The sweep moves `$FFE608` and `$FFE5C8`: the game itself then draws the rows it comes to.
- Before a game the camera jumps, and what was at the top was another picture: such a jump undoes the last recording (`undo_fresh`).
- **The ball**: `$FFE70C` x (357 more) and `$FFE70E` y (265 more), 1/64 of a pixel, unsigned; speeds `$FFE712`, `$FFE714`. Tiles `$2C0` to `$2CC`.
- Seven flippers, sprites of palette 2 whose tiles are always loaded: `$2DD`, `$2E6` at rest, `$2EA`, `$2F0`, `$2F6`, `$2F8` up (`FLIP_SETS`).
- Keys: LEFT, B (also the plunger); A, C, or both nudge.

### Crue Ball

- Planes A and B, 64 x 32 cells, streamed; registers 17, 18 = `$94`, `$99`. The window's lines 200 to 223 are the dot-matrix display, put under the table.
- Table 370 x 786. Camera `$FF859C` (0 to 586; the scroll is its low 8 bits), 0 sideways on the table and 50 at the plunger.
- **The ball**: `$FF9330` x and `$FF9334` y, 16.16 in table pixels, speed `$FF933C` and `$FF9340`. The game draws its rows only as the ball takes the camera along: a camera written to memory shows old rows, so the unseen parts are fetched by lifting the ball (`ball_ride`).
- Six flippers, palette 3: blades `$446`, `$43A`, `$42A`, tips `$45C`, `$458`, `$452`, from rest to up.
- Keys: any arrow, C; A held and let go is the plunger, and does nothing in play. START pauses. No nudge.

### Flippers of the streamed tables

(Only when the echoes do not show them: on a slow phone, or before they have come.) Their boxes, in picture coordinates, are the table `FK_DEFS` in `pinball.c`, found with `uisim flipheat:`.

## The Super Nintendo tables (`PROFILES` in `sntall.c`)

LoROM, NTSC, no battery. Recognised by the name in their header. On all four, L and R nudge, START pauses, and **SELECT ends the game** (but in Battle Pinball): the app never presses it.

### Pinball Dreams, Pinball Fantasies

The same engine. Mode 1; maps `$7000` and `$7800`, tiles `$0000` with `$2000` (Dreams) or `$3000` (Fantasies; Speed Devils has them the other way round); the display is background 3, the screen's lines from 201 (Dreams) or 192.

- Tables of 320 x 520 and 320 x 574. All 320 columns of a row are always loaded: the lines in view are drawn whole, no need to scroll sideways.
- Table: `$7E0704` (Dreams: Ignition, Steel Wheel, Beat Box, Nightmare), `$7E03C6` (Fantasies: Party Land, Speed Devils, Billion Dollar Gameshow, Stones 'n Bones). Camera `$30`: -8 to 320, to 383.
- **The ball**: `$36` x and `$39` y, 24 bits, 1/1024 of a pixel, 7.25 pixels from its sprite's corner; speeds `$3C`, `$3E`. Sprite tile `$02`, 16 x 16. Held still anywhere it scores nothing. Out of play it is at 139, 521 (583).
- Before a game the camera goes over the whole table, which records it. Rows come late near the edges of the view when the camera is fast.
- Keys: LEFT, A; B or DOWN is the plunger. The menus choose with START.

### Jaki Crush

- 256 x 760, rows streamed. Background 1 the table (map `$1000`), background 2 the ogre's face, added from the other screen. Camera `$1C67`, 0 to 536, a frame ahead; the scroll is that and 232, in 8 bits.
- The score is background 1's columns 32 to 63, rows 7 to 30, always there; the game passes it over the table's first lines now and then.
- **The ball** is an object in tables of 48 words: x `$598`, y `$658`, speeds `$718`, `$7D8` (8.8), 6 pixels from its sprite's corner (tiles `$0C`, `$0E`, `$2C`, `$2E`). **The camera follows its speed**, and only when it is within 12 lines of the top or 96 of the bottom of the screen: so it is driven, by a ball held near an edge with a speed (`hold`).
- Keys: LEFT, A; A held and let go is the plunger.

### Battle Pinball

`battle.c`, since 3.10.

- Four stages: Kamen Rider, Gundam, Ultraman, Loa. **Each is a tower of boards**: the ball leaves one by the top and comes into the next by the bottom, and falls back the same way. (Up to 3.9 these were taken for separate screens. The user's video showed what they are.)
- **`$0431` is the board**: 0 to 3 Rider, 4 to 7 Gundam, 8 to 11 Ultraman, 12 to 15 Loa, from the bottom up, the last of each the enemy's, shown alone; from 16 bonus boards and the end of a ball. From 128: on its way to one.
- Maps `$4000`, `$4800`. A board of one screen is at scroll 288, rows 289 to 511 (Loa's sway by 2 or 3); the upper half of the map then holds pieces of its animations. Gundam's first board is two screens, scroll 64 to 288.
- A change of board: `$0431` changes, two or three frames are black, two dark. A ball above the line 262 (40 on board 4) goes up, one under 500 goes down, wherever it is across, even before it is launched: so an echo goes from a board to another in a few frames. It is held between the flippers (120, 486): nothing scores there.
- **Between two boards** the ball keeps its column and its speed, and goes on through the black frames; it only loses 9 to 17 rows. Its sprite is 4 rows under its line, a frame late. It is drawn on the tower there, not by the console, whose screen ends (`ball_take`, `ball_draw`, 3.11).
- BONUS, BALL and the score are background 3 from the screen's line 192: put under the tower.
- **The ball**: y 8.8 at `$420` and its page at `$402`, x 8.8 at `$422`; speeds `$410`, `$412`. Its sprite's corner is 8 left and 12 above. Tile `$42`.
- Keys: LEFT, A; B held 80 frames and let go is the plunger, and a flipper in play.

## Pokémon Pinball: Ruby & Sapphire (`src/ag/agtall.c`)

US ROM, 8 MB, code `BPPE` (SHA-1 `9fec81ce...`). Recognised by its header and its code. Names in brackets are those of pret's decompilation.

A table is 256 x 436 pixels; the console shows 240 x 160 of it. Addresses in the work RAM (`$02000000`):

| Address | What |
|---|---|
| `$0200B0C0` | the program (`gMain`): +2 its state (2 a game, 3 the demo), +3 a step of it, +4 the table (0 Ruby, 1 Sapphire, 2-7 the bonus stages), +$48 the number of chance, +$2F6 where the layers are scrolled to |
| `$02000000` | the game (`gCurrentPinballGame`): |
| +$13, +$16, +$17 | the board's state, its phase and its step |
| +$38 to +$4B | points to be added, the score |
| +$4C, +$4E; +$58, +$5A; +$68 | the camera: where it is held, where it is, the view of the frame before |
| +$5FA | the camera does not follow the ball |
| +$308, +$624, +$625 | the bumpers: hits, a hit in this frame, cells of a creature won |
| +$6C5, +$6C6 | cells being shown, cells shown |
| +$132C | the ball: its place in pixels at +$10 and +$12 |
| `$0200FBB0`, `$020030A0` | the patterns of the table's rows of cells, 0-31 and 32-55, $400 bytes each |

- **Video memory**: 22 of the 56 rows of patterns at a time, from `$06008000`; the row `r` is at `(r + 10) % 22`. The row under the screen may be half written.
- **Layer 0** is over the table: the score in its rows 62-63, the timer in 11-12 (columns 25-28), the panels elsewhere. It is scrolled again on the way down the screen for a message's dark band.
- **Rules that look at the camera**: the cells of a creature are shown once the view is under row 138; the bumpers, the caves and most creatures are worked out only near the view (110, 168, 220 from the top; 63, 115, 130, 168 from the bottom).
- **Buttons**: LEFT and A the flippers, A the plunger, L and R the tilt (both: up). The app's DOWN is L, its B is R, its SELECT both.
- **Seen**: both tables, catching, hatching, evolving, travelling, the slot, the end of a ball, Kecleon's stage. Not seen: the other bonus stages.
- **Not done**: other countries' versions.

## Vibration (4.5, `src/game/feel.h`)

What is felt in a frame (`pb_feel`: a kind, a strength, a length) is only read, never asked of a game.

- **Pokémon Pinball**: the cartridge's motor, on or off for each frame. `$D803` is a pattern turned by one bit a frame, `$D804` the frames left (`$D917`: off in the game's options); found by their code in the ROM played: Generations 1.6 has them at `$D806`, `$D807` and `$D91A`. Checked there on its four tables (4.6: 90% to 98% of the motor's pulses seen; Ruby and Sapphire are in its source, but its menu stops at Johto). They are set in the frame of the hit, one before the motor turns. A ball that hits a wall hard: `FF`, 1 frame (`ApplyCollisionForces`); bumpers, Voltorb, Shellder, Meowth: `FF`, 3 frames; Diglett, Psyduck, Poliwag: `55`, 4; the slot, force fields, Mewtwo: `05`, 8; Gengar, Seel, the Diglett stage: `33`, `11`, `01`, 8; the Pikachu saver: `FF`, 96.
- **Little Mermaid II has a motor too** (its header says so): half a second, or three short ones. (Up to 4.4 it was thought that Pokémon alone had one.)
- **Ruby & Sapphire**: `PlayRumble` (94 places, patterns 6 to 13) for the Game Boy Player. It does nothing without one: its option, `$0200B201`, is off. The routine is seen as it reads that option (`$080011B6`, the pattern in r1), by a watch in the emulator (`ag_watch`); nothing is written.
- **The others**: a sudden change of the ball's speed. Faster than it came: a bumper, or a flipper if its key has just gone down. Slower: a wall. Stopped: a hole. Checked against Pokémon's motor over 326 s: 87% of its pulses are within 2 frames of a hit read that way.
- **The ball's own speed**, in pixels a frame: Kirby and 'Gator `$FF8E`, `$FF90` (8.8); Super Robot `$C5B2`, `$C5B4` (8.8), its place `$C58D` and `$C590` (16.8); the Little Mermaid at `+3` and `+7` of each ball (about 1/14); Devil Crash `$FFB9CC`, `$FFB9CE` (1/32); Battle Pinball `$412`, `$410` (8.8); Ruby & Sapphire `+$30`, `+$32` of the ball (8.8, moved three times a frame). Psycho Pinball: from its places; it misses a frame now and then, the ball still for one, which is not a stop.
