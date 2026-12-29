# For AI coding agents (and people new to the code)

Retro Console Pinball Lounge plays console pinball games from the player's own ROMs and shows the **whole table on one tall phone screen**, where the console showed a small window scrolling after the ball. It is C, with emulators inside. It is a fork of Pinball NS.

Read this page first, then the one you need:

| Document | For |
|---|---|
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | How a frame goes from the ROM to the screen, the modules, the coordinate systems |
| [docs/GAMES.md](docs/GAMES.md) | What was found out about each game: memory addresses, table sizes, flippers |
| [docs/ROMS.md](docs/ROMS.md) | The exact version of each ROM, how strict the app is about it |
| [docs/ADDING-A-GAME.md](docs/ADDING-A-GAME.md) | Adding a table, step by step, and how to find what it needs |
| [docs/TESTING.md](docs/TESTING.md) | The simulator, its commands, what to check before a commit |
| [docs/DECISIONS.md](docs/DECISIONS.md) | What the app must feel like, and what was tried and dropped |
| [docs/FORKING.md](docs/FORKING.md) | Publishing a fork: licences, name, signing key; what was changed in the emulators |
| [docs/AI-PROMPTS.md](docs/AI-PROMPTS.md) | Prompts ready to paste: understand, extend, fix, re-implement |

## Rules

1. **No ROM, patch or save in the repository**, its history, its issues or its releases. Pictures of a game: only the README's few screenshots of the app, in `docs/images` (the user's wish); nothing taken out of a ROM. Mega Drive ROMs are often named `.md`: look at `git status` before each commit.
2. **No signing key or password** in the repository or in a log. The Android key is in the repository's secrets.
3. **The ROM is never modified and the game's rules never change.** Physics, scoring and timing are the original's: only what is shown changes (and the console's loading in the middle of play, which takes no time). Hooks and copies of the machine's state are fine; writing to the game's memory is only for a run that is thrown away afterwards (a *sweep*).
4. **Every game goes through the same `pb_*` calls** (`src/game/pinball.h`). Front-ends know nothing of a game.
5. **Look at the result.** Most bugs here are wrong pictures that no assertion sees. Make a picture with `build/uisim`, open it, and look at several moments of play, not one.
6. Do not reformat `src/md/gpgx` (Genesis Plus GX) or the generated `src/core/cpu_*.asm/.S`.

## Commands

```sh
make tools                                    # everything for testing on Linux; needs gcc, a JDK (jni.h), make
make test ROM=/path/pokemon_pinball_us.gbc    # the automatic tests
make build/uisim_gl                           # the simulator with Android's own renderer (needs Mesa's EGL/GLES)

# play a ROM in the simulated phone, and save pictures (out_a.png)
build/uisim -size 1080x2400 -insets 80,60,0,0,60 -dir /tmp/app -shot out import:/path/rom.md go:4000:s w:200 p:a:90 bot:600:1 s:a
```

The APK and the handhelds' `pinball-lounge.zip` are built by GitHub at each push to `main` (`.github/workflows/android.yml`) and published as the release `latest`. If either does not build, the last release stays.

## Where things are

| Path | What |
|---|---|
| `src/core/` | Game Boy / Game Boy Color emulator |
| `src/md/md.c`, `md.h` | the Mega Drive (Genesis Plus GX, in `src/md/gpgx/`) behind a few calls |
| `src/md/mdtall.c` | Mega Drive tables as one tall picture |
| `src/md/mdwall.c` | the background of a title or a bonus stage, going on over the whole screen (Psycho Pinball, Devil Crash) |
| `src/game/backdrop.c` | the same for the Game Boy games: Kirby, 'Gator, the Little Mermaid, Super Robot |
| `src/md/mdecho.c`, `copies.sh` | the parts of a Mega Drive table out of view, alive: copies of the machine beside the game |
| `src/core/crew.h` | jobs of a frame on several threads: the echoes, and (4.1) a table's rows where a part of it is shown |
| `src/sn/sn.c`, `sn.h` | the Super Nintendo (LakeSnes, in `src/sn/lakesnes/`) behind a few calls; many machines at once |
| `src/sn/snline.c` | a line of the Super Nintendo's picture, of any width |
| `src/sn/battle.c` | Battle Pinball: the three boards of a stage as one tower, the others alive |
| `src/sn/sntall.c` | Super Nintendo tables as one tall picture, their parts out of view alive (echoes) |
| `src/ag/ag.c`, `ag.h` | the Game Boy Advance (mGBA, in `src/ag/mgba/`) behind a few calls; many machines at once |
| `src/ag/agmix.c` | (5.3) the inner loops of the Game Boy Advance games' sound mixer, run natively, to the cycle |
| `src/ag/agtall.c` | Pokémon Ruby & Sapphire: a table as one tall picture, its parts out of view shown by *twins* |
| `src/game/pinball.c` | the `pb_*` interface, Pokémon Pinball, the flippers out of view (`flip_keep`) |
| `src/game/feel.h` | what is felt: the hits of the ball, for the vibration (`pb_feel`) |
| `src/game/srp.c`, `kirby.c`, `mermaid.c` | Super Robot Pinball; Kirby and Revenge of the 'Gator; Little Mermaid II |
| `platform/mobile/app.c` | the app: ROMs, patches, saves, settings, menu actions |
| `platform/mobile/screen.c` | the picture of the whole screen; FULL WIDTH scrolling |
| `platform/mobile/design.c` | layout and drawing of the game, its surroundings and the controls (the console's buttons: `pb_theme`) |
| `platform/mobile/crt_look.h`, `lcd_look.h` | the looks of a television and of the Game Boys' screens: one GLSL shader each, and the same in C |
| `platform/mobile/shell.h` | the console drawn around a Game Boy game (SIDES: CONSOLE), a design of its own |
| `platform/mobile/board.h`, `server/` | the online leaderboard: when a game has ended and what is sent; its server ([README](server/README.md)) |
| `platform/mobile/ui.c` | touches, menu, game picker; makes the display list |
| `platform/portmaster/` | the version for handhelds with buttons (SDL2): `main_sdl.c`, `crt_gl.h` (the looks, in SDL's own OpenGL), `build.sh`, [NOTES.md](platform/portmaster/NOTES.md) |
| `platform/android/`, `ios/`, `linux/`, `macos/`, `windows/` | each system's own part |
| `docs/images/logo.png`, `tools/make_icons.py` | the logo, and what makes the app's icon (`platform/android/res`) and the handhelds' cover from it |
| `tools/uisim.c` | the simulated phone; `tools/mdprobe.c`: looking inside a Mega Drive game |

## Habits of the code

- C11, 4 spaces, lines up to about 130 columns, `static` helpers above their use, no dependencies beyond the C library.
- Each function has a line above it that says what it is for; calls whose name says it all may go without.
- Comments say **why**, and what was found out about the game (addresses in hexadecimal with `$`). "(3.0)", "(3.2)" in a comment is the version of the app the change came with.
- Pictures are `uint32_t` `0x00RRGGBB`, with a stride in pixels.
- Nothing slow on the game's thread: files are written by a writer thread, and a frame must stay well under 16 ms on a phone.

The version is in `platform/mobile/version.h` and in `platform/android/AndroidManifest.xml` (with `versionCode`, which must go up): change both; `build_apk.sh` stops if they differ.

## Mistakes already made here (do not make them again)

- **Out of the camera's view the game draws no sprites.** Keeping each line's last look smears whatever was moving when the camera left: flippers must be drawn from their tiles, or from whole looks recorded, in step with their keys.
- **The layout must be computed before the display list** (`lay_out` in `screen.c`); after it, a stray piece shows for one frame.
- **Colours change with the palette, not only with the pixels.** Anything stored as RGB stays lit when the game fades to black. Store palette indexes, or compare with the light around.
- **The software renderer and the GLES one can differ.** A change in drawing is checked with `build/uisim_gl` too.
- **`GBC`'s layout in memory is used by the assembly interpreter**: new fields go at its end.
- **A byte that seems to name the screen may be something else** (the music, the last event). Check it over long random games, on every kind of screen, going into a table and coming back to it: Kirby's tables were lost after each ball because of one.
- **Saving the machine does not save its last picture** (`g->fb`): put it back too after a sweep, or it shows for a frame.
- **"It is a separate screen of the game" is a guess until checked.** Look at the console's own picture, and at what the player says.
- **Code that runs on several threads has no `static` buffers.** The echoes of the Super Nintendo draw their lines at the same time.
- **Patterns in the video memory may be those of the part of the table where the ball is**, not of the whole table (Devil Crash): drawn for another part they are wrong pictures at the right places.
- **A ball that goes from a board to another is drawn by neither** while it is past the edge of the console's screen: it vanished in the gap (Battle Pinball). Draw it on the whole picture, from its place in the game's memory.
- **A game may have more than one routine that writes sprites.** Look for everything that touches its list (here `$CB71`). What is left there is not always made for the screen: a robot at a place of the table went down with the camera (Super Robot).
- **An echo must not show what the game has thrown away.** Kirby's Scarfies lived on out of view, one of them back from the dead, and vanished as the ball came back: look at what the game itself has on a return, over many of them.
- **An echo's ball must be where nothing meets it.** Held in the open, creatures fight it, and a second ball is seen when its looks change (Kirby and Scarfy).
- **An echo drifts from the game** once chance has a part in it: its ball is then a second one, a ghost (Little Mermaid). Balls come from the game's own memory only.
- **What is out of view is kept as whole objects, not as rows of pixels**: rows seen at different moments left slices of a ball.
- **A ball that is not where the ball's memory says** (Kirby shot up by the spring): look for the object that is drawn, in every way the game has of moving it.
- **An echo that arrives still holding the plunger's key ignores the player's**: its flippers are dead for a second. It lives only once that key is let go.
- **A bot that presses START on a table pauses the game**, and everything measured after that is wrong.
- **A call for each pixel of a whole table is most of the frame** (3.10: Psycho Pinball, 260,000 pixels, six layers, and each echo's own): read patterns 8 pixels at once, mix layers 16 at once, copy rows. Check with a sum of every picture of a long game, before and after: it must be the same.
- **Work saved for a moment is a hitch at that moment.** An echo 12 to 24 frames behind caught up in the one frame where the ball changed floor: a few frames at a time is not seen (Kirby).
- **A choice made in the part of a table shown changes as that part moves** (4.0: the bricks beside a close-up): make it for the whole table, then cut it.
- **A picture drawn by our own OpenGL into one of SDL's has red first**: an ARGB one came out with red and blue the wrong way round (the turned screen of a handheld).
- **An SDL picture whose fourth byte is 0 adds no light** (`SDL_BLENDMODE_ADD` counts it): the looks were dim. Use a kind without that byte.
- **A picture that is not shown can matter** (4.1): what flickers at 30 Hz is in every second one; left out, it is always there or never.
- **A game's rules can look at the camera** (4.2: the cells of a creature to catch are shown when the camera is back under them): a copy whose camera is held elsewhere runs ahead. Look for every test of the camera in the rules, and carry over what a copy does not do.
- **A sprite's place on the Game Boy Advance counts 256 rows**: what the game draws without looking at the camera is also on the screen of a copy 256 rows away (a second ball, a second EVOLUTION).
- **Registers change on the way down the screen**: read at the end of a frame they are the last lines'. The dark behind "WAS CAUGHT" was missing.
- **SDL's desktop OpenGL leaves its row length set** (`GL_UNPACK_ROW_LENGTH`): our own uploads came out scrambled. Check the handheld version with both `SDL_RENDER_DRIVER=opengl` and `opengles2`.
- **`memcmp(a, b, n) == 0` on rows of pixels is slow in the handheld's program**: zig's own `bcmp` goes a byte at a time. Compare 64 bytes at once with a loop the compiler can turn to NEON (`deflicker_same`) (4.3).
- **A picture beside the table made again for each light that blinks** is a hitch of 10 ms several times a second ('Gator's bricks). Keep a few, and wait before making a new one (4.3).
- **A line marked "the same as before" must have been taken before**: Battle Pinball's echoes draw while they travel, and those lines are never copied. Forget the marks whenever a picture is not used (4.3).
- **Check a game quit and come back to, in the middle of a ball**: Kirby's and 'Gator's stayed blank for up to a second and a half after a load, with the ball in play, while the floors were gathered (4.3).
- **Measure before translating a ROM**: the games' own code was a small part of the frame; drawing, waiting loops and copies were the rest (4.3).
- **A ball still for one frame may be a frame the game missed**, not a stop (Psycho Pinball, 4.5).
- **Check what the code already does before saying a game lacks it**: the Little Mermaid's cartridge has a motor, and it was used (4.5).
- **Files come in any order**: a patch before its ROM was kept and never applied, or thrown away with another game installed (Generations, 4.6). Try both orders, one by one and as a folder.
- **"The same sound as before" can be the same silence**: Ruby & Sapphire had none from 4.2 to 4.6 (mGBA's volume was 0) and every comparison passed. `build/uisim` ends with `loudest=`: 0 is a silent game (4.7).
- **The graphics chip is a budget of its own**: Devil Crash was slow on a handheld with the processor two thirds idle. Count the shader's steps for a pixel and how many times each pixel is drawn; nothing goes under an opaque picture (4.8, `platform/portmaster/NOTES.md`).
- **A change made by a script that finds nothing changes nothing, silently**: 4.8 went out calling itself 4.7. Look for what was meant to change in the thing that was built (4.9).
- **A demo scores too** (Devil Crash, Battle Pinball): a score is the player's only if the flippers were worked (5.0).
- **What nobody hears can still cost** (5.3): the twins of Ruby & Sapphire mixed a sound that is thrown away, and their noise channel, left asleep, made up for hundreds of frames in one, a hitch every few seconds. Time each machine's own frames and look at the worst, not at the average.
- **Measure every kind of screen, not the table alone** (5.4): Devil Crash's bonus stages took twice a table's time on a handheld, more than half of it for the scenery beside them, made again from nothing for each frame, 215,000 pixels from a piece of 96 x 40 that had not changed. What seldom changes gets a number (`pb_backdrop_made`), and is kept until that does.
- **A piece copied from the console's screen has what passes over it too** (5.5): the plunger's steam stood in Devil Crash's panel, at the top of the table. Draw a fixed display from its own cells, and the sprites at their place on the table.
- **"The camera has not reached the next part yet" is not "the patterns are still the last one's"** (5.5): kept a few frames too long, a part's patterns were its neighbour's. Look at what is loaded.
- **A state left over from the frame before** is the usual cause of a one-frame glitch: a jump of the camera, a table change, a loaded snapshot must reset what was recorded.
