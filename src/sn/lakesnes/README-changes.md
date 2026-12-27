LakeSnes by angelo_wf and contributors, from the fork of dinkc64 (https://github.com/dinkc64/LakeSnes, commit 048a0d5), MIT licence (LICENSE.txt).

Changed for Retro Console Pinball Lounge:

- `names.h`: every function has the prefix `ls_`, not to clash with the Mega Drive core's;
- the CX4 chip, the messages on the console and the picture and sound copies for SDL are left out;
- `snes_runCycles`: the cycles up to the next event at once;
- the table of access times: one byte for 256 addresses, in each machine (it was 16 MB, one for all of them);
- the picture is 256 x 239 pixels of 0x00RRGGBB; its lines are made by `../snline.c`, and only the modes it does not know by `ppu.c`;
- `Ppu.lineFn`: a line drawn by someone else (`../sntall.c`); `Dsp.silent`: no sound made.
- (4.3) `fast.h`: memory read through a table of pages, where nothing listens to the address; `cart_shareRom`: a second machine uses the first one's ROM;
- (4.3) `cpu_loop` in `cpu.c`: a short loop that reads and compares the same values until an interrupt is jumped over, whole turns at a time, with the same cycles as if it ran. WAI too;
- (4.3) `Ppu.changes`: counts the changes of the video memory and colours, for `../battle.c` to know when a line is the same; `dsp.c`: a voice at volume 0 fetches no samples.
