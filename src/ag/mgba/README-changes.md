mGBA 0.10.5 by Jeffrey Pfau and contributors (https://github.com/mgba-emu/mgba, commit 26b7884), Mozilla Public License 2.0 (LICENSE.txt). The files here stay under that licence.

Changed for Retro Console Pinball Lounge (each place says "Pinball Lounge"):

- only the files a Game Boy Advance needs: no Game Boy, no debugger, no scripts, no program of its own; `../ag_build.h` is included before each;
- `src/version.c`: written by hand (mGBA's build makes it);
- `src/gba/audio.c`, `audio.h`: `muted`, a machine that is never heard does not mix its sound; the game is the same;
- `src/gba/dma.c`: a copy from memory to memory is made at once up to the machine's next event, with the same timing; (5.3) a piece of memory as a whole, not word by word;
- `src/gb/audio.c`, `audio.h`: (5.3) `muted`, the same for the older sound channels: only their clock goes on;
- `src/gba/audio.c`: (5.3) a sample that is the same as the one before adds nothing, and is not added;
- `src/arm/arm.c`, `arm.h`: (5.3) `mix`, called where the inner loops of the game's sound mixer begin (`../agmix.c`);
- `src/gba/video.c`, `video.h`: `effects`, the colour effects and the place of layer 0 that each line was drawn with;
- `src/gba/memory.c`, `memory.h`: `watch`, a byte of the work RAM whose reads from one place of the ROM are noticed (4.5: what Ruby & Sapphire asks of the Game Boy Player's motor). Nothing is changed by it.
