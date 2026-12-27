/*
 * md.c - Genesis Plus GX (src/md/gpgx) as the Mega Drive of Retro Console Pinball Lounge. See md.h.
 */
#include "md.h"
#include "shared.h"

t_config config;

static struct {
    bool open;
    const uint8_t *rom;            /* while md_open loads it (load_archive) */
    size_t rom_size;
    uint32_t *bmp;                 /* the core's bitmap: 720 x 576, 0xAARRGGBB */
    int16_t buf[4096 * 2];         /* one frame of sound */
    int16_t ring[16384 * 2];       /* sound not read yet */
    int ring_r, ring_w;
    uint16_t pad;
    uint32_t rate;
} M;

#define BMP_W 720
#define BMP_H 576
#define RING_N 16384

/* the core loads the ROM by a file name: here, the one given to md_open */
int load_archive(char *filename, unsigned char *buffer, int maxsize, char *extension)
{
    if (!M.rom || !filename || strcmp(filename, "rom.md") != 0) return 0;
    int n = (int)(M.rom_size < (size_t)maxsize ? M.rom_size : (size_t)maxsize);
    memcpy(buffer, M.rom, (size_t)n);
    if (extension) { strcpy(extension, "md"); }
    return n;
}

/* The checksum Genesis Plus GX asks zlib for: here to do without zlib */
unsigned long md_crc32(unsigned long crc, const unsigned char *buf, unsigned int len)
{
    static uint32_t table[256];
    if (!table[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    uint32_t c = (uint32_t)crc ^ 0xFFFFFFFFu;
    for (unsigned int i = 0; i < len; i++) c = table[(c ^ buf[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

/* Called by the emulator when the game reads the gamepad */
void osd_input_update(void)
{
    input.pad[0] = M.pad;
    input.pad[1] = 0;
}

/* The settings of the emulator: its best sound, the console of the cartridge's region, a pad with three buttons */
static void config_defaults(void)
{
    memset(&config, 0, sizeof config);
    config.psg_preamp = 150;
    config.fm_preamp = 100;
    config.cdda_volume = 100;
    config.pcm_volume = 100;
    config.hq_fm = 1;
    config.hq_psg = 1;
    config.filter = 0;
    config.lp_range = 0x9999;
    config.low_freq = 880;
    config.high_freq = 5000;
    config.lg = config.mg = config.hg = 100;
    config.ym2612 = YM2612_DISCRETE;
    config.ym2413 = 2;
    config.mono = 0;
    config.system = 0;             /* the cartridge's */
    config.region_detect = 0;      /* the cartridge's regions: USA first (60 Hz), then Japan, then Europe */
    config.vdp_mode = 0;
    config.master_clock = 0;
    config.force_dtack = 0;
    config.addr_error = 1;
    config.bios = 0;
    config.lock_on = 0;
    config.add_on = HW_ADDON_NONE;
    config.overscan = 0;
    config.ntsc = 0;
    config.render = 0;
    config.no_sprite_limit = 0;
    config.enhanced_vscroll = 0;
    config.enhanced_vscroll_limit = 8;
    input.system[0] = SYSTEM_GAMEPAD;
    input.system[1] = SYSTEM_GAMEPAD;
    for (int i = 0; i < MAX_INPUTS; i++) config.input[i].padtype = DEVICE_PAD3B;   /* the pinball games' pad */
}

/* SEGA in the header */
bool md_is_rom(const uint8_t *rom, size_t size)
{
    if (!rom || size < 0x200 || size > MAXROMSIZE) return false;
    return memcmp(rom + 0x100, "SEGA", 4) == 0 || memcmp(rom + 0x101, "SEGA", 4) == 0;
}

/* The game's name in its header, with single spaces: how the games are told apart */
void md_rom_name(const uint8_t *rom, size_t size, char *out, size_t n)
{
    if (!n) return;
    out[0] = 0;
    if (!md_is_rom(rom, size)) return;
    const uint8_t *s = rom + 0x150;                 /* overseas name */
    int len = 48;
    bool blank = true;
    for (int i = 0; i < len; i++) if (s[i] != ' ' && s[i] != 0) blank = false;
    if (blank) s = rom + 0x120;                    /* domestic name */
    size_t k = 0;
    bool space = false;
    for (int i = 0; i < len && k + 1 < n; i++) {
        uint8_t c = s[i];
        if (c < 0x20 || c > 0x7E) c = ' ';
        if (c == ' ') { space = k > 0; continue; }
        if (space && k + 2 < n) out[k++] = ' ';
        space = false;
        out[k++] = (char)c;
    }
    out[k] = 0;
}

/* Switches the one Mega Drive of the program on with this ROM */
int md_open(const uint8_t *rom, size_t size, uint32_t sample_rate)
{
    md_close();
    if (!md_is_rom(rom, size)) return -1;
    if (!M.bmp) M.bmp = (uint32_t *)calloc((size_t)BMP_W * BMP_H, sizeof(uint32_t));
    if (!M.bmp) return -1;
    memset(M.bmp, 0, (size_t)BMP_W * BMP_H * sizeof(uint32_t));      /* nothing of the last game */
    config_defaults();
    memset(&bitmap, 0, sizeof bitmap);
    bitmap.width = BMP_W;
    bitmap.height = BMP_H;
    bitmap.pitch = BMP_W * 4;
    bitmap.data = (uint8 *)M.bmp;
    bitmap.viewport.changed = 3;
    M.rom = rom;
    M.rom_size = size;
    int ok = load_rom("rom.md");
    M.rom = NULL;
    if (ok <= 0 || system_hw != SYSTEM_MD) return -1;
    M.rate = sample_rate ? sample_rate : 48000;
    audio_init((int)M.rate, 0);
    system_init();
    system_reset();
    M.ring_r = M.ring_w = 0;
    M.pad = 0;
    M.open = true;
    return 0;
}

/* Switches it off */
void md_close(void)
{
    if (!M.open) return;
    audio_shutdown();
    M.open = false;
}

bool md_is_open(void) { return M.open; }
/* How wide a pixel was on a television, for its height */
float md_pixel_aspect(void)
{
    bool narrow = M.open && bitmap.viewport.w > 0 && bitmap.viewport.w <= 256;
    return md_pal() ? (narrow ? 1.386f : 1.109f) : narrow ? 8.0f / 7 : 32.0f / 35;
}

bool md_pal(void) { return M.open && vdp_pal; }

void md_set_pad(uint16_t buttons) { M.pad = buttons; }

/* A frame, and its sound put in the ring the app reads. `unseen`: the lines of the picture are not made (4.1) */
static void run_frame(int unseen)
{
    if (!M.open) return;
    system_frame_gen(unseen);
    int n = audio_update(M.buf);
    for (int i = 0; i < n; i++) {
        int w = M.ring_w, nw = (w + 1) % RING_N;
        if (nw == M.ring_r) M.ring_r = (M.ring_r + 1) % RING_N;   /* full: the oldest goes */
        M.ring[w * 2] = M.buf[i * 2];
        M.ring[w * 2 + 1] = M.buf[i * 2 + 1];
        M.ring_w = nw;
    }
}

void md_run_frame(void) { run_frame(0); }
void md_run_unseen(int lines) { run_frame(1 + lines); }

extern int md_ym_silent;            /* sound/ym2612.c */
void md_run_silent(void)
{
    if (!M.open) return;
    md_ym_silent = 1;
    config.hq_fm = config.hq_psg = 0;
    system_frame_gen(1);
    audio_update(M.buf);
}

/* The console's own picture, where the emulator drew it */
const uint32_t *md_screen(int *w, int *h, int *stride)
{
    *w = bitmap.viewport.w > 0 ? bitmap.viewport.w : 320;
    *h = bitmap.viewport.h > 0 ? bitmap.viewport.h : 224;
    *stride = BMP_W;
    if (!M.bmp) return NULL;
    return M.bmp + (size_t)bitmap.viewport.y * BMP_W + bitmap.viewport.x;
}

/* The sound made since the last call */
int md_audio_read(int16_t *out, int max_frames)
{
    int n = 0;
    while (n < max_frames && M.ring_r != M.ring_w) {
        out[n * 2] = M.ring[M.ring_r * 2];
        out[n * 2 + 1] = M.ring[M.ring_r * 2 + 1];
        M.ring_r = (M.ring_r + 1) % RING_N;
        n++;
    }
    return n;
}

/* The app changes the rate a little to keep in step with the phone's sound (pacing.h) */
void md_set_audio_rate(double sample_rate)
{
    if (!M.open || sample_rate < 8000 || sample_rate > 96000) return;
    audio_set_rate((int)(sample_rate + 0.5), 0);
}

uint8_t md_ram8(uint32_t addr) { return work_ram[(addr & 0xFFFF) ^ 1]; }
uint16_t md_ram16(uint32_t addr) { return (uint16_t)(md_ram8(addr) << 8 | md_ram8(addr + 1)); }
void md_ram_write8(uint32_t addr, uint8_t v) { work_ram[(addr & 0xFFFF) ^ 1] = v; }
void md_ram_write16(uint32_t addr, uint16_t v) { md_ram_write8(addr, (uint8_t)(v >> 8)); md_ram_write8(addr + 1, (uint8_t)v); }

uint8_t md_vdp_reg(int r) { return reg[r & 0x1F]; }
uint8_t md_vram8(uint32_t addr) { return vram[(addr & 0xFFFF) ^ 1]; }
const uint8_t *md_vram(void) { return vram; }
uint16_t md_vram16(uint32_t addr) { return *(uint16_t *)&vram[addr & 0xFFFE]; }

/* Patterns out of the video memory, in the console's order of bytes */
void md_vram_copy(uint8_t *dst, uint32_t addr, size_t n)
{
    for (size_t i = 0; i + 1 < n; i += 2) { uint16_t w = md_vram16(addr + (uint32_t)i); dst[i] = (uint8_t)(w >> 8); dst[i + 1] = (uint8_t)w; }
}

/* One of the 64 colours, now */
uint32_t md_cram_rgb(int index)
{
    unsigned c = *(uint16_t *)&cram[(index & 63) << 1];      /* BBBGGGRRR */
    unsigned r = (c & 7) << 1, g = ((c >> 3) & 7) << 1, b = ((c >> 6) & 7) << 1;
    return (r * 17) << 16 | (g * 17) << 8 | (b * 17);
}

uint16_t md_vsram16(int index) { return *(uint16_t *)&vsram[(index % 40) << 1]; }

/* The cartridge's save memory; NULL: it has none */
uint8_t *md_sram(size_t *size)
{
    if (!M.open || !sram.on) { *size = 0; return NULL; }
    *size = sizeof sram.sram;
    return sram.sram;
}

/* A save put in the cartridge */
void md_load_sram(const uint8_t *data, size_t size)
{
    if (!M.open || !sram.on || !data) return;
    memcpy(sram.sram, data, size < sizeof sram.sram ? size : sizeof sram.sram);
}

size_t md_state_size(void) { return STATE_SIZE; }

/* The whole machine in `dst`. What is not used of it is 0, so that two saves of the same moment are the same */
void md_state_save(uint8_t *dst)
{
    memset(dst, 0, STATE_SIZE);
    if (M.open) state_save(dst);
}

/* The machine put back. -1: not a save of this version */
int md_state_load(const uint8_t *src)
{
    if (!M.open) return -1;
    static uint8_t tmp[STATE_SIZE];
    memcpy(tmp, src, STATE_SIZE);                          /* the core reads it as its own */
    return state_load(tmp) > 0 ? 0 : -1;
}
