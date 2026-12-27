/* snline.c - see snline.h */
#include "snline.h"
#include "lakesnes/ppu.h"
#include <string.h>

/* the layers of a mode from the front: 0-3 backgrounds, 4 sprites, with their priority (modes 0-4, then 1 with its third
 * background in front) */
typedef struct { int8_t layer, prio; } Order;
static const Order ORDER[6][13] = {
    { { 4, 3 }, { 0, 1 }, { 1, 1 }, { 4, 2 }, { 0, 0 }, { 1, 0 }, { 4, 1 }, { 2, 1 }, { 3, 1 }, { 4, 0 }, { 2, 0 }, { 3, 0 }, { -1, 0 } },
    { { 4, 3 }, { 0, 1 }, { 1, 1 }, { 4, 2 }, { 0, 0 }, { 1, 0 }, { 4, 1 }, { 2, 1 }, { 4, 0 }, { 2, 0 }, { -1, 0 } },
    { { 4, 3 }, { 0, 1 }, { 4, 2 }, { 1, 1 }, { 4, 1 }, { 0, 0 }, { 4, 0 }, { 1, 0 }, { -1, 0 } },
    { { 4, 3 }, { 0, 1 }, { 4, 2 }, { 1, 1 }, { 4, 1 }, { 0, 0 }, { 4, 0 }, { 1, 0 }, { -1, 0 } },
    { { 4, 3 }, { 0, 1 }, { 4, 2 }, { 1, 1 }, { 4, 1 }, { 0, 0 }, { 4, 0 }, { 1, 0 }, { -1, 0 } },
    { { 2, 1 }, { 4, 3 }, { 0, 1 }, { 1, 1 }, { 4, 2 }, { 0, 0 }, { 1, 0 }, { 4, 1 }, { 4, 0 }, { 2, 0 }, { -1, 0 } },
};
static const uint8_t DEPTH[5][4] = { { 2, 2, 2, 2 }, { 4, 4, 2, 0 }, { 4, 4, 0, 0 }, { 8, 4, 0, 0 }, { 8, 2, 0, 0 } };

/* eight pixels of two bit planes (a word of video memory): each pixel's two bits in a byte */
static uint64_t PLANES[256];
static bool ready;
/* PLANES: the 8 bits of a byte spread over 8 bytes, to turn a tile's row into pixels at once */
static void init(void)
{
    for (int i = 0; i < 256; i++) {
        uint64_t v = 0;
        for (int b = 0; b < 8; b++) if (i >> (7 - b) & 1) v |= 1ull << (8 * b);
        PLANES[i] = v;
    }
    ready = true;
}


/* Whether this file can draw what the picture chip is asked for; if not, LakeSnes draws it, a pixel at a time */
bool snl_can(const Ppu *p)
{
    if (p->mode > 4 || p->mode == 2 || p->mode == 4 || p->pseudoHires || p->directColor) return false;
    if (p->mosaicSize > 1) for (int i = 0; i < 4; i++) if (p->bgLayer[i].mosaicEnabled) return false;
    return true;
}

/* sixteen pixels at once (4.3) */
typedef uint8_t V16 __attribute__((vector_size(16)));
static inline V16 get(const uint8_t *p) { V16 v; memcpy(&v, p, 16); return v; }
static inline void put(uint8_t *p, V16 v) { memcpy(p, &v, 16); }
#define ALL(b) (0x0101010101010101ull * (uint8_t)(b))

/* 8 pixels of a tile, one a byte, from the 2, 4 or 8 bit planes it is stored in */
static inline uint64_t tile_row(const Ppu *p, unsigned adr, int depth, bool hf)
{
    uint64_t v = 0;
    for (int k = 0; k < depth / 2; k++) {
        uint16_t w = p->vram[(adr + 8u * (unsigned)k) & 0x7FFF];
        v |= PLANES[w & 255] << (2 * k) | PLANES[w >> 8] << (2 * k + 1);
    }
    return hf ? __builtin_bswap64(v) : v;                   /* (a little-endian machine, as all of those the app runs on) */
}

/* (4.3: everything the loop needs in variables of its own: px and pr are bytes, which may be anything's to the compiler, and it read the
 * registers again at each cell) */
void snl_bg(const Ppu *p, int bg, int x0, int y, int w, uint8_t *restrict px, uint8_t *restrict pr)
{
    if (!ready) init();
    const BgLayer *l = &p->bgLayer[bg];
    const uint16_t *vram = p->vram;
    const int depth = DEPTH[p->mode][bg], bits = l->bigTiles ? 4 : 3, size = 1 << bits;
    y &= 1023;
    const int ty = y >> bits, base = p->mode == 0 ? bg * 32 : 0, fine = y & (size - 1);
    const unsigned row = l->tilemapAdr + (unsigned)(ty & 31) * 32 + ((ty & 32) && l->tilemapHigher ? (l->tilemapWider ? 0x800 : 0x400) : 0);
    const unsigned tiles = l->tileAdr, wide = l->tilemapWider ? 0x400 : 0;
    for (int x = -(x0 & 7); x < w; x += 8) {                /* eight pixels at a time */
        int cx = (x0 + x) & 1023, tx = cx >> bits;
        uint16_t t = vram[(row + (unsigned)(tx & 31) + (tx & 32 ? wide : 0)) & 0x7FFF];
        bool hf = t & 0x4000;
        int num = t & 0x3FF, fy = t & 0x8000 ? size - 1 - fine : fine;
        if (size == 16) num += ((cx >> 3 & 1) ^ hf) + (fy >> 3) * 16;
        unsigned adr = tiles + (unsigned)(num & 0x3FF) * 4u * (unsigned)depth + (unsigned)(fy & 7);
        uint16_t q = vram[adr & 0x7FFF];
        uint64_t v = PLANES[q & 255] | PLANES[q >> 8] << 1;
        for (int k = 1; k < depth / 2; k++) {
            q = vram[(adr + 8u * (unsigned)k) & 0x7FFF];
            if (q) v |= PLANES[q & 255] << (2 * k) | PLANES[q >> 8] << (2 * k + 1);
        }
        uint64_t prio = ALL(t >> 13 & 1);
        if (v) {
            if (hf) v = __builtin_bswap64(v);
            if (depth < 8) v += ((v + ALL(0x7F)) >> 7 & ALL(1)) * (uint8_t)(base + ((t >> 10 & 7) << depth));      /* (not to the clear ones; no byte carries) */
        }
        if (x >= 0 && x + 8 <= w) { memcpy(px + x, &v, 8); memcpy(pr + x, &prio, 8); }
        else {
            int a = x < 0 ? -x : 0, e = x + 8 > w ? w - x : 8;
            v >>= 8 * a;
            memcpy(px + x + a, &v, (size_t)(e - a));
            memcpy(pr + x + a, &prio, (size_t)(e - a));
        }
    }
}

/* A line of the sprites, `w` pixels from column `dx`: their colours in `ob`, their priorities in `op`. `limits`: the
 * console's 32 sprites and 34 tiles a line */
int snl_obj(Ppu *p, int y, int dx, int w, uint8_t *ob, uint8_t *op, bool limits)
{
    static const uint8_t SIZES[8][2] = { { 8, 16 }, { 8, 32 }, { 8, 64 }, { 16, 32 }, { 16, 64 }, { 32, 64 }, { 16, 32 }, { 16, 32 } };
    if (!ready) init();
    uint8_t index = p->objPriority ? p->oamAdr & 0xFE : 0, found[128];
    int n = 0, tiles = 0;
    memset(ob, 0, (size_t)w);
    for (int i = 0; i < 128; i++, index = (uint8_t)(index + 2)) {
        int hi = p->highOam[index >> 3] >> (index & 7), size = SIZES[p->objSize][hi >> 1 & 1], high = p->objInterlace ? size / 2 : size;
        uint8_t row = (uint8_t)(y - (p->oam[index] >> 8));
        if (row >= high) continue;
        int x = (p->oam[index] & 0xFF) - ((hi & 1) << 8);
        if (x <= -size && x != -256) continue;
        if (limits && n == 32) { p->rangeOver = true; break; }
        found[n++] = index;
    }
    for (int i = n - 1; i >= 0; i--) {
        index = found[i];
        int hi = p->highOam[index >> 3] >> (index & 7), size = SIZES[p->objSize][hi >> 1 & 1];
        int x = (p->oam[index] & 0xFF) - ((hi & 1) << 8);
        uint16_t at = p->oam[index + 1];
        int row = (uint8_t)(y - (p->oam[index] >> 8));
        if (p->objInterlace) row = row * 2 + (p->evenFrame ? 0 : 1);
        if (at & 0x8000) row = size - 1 - row;
        bool hf = at & 0x4000;
        unsigned adr = at & 0x100 ? p->objTileAdr2 : p->objTileAdr1;
        uint8_t pal = (uint8_t)(0x80 + 16 * (at >> 9 & 7)), prio = at >> 12 & 3;
        for (int c = 0; c < size; c += 8) {
            int X = x + c;
            if (limits) {
                if (X <= -8 || X >= 256) continue;
                if (++tiles > 34) { p->timeOver = true; return n; }
            }
            if (X + dx <= -8 || X + dx >= w) continue;
            int col = hf ? size - 8 - c : c;
            unsigned t = (((at >> 4 & 15) + (unsigned)(row >> 3)) & 15) << 4 | (((at & 15) + (unsigned)(col >> 3)) & 15);
            uint64_t v = tile_row(p, adr + t * 16 + (unsigned)(row & 7), 4, hf);
            if (!v) continue;
            uint8_t b[8];
            memcpy(b, &v, 8);
            for (int k = 0; k < 8; k++) {
                int q = X + dx + k;
                if (b[k] && q >= 0 && q < w) { ob[q] = (uint8_t)(pal + b[k]); op[q] = prio; }
            }
        }
    }
    return n;
}

/* where a layer's window is (5: the colour window) */
static bool window(const Ppu *p, int layer, int sx, int w, uint8_t *in)
{
    const WindowLayer *l = &p->windowLayer[layer];
    if (!l->window1enabled && !l->window2enabled) return false;
    for (int i = 0; i < w; i++) {
        int x = sx + i < 0 ? 0 : sx + i > 255 ? 255 : sx + i;
        bool a = (x >= p->window1left && x <= p->window1right) != l->window1inversed, b = (x >= p->window2left && x <= p->window2right) != l->window2inversed;
        if (!l->window2enabled) in[i] = a;
        else if (!l->window1enabled) in[i] = b;
        else in[i] = l->maskLogic == 0 ? a || b : l->maskLogic == 1 ? a && b : l->maskLogic == 2 ? a != b : a == b;
    }
    return true;
}

/* one of the two screens: the front pixel's colour and layer (5: none) */
static void screen(const Ppu *p, const SnlRow *r, bool sub, int w, unsigned skip, const uint8_t win[6][SNL_W], const bool haswin[6], uint8_t *c, uint8_t *lay)
{
    memset(c, 0, (size_t)w);
    memset(lay, 5, (size_t)w);
    const Order *o = ORDER[p->mode == 1 && p->bg3priority ? 5 : p->mode];
    int n = 0;
    while (o[n].layer >= 0) n++;
    while (n-- > 0) {                                       /* the back ones first */
        int l = o[n].layer, prio = o[n].prio;
        const Layer *y = &p->layer[l];
        if (sub ? !y->subScreenEnabled : !y->mainScreenEnabled) continue;
        if (l < 4 && (skip >> l & 1)) continue;
        const uint8_t *px = l == 4 ? r->ob : r->px[l], *pr = l == 4 ? r->op : r->pr[l];
        bool masked = haswin[l] && (sub ? y->subScreenWindowed : y->mainScreenWindowed);
        const uint8_t *m = win[l];
        int x = 0;
        for (; x + 16 <= w; x += 16) {
            V16 p16 = get(px + x), on = (V16)(p16 != 0) & (V16)(get(pr + x) == (uint8_t)prio);
            if (masked) on &= (V16)(get(m + x) == 0);
            put(c + x, (on & p16) | (~on & get(c + x)));
            put(lay + x, (on & (uint8_t)l) | (~on & get(lay + x)));
        }
        for (; x < w; x++)
            if (px[x] && pr[x] == prio && !(masked && m[x])) { c[x] = px[x]; lay[x] = (uint8_t)l; }
    }
}

/* The 256 colours as 0x00RRGGBB, darkened by the screen's brightness: only when one has changed */
static void palette(Ppu *p)
{
    p->palDirty = false;
    int k = p->forcedBlank ? 0 : p->brightness;
    for (int i = 0; i < 256; i++) {
        int c = p->cgram[i], r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        p->pal[i] = (uint32_t)((r << 3 | r >> 2) * k / 15) << 16 | (uint32_t)((g << 3 | g >> 2) * k / 15) << 8 | (uint32_t)((b << 3 | b >> 2) * k / 15);
    }
}

/* The layers and the sprites of a line put together as the console does: priorities, windows, half colours */
void snl_mix(Ppu *p, const SnlRow *r, int sx, int w, unsigned skip, uint32_t *out)
{
    uint8_t win[6][SNL_W], mc[SNL_W], ml[SNL_W], sc[SNL_W], sl[SNL_W];
    if (p->palDirty) palette(p);
    if (p->forcedBlank) { memset(out, 0, (size_t)w * sizeof *out); return; }
    bool has[6];
    for (int i = 0; i < 6; i++) has[i] = window(p, i, sx, w, win[i]);
    screen(p, r, false, w, skip, win, has, mc, ml);
    bool math = p->preventMathMode != 3 && (p->mathEnabled[0] || p->mathEnabled[1] || p->mathEnabled[2] || p->mathEnabled[3] || p->mathEnabled[4] || p->mathEnabled[5]);
    if (!math && p->clipMode == 0) { for (int x = 0; x < w; x++) out[x] = p->pal[mc[x]]; return; }
    if (math && p->addSubscreen) screen(p, r, true, w, skip, win, has, sc, sl);
    for (int x = 0; x < w; x++) {
        int l = ml[x], c = p->cgram[mc[x]], R = c & 31, G = c >> 5 & 31, B = c >> 10 & 31;
        bool in = has[5] && win[5][x], half = p->halfColor;
        if (p->clipMode == 3 || (p->clipMode == 2 && in) || (p->clipMode == 1 && !in)) { R = G = B = 0; if (p->clipMode < 3) half = false; }
        bool on = math && p->mathEnabled[l] && !(l == 4 && mc[x] < 0xC0) && !(p->preventMathMode == 2 && in) && !(p->preventMathMode == 1 && !in);
        if (!on) {
            if (R | G | B) { out[x] = p->pal[mc[x]]; continue; }
        } else {
            int r2 = p->fixedColorR, g2 = p->fixedColorG, b2 = p->fixedColorB;
            if (p->addSubscreen) {
                if (sl[x] != 5) { int d = p->cgram[sc[x]]; r2 = d & 31; g2 = d >> 5 & 31; b2 = d >> 10 & 31; }
                else half = false;
            }
            if (p->subtractColor) { R -= r2; G -= g2; B -= b2; } else { R += r2; G += g2; B += b2; }
            if (half) { R >>= 1; G >>= 1; B >>= 1; }
            R = R < 0 ? 0 : R > 31 ? 31 : R; G = G < 0 ? 0 : G > 31 ? 31 : G; B = B < 0 ? 0 : B > 31 ? 31 : B;
        }
        int k = p->brightness;
        out[x] = (uint32_t)((R << 3 | R >> 2) * k / 15) << 16 | (uint32_t)((G << 3 | G >> 2) * k / 15) << 8 | (uint32_t)((B << 3 | B >> 2) * k / 15);
    }
}

/* A line of the console's own screen. false: not one this file can draw */
bool snl_screen_line(Ppu *p, int line, uint32_t *out)
{
    if (!snl_can(p)) return false;
    SnlRow r;
    if (p->forcedBlank) { memset(out, 0, 256 * sizeof *out); return true; }
    snl_obj(p, line - 1, 0, 256, r.ob, r.op, true);
    for (int b = 0; b < 4; b++)
        if (DEPTH[p->mode][b] && (p->layer[b].mainScreenEnabled || p->layer[b].subScreenEnabled))
            snl_bg(p, b, p->bgLayer[b].hScroll, line + p->bgLayer[b].vScroll, 256, r.px[b], r.pr[b]);
    snl_mix(p, &r, 0, 256, 0, out);
    return true;
}
