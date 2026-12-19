/*
 * kirby.c - Kirby's Pinball Land: the whole table on one tall screen (see kirby.h).
 */
#include "kirby.h"
#include <stdlib.h>
#include <string.h>
#ifdef KIRBY_DEBUG
#include <stdio.h>
#define KDBG(...) fprintf(stderr, __VA_ARGS__)
#else
#define KDBG(...) ((void)0)
#endif

#define W_SCREEN  0x1E11      /* $DE11 (work RAM offset) */
#define W_BALL_Y  0x047D      /* $C47D */
#define W_BALL_VY 0x0480      /* $C480-$C481 */
#define H_STOP    0x4D        /* $FFCD */
#define H_BALL_Y  0x0D        /* $FF8D */
#define H_BALL_VY 0x10        /* $FF90-$FF91 */
#define SCR_HUB   108

/* $DE11 changes with the table, its floor and its state (the bonus multiplier...): 102-105 Frosty's table, 114-123 Poppy's,
 * 124-125 Kracko's... 101 the warp star bonus, 108 the hub, 99 the ranking, 96 the title */
static bool table_screen(uint8_t s) { return s >= 102 && s <= 127 && s != SCR_HUB; }

bool kirby_rom_ok(const uint8_t *rom, size_t size)
{
    return size >= 0x40000 && !memcmp(rom + 0x134, "KIRBY'S PINBALL", 15);
}

void kirby_init(Kirby *k, GBC *g)
{
    memset(k, 0, sizeof *k);
    k->g = g;
}

void kirby_reset(Kirby *k)
{
    memset(k->have, 0, sizeof k->have);
    k->table = false;
    k->settle = 0;
    k->retry = 0;
    k->rides = 0;
}

/* the world row of the view's top when the screen shows a table at one of its stops, else -1 */
static int view_top(const GBC *g)
{
    if (!(g->s.io[0x40] & 0x80) || !table_screen(g->s.wram[W_SCREEN])) return -1;
    int stop = g->s.hram[H_STOP];
    if (stop < 2 || stop > 6) return -1;
    int want = 72 * stop, scy = g->s.io[0x42], best = -1;
    for (int n = 0; n < 3; n++) {
        int v = scy + 256 * n;
        if (best < 0 || abs(v - want) < abs(best - want)) best = v;
    }
    return abs(best - want) <= 4 ? best : -1;
}

/* the background of the view (its 136 rows above the score bar) into the canvas */
static void capture(Kirby *k, int vt)
{
    GBC *g = k->g;
    uint8_t lcdc = g->s.io[0x40];
    g->s.io[0x40] = (uint8_t)(lcdc & ~0x22);           /* no sprites, no window */
    for (int ly = 0; ly < 136; ly++) {
        int row = vt + ly - KB_TOP;
        if (row < 0 || row >= KB_PLAY) continue;
        gbc_render_band_line(g, 0, ly, k->canvas[row], KB_W, 0, 0);
    }
    g->s.io[0x40] = lcdc;
    int stop = (vt + 36) / 72;
    if (stop >= 0 && stop < 8) k->have[stop] = true;
}

/* The ride: on a copy of the game, the ball held at the bottom floor, then pushed up through every stop; each one
 * seen is kept; then the game is put back. */
static void ride(Kirby *k)
{
    GBC *g = k->g;
    if (!k->tmp) k->tmp = (GBCState *)malloc(sizeof(GBCState));
    if (!k->tmp) return;
    gbc_state_save(g, k->tmp);
    int phase = 0, prev = -1, still = 0;               /* 0: down to the bottom floor, 1: up */
    for (int f = 0; f < 700; f++) {
        int stop = g->s.hram[H_STOP];
        uint8_t y = 60, vhi = 0;                        /* held in the middle of the view */
        if (phase == 0 && stop < 6) y = 140;            /* just under the view: the camera goes a stop down */
        else if (phase == 1 && stop > 2 && k->have[stop]) { y = 2; vhi = 0xFF; }   /* just over it, going up: a stop up */
        g->s.wram[W_BALL_Y] = g->s.hram[H_BALL_Y] = y;
        g->s.wram[W_BALL_VY] = g->s.hram[H_BALL_VY] = 0;
        g->s.wram[W_BALL_VY + 1] = g->s.hram[H_BALL_VY + 1] = vhi;
        gbc_set_buttons(g, 0);
        gbc_run_frame(g);
        int vt = view_top(g);
        still = vt >= 0 && vt == prev ? still + 1 : 0;
        prev = vt;
        if (still >= 2 && g->s.hram[H_STOP] == (vt + 36) / 72 && !k->have[(vt + 36) / 72]) {
            capture(k, vt);
            if (phase == 0 && g->s.hram[H_STOP] == 6) phase = 1;
        }
        if (phase == 0 && g->s.hram[H_STOP] == 6 && k->have[6]) phase = 1;
        bool all = true;
        for (int s = 2; s <= 6; s++) all = all && k->have[s];
        if (all) break;
        if (!table_screen(g->s.wram[W_SCREEN]) && (g->s.io[0x40] & 0x80)) break;   /* out of the table */
    }
    KDBG("  ride end: stop %d screen %d lcdc %02x\n", g->s.hram[H_STOP], g->s.wram[W_SCREEN], g->s.io[0x40]);
    gbc_state_load(g, k->tmp, sizeof(GBCState));
}

void kirby_run_frame(Kirby *k)
{
    GBC *g = k->g;
    gbc_run_frame(g);
    uint8_t scr = g->s.wram[W_SCREEN];
    int vt = view_top(g);
    k->lcd_was_off = !(g->s.io[0x40] & 0x80);
    if (!table_screen(scr) && !k->lcd_was_off) {        /* another screen: the table is looked at again next time */
        kirby_reset(k);
    }
    k->field = table_screen(scr) || scr == SCR_HUB;
    if (vt < 0) {                                       /* moving between stops: the last picture stays */
        if (!k->lcd_was_off && table_screen(scr)) k->settle = 0;
        return;
    }
    k->vt = vt;
    if (++k->settle < 30) return;                       /* the table is shown once it is played */
    if (k->retry > 0) k->retry--;
    if (!k->table && k->retry == 0 && k->rides < 3) {
        ride(k);
        k->rides++;
        bool all = true;
        for (int s = 2; s <= 6; s++) all = all && k->have[s];
        if (all) k->table = true;
        else k->retry = 300;
        KDBG("kirby ride %d: screen %d stops %d%d%d%d%d\n", k->rides, g->s.wram[W_SCREEN], k->have[2], k->have[3], k->have[4], k->have[5], k->have[6]);
    }
    capture(k, vt);
}

/* a sprite (8 x 16: the game's mode) at x, y of the picture, as the game draws it */
static void draw_sprite(const GBC *g, uint32_t *dst, int stride, int hmax, int x, int y, uint8_t tile, uint8_t attr)
{
    const GBCPage *pg = &g->s.page[0];
    int bank = g->dmg ? 0 : (attr >> 3) & 1, pal = g->dmg ? (attr >> 4) & 1 : attr & 7;
    int h = (g->s.io[0x40] & 0x04) ? 16 : 8;
    if (h == 16) tile &= 0xFE;
    for (int r = 0; r < h; r++) {
        int yy = y + r;
        if (yy < 0 || yy >= hmax) continue;
        int row = (attr & 0x40) ? h - 1 - r : r;
        const uint8_t *td = &pg->vram[bank][tile * 16 + row * 2];
        for (int c = 0; c < 8; c++) {
            int xx = x + c;
            if (xx < 0 || xx >= KB_W) continue;
            int bit = (attr & 0x20) ? c : 7 - c;
            int ci = ((td[0] >> bit) & 1) | (((td[1] >> bit) & 1) << 1);
            if (!ci) continue;
            const uint8_t *p = &pg->obpal[pal * 8 + ci * 2];
            uint16_t v = (uint16_t)(p[0] | p[1] << 8);
            int rr = v & 31, gg = (v >> 5) & 31, bb = (v >> 10) & 31;
            dst[(size_t)yy * stride + xx] = ((uint32_t)((rr * 255 + 15) / 31) << 16) | ((uint32_t)((gg * 255 + 15) / 31) << 8) |
                                            (uint32_t)((bb * 255 + 15) / 31);
        }
    }
}

/* a flipper's sprite: tiles 04-0E at the flippers' columns */
static bool is_flipper(const uint8_t *o)
{
    int x = o[1] - 8, t = o[2];
    if (t < 0x04 || t > 0x0F) return false;
    return x == 49 || x == 57 || x == 65 || x == 87 || x == 95 || x == 103;
}

void kirby_compose(Kirby *k, uint32_t *dst, int stride, int *w, int *h)
{
    GBC *g = k->g;
    if (!k->table) {                                    /* the game's own screen */
        if (!(g->s.io[0x40] & 0x80) && *w == 160 && *h == 144) return;
        *w = 160;
        *h = 144;
        for (int y = 0; y < 144; y++) memcpy(&dst[(size_t)y * stride], g->fb[y], 160 * sizeof(uint32_t));
        return;
    }
    *w = KB_W;
    *h = KB_H;
    if (view_top(g) < 0) return;                        /* between stops: the last picture */
    int vt = k->vt;
    for (int r = 0; r < KB_PLAY; r++) {
        int ly = r + KB_TOP - vt;
        const uint32_t *src = ly >= 0 && ly < 136 ? g->fb[ly] : k->canvas[r];
        memcpy(&dst[(size_t)r * stride], src, KB_W * sizeof(uint32_t));
    }
    for (int r = 0; r < KB_BAR; r++) memcpy(&dst[(size_t)(KB_PLAY + r) * stride], g->fb[136 + r], KB_W * sizeof(uint32_t));
    /* the flippers of the other floors: the game's own, a floor (144 rows) up or down, out of the view */
    const uint8_t *oam = g->s.page[0].oam;
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &oam[i * 4];
        if (!o[0] || !is_flipper(o)) continue;
        int wy = vt + o[0] - 16;
        for (int d = -2; d <= 2; d++) {
            if (!d) continue;
            int cy = wy + 144 * d;
            if (cy + 16 <= KB_TOP || cy >= KB_TOP + KB_PLAY) continue;
            if (cy + 16 > vt && cy < vt + 136) continue;      /* in the view: the game draws its own */
            draw_sprite(g, dst, stride, KB_PLAY, o[1] - 8, cy - KB_TOP, o[2], o[3]);
        }
    }
}
