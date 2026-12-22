# Prompts for AI assistants

Ready to paste into a coding assistant that has this repository open. Replace what is in `CAPITALS`. They work best with an assistant that can run commands and look at pictures. Give ROMs as paths outside the repository.

## Understand the project

> Read AGENTS.md, docs/ARCHITECTURE.md and docs/GAMES.md, then src/game/pinball.h and src/md/mdtall.h. Explain in one page how a frame of Devil Crash goes from the emulator to the phone's screen, naming the functions in order. Then list which parts would change to add a Super Nintendo game and which would not. Do not change anything.

## Fix something that looks wrong

> In GAME, WHAT I SEE, WHEN IT HAPPENS (table, where the ball is, VIEW and CONTROLS settings, phone).
> First reproduce it with build/uisim (docs/TESTING.md) and show me the picture. Do not guess: find in the game's memory why it is wrong, with build/mdprobe or a small program. Then fix the cause, not that one picture. Check the same moment again, other moments of play with the ball low and high, and the other games if the code is shared. Finish with make test. Tell me what you could not check without a phone.

## Add a Mega Drive game

> Add NAME (ROM at PATH, outside the repository; never copy it in) following docs/ADDING-A-GAME.md. Work in this order and show me what you found at each step: 1. the video registers that mean the table is on screen; 2. the table's planes, lines and whether it is streamed; 3. the camera; 4. the flippers' sprites or boxes; 5. the keys. Then write its profile. Show me the whole table, FULL WIDTH and FLIPPAD, with the flippers up and at rest while the ball is at the other end. Add what you found to docs/GAMES.md.

## Add a console

> Add the CONSOLE for GAMES. Propose two emulator cores in C or C++ that can be built into an Android app, with their licences and what each licence allows. After I choose, put it behind a header like src/md/md.h, with the same calls, and a stand-in like src/md/md_none.c for the builds without it. Only then start on the first table. The front-ends must not change.

## Port to another device

> Write a front-end for DEVICE using only the pb_* calls of src/game/pinball.h, with platform/linux/main_linux.c as the model and platform/portmaster/NOTES.md for handhelds. It must fit any picture size pb_frame gives, which changes between tables and menus, keep the sound in step (src/front/pacing.h) and save as the others do.

## Add a phone for the FlipPad

> Add PHONE to the table in query_size (platform/android/main_android.c). Find its Build.MODEL, the width of its screen in millimetres (from its diagonal and resolution) and the bezel under the screen (measured on the maker's front picture, against the height of the body). Give your sources and the arithmetic, then the rows left above the pad.

## Review before a release

> Review every game in WHOLE TABLE, FULL WIDTH and FLIPPAD with build/uisim, then the same with build/uisim_gl. For each, look at the title, a table at the start, mid-play with the ball low and high, each flipper held, the menu and the ABOUT pages. List what is wrong with pictures, worst first, and what you did not check. Fix after I agree.

## Re-implement the idea from nothing

For writing it again in another language or engine. Give the assistant the documents, not only this prompt.

> Build an app that plays console pinball games from the player's own ROMs and shows each table whole on a tall phone screen.
>
> **Method.** Embed an existing emulator for each console. Never modify the ROM or the game's rules. After each emulated frame, decide from video registers and memory whether the screen is a table; if so, draw the whole table yourself from the console's memory; if not, show the console's own screen.
>
> **Tables.** Support these kinds: (a) the whole map is in memory: draw it at each frame; (b) streamed as the camera moves: record each line at its place as palette indexes with their priority, and fetch the lines never seen by saving the machine, moving the camera, recording and restoring; (c) halves or floors loaded in turn: capture each one, or run both.
>
> **Sprites.** Place them by camera + screen position. Out of the camera's view the game draws none, so draw the flippers yourself in step with their keys, from their tiles or from whole looks recorded in view. Never keep line-by-line leftovers of something that moves.
>
> **Screen.** One interface for all the games: init, run a frame, picture, fixed rows, row to follow, audio, save state. Layouts: whole table; full width scrolling with the ball, with the score fixed; and full width above a physical controller of known size in millimetres. The controls keep one size and one place everywhere. The bottom left and right of the screen are the flippers.
>
> **Accept it when** the tall picture equals the console's own screen inside the camera's view over 30,000 frames of random play; every flipper of the table moves with its key wherever the ball is; fades darken the whole picture; nothing changes size or place between menus and tables; a frame takes under 16 ms on a mid-range phone; and a simulator can play the app from a script and save pictures of it.
>
> Start with one game of kind (a), end to end on a phone, before the others. docs/GAMES.md has the addresses already found.
