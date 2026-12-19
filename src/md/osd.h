/*
 * osd.h - Retro Console Pinball Lounge's front end for Genesis Plus GX (src/md/gpgx, its own licence:
 * src/md/gpgx/LICENSE.txt). The core asks its front end for its settings (config), a ROM (load_archive:
 * here from memory, md.c) and the buttons (osd_input_update). Only the Mega Drive is used; the Mega-CD,
 * the Master System and the extra files (BIOS, Game Genie...) are never loaded.
 */
#ifndef _OSD_H_
#define _OSD_H_

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_INPUTS 8
#define MAX_KEYS 8
#define MAXPATHLEN 1024
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
#ifndef M_PI
#define M_PI 3.1415926535897932385
#endif

#define CHEATS_UPDATE()
#define HAVE_NO_SPRITE_LIMIT
#define MAX_SPRITES_PER_LINE 80
#define TMS_MAX_SPRITES_PER_LINE (config.no_sprite_limit ? MAX_SPRITES_PER_LINE : 4)
#define MODE4_MAX_SPRITES_PER_LINE (config.no_sprite_limit ? MAX_SPRITES_PER_LINE : 8)
#define MODE5_MAX_SPRITES_PER_LINE (config.no_sprite_limit ? MAX_SPRITES_PER_LINE : (bitmap.viewport.w >> 4))
#define MODE5_MAX_SPRITE_PIXELS (config.no_sprite_limit ? MAX_SPRITES_PER_LINE * 32 : max_sprite_pixels)

typedef struct
{
  uint8_t padtype;
} t_input_config;

typedef struct
{
  uint8_t hq_fm;
  uint8_t filter;
  uint8_t hq_psg;
  uint8_t ym2612;
  uint8_t ym2413;
  uint8_t mono;
  int16_t psg_preamp;
  int16_t fm_preamp;
  int16_t cdda_volume;
  int16_t pcm_volume;
  uint32_t lp_range;
  int16_t low_freq;
  int16_t high_freq;
  int16_t lg;
  int16_t mg;
  int16_t hg;
  uint8_t system;
  uint8_t region_detect;
  uint8_t master_clock;
  uint8_t vdp_mode;
  uint8_t force_dtack;
  uint8_t addr_error;
  uint8_t bios;
  uint8_t lock_on;
  uint8_t add_on;
  uint8_t overscan;
  uint8_t ntsc;
  uint8_t lcd;
  uint8_t gg_extra;
  uint8_t render;
  t_input_config input[MAX_INPUTS];
  uint8_t invert_mouse;
  uint8_t gun_cursor[2];
  uint8_t no_sprite_limit;
  uint8_t enhanced_vscroll;
  uint8_t enhanced_vscroll_limit;
  uint8_t cd_latency;
} t_config;

extern t_config config;

/* never found: no extra file is loaded */
#define GG_ROM      "/nonexistent/ggenie.bin"
#define AR_ROM      "/nonexistent/areplay.bin"
#define SK_ROM      "/nonexistent/sk.bin"
#define SK_UPMEM    "/nonexistent/sk2chip.bin"
#define CD_BIOS_US  "/nonexistent/bios_CD_U.bin"
#define CD_BIOS_EU  "/nonexistent/bios_CD_E.bin"
#define CD_BIOS_JP  "/nonexistent/bios_CD_J.bin"
#define MD_BIOS     "/nonexistent/bios_MD.bin"
#define MS_BIOS_US  "/nonexistent/bios_U.sms"
#define MS_BIOS_EU  "/nonexistent/bios_E.sms"
#define MS_BIOS_JP  "/nonexistent/bios_J.sms"
#define GG_BIOS     "/nonexistent/bios.gg"

/* zlib's CRC-32 (the core recognises some cartridges by it), under its own name: no zlib is linked */
#define crc32 md_crc32
extern unsigned long md_crc32(unsigned long crc, const unsigned char *buf, unsigned int len);

extern void osd_input_update(void);
extern int load_archive(char *filename, unsigned char *buffer, int maxsize, char *extension);

/* the CD's audio files are never opened (no Mega-CD) */
#define cdStream            FILE
#define cdStreamOpen(fname) fopen(fname, "rb")
#define cdStreamClose       fclose
#define cdStreamRead        fread
#define cdStreamSeek        fseek
#define cdStreamTell        ftell
#define cdStreamGets        fgets

#ifndef error
#define error(...) ((void)0)
#endif

#endif /* _OSD_H_ */
