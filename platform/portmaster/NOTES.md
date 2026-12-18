# Notes: a native 640x480 PortMaster build (target: R36S)

Working notes, kept while building the Super Robot Pinball support. Things marked (unverified) are from
memory of the hardware and PortMaster, not tested here.

## Target (unverified)
- R36S: RK3326 (4x Cortex-A35, aarch64), 1 GB RAM, 640x480 screen, Linux (ArkOS / dArkOS style), SDL2.
- Inputs: D-pad, A/B/X/Y, L1/R1, L2/R2, Start/Select, two sticks. Many clones differ in button
  numbering, so read buttons through SDL_GameController / PortMaster's gptokeyb mapping, not raw numbers.
- PortMaster package = a folder with a launch script (`Name.sh`), a `name/` folder with the aarch64 binary,
  libs and a `port.json`. The ROM is supplied by the user and never shipped.

## What is already portable
- The core and `pb_*` API are plain C (no OS calls): `pb_init` / `pb_run_frame` / `pb_frame` / `pb_audio`.
  Super Robot Pinball is recognised there (`srp_rom_ok`), so a new front-end needs nothing game-specific.
- `platform/desktop/desk.c` is the windowed front-end logic (picture fit, filters, input); the Linux
  front-end (`platform/linux/main_linux.c`) is the only part that touches the display and needs replacing
  with an SDL2 one: window/KMSDRM, audio callback, gamepad events.
- The C core has an aarch64 assembly interpreter (`cpu_a64.S`, `-DPB_ASM`): use it on the device, and also
  build once without it to compare. Not tested with Super Robot Pinball yet.

## Picture at 640x480
- Table picture is 208 x 410 (`SRP_PIC_W`, `SRP_PIC_H`): 1x leaves 70 px of height unused; 2x does not fit.
  Choices: (a) 1x centred with black sides (sharp, small); (b) scale to 480 high = 1.17x (not whole,
  use bilinear or a sharp-bilinear shader); (c) crop to a 160 x 144-style window and scroll (loses the point).
  Favour (b) with an option for (a).
- Menus, bonus and result screens are 160 x 144: 3x = 480 x 432 fits (whole zoom, centred).
- The picture size changes between table and menus: the front-end must re-fit on every size change.

## Controls
- Flippers (confirmed on the ROM): LEFT (0x20) raises the left flipper, A (0x01) the right one;
  UP (0x40) bumps the table; Start pauses/menu; B and Select not measured yet.
- Wanted mapping: L1 = left flipper, R1 = right flipper, A/B also flippers, D-pad up = bump,
  Start/Select as the game. Shoulder buttons map by pressing the game's LEFT and A, no game change needed.
- Hotkeys (quit, save state) via a Select+Start combination.

## Performance
- Rendering the table costs 3 renderer passes of 144 lines per frame on top of the emulation (measured
  nowhere near a problem on the PC; not measured on ARM). Cheap to cache when nothing changed if needed.

## Open items
- Write the SDL2 front-end (`platform/portmaster/`) and a build script (aarch64 cross build in a container).
- Audio: the core outputs stereo s16 at the rate asked in `pb_init`; use 48000 or the device's rate.
- Saves: `pb_sram` / `pb_load_sram` (cartridge save) and `pb_snapshot_*` (quick save).
- Test on real R36S hardware; I cannot run it from here.

## Other devices, and other games (added 2026-12-18)
Aim: one SDL2 front-end for every PortMaster device; the R36S is only the first test target.

### Devices (unverified, from memory)
- Screens in the wild: 480x320, 640x480, 720x720, 854x480, 960x544, 1280x720. Nothing may assume 640x480.
- So: the front-end asks SDL for the output size, then fits whatever picture `pb_frame` gives (its size
  changes between table and menus). Scale modes: whole zoom (sharp), fit (sharp-bilinear), fill height.
- Square screens (720x720): the tall table fills the height with side bars; no rotation needed.
- Wide screens (1280x720): side bars; room for an optional side panel with the status bar.
- Short screens (480x320): the table (410 tall) does NOT fit at 1x: needs scaling down (~0.78x) or
  scrolling the 160x144 window as the original does. Offer both (the game's own scroll is `pb_set_narrow`
  for Pokemon; for Super Robot Pinball it would be the camera window already in `srp.c`).
- Input: map by SDL_GameController names, with an on-screen remap for clones; flippers on L1/R1 where
  there are shoulder buttons, else on the face buttons or D-pad left/right.
- CPU: 32-bit armhf devices exist too; the aarch64 assembly interpreter would not apply there (C core).

### Games behind one interface
- Keep the front-end ignorant of the game: it only uses `pb_init / pb_run_frame / pb_frame / pb_audio /
  pb_sram / pb_snapshot_*` and the view info (`pb_screen`, `pb_playing`). Pokemon Pinball (existing,
  Pokemon-specific hooks) and Super Robot Pinball (`srp.c`) already sit behind it.
- Pokemon Pinball GBC: already works through this API (two-half table made one screen, 192x280 + status
  bar). Its front-end needs (key config, narrow option, double speed, anti-lag) should be exposed as
  menu options, not hard-coded.
- Devil Crush (Mega Drive): a different machine (68000 + Z80 + YM2612/PSG), so the SM83 core cannot run
  it. Needs a Mega Drive core (an existing GPL/permissive core would have to be vendored and its licence
  checked). The whole-table idea would then be done in the VDP: the table is a vertically scrolling
  tile map, so the same approach applies (find the camera variable, draw the whole plane A/B map, take
  sprites in table coordinates by hooking the sprite-list builder). I have not looked at the ROM and do
  not know the table's size or how many screens it has. Nothing here is started.
- Therefore: define a small backend struct (init, run_frame, frame, audio, sram, snapshot, buttons,
  is_table) so a second core slots in. Do this when the front-end is written, not before; the current
  `pb_*` API is already close to it.

### Order of work
1. Finish SRP through the existing front-ends (phone status bar crop is the one visible defect).
2. SDL2 front-end, resolution-agnostic, tested on Linux desktop at several window sizes
   (480x320, 640x480, 720x720, 1280x720).
3. PortMaster packaging, then hardware test (needs a device).
4. Devil Crush MD: PARKED by the user (2026-12-18). Wanted eventually, using an existing Mega Drive emulator core. Look at the ROM and a candidate core (and its licence) when picked up again.

## What was learnt about Super Robot Pinball (for the build)
- The table is a tile map in work RAM (bank 2 tiles, bank 3 attributes, 32 per row, first 50 rows = 208 x 400).
- Video memory holds a ring of 32 map rows; table row r is at (r - k) mod 32 and k is NOT constant (20 normally,
  19 or 1 after a pan, and SCY wraps at 256). So the table position of the screen is camera Y (`$C511`) matched
  to SCY + 8j, confirmed by the rows themselves (`view_find` in srp.c). Camera X = SCX.
- `$CBAD` is 0 on the table and $FF on the corridor bonus stage, which reuses the same map buffer.
- The slot (and fades) are drawn with scroll changes in mid-screen: lines of the real screen that differ much
  from the table are copied into the picture (`SRP_PATCH_PIXELS`).
- Objects: the visibility test `$2332` and sprite writer `$2226` are hooked; with the table on, the whole table is
  the window, so the flippers are always drawn. The real OAM lags the game's list by one frame.
- HDMA (FF51-FF55) had to be added to the core: this game loads graphics with it.
- Checks: `tools/srpscan` (table against the real screen on long random runs), `tools/srpplay` (pictures via
  the pb_* API, snapshot round trip), sanitizer builds clean on 30000 frames.
