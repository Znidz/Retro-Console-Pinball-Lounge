# Testing without a phone

`build/uisim` is the app itself (`app.c`, `ui.c`, `design.c`, the games) on a simulated screen. It is driven by commands and saves PNG pictures. `build/uisim_gl` draws with Android's renderer, through Mesa.

```sh
build/uisim -size WxH -insets TOP,BOTTOM,LEFT,RIGHT,CORNER -dir DIR -shot PREFIX command...
```

`DIR` is the app's private storage: keep one with your ROMs imported and copy it for each run. Settings are in `DIR/settings.txt`. A Pixel 7a is `-size 1080x2400 -insets 80,60,0,0,60`.

## Commands used most

| Command | Does |
|---|---|
| `import:PATH`, `folder:PATH` | adds a ROM, a patch or a zip; a folder of them |
| `pick:G` | chooses game G (`APP_GAME_*`) |
| `go:MAX:SEQ` | presses the keys of SEQ in turn (s START, a A, b B, u d l r) until a game is on |
| `w:N` | N frames |
| `p:BTN:N` | holds a button N frames |
| `bot:N:SEED` | N frames of random flippers |
| `pbot:N:SEED` | the same with a gamepad: the only one that plays in FLIPPAD |
| `rec:NAME` ... `rec:off` | every frame of the canvas, to compare each with its neighbours |
| `d:ID:X:Y`, `u:ID:X:Y`, `tap:X:Y`, `hold:X:Y:N` | fingers, in screen pixels |
| `s:NAME`, `c:NAME` | a picture of the screen; of the game's canvas |
| `back`, `mi:N` | opens the menu; taps its row N |
| `name:TEXT`, `run`, `net:COMMAND` | the leaderboard: a NAME; the game being played as it counts it; what the app asks its server, given to COMMAND (address, what is posted), which prints the status, a new line and the answer |
| `view` | WHOLE TABLE / FULL WIDTH |
| `fit`, `cab`, `info` | the layout, in numbers |
| `hitcheck:NAME` | each control answers exactly on its picture |
| `flipheat:N:SEED:NAME` | which pixels change with the flippers' keys, and their boxes |
| `upflip:MAX:SEED:NAME` | the ball brought to the top, then the flippers held and let go: they must move at the bottom too |
| `flick:N:SEED:NAME`, `glitch:N:SEED` | pixels that blink; one-frame pictures unlike both neighbours |
| `perf:N:SEED` | the time of each frame |

Starts that work: `go:4000:sa` for Super Robot Pinball and Pokémon Pinball, `go:4000:s` for most others, `go:3000:s w:120 p:a:90` for Dragon's Revenge. On the Mega Drive, `p:a:90` pulls the plunger and launches the ball: **without it the ball never leaves**, and a picture of a waiting ball proves nothing.

## Settings worth a run each

`settings.txt`: `controls=0` shown, `1` hidden, `2` FlipPad; `padedge=-6..6`; `wide=BITS` and `wideset=BITS` (a bit a game); `sides=0..4`; `filtergb=`, `filtertv=` (`UI_FILTER_*` in `ui.h`), `dmg=BITS` (GAME BOY GREEN, a bit a game: 16 Kirby, 32 'Gator); `colors=`. Always write `defaults=4` with them, or the defaults of newer versions replace yours.

## Other tools

| Tool | Checks |
|---|---|
| `make test ROM=...` | pacing, motion, the Android glue, long Pokémon games with consistency checks |
| `build/androidmock ROM` | `main_android.c` on a fake Android (JNI, EGL, AAudio): lifecycle, files, threads, the size of the phone, the vibration (`MOCK_VIB=0`, `1` or `2`: a poorer or a better motor) |
| `build/mdprobe` | looks inside a Mega Drive game (see its first comment) |
| `srpscan`, `srptall`, `srpplay` | Super Robot Pinball's tall picture against the real screen |

## Before a commit

1. `make tools` without new warnings, `make test`.
2. Every game touched: a picture at the start, one in the middle of play with the ball **low and high**, one with each flipper held, one of its menu.
3. Shared code touched (`ui.c`, `design.c`, `screen.c`): all the games, in WHOLE TABLE, FULL WIDTH and FLIPPAD.
4. Drawing touched: the same picture from `build/uisim_gl`.
5. `git status`: no ROM, no picture.

What this cannot show: real touch latency, sound in the hand, Bluetooth, the exact place of a FlipPad. Those need a phone; say so when reporting.
