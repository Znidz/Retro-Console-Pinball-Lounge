# Architecture

## The idea

A console pinball game keeps a table two to five screens tall and shows a window of it that follows the ball. The app runs the real game in an emulator and draws the table itself, whole, from the console's memory at each frame. The game does not know.

There are three difficulties, and every module is an answer to them:

1. **Finding the table.** Is the screen a table now? Where is the camera on it?
2. **What the console does not have.** Some tables are never whole in video memory: their parts are loaded as the camera comes.
3. **What the game does not draw.** Sprites out of the camera's view (flippers, targets, monsters) are not drawn at all.

## A frame

```
platform (Android...)                          60 times a second
  └ app_run_frame            platform/mobile/app.c
      └ pb_run_frame(buttons)        src/game/pinball.c
          ├ Game Boy: gbc_run_frame, then srp / kirby / mermaid draws the table
          ├ Mega Drive: md_run_frame, then mdt_frame draws the table
          ├ Super Nintendo: snt_run_frame (battle.c: bat_run_frame)
          ├ Game Boy Advance: agt_run_frame
          └ feel_run: what the ball has hit (feel.h)
      └ screen_new_picture           platform/mobile/screen.c
          (30 Hz flicker mixed; FULL WIDTH: the part shown; what surrounds the game)
  └ app_build    -> display list (UiList)       ui.c
  └ app_frame    -> one picture, 0x00RRGGBB     screen.c, design.c
  └ the platform's renderer draws the list      gles_render.c, metal_render.c, softui.h
```

Input goes the other way: touches and gamepads become Game Boy buttons (`GBC_LEFT`: left flipper, `GBC_A`: right flipper, `GBC_DOWN` / `GBC_B` / `GBC_SELECT`: tilts, `GBC_START`), and `pinball.c` translates them for the Mega Drive games (`md_buttons`).

## The interface of the games: `pb_*`

| Call | Meaning |
|---|---|
| `pb_init(pb, rom, size, rate)` | recognises the game from its header |
| `pb_run_frame(pb, buttons)` | one frame |
| `pb_frame(pb, &w, &h, &stride)` | the picture: the whole table, or the console's own screen elsewhere |
| `pb_layout_size` | the size the layout is made for: the same in a game's menus and tables, so that nothing jumps |
| `pb_table_edges(pb, &y0, &y1, &l, &r)` | the rows that scroll: above `y0` and from `y1` on are fixed displays (score, status bar) |
| `pb_focus_y` | the row to follow: the ball, or the middle of the game's own view |
| `pb_set_full_width` | the table alone, without a panel beside it |
| `pb_snapshot_*`, `pb_sram`, `pb_table_memo` | saves; the recorded parts of a streamed table |
| `pb_feel` | the hit of the frame just run: its kind and strength, for the vibration |
| `pb_theme`, `pb_console_size` | the kind and colours of the buttons on the screen; the size of the console's own picture |

`Pinball` holds one of five engines: `pb->md` (Mega Drive), `pb->sn` (Super Nintendo), `pb->ag` (Game Boy Advance), `pb->srp` (Game Boy games but Pokémon's), or none of these (Pokémon Pinball, the original of the project).

## How each kind of table is drawn

| Kind | Games | How |
|---|---|---|
| Two halves loaded separately | Pokémon Pinball, Generations | Both halves run every frame, each in its own page of video memory, through hooks on the game's routines (`pinball.c`) |
| Whole map in work RAM | Super Robot Pinball | Drawn from the map; the game's visibility test is hooked so that it draws every object (`srp.c`) |
| Floors in a ring, camera in steps | Kirby, Revenge of the 'Gator | Each floor captured; at the start a copy of the machine is run with the ball pushed through all floors, then thrown away (`kirby.c`) |
| Whole map in video memory | Devil Crash | Drawn from the planes at each frame (`draw_plane` in `mdtall.c`) |
| Lines drawn wide, the rest by echoes | Pinball Dreams, Pinball Fantasies, Jaki Crush | At each line the console draws, the same line is drawn at the table's whole width (`Ppu.lineFn`, `live_line` in `sntall.c`); the lines out of the view come from the echoes, or from the record (`far_lines`) |
| Boards stacked, each by its own machine | Battle Pinball | The console loads one board of the stage at a time. The others are drawn by echoes whose ball was sent there; the one the ball leaves goes on from a copy made a few frames before (`battle.c`) |
| Rows in and out of the video memory, everything out of view asleep | Pokémon Ruby & Sapphire | Three *twins* of the machine, their cameras held at the top, the middle and the bottom; the picture is made from their sprites and from rows of patterns kept (`agtall.c`) |
| Streamed as the camera moves | Psycho Pinball, Dragon's Revenge, Little Mermaid II | Each line recorded at its place as the camera shows it; the parts never seen are fetched by a *sweep* |

**Sweep.** The machine is saved, the camera's words in memory are moved over the whole table while the frames are recorded, and the machine is put back. The player sees and hears nothing. It takes some tens of milliseconds, once a table, while the ball waits. What was recorded is saved with the game (`table.map`), so it is needed once.

**Recorded pixels are palette indexes** on the Mega Drive (bit 7 priority, bits 0-5 colour), so that fades and colour cycles still apply. Little Mermaid II records RGB.

## Echoes

What a console does not show, most games do not move: out of its view a table is dead. On the Mega Drive (`mdecho.c`), the Super Nintendo (`Echo` in `sntall.c`), and for Kirby and Gator (`KbEcho` in `kirby.c`), the parts out of view are shown by **other machines that run beside the game**:

1. A machine is made a copy of the game's, and silent. Its ball is held still, by writing its place and speed at each frame, where the game's own camera then shows the part wanted.
2. It gets the player's flipper keys. Its lines are drawn at their place of the table, without its ball.
3. It does not know what the ball does in the real game after the copy. So another copy is always on its way, for the part whose echo is the oldest, and takes its place once its camera has arrived: every part is a few seconds old at most.

In Little Mermaid II (`MerEcho`) the camera can be moved without the ball: an echo there is the same game, in step with the first, looking elsewhere.

Nothing goes back to the game. An echo whose ball the game itself holds (on the plunger) launches it first. They run on two threads (`src/core/crew.h`) while the game runs on its own; a phone too slow for them (`SLOW`) does without, and shows the parts as last seen.

The lines near the edges of the console's own view come from an echo too, away from the ball: the games leave out a creature or a flipper that is half off their screen. For the same reason the parts are chosen so that no flipper is half way of what two neighbours both show, where one takes over from the other.

**Genesis Plus GX has one machine, in global variables.** So it is in the program six times: `src/md/copies.sh` copies its object files with every name changed (`mc1_`, `mc2_`...), and each copy is reached through a table of calls (`MdCopy`). An echo there makes no picture and no sound (`md_run_silent`): its lines are read from its video memory as colour numbers (`mdt_lines`) and go in the table's record, drawn with the game's own colours.

**What is not shown costs less** (4.3). With `pb_set_rows`, Battle Pinball's boards out of the rows shown run once in four frames and only the rows asked for are drawn; `pb_more_rows` brings the others when a view jumps. The echoes of Kirby and the Little Mermaid run on two other threads (`crew.h`): the Mermaid's beside the game's frame, Kirby's after it.

## Twins (Pokémon Ruby & Sapphire)

An echo has a ball of its own; a twin is the same game. It gets the same buttons at the same frame, and only its camera is held at another place (`hold` in `agtall.c`), so its ball, its lights and its creatures are the game's.

- **WHOLE TABLE**: three, at rows 0, 138 and 276. **A part of the table** (`pb_set_rows`, a handheld's CLOSE-UP): two, that go with the view.
- The game's rules look at the camera in a few places. What a far camera leaves out (a bumper's points, a number of chance) is carried over after each frame (`agree`), and what a near one would start too soon is held back (`wait_for_game`).
- Each frame the ball's place and the board's state are compared. A twin that is not the game any more is copied from it again; for three frames it shows its last sprites.
- The picture: the table's patterns from `cells`, a copy of each row as last seen for sure in a video memory; the sprites from the twin whose screen has the row the furthest from its edges; what keeps to the screen (banners, messages, the pause) once, from the game itself. Sprites at two places 256 rows apart are one: the game's own screen says which.
- The bar under the table is layer 0's score, timer, coins and balls, which the game draws over the table.

A frame costs four machines and the drawing, on four threads (`crew_open3`).

## Sprites out of view

- Devil Crash: all its sprites, flippers included, are drawn from the game's own table of objects (`draw_objects`), with the patterns of their part of the table (`bank_of`).
- Where echoes run they show everything. The rest of this list is what is left without them (a slow phone, the first seconds of a table).
- Psycho Pinball, Dragon's Revenge, Little Mermaid II: each flipper's box is recorded while in view, key held and key let go, and the look its key asks for is drawn when it is out of view (`flip_keep` in `pinball.c`).
- Kirby, Revenge of the 'Gator: flippers drawn from their tiles at the known places of each floor (`draw_flippers` in `kirby.c`); enemies and targets kept as whole sprites, as last seen (`keep_objects`).
- Everything else keeps its last look.

## Coordinates

| Name | Origin and unit |
|---|---|
| table | the game's own world pixels (`wy0`..`wy1` in a Mega Drive profile) |
| picture | what `pb_frame` gives: fixed rows at the top, then the table |
| view | FULL WIDTH: the part of the picture shown (`full_width_view`) |
| canvas | the phone's screen in game pixels (`NdLayout`: `cw` x `ch`, `scale` screen pixels each) |
| controls | their own pixels (`NdLayout.cs` screen pixels each), the same in every game |
| screen | the phone's pixels: touches, insets, the display list |

On the Mega Drive: picture row = `hud_rows(t)` + camera + screen line - `wy0`.

## Layout modes

- **WHOLE TABLE**: scaled to fit above the controls. The sides are filled as SIDES says (blank, walls continued, frame, blur, a console).
- **FULL WIDTH**: the table as wide as the screen, scrolled with the ball; the fixed displays stay.
- **FLIPPAD**: FULL WIDTH in the part of the screen above an 8BitDo FlipPad. `ui_pad_top` computes that part from real sizes: the pad's edge is 57 mm above the phone's bottom edge, plus a 2 mm margin; the phone gives its pixels a millimetre and its bezel (`query_size` in `main_android.c` has a table of measured phones; others use the density they report). PAD EDGE moves it by up to 6 mm.

## Renderers

`ui.c` makes a display list: shapes, text, and pieces of one picture (`UiItem`). Three renderers draw it the same way: `gles_render.c` (Android), `metal_render.c` (iPhone), `softui.h` (tools, desktop). The controls are under the canvas in the same picture, their top byte saying what is transparent (`UiItem.keyed`). **A change in one renderer goes in all three.**

The screen filters: DOT and LCD are in each renderer; the television's (`crt_look.h`) and the Game Boys' (`lcd_look.h`) are a shader in one header, with the same in C for `softui.h`. They work on the canvas, in game pixels, and get the size of one on the screen, so lines and dots are the console's own at any scale; the controls and a surround are left alone. `metal_render.c` has a simpler version, never run. The handheld draws them in SDL's OpenGL ES 2 (`crt_gl.h`), or with masks where there is none.

## Threads (Android)

The game thread runs the game, builds the display list and draws. The audio callback pulls from a ring (`app_audio_pull`). A writer thread writes the files. Java calls (`MainActivity`) arrive on the interface thread and take the `g_game` lock.
