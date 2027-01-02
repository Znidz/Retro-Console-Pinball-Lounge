# Decisions

What the app must feel like, and why it is as it is. A change that goes against one of these should be asked for, not slipped in.

## What it must feel like

- **The table is the point.** As much of it as the phone can show, sharp, with nothing over it.
- **Flippers answer at once**, everywhere, and all of them move, wherever the ball is.
- **Nothing jumps.** The controls have one size and one place in every game and on every screen. No panel slides in, no picture pops.
- **Nothing blinks or glitches**: a part of the table not yet known is filled before it is seen.
- **60 frames a second.**
- **Every game behaves the same**: the same menu, words, controls and options.

## Choices

| Choice | Why |
|---|---|
| Whole table by default; FULL WIDTH for Psycho Pinball, Devil Crash and Dragon's Revenge | Those are too small on a phone when shown whole |
| VIEW is remembered for each game | The right one depends on the table |
| The bottom corners of the screen are the flippers, in every game | Large targets for the thumbs |
| MENU and START on either side of a centred pad | The owner's design |
| The buttons look like those of the console played, in the game's colours, with no flipper on them (4.4, the user's wish) | `pb_theme` in `pinball.c` gives the console and the colours, `draw_key`, `draw_pill` and `draw_pad` in `design.c` the shapes: designs of our own, no real pad copied. The boxes are the same in every game. B and A are written on them in the game's menus only |
| Vibration tells what was hit, and how hard, in every game (4.5, the user's wish): OFF, LIGHT, FULL | One buzz of 60 ms for all felt alike. Walls tick, flippers click, bumpers knock twice. About one a second in play; a long one is not cut by a wall |
| Pokémon Pinball is not listed where Generations is installed (4.6, the user's wish) | Generations has its Red and Blue tables, and Gold and Silver. The original's ROM and saves stay: the patch needs the ROM |
| BLUR is in pixels of the console's size and in few colours, under the filter like the table (4.4, the user's wish) | As smooth as the phone's screen, it did not go with the picture |
| SIDES: BLANK, WALLS, FRAME, BLUR, CONSOLE | WALLS only where a table's walls can be repeated; the others get FRAME in its place. CONSOLE (4.0, the user's wish) for the Game Boy games: a design of our own, no real console's shape, name or colours |
| SCREEN FILTER: a choice for the Game Boy games, another for the television ones (4.0) | DOT at first for the first (the user's wish), NONE for the others |
| GAME BOY GREEN plays the ROM without its colour patch (Kirby, 'Gator) | The user's wish: the green screen showed four greys, not colours. Its saves are apart (`dmg_`): the two ROMs' states are not interchangeable |
| A look is one pass, at most six fetches a pixel, in the console's own lines and dots | 60 pictures a second on small machines. No ghosting on the green screen: the ball would smear |
| Looks from public domain shaders only | The GPL ones (zfast-crt, crt-pi) do not go with Genesis Plus GX's licence |
| Menus and bonus screens are the game's own, centred | They fit already |
| What surrounds such a screen goes on over the phone's (3.16, the user's wish): a grid, a floor in perspective, a wall, never a black box where the game has a pattern | `backdrop.c`, `mdwall.c` |
| Missing parts fetched by a sweep | Better than bundled pictures of tables: nothing of a game is in the repository, and lights and colours stay live |
| A folder of ROMs can be watched | Adding nine games one at a time is tedious |
| ROMs and patches recognised from their contents | File names are unreliable |

- **Nothing stops because the ball is elsewhere** (the user's wish, for all games): enemies move, lamps flash and flippers answer on the whole table. Kirby and Gator run each floor in a machine of its own (`KbEcho`), the games of the Mega Drive and the Super Nintendo each part of the table (`mdecho.c`, `sntall.c`). Little Mermaid II's are the same game with its camera elsewhere (`MerEcho`).
- **What is shown out of view is what the player will find there** (3.14): Scarfies go with the ball that leaves their floor, as in the game, not when it comes back.
- **A creature is the same one wherever the camera is** (3.9, the user's wish, for Devil Crash): an echo's goes its own way, and jumps when the camera comes. Where a game keeps its creatures' places itself, they are drawn from there; echoes only for what does not move.
- **One colour around a cutscene or a menu**, above and below it, and the picture as wide as the screen whatever its size.
- **A screen on a gradient goes on above and below it** (the user's wish, for Battle Pinball's title): its colours continue as they were going, slower and slower (`gradient` in `design.c`), and a beam of light on black runs the whole height (`beam`). Found from the picture, for any game.
- **A pattern behind a title goes on over the whole screen** (3.8 and 3.9, the user's wish): read from the game's own memory at each frame, without what stands on it, so it moves and fades with it. Psycho Pinball's patterns, Devil Crash's bricks (`mdwall.c`); Kirby's sky, meadow and ground, the Little Mermaid's bubbles, Super Robot's white above and black below (`backdrop.c`). Pokémon's and 'Gator's are plain white: nothing to go on with.
- **A board of one screen has its own colours, blurred, above and below it** (3.8, the user's wish, for Battle Pinball), but with SIDES: BLANK.
- **Fewer games, done well** (3.8, the user's wish): Dragon's Revenge, Crue Ball, Jaki Crush, Pinball Dreams and Pinball Fantasies are put aside. Their code, numbers and files stay (`APP_ASIDE` in `app.h`; the picker's rows are `PICK` in `ui.c`); `make ALL_GAMES=1` builds the tools with them.
- **The ball does not wait while the console loads** (3.13, the user's wish): Kirby and Gator stopped for up to a quarter of a second at each change of floor, to hide a jump of the view that is not there on a whole table. Only the loading is skipped; the ball's movement is the game's. The other games were looked at: they stop only where the game means to (a lost ball, a bonus, the slot).
- **The camera rests**: in FULL WIDTH it goes from stop to stop with a glide, it does not follow the ball row by row.
- **A table wider than the console's screen never scrolls sideways**: the picture is its whole width.
- **Pinball Dreams and Fantasies are locked**: whole, at the width of the screen, nothing scrolls (the user's wish). They fit, so WHOLE TABLE and FULL WIDTH are the same there.
- **Boards that the ball goes between are one table** (3.10, the user's wish, for Battle Pinball): stacked as they join, all alive. The enemy's board and the bonuses are shown alone, as Kirby's. The ball must be seen all the way from one to the next, at its speed, and the view goes along before it is there (3.11): without that the user would rather have one screen.
- **A board of one screen is centred** over the controls (Battle Pinball's enemies), as are titles and cutscenes.
- **WALLS** continues each row with bricks from the same height of the table, in its colours.

- **LOW PASS FILTER, LIGHT at first, in every version** (5.7; the user: "a bit of the top end taking off"). It was on the handhelds only, and off.
- **Kirby goes over shadows** (5.7), not under them as on the console (the user took it for a fault). Bodies still pass over him.
- **The column under Devil Crash's panel** (5.5; the user: "how should we fill the black area?"): the panel's own silver frame goes on down to the table's last line, over the bricks of the table's right wall at half their light. Full bricks were too loud beside the table, and the skull's hair ended in the middle of them; the frame gives it an edge.
- **Speed before small things nobody plays by** (4.3, the user's wish: 60 pictures a second on an R36S, accuracy can go where play does not change). So Devil Crash's bonus panel comes a frame later, Battle Pinball's boards out of view move in steps in CLOSE-UP, and the wall beside a table follows a blinking light a few frames late. Rules, scores, timing and sound are the same, to the bit.
- **Pokémon Ruby & Sapphire is in** (4.2, the user's wish; it was left out before, for another project's sake): the console's own game in an emulator, as the others here, not a port of its code.
- **Handhelds** (4.0, the user's design): 640 x 480 first, any size; WHOLE TABLE or CLOSE-UP, no map; only whole sizes (1x, 2x, 3x), on this version alone (WIDTH: TV or STRETCHED widens it, if asked for); flippers on the triggers too, the right stick the plunger, the left one the nudge. Beside the picture its pattern goes on where it has one, else its colours blurred ([notes](../platform/portmaster/NOTES.md)).

## Tried and dropped

- **A small overview of the table beside a zoomed one** (FlipPad): distracting. Now the table fills the width and scrolls.
- **Devil Crash's panel sliding over the table when its numbers changed**: annoying in play. Now a row under the score.
- **Assuming a FlipPad covers half of the screen**: it covers 37% of a Pixel 7a. The size is now computed in millimetres.
- **Table walls stretched to the edges in every game**: ugly where the walls do not tile.
- **COLOURS in the menu** (black and white, green): out in 4.4, the user's wish. SCREEN FILTER does it better.
- **A tap on the table as a nudge, with the controls hidden** (up to 4.3): a flip that came down too high was a tilt, and a table as tall as the screen had no flippers. Now the corners always flip and a swipe nudges (4.4, the user's wish). A swipe down is the straight nudge, as one up: no game has a nudge down.
- **Shades of BLUR made for red, green and blue apart**: greys were red and green dots. The brightness alone is stepped (`nd_coarse`).
- **Controls drawn in the game's pixels**: their size changed from game to game.
- **Keeping sprites out of view as last seen, flippers included**: smeared flippers.

## Out of scope

- Changing the games: no cheats, no new physics.
