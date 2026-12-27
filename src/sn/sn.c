/* sn.c - see sn.h */
#include "sn.h"
#include "lakesnes/snes.h"
#include "lakesnes/spc.h"
#include "lakesnes/dsp.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct Sn {
    Snes *m;
    size_t state;
    double rate, at;                /* the sound: samples a second wanted, the place in the machine's (32040 a second) */
    uint32_t got;                   /* samples of the machine taken */
};
#define SN_RATE 32040.0

/* the header at $7FC0 (LoROM) or $FFC0 (HiROM): the checksum and its complement make $FFFF */
bool sn_is_rom(const uint8_t *rom, size_t size, char *title)
{
    if (size < 0x8000) return false;
    size_t skip = size % 0x8000 == 512 ? 512 : 0;           /* a copier's header */
    for (int k = 0; k < 2; k++) {
        size_t at = skip + (k ? 0xFFC0 : 0x7FC0);
        if (at + 0x40 > size) continue;
        const uint8_t *h = rom + at;
        if (((h[0x1C] | h[0x1D] << 8) ^ (h[0x1E] | h[0x1F] << 8)) != 0xFFFF) continue;
        if ((h[0x15] & 0xE0) != 0x20 || (h[0x15] & 1) != k) continue;
        bool text = true;
        for (int i = 0; i < 21; i++) text = text && ((h[i] >= 0x20 && h[i] < 0x7F) || h[i] >= 0xA0);
        if (!text) continue;
        if (title) {
            memcpy(title, h, 21);
            int n = 21;
            while (n > 0 && title[n - 1] == ' ') n--;
            title[n] = 0;
        }
        return true;
    }
    return false;
}

/* A machine with this ROM, just switched on */
Sn *sn_open(const uint8_t *rom, size_t size, uint32_t sample_rate)
{
    if (!sn_is_rom(rom, size, NULL)) return NULL;
    Sn *s = (Sn *)calloc(1, sizeof *s);
    if (!s) return NULL;
    s->m = snes_init();
    s->rate = sample_rate;
    if (!s->m || !snes_loadRom(s->m, rom, (int)size)) { sn_close(s); return NULL; }
    s->state = (size_t)snes_saveState(s->m, NULL);
    return s;
}

/* The machine freed */
void sn_close(Sn *s)
{
    if (!s) return;
    if (s->m) snes_free(s->m);
    free(s);
}

void sn_set_pad(Sn *s, uint16_t b) { s->m->input1->currentState = b; }
uint16_t sn_pad(Sn *s) { return s->m->input1->currentState; }
void sn_run_frame(Sn *s) { snes_runFrame(s->m); }
void sn_set_mute(Sn *s, bool on) { s->m->apu->dsp->silent = on; }
const uint32_t *sn_screen(Sn *s) { return s->m->ppu->frame[0]; }
uint8_t *sn_ram(Sn *s) { return s->m->ram; }
struct Ppu *sn_ppu(Sn *s) { return s->m->ppu; }
void sn_set_audio_rate(Sn *s, double rate) { if (rate > 1000) s->rate = rate; }

/* the machine's samples made since, at the rate wanted, a straight line between two */
int sn_audio_read(Sn *s, int16_t *out, int max)
{
    const Dsp *d = s->m->apu->dsp;
    uint32_t have = (uint16_t)(d->sampleOffset - (uint16_t)s->got);
    if (have > 1900) { s->got += have - 1000; have = 1000; }                 /* not read for long: the last ones */
    double step = SN_RATE / s->rate;
    int n = 0;
    while (n < max && s->at + 1 < have) {
        int i = (int)s->at;
        double f = s->at - i;
        const int16_t *a = &d->sampleBuffer[((s->got + (uint32_t)i) & 0x7FF) * 2], *b = &d->sampleBuffer[((s->got + (uint32_t)i + 1) & 0x7FF) * 2];
        out[2 * n] = (int16_t)(a[0] + (b[0] - a[0]) * f);
        out[2 * n + 1] = (int16_t)(a[1] + (b[1] - a[1]) * f);
        n++;
        s->at += step;
    }
    uint32_t used = (uint32_t)s->at;
    if (used > have) used = have;
    s->got += used;
    s->at -= used;
    return n;
}

size_t sn_state_size(Sn *s) { return s->state; }
void sn_state_save(Sn *s, uint8_t *dst) { snes_saveState(s->m, dst); }
/* A machine put back as it was saved; its colours are made again */
bool sn_state_load(Sn *s, const uint8_t *src, size_t size)
{
    bool ok = snes_loadState(s->m, (uint8_t *)src, (int)size);
    s->m->ppu->palDirty = true;
    s->m->ppu->changes++;
    return ok;
}

/* A machine made the same as another, faster than saving and loading: the pointers between the parts of each are kept */
void sn_copy(Sn *to, const Sn *from)
{
    Snes *a = to->m;
    const Snes *b = from->m;
    Snes keep = { 0 };
    /* each part, but its pointers to the others */
    keep.page = a->page;
    keep.cpu = a->cpu; keep.apu = a->apu; keep.ppu = a->ppu; keep.dma = a->dma; keep.cart = a->cart; keep.input1 = a->input1; keep.input2 = a->input2;
    memcpy(a, b, a->fastMem == b->fastMem ? offsetof(Snes, access) : sizeof *a);        /* (the table of access times: the same) */
    a->page = keep.page;
    a->cpu = keep.cpu; a->apu = keep.apu; a->ppu = keep.ppu; a->dma = keep.dma; a->cart = keep.cart; a->input1 = keep.input1; a->input2 = keep.input2;
    { void *m = a->cpu->mem; *a->cpu = *b->cpu; a->cpu->mem = m; }
    { Snes *p = a->dma->snes; *a->dma = *b->dma; a->dma->snes = p; }
    { Snes *p = a->input1->snes; *a->input1 = *b->input1; a->input1->snes = p; }
    { Snes *p = a->input2->snes; *a->input2 = *b->input2; a->input2->snes = p; }
    { Ppu *p = a->ppu; Snes *m = p->snes; bool (*fn)(void *, Ppu *, int) = p->lineFn; void *arg = p->lineArg;
      memcpy(p, b->ppu, offsetof(Ppu, frame)); p->snes = m; p->lineFn = fn; p->lineArg = arg; p->palDirty = true; p->changes++; }
    { Apu *p = a->apu; Snes *m = p->snes; Spc *spc = p->spc; Dsp *dsp = p->dsp; *p = *b->apu; p->snes = m; p->spc = spc; p->dsp = dsp;
      void *mem = spc->mem; *spc = *b->apu->spc; spc->mem = mem;
      bool silent = dsp->silent; *dsp = *b->apu->dsp; dsp->apu = p; dsp->silent = silent; }
    if (a->cart->ram && b->cart->ram && a->cart->ramSize == b->cart->ramSize) memcpy(a->cart->ram, b->cart->ram, a->cart->ramSize);
}

/* the ROM is in memory once for all of them (4.3: a handheld's cache is small) */
Sn *sn_twin(const Sn *s)
{
    Sn *n = sn_open(s->m->cart->rom, s->m->cart->romSize, (uint32_t)s->rate);
    if (n && n->m->cart->romSize == s->m->cart->romSize) cart_shareRom(n->m->cart, s->m->cart);
    return n;
}
