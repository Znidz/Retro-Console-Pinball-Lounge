/* ag.c - see ag.h */
#include "ag.h"
#include "agmix.h"
#include <mgba/core/blip_buf.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/gba/core.h>
#include <mgba/internal/gba/gba.h>
#include <mgba-util/vfs.h>
#include <stdlib.h>
#include <string.h>

struct Ag {
    struct mCore *core;
    uint32_t fb[256 * AG_H];        /* 0x00BBGGRR */
    double rate;
    size_t state;
    uint16_t effects[AG_H][5];
    uint8_t sram[0x8000];
};

static void quiet(struct mLogger *l, int c, enum mLogLevel v, const char *f, va_list a) { (void)l; (void)c; (void)v; (void)f; (void)a; }
static struct mLogger logger = { .log = quiet };

/* A Game Boy Advance ROM: the fixed byte $96 at $B2 and the header's own checksum. Its game code (BPPE...) in `code` */
bool ag_is_rom(const uint8_t *rom, size_t size, char code[5])
{
    if (!rom || size < 0x40000 || size > 0x2000000 || rom[0xB2] != 0x96) return false;
    uint8_t s = 0x19;
    for (int i = 0xA0; i < 0xBD; i++) s = (uint8_t)(s + rom[i]);
    if ((uint8_t)-s != rom[0xBD]) return false;
    if (code) { memcpy(code, rom + 0xAC, 4); code[4] = 0; }
    return true;
}

static struct GBA *board(const Ag *a) { return (struct GBA *)a->core->board; }

/* The sound comes out at the rate the app wants (the console's own is much higher) */
static void rates(Ag *a)
{
    for (int i = 0; i < 2; i++) blip_set_rates(a->core->getAudioChannel(a->core, i), a->core->frequency(a->core), a->rate);
}

/* A machine with this ROM, started without the console's BIOS (mGBA has its own replacement). The ROM is not copied: it must
 * stay in memory */
Ag *ag_open(const uint8_t *rom, size_t size, uint32_t sample_rate)
{
    if (!ag_is_rom(rom, size, NULL)) return NULL;
    Ag *a = (Ag *)calloc(1, sizeof *a);
    if (!a) return NULL;
    mLogSetDefaultLogger(&logger);
    a->core = GBACoreCreate();
    if (!a->core || !a->core->init(a->core)) { free(a); return NULL; }
    struct mCore *k = a->core;
    mCoreInitConfig(k, NULL);
    k->setVideoBuffer(k, (color_t *)a->fb, 256);
    k->setAudioBufferSize(k, 2048);
    struct mCoreOptions o = { .useBios = false, .skipBios = true, .volume = 0x100 };
    mCoreConfigLoadDefaults(&k->config, &o);
    k->opts.volume = 0x100;                                 /* (4.7: loadConfig takes it from here, not from the config: it was 0, all silent) */
    k->loadConfig(k, &k->config);
    struct VFile *f = VFileFromConstMemory(rom, size);
    if (!f || !k->loadROM(k, f)) { ag_close(a); return NULL; }
    k->reset(k);
    board(a)->video.effects = a->effects;
    ag_watch(a, 0, 0);
    if (!memcmp(rom + 0xAC, "BPPE", 4)) agmix_open((struct ARMCore *)k->cpu, 0x0300741C);
    a->rate = sample_rate ? sample_rate : 48000;
    rates(a);
    a->state = k->stateSize(k);
    return a;
}

/* The machine and all it holds freed */
void ag_close(Ag *a)
{
    if (!a) return;
    mCoreConfigDeinit(&a->core->config);
    a->core->deinit(a->core);
    free(a);
}

void ag_set_pad(Ag *a, uint16_t buttons) { a->core->setKeys(a->core, buttons); }

/* One frame. Without a picture mGBA skips the drawing, the slowest part; the game is the same */
void ag_run_frame(Ag *a, bool picture, bool sound)
{
    struct mCore *k = a->core;
    board(a)->video.frameskipCounter = picture ? 0 : 1;
    ((struct ARMCore *)k->cpu)->mixKnown = 0;
    k->runFrame(k);
    if (!sound && !board(a)->audio.muted) for (int i = 0; i < 2; i++) blip_clear(k->getAudioChannel(k, i));
}

const uint16_t (*ag_effects(const Ag *a))[5] { return a->effects; }

/* The reads of one byte made by one instruction are noticed: a way to see a routine run without changing anything */
void ag_watch(Ag *a, uint32_t address, uint32_t pc)
{
    struct GBAMemory *m = &board(a)->memory;
    m->watch = address;
    m->watchPc = pc + 4;                                    /* (r15 is two instructions ahead) */
    m->watched = -1;
}

/* What r1 held at the last watched read since the last call, or -1 (what it is: see memory.c) */
int ag_watched(Ag *a)
{
    struct GBAMemory *m = &board(a)->memory;
    int v = m->watch ? m->watched : -1;
    m->watched = -1;
    return v;
}

void ag_mute(Ag *a) { board(a)->audio.muted = board(a)->audio.psg.muted = true; }

/* The picture as the rest of the app has it: 0x00RRGGBB, where mGBA has red first */
void ag_screen(const Ag *a, uint32_t *out, int stride)
{
    for (int y = 0; y < AG_H; y++)
        for (int x = 0; x < AG_W; x++) {
            uint32_t c = a->fb[y * 256 + x];
            out[y * stride + x] = (c & 0xFF) << 16 | (c & 0xFF00) | (c >> 16 & 0xFF);
        }
}

/* The sound made since the last call, left and right in turn */
int ag_audio_read(Ag *a, int16_t *out, int max_frames)
{
    struct blip_t *l = a->core->getAudioChannel(a->core, 0), *r = a->core->getAudioChannel(a->core, 1);
    int n = blip_samples_avail(l);
    if (n > max_frames) n = max_frames;
    if (n <= 0) return 0;
    blip_read_samples(l, out, n, 1);
    blip_read_samples(r, out + 1, n, 1);
    return n;
}

/* The app changes the rate a little to keep in step with the phone's sound (pacing.h) */
void ag_set_audio_rate(Ag *a, double sample_rate)
{
    if (sample_rate < 8000 || sample_rate > 192000) return;
    a->rate = sample_rate;
    rates(a);
}

uint8_t        *ag_wram(Ag *a) { return (uint8_t *)board(a)->memory.wram; }
const uint8_t  *ag_vram(const Ag *a) { return (const uint8_t *)board(a)->video.vram; }
uint8_t        *ag_vram_w(Ag *a) { return (uint8_t *)board(a)->video.vram; }
const uint16_t *ag_oam(const Ag *a) { return board(a)->video.oam.raw; }
const uint16_t *ag_palette(const Ag *a) { return board(a)->video.palette; }
uint16_t        ag_reg(const Ag *a, int offset) { return board(a)->memory.io[offset >> 1]; }

/* The cartridge's save memory, once the game has used it */
uint8_t *ag_sram(Ag *a, size_t *size)
{
    struct GBASavedata *s = &board(a)->memory.savedata;
    *size = 0;
    if (s->type != SAVEDATA_SRAM || !s->data) return NULL;
    *size = sizeof a->sram;
    return s->data;
}

/* A save put in the cartridge, before the game looks for it */
void ag_load_sram(Ag *a, const uint8_t *data, size_t size)
{
    if (!data || size > sizeof a->sram) return;
    memset(a->sram, 0xFF, sizeof a->sram);
    memcpy(a->sram, data, size);
    struct GBASavedata *s = &board(a)->memory.savedata;
    if (s->type != SAVEDATA_SRAM) GBASavedataForceType(s, SAVEDATA_SRAM);
    if (s->data) memcpy(s->data, a->sram, sizeof a->sram);
}

/* (the picture is a matter of each machine: kept) */
size_t ag_state_size(const Ag *a) { return a->state; }
void   ag_state_save(Ag *a, uint8_t *dst) { a->core->saveState(a->core, dst); }
bool   ag_state_load(Ag *a, const uint8_t *src) { return a->core->loadState(a->core, src); }
