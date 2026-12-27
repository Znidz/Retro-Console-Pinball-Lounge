/*
 * ag.h - the Game Boy Advance of Retro Console Pinball Lounge (4.2): mGBA (src/ag/mgba, MPL 2.0) behind a few calls. Several machines at once:
 * the one played, and its twins (agtall.h).
 */
#ifndef PB_AG_H
#define PB_AG_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the pad's buttons, as the console has them */
#define AG_A      0x001
#define AG_B      0x002
#define AG_SELECT 0x004
#define AG_START  0x008
#define AG_RIGHT  0x010
#define AG_LEFT   0x020
#define AG_UP     0x040
#define AG_DOWN   0x080
#define AG_R      0x100
#define AG_L      0x200

#define AG_W 240
#define AG_H 160

typedef struct Ag Ag;

/* a Game Boy Advance cartridge (the fixed byte and the checksum of its header, as the console checks them); its four letters, if wanted */
bool ag_is_rom(const uint8_t *rom, size_t size, char code[5]);

/* NULL: not possible. The ROM is not copied: it must stay */
Ag  *ag_open(const uint8_t *rom, size_t size, uint32_t sample_rate);
void ag_close(Ag *a);
void ag_set_pad(Ag *a, uint16_t buttons);
/* one frame; its picture (ag_screen) and its sound (ag_audio_read) only if wanted: the game is the same without them */
void ag_run_frame(Ag *a, bool picture, bool sound);
/* a machine that is never heard: its sound is not mixed (the game is the same). */
void ag_mute(Ag *a);
/* the colour effects (registers $50, $52, $54) of each line of the last frame, and where its layer 0 was scrolled to ($10, $12): a game changes
 * them on the way down the screen */
const uint16_t (*ag_effects(const Ag *a))[5];
void ag_screen(const Ag *a, uint32_t *out, int stride);         /* AG_W x AG_H, 0x00RRGGBB */
int  ag_audio_read(Ag *a, int16_t *out, int max_frames);
void ag_set_audio_rate(Ag *a, double sample_rate);

/* its memories, little endian as there: the work RAM (256 KB at $02000000), the video memory (96 KB), the sprite list and the palettes (1 KB
 * each), the registers (by halfword, from $04000000), as they were for the frame just run */
uint8_t        *ag_wram(Ag *a);
const uint8_t  *ag_vram(const Ag *a);
uint8_t        *ag_vram_w(Ag *a);                          /* (to write there: only for machines whose picture is not asked for) */
const uint16_t *ag_oam(const Ag *a);
const uint16_t *ag_palette(const Ag *a);
uint16_t        ag_reg(const Ag *a, int offset);

/* 4.5: the byte at `address` of the work RAM read by the ROM's instruction at `pc`: ag_watched gives the processor's r1 of the last time since it was
 * asked, or -1 */
void ag_watch(Ag *a, uint32_t address, uint32_t pc);
int  ag_watched(Ag *a);

/* the cartridge's battery memory (NULL: none known yet) */
uint8_t *ag_sram(Ag *a, size_t *size);
void     ag_load_sram(Ag *a, const uint8_t *data, size_t size);

/* the whole machine */
size_t ag_state_size(const Ag *a);
void   ag_state_save(Ag *a, uint8_t *dst);
bool   ag_state_load(Ag *a, const uint8_t *src);

#endif
