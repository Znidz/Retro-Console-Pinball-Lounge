/*
 * sn.h - the Super Nintendo of Retro Console Pinball Lounge: LakeSnes (src/sn/lakesnes) behind a few calls.
 *
 * A machine is a value (as many as wanted at once: unlike the Mega Drive's). Pictures are 0x00RRGGBB, sound is stereo
 * 16-bit. LoROM and HiROM cartridges without coprocessor.
 */
#ifndef SN_H
#define SN_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* the pad's buttons (LakeSnes's bits) */
#define SN_B      0x001
#define SN_Y      0x002
#define SN_SELECT 0x004
#define SN_START  0x008
#define SN_UP     0x010
#define SN_DOWN   0x020
#define SN_LEFT   0x040
#define SN_RIGHT  0x080
#define SN_A      0x100
#define SN_X      0x200
#define SN_L      0x400
#define SN_R      0x800

typedef struct Sn Sn;
struct Ppu;

/* a Super Nintendo cartridge by its header (its checksum and the complement); title: its name, trimmed (22 bytes) */
bool sn_is_rom(const uint8_t *rom, size_t size, char *title);

Sn  *sn_open(const uint8_t *rom, size_t size, uint32_t sample_rate);     /* NULL: not one */
void sn_close(Sn *s);
void sn_set_pad(Sn *s, uint16_t buttons);
uint16_t sn_pad(Sn *s);
void sn_run_frame(Sn *s);
/* no sound made (a machine nobody hears) */
void sn_set_mute(Sn *s, bool on);
/* the screen of the last frame: 256 x 224, 256 pixels a row */
const uint32_t *sn_screen(Sn *s);
int  sn_audio_read(Sn *s, int16_t *out, int max_frames);
void sn_set_audio_rate(Sn *s, double rate);

/* the work RAM, 128 KB ($7E0000), and the picture chip */
uint8_t *sn_ram(Sn *s);
struct Ppu *sn_ppu(Sn *s);
static inline int sn_word(const uint8_t *ram, uint32_t a) { return (int16_t)(ram[a & 0x1FFFF] | ram[(a + 1) & 0x1FFFF] << 8); }

/* the whole machine */
size_t sn_state_size(Sn *s);
void sn_state_save(Sn *s, uint8_t *dst);
bool sn_state_load(Sn *s, const uint8_t *src, size_t size);
/* the machine `from` in `to` (the same cartridge), quickly */
void sn_copy(Sn *to, const Sn *from);
/* another machine with the same cartridge */
Sn *sn_twin(const Sn *s);

#endif
