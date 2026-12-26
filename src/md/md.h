/*
 * md.h - the Mega Drive of Retro Console Pinball Lounge: Genesis Plus GX (src/md/gpgx) behind a few calls.
 *
 * The core keeps its machine in global variables: one Mega Drive at a time (the app plays one game). The ROM
 * is given from memory; the machine is a US one (NTSC, 60 frames a second) whatever the cartridge's regions,
 * unless the cartridge is only for Europe. Pictures are 0x00RRGGBB, sound is stereo 16-bit.
 */
#ifndef MD_H
#define MD_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the Mega Drive pad's buttons (the core's INPUT_* bits) */
#define MD_UP    0x0001
#define MD_DOWN  0x0002
#define MD_LEFT  0x0004
#define MD_RIGHT 0x0008
#define MD_B     0x0010
#define MD_C     0x0020
#define MD_A     0x0040
#define MD_START 0x0080

/* a Mega Drive cartridge ("SEGA" at 0x100, as the console itself checks) */
bool md_is_rom(const uint8_t *rom, size_t size);
/* the cartridge's name in its header (the overseas name, else the Japanese one), trimmed */
void md_rom_name(const uint8_t *rom, size_t size, char *out, size_t n);

/* 0 on success. The ROM is copied. */
int  md_open(const uint8_t *rom, size_t size, uint32_t sample_rate);
void md_close(void);
bool md_is_open(void);
float md_pixel_aspect(void);            /* 4.0: how wide a pixel was on a television, for its height: 32/35 in 320 columns, 8/7 in 256 (Europe: 1.109, 1.386) */
bool md_pal(void);                      /* a European machine: 50 frames a second */

void md_set_pad(uint16_t buttons);      /* player 1, MD_* */
void md_run_frame(void);
/* 4.1: the same with the first lines alone of the console's own picture (the others of md_screen: old ones), for a table drawn from the
 * video memory: the sound and the game are the same */
void md_run_unseen(int lines);
/* the same without picture nor sound: the machine's program and its video memory alone (mdecho.h) */
void md_run_silent(void);
/* the screen of the last frame (its visible part: 320 or 256 x 224 most of the time) */
const uint32_t *md_screen(int *w, int *h, int *stride);
int  md_audio_read(int16_t *out, int max_frames);
void md_set_audio_rate(double sample_rate);

/* the 68000's work RAM, by its address (0xFF0000-0xFFFFFF, or 0x0000-0xFFFF) */
uint8_t  md_ram8(uint32_t addr);
uint16_t md_ram16(uint32_t addr);
void     md_ram_write8(uint32_t addr, uint8_t v);
void     md_ram_write16(uint32_t addr, uint16_t v);

/* the video chip: its registers, its memory (byte addresses: words are big-endian there, as on the console),
 * its colours (as 0x00RRGGBB) and the vertical scroll memory */
uint8_t  md_vdp_reg(int r);
uint8_t  md_vram8(uint32_t addr);
uint16_t md_vram16(uint32_t addr);
const uint8_t *md_vram(void);          /* all of it, 64 KB; each word in the host's order: the byte of `addr` is at addr ^ 1 */
void     md_vram_copy(uint8_t *dst, uint32_t addr, size_t n);     /* n bytes, both even */
uint32_t md_cram_rgb(int index);        /* 0-63 */
uint16_t md_vsram16(int index);         /* 0-39 */

/* the cartridge's battery RAM (none: NULL) */
uint8_t *md_sram(size_t *size);
void md_load_sram(const uint8_t *data, size_t size);

/* the whole machine */
size_t md_state_size(void);
void md_state_save(uint8_t *dst);       /* md_state_size() bytes */
int  md_state_load(const uint8_t *src); /* 0 on success */

#endif
