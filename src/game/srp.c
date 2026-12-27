/* srp.c - Super Robot Pinball: the whole table drawn from the game's work RAM map (see srp.h). */
#include "srp.h"
#include <stdlib.h>
#include <string.h>

/* How the screen's map relates to the table: the video memory map is a ring of 32 rows, and the map row of table
 * row r is (r - k) mod 32, with k not constant (20 on most of the table, 19 or 1 after a pan...). So the scroll
 * register alone does not tell where on the table the screen is; the table y of the screen's top line is
 * SCY + 8k, which the camera (wCamY, up to a few pixels off) gives to a row, and the rows themselves confirm:
 * the k whose rows match the work RAM map best near the camera wins. `score` (0..100): how much of the rows in
 * view match. */
static int view_match(const GBC *g, int tx, int ty, int k)
{
    const uint8_t *w = g->s.wram, *v = &g->s.page[0].vram[0][0x1800];
    int c0 = tx >> 3, c1 = (tx + 159) >> 3, r0 = (ty + 10) >> 3, r1 = (ty + 143) >> 3, same = 0, all = 0;
    if (c1 > 25) c1 = 25;
    if (r0 < 0) r0 = 0;
    if (r1 > 49) r1 = 49;
    for (int r = r0; r <= r1; r++)
        for (int c = c0; c <= c1; c++, all++) same += v[((r - k) & 31) * 32 + c] == w[(2 << 12) + r * 32 + c];
    return all > 0 ? same * 100 / all : 0;
}

/* Where the game's window is on the table: the place, near the camera's, where the map in work RAM is what the screen shows */
static void view_find(const GBC *g, int *tx, int *ty, int *score)
{
    int scy = g->s.io[0x42], x = g->s.io[0x43];
    int camy = g->s.wram[SRP_W_CAMY - 0xC000] | (g->s.wram[SRP_W_CAMY - 0xC000 + 1] << 8);
    int j0 = (camy - scy + 4) >> 3, best = -1, by = (scy + 160) & 0xFF;      /* (the scroll register wraps at 256: j may be < 0) */
    for (int j = j0 - 1; j <= j0 + 1; j++) {
        int y = scy + 8 * j, sc = view_match(g, x, y, j & 31);
        if (y < -8 || y > SRP_TABLE_H - 144 + 8) continue;       /* 3.4: 8 rows out: the screen shakes in a battle */
        if (sc > best || (sc == best && abs(y - camy) < abs(by - camy))) { best = sc; by = y; }
    }
    *tx = x;
    *ty = by;
    *score = best < 0 ? 0 : best;
}

/* The same, for the tools */
void srp_viewport(const GBC *g, int *tx, int *ty)
{
    int sc, x, y;
    view_find(g, &x, &y, &sc);
    if (tx) *tx = x;
    if (ty) *ty = y;
}

/* The console's sprites, with their place on the table instead of on the screen */
int srp_visible_sprites(const GBC *g, SrpSprite *out, int max)
{
    int tx, ty, n = 0;
    srp_viewport(g, &tx, &ty);
    const uint8_t *oam = g->s.page[0].oam;
    for (int i = 0; i < 40 && n < max; i++) {
        const uint8_t *o = &oam[i * 4];
        if (o[0] == 0 || o[0] >= 160) continue;      /* off the 144 lines (y = line + 16) */
        out[n].y = (int16_t)(o[0] - 16 + ty);
        out[n].x = (int16_t)(o[1] - 8 + tx);
        out[n].tile = o[2];
        out[n].attr = o[3];
        n++;
    }
    return n;
}

/* The screen shows the table when the rows it shows are the table's (see view_find), whatever the camera. */
bool srp_on_table(const GBC *g)
{
    if (!(g->s.io[0x40] & 0x80) || (g->s.io[0x40] & 0x08)) return false;      /* the map at $9800 */
    const uint8_t *w = g->s.wram;
    if (w[SRP_W_BONUS - 0xC000]) return false;   /* the corridor stage draws into the same buffer */
    int nz = 0;                                  /* a table in the map: most of its 26 x 50 tiles are not blank */
    for (int r = 0; r < 50; r++)
        for (int c = 0; c < 26; c++) nz += w[(2 << 12) + r * 32 + c] != 0;
    if (nz <= 1000) return false;
    int tx, ty, sc;
    view_find(g, &tx, &ty, &sc);
    return sc >= 90;
}

/* The size of the board on show. The main table is the whole SRP_TABLE_W x SRP_TABLE_H map; the single-screen boards
 * (the boss and mission arenas) reuse the same work RAM buffer but only draw their own few rows and columns, the rest
 * being what the previous board left there: drawn as it is it shows as garbage below and to the right. The game
 * keeps the camera's limits for the board in work RAM ($C51F: furthest x, $C521: furthest y; 40 and 176 on the table,
 * 8 and 64 on the arenas, up to 127 on the larger ones), which gives the area its screen can ever show. */
void srp_board_size(const GBC *g, int *w, int *h)
{
    const uint8_t *m = g->s.wram;
    int xmax = m[SRP_W_LIMX - 0xC000] | (m[SRP_W_LIMX - 0xC000 + 1] << 8);
    int ymax = m[SRP_W_LIMY - 0xC000] | (m[SRP_W_LIMY - 0xC000 + 1] << 8);
    int tw = SRP_TABLE_W, th = SRP_TABLE_H;
    if (xmax > 0 && xmax < 0x30 && ymax > 0 && ymax < 0x80) {
        tw = xmax + 168;
        th = (ymax + 144 + 7) & ~7;      /* the lowest line the camera can show, to a tile */
        if (tw > SRP_TABLE_W) tw = SRP_TABLE_W;
        if (th > SRP_TABLE_H) th = SRP_TABLE_H;
    }
    *w = tw;
    *h = th;
}

/* a routine of the game run in place by a hook, without time; false: it did not finish and the
 * registers and the program counter are back as they were (the caller then lets the game run it) */
static bool run_orig(GBC *g, uint16_t addr)
{
    GBCState *s = &g->s;
    uint8_t a = s->a, f = s->f, b = s->b, c = s->c, d = s->d, e = s->e, h = s->h, l = s->l;
    uint16_t sp = s->sp, pc = s->pc;
    if (gbc_call_frozen(g, addr, true, 200000)) return true;
    s->a = a; s->f = f; s->b = b; s->c = c; s->d = d; s->e = e; s->h = h; s->l = l;
    s->sp = sp; s->pc = pc;
    return false;
}

static uint16_t caller(GBC *g) { return (uint16_t)(gbc_read(g, g->s.sp) | gbc_read(g, (uint16_t)(g->s.sp + 1)) << 8); }

/* $2332: the visibility test. On the table the whole table is its window; in observe mode (tools) the
 * game's own test runs and decides, and only the world position is noted */
static bool hk_visible(GBC *g, void *u)
{
    Srp *srp = (Srp *)u;
    GBCState *s = &g->s;
    if (!srp->table) return false;
    srp->calls++;
    srp->tsp = s->sp;
    srp->tret = caller(g);
    srp->played = srp->tret == 0x1F89;
    int x = s->b << 8 | s->c, y = s->d << 8 | s->e;
    int hx = s->h, hy = s->l;
    if (x >= 0x8000) x -= 0x10000;
    if (y >= 0x8000) y -= 0x10000;
    if (srp->observe) {
        if (!run_orig(g, 0x2332)) return false;
        srp->wvalid = !(s->f & 0x10);
        srp->wx = x;
        srp->wy = y;
        srp->sx = s->b;
        srp->sy = s->c;
        gbc_ret(g);
        return true;
    }
    if (x + hx < 0 || x - hx >= SRP_TABLE_W || y + hy < 0 || y - hy >= SRP_TABLE_H) {
        s->b = s->c = 0xF0;                      /* as the game's own: not visible */
        s->a = 0x40;
        s->f = (uint8_t)((s->f & 0x80) | 0x10);  /* SCF: carry set, N and H clear */
        srp->wvalid = false;
    } else {
        s->b = (uint8_t)x;
        s->c = (uint8_t)y;
        s->d = 0;
        s->e = (uint8_t)y;
        s->a = 0;
        s->f = 0x80;                             /* as XOR A leaves it */
        srp->wvalid = true;
        srp->wx = x;
        srp->wy = y;
        srp->sx = s->b;
        srp->sy = s->c;
    }
    gbc_ret(g);
    return true;
}

/* sprites the game has written in its list, into the runtime's: the test had put their object at sx, sy. own_x: x is the
 * screen's (its scroll is kept at $FFC3), and what is more than a screen and a half to the right is on its left */
static void take(Srp *srp, int start, int end, bool own_x)
{
    const uint8_t *w = srp->g->s.wram;
    int bx = srp->sx, by = srp->sy, scx = srp->g->s.hram[0xC3 - 0x80];
    for (int i = start / 4; i < end / 4 && i < 40 && srp->nspr < SRP_MAX_SPR; i++) {
        const uint8_t *o = &w[0x100 + i * 4];
        int dy = ((o[0] - by + 128) & 255) - 128;
        int dx = ((o[1] - bx + 128) & 255) - 128;
        SrpSprite *d = &srp->spr[srp->nspr++];
        d->y = (int16_t)(srp->wy + dy - 16);
        d->x = (int16_t)(own_x ? (o[1] >= 208 ? o[1] - 256 : o[1]) - 8 + scx : srp->wx + dx - 8);
        d->tile = o[2];
        d->attr = o[3];
    }
}

/* $1F5F: an animated object. $2091: about to write its sprites; $20D1: done */
static bool hk_object(GBC *g, void *u)
{
    (void)g;
    ((Srp *)u)->played = false;
    ((Srp *)u)->from = -1;
    return false;
}

/* hook: an object of the table is about to write its sprites: from here on in the list they are its own */
static bool hk_object_writes(GBC *g, void *u)
{
    Srp *srp = (Srp *)u;
    if (srp->table && srp->played && srp->wvalid) srp->from = g->s.wram[0xB71];
    return false;
}

/* Hook: it has: they are taken to our own list, longer than the console's 40, and leave the game's */
static bool hk_object_done(GBC *g, void *u)
{
    Srp *srp = (Srp *)u;
    uint8_t *w = g->s.wram;
    int from = srp->from, end = w[0xB71];
    if (srp->played) srp->wvalid = false;
    srp->played = false;
    srp->from = -1;
    if (from < 0 || end <= from || end > 0xA0) return false;
    take(srp, from, end, false);
    if (!srp->observe) {                         /* out of the game's list: the places are free again */
        memset(&w[0x100 + from], 0, (size_t)(end - from));
        w[0xB71] = (uint8_t)from;
    }
    return false;
}

/* $07A7: the game's list is complete */
static void close_list(Srp *srp)
{
    memcpy(srp->next, srp->spr, sizeof(SrpSprite) * (size_t)srp->nspr);
    srp->nnext = srp->nspr;
    srp->nspr = srp->open = 0;
    srp->closed = true;
}

/* hook: every object has been drawn: our list is complete */
static bool hk_list_done(GBC *g, void *u)
{
    (void)g;
    if (((Srp *)u)->table) close_list((Srp *)u);
    return false;
}

/* $2226: the writer of the sprites of an object. Its output (screen coordinates: the position the
 * test gave plus the offsets of the picture) is taken into the list of the runtime; the game's own
 * list is left as it was, except in observe mode, where it is the game's */
static bool hk_sprites(GBC *g, void *u)
{
    Srp *srp = (Srp *)u;
    GBCState *s = &g->s;
    int far = caller(g) - srp->tret;
    if (!srp->table || !srp->wvalid || srp->played || s->sp != srp->tsp || far <= 0 || far > 0x60) return false;     /* another object's test */
    srp->wvalid = false;
    uint8_t *w = s->wram;
    uint8_t saved_idx = w[0xB71];
    uint8_t saved_buf[0xA0];
    memcpy(saved_buf, &w[0x100], sizeof saved_buf);
    int start = srp->observe ? saved_idx : 0;
    w[0xB71] = (uint8_t)start;
    bool own_x = s->b != srp->sx;                /* a place across the screen worked out by the routine: see srp.h */
    if (!run_orig(g, 0x2226)) {
        memcpy(&w[0x100], saved_buf, sizeof saved_buf);
        w[0xB71] = saved_idx;
        return false;
    }
    take(srp, start, w[0xB71], own_x);
    if (!srp->observe) {
        memcpy(&w[0x100], saved_buf, sizeof saved_buf);
        w[0xB71] = saved_idx;
    }
    gbc_ret(g);
    return true;
}

/* Super Robot Pinball: the hooks on its routines */
void srp_init(Srp *srp, GBC *g)
{
    memset(srp, 0, sizeof *srp);
    srp->g = g;
    gbc_add_hook(g, -1, 0x2332, hk_visible, srp);
    gbc_add_hook(g, -1, 0x2226, hk_sprites, srp);
    gbc_add_hook(g, -1, 0x07A7, hk_list_done, srp);
    gbc_add_hook(g, -1, 0x1F5F, hk_object, srp);
    gbc_add_hook(g, -1, 0x2091, hk_object_writes, srp);
    gbc_add_hook(g, -1, 0x20D1, hk_object_done, srp);
    srp->from = -1;
}

/* The Game Boy games that need no patch of ours: Kirby and 'Gator, or the Little Mermaid */
void srp_init_plain(Srp *srp, GBC *g)
{
    memset(srp, 0, sizeof *srp);
    srp->g = g;
    srp->plain = true;
    if (kb_profile(g->rom, g->rom_size)) {
        srp->kirby = (Kirby *)malloc(sizeof(Kirby));
        if (srp->kirby) kirby_init(srp->kirby, g);
    }
    if (mer_is_rom(g->rom, g->rom_size)) {
        srp->mer = (Mermaid *)malloc(sizeof(Mermaid));
        if (srp->mer) mer_init(srp->mer, g);
    }
}

/* All of it freed */
void srp_free(Srp *srp)
{
    if (!srp) return;
    free(srp->work);
    srp->work = NULL;
    if (srp->kirby) kirby_free(srp->kirby);
    free(srp->kirby);
    srp->kirby = NULL;
    if (srp->mer) mer_free(srp->mer);
    free(srp->mer);
    srp->mer = NULL;
}

/* A frame of whichever of these games it is; then whether its screen is a table */
void srp_run_frame(Srp *srp)
{
    GBC *g = srp->g;
    if (srp->plain) {
        if (srp->kirby) {
            kirby_run_frame(srp->kirby);
            srp->table = srp->kirby->table;
            srp->field = srp->kirby->field;
        } else if (srp->mer) {
            mer_start(srp->mer);
            gbc_run_frame(g);
            mer_frame(srp->mer);
            srp->table = srp->field = srp->mer->table;      /* on its table: the pinball controls (the d-pad and A) */
        } else gbc_run_frame(g);
        return;
    }
    srp->calls = 0;
    srp->closed = false;
    for (int b = 0; b < 2; b++) memcpy(srp->map[b], &g->s.wram[(2 + b) << 12], sizeof srp->map[b]);
    gbc_run_frame(g);
    memcpy(srp->bgpal_hist[1], srp->bgpal_hist[0], 64);            /* this frame's end, newest first */
    memcpy(srp->bgpal_hist[0], g->s.page[0].bgpal, 64);
    if (srp->hist_n < 2) srp->hist_n++;
    if (srp->table) {                            /* (3.12: also when it draws none for a while: a battle's fade in had no robot) */
        memcpy(srp->last, srp->pend, sizeof(SrpSprite) * (size_t)srp->npend);
        srp->nlast = srp->npend;
    }
    if (srp->nspr && ++srp->open > 4) close_list(srp);             /* (never seen: a list left open) */
    if (srp->table && srp->closed) {
        memcpy(srp->pend, srp->next, sizeof(SrpSprite) * (size_t)srp->nnext);
        srp->npend = srp->nnext;
    }
    bool t = srp_on_table(g);
    if (g->s.io[0x40] & 0x80) {
        /* on at once, off after a few frames that do not match (the rows are streamed in as the screen scrolls) */
        srp->miss = t ? 0 : srp->miss + 1;
        if (t != srp->table && (t || srp->miss >= 3)) {
            srp->nlast = srp->npend = srp->nspr = srp->open = 0;
            srp->wvalid = false;
            srp->table = t;
        }
    }
}

/* the table is drawn in windows of 144 lines (a screen's worth), each through the renderer of the
 * core on the scratch page: the map rows of the window are copied to its video map, the sprites
 * that touch it to its OAM */
void srp_render_table(GBC *g, uint32_t *out, int stride, const SrpSprite *spr, int nspr)
{
    GBCState *s = &g->s;
    GBCPage *src = &s->page[0], *dst = &s->page[1];
    uint8_t io40 = s->io[0x40], io42 = s->io[0x42], io43 = s->io[0x43];
    int wins[3] = { 0, 144, SRP_TABLE_H - 144 };

    /* tiles and palettes of the game; the maps and the OAM are ours */
    memcpy(dst->vram[0], src->vram[0], 0x1800);
    memcpy(dst->vram[1], src->vram[1], 0x1800);
    {   /* The English patch's ROM has no tile under the pivot ring of the resting flippers (tile $1D of the sprite
         * tiles is blank where the original has the lower rim of the ring and the start of the green stripe, which
         * left a gap between them). It is drawn again from the edges of its neighbours: the ring's tile above it
         * ($1C, recognised by its pixels) and the blade tile next to it ($1F). Only when the tile is blank. */
        static const uint8_t ring[16] = { 0x00, 0x00, 0x3E, 0x3E, 0x5F, 0x61, 0xBF, 0xD8, 0xB7, 0xEC, 0xA7, 0xFC, 0x9F, 0xF8, 0x83, 0xFC };
        static const uint8_t lower[16] = { 0x40, 0x7F, 0x20, 0x3F, 0x10, 0x1F, 0x0F, 0x0F, 0, 0, 0, 0, 0, 0, 0, 0 };
        uint8_t *t = dst->vram[0];
        static const uint8_t zero[16] = { 0 };
        if (!memcmp(&t[0x1C0], ring, 16) && !memcmp(&t[0x1D0], zero, 16)) memcpy(&t[0x1D0], lower, 16);
    }
    memcpy(dst->bgpal, src->bgpal, sizeof dst->bgpal);
    memcpy(dst->obpal, src->obpal, sizeof dst->obpal);

    /* BG and sprites on, window off, the map at $9800, the game's tile data and sprite size */
    s->io[0x40] = (uint8_t)((io40 | 0x83) & ~0x28);
    s->io[0x43] = 0;

    for (int w = 0; w < 3; w++) {
        int y0 = wins[w];
        int r0 = y0 >> 3;
        if (r0 > SRP_MAP_ROWS - 32) r0 = SRP_MAP_ROWS - 32;
        for (int r = 0; r < 32; r++) {
            memcpy(&dst->vram[0][0x1800 + r * 32], &s->wram[(2 << 12) + (r0 + r) * 32], 32);
            memcpy(&dst->vram[1][0x1800 + r * 32], &s->wram[(3 << 12) + (r0 + r) * 32], 32);
        }
        int h = (s->io[0x40] & 4) ? 16 : 8;
        memset(dst->oam, 0, sizeof dst->oam);
        int k = 0;
        for (int i = 0; i < nspr && k < 40; i++) {
            int sy = spr[i].y - y0, sx = spr[i].x;
            if (sy + h <= 0 || sy >= 144 || sx + 8 <= 0 || sx >= SRP_TABLE_W) continue;
            uint8_t *o = &dst->oam[k++ * 4];
            o[0] = (uint8_t)(sy + 16);
            o[1] = (uint8_t)(sx + 8);
            o[2] = spr[i].tile;
            o[3] = spr[i].attr;
        }
        s->io[0x42] = (uint8_t)(y0 - r0 * 8);
        for (int ly = 0; ly < 144; ly++) {
            int row = y0 + ly;
            if (row >= SRP_TABLE_H || (w == 1 && row >= wins[2]) ) continue;
            gbc_render_band_line(g, 1, ly, &out[(size_t)row * stride], SRP_TABLE_W, 0, 0);
        }
    }
    s->io[0x40] = io40;
    s->io[0x42] = io42;
    s->io[0x43] = io43;
}

/* Super Robot Pinball, by its title and by the two routines the hooks are put on */
bool srp_rom_ok(const uint8_t *rom, size_t size)
{
    static const uint8_t test[12] = { 0xE0, 0x96, 0xE5, 0xD5, 0x21, 0x0F, 0xC5, 0x79, 0x96, 0x5F, 0x23, 0x78 };
    static const uint8_t writer[12] = { 0x5F, 0xF0, 0xF8, 0xF5, 0x7A, 0xE0, 0xF8, 0xEA, 0x00, 0x20, 0xAF, 0xE0 };
    return size >= 0x200000 && !memcmp(rom + 0x134, "S.PINBALL", 9) && !memcmp(rom + 0x13F, "BSUJ", 4) &&
           !memcmp(rom + 0x2332, test, sizeof test) && !memcmp(rom + 0x2226, writer, sizeof writer);
}

/* Kirby, 'Gator or the Little Mermaid, by the title in the header. 'Gator's is only PINBALL: its size counts too */
int srp_plain_game(const uint8_t *rom, size_t size)
{
    if (size < 0x8000 || size > 0x400000) return SRP_PLAIN_NONE;
    if (!memcmp(rom + 0x134, "PNBALFRENZY", 11)) return SRP_PLAIN_MERMAID;
    if (!memcmp(rom + 0x134, "KIRBY'S PINBALL", 15)) return SRP_PLAIN_KIRBY;
    if (!memcmp(rom + 0x134, "GATOR GOLD", 10)) return SRP_PLAIN_GATOR;       /* Revenge of the 'Gator Gold (colour patch) */
    static const uint8_t zeros[9] = { 0 };
    if (!memcmp(rom + 0x134, "PINBALL", 7) && !memcmp(rom + 0x13B, zeros, 8) && size <= 0x40000) return SRP_PLAIN_GATOR;
    return SRP_PLAIN_NONE;
}

static int darkness(uint32_t c) { return 255 - (int)((2 * (c >> 16 & 255) + 5 * (c >> 8 & 255) + (c & 255)) / 8); }

/* the console's screen one colour, or as good as (the last step of a fade) */
static bool blank_screen(const GBC *g)
{
    int c = darkness(g->fb[72][80]), other = 0;
    for (int y = 0; y < 144; y += 3) for (int x = 0; x < 160; x += 3) other += abs(darkness(g->fb[y][x]) - c) > 36;
    return other < 12;
}

/* most of the background's colours changed from one frame to the next: a fade */
static bool palette_moves(const uint8_t *a, const uint8_t *b)
{
    int n = 0;
    for (int i = 0; i < 64; i += 2) n += a[i] != b[i] || a[i + 1] != b[i + 1];
    return n >= 14;
}

/* The time left (tiles $22-$34 the digits, $36 the colon) and the enemy's strength under it, which the game keeps in the
 * corner of its screen: on the table they would run up and down with the camera. 3.4: in the status bar, beside it, which is
 * always in view, and stands still. */
typedef struct { int d[3]; bool bar; uint32_t gauge[32]; } SrpClock;

static bool is_clock(int x, int y) { return x >= 128 && x < 160 && (y == 10 || y == 26); }

/* The clock of a battle, which the game writes with sprites on the table's right side: its digits */
static bool read_clock(const GBC *g, SrpClock *c)
{
    const GBCPage *p = &g->s.page[0];
    const uint8_t *at[2][4] = { { 0 } };
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &p->oam[i * 4];
        int x = o[1] - 8, y = o[0] - 16;
        if (is_clock(x, y) && !(x & 7)) at[y == 26][(x - 128) / 8] = o;
    }
    for (int i = 0; i < 4; i++) if (!at[0][i] || at[0][i][2] < 0x22 || at[0][i][2] > 0x36 || (at[0][i][2] & 1)) return false;
    if (at[0][1][2] != 0x36) return false;
    c->d[0] = (at[0][0][2] - 0x22) / 2;
    c->d[1] = (at[0][2][2] - 0x22) / 2;
    c->d[2] = (at[0][3][2] - 0x22) / 2;
    if (c->d[0] > 9 || c->d[1] > 9 || c->d[2] > 9) return false;
    c->bar = at[1][0] && at[1][1] && at[1][2] && at[1][3];
    for (int x = 0; c->bar && x < 32; x++) {                  /* the line through the middle of the bar */
        const uint8_t *o = at[1][x / 8];
        const uint8_t *t = &p->vram[o[3] >> 3 & 1][(o[2] & 0xFE) * 16 + 6 * 2];
        int bit = o[3] & 0x20 ? x & 7 : 7 - (x & 7), v = (t[0] >> bit & 1) | (t[1] >> bit & 1) << 1;
        const uint8_t *pal = &p->obpal[(o[3] & 7) * 8 + v * 2];
        int rgb = pal[0] | pal[1] << 8, r5 = rgb & 31, g5 = rgb >> 5 & 31, b5 = rgb >> 10 & 31;
        c->gauge[x] = v ? (uint32_t)((r5 << 3 | r5 >> 2) << 16 | (g5 << 3 | g5 >> 2) << 8 | (b5 << 3 | b5 >> 2)) : 0;
    }
    return true;
}

/* The clock written again in the status bar, so that it does not hide the table */
static void draw_clock(uint32_t *pic, int tw, int y0, const SrpClock *c)
{
    static const uint8_t font[10][7] = {                      /* 5 x 7 */
        { 14, 27, 27, 27, 27, 27, 14 }, { 6, 14, 6, 6, 6, 6, 15 }, { 14, 27, 3, 6, 12, 24, 31 }, { 14, 27, 3, 14, 3, 27, 14 },
        { 3, 7, 11, 27, 31, 3, 3 }, { 31, 24, 30, 3, 3, 27, 14 }, { 14, 24, 30, 27, 27, 27, 14 }, { 31, 3, 6, 6, 12, 12, 12 },
        { 14, 27, 27, 14, 27, 27, 14 }, { 14, 27, 27, 27, 15, 3, 14 } };
    static const int at[3] = { 0, 9, 15 };
    uint32_t back = pic[(size_t)(y0 + 1) * SRP_TABLE_W + tw - 1], ink = darkness(back) > 128 ? 0xFFFFFF : 0;
    uint32_t *q = &pic[(size_t)(y0 + 1) * SRP_TABLE_W + tw - 22];
    for (int k = 0; k < 3; k++)
        for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) if (font[c->d[k]][y] >> (4 - x) & 1) q[y * SRP_TABLE_W + at[k] + x] = ink;
    q[2 * SRP_TABLE_W + 7] = q[5 * SRP_TABLE_W + 7] = q[2 * SRP_TABLE_W + 6] = q[5 * SRP_TABLE_W + 6] = ink;
    if (!c->bar) return;
    q = &pic[(size_t)(y0 + 2) * SRP_TABLE_W + 1];
    for (int y = 0; y < 5; y++) for (int x = 0; x < 22; x++) q[y * SRP_TABLE_W + x] = y == 0 || y == 4 || x == 0 || x == 21 ? ink : c->gauge[2 + (x - 1) * 28 / 20];
}

#define SRP_OTHER 55           /* per cent */
#define SRP_HOLD  60           /* frames */
#ifndef SRP_TRACE
#define SRP_TRACE(far, all, fade) ((void)0)
#endif

/* The picture: the table drawn from the game's map, its objects, then the status bar */
void srp_compose(Srp *srp, uint32_t *dst, int stride, int *w, int *h)
{
    GBC *g = srp->g;
    if (srp->kirby) { kirby_compose(srp->kirby, dst, stride, w, h); return; }
    if (srp->mer) { mer_compose(srp->mer, dst, stride, w, h); return; }
    if (!srp->table) {                                   /* the game's own screen */
        *w = g->s.fw ? g->s.fw : 160;
        *h = g->s.fh ? g->s.fh : 144;
        for (int y = 0; y < *h; y++) memcpy(&dst[(size_t)y * stride], g->fb[y], (size_t)*w * sizeof(uint32_t));
        return;
    }
    SrpClock clock;
    bool clock_on = false;
    uint32_t *pic = srp->work;                           /* made here, shown once it is known to be right */
    if (!pic) pic = srp->work = (uint32_t *)malloc(sizeof(uint32_t) * SRP_TABLE_W * (SRP_TABLE_H + SRP_HUD_H));
    if (!pic) return;
    int tw, th;
    srp_board_size(g, &tw, &th);
    bool blank = blank_screen(g);
    {   /* (Up to 3.11 with the palettes of two frames before: it was the map that was a frame early, see below.) */
        /* 3.4: what is left in the game's own list was written without the visibility test: the finishing move of a battle
         * (the player's robot, its shots, the explosion, the name and the points) and other scenes made for the screen
         * where the camera stands. It was missing from the table. (Not the lines of the status bar, taken as they are.) */
        SrpSprite all_spr[SRP_MAX_SPR + 40];
        int vx, vy, n = 0, tall = g->s.io[0x40] & 4 ? 16 : 8;
        srp_viewport(g, &vx, &vy);
        SrpSprite own[40];
        int nown = srp_visible_sprites(g, own, 40);
        clock_on = read_clock(g, &clock);
        for (int i = 0; i < nown; i++) {
            if (own[i].y - vy + tall <= SRP_HUD_H) continue;
            if (clock_on && is_clock(own[i].x - vx, own[i].y - vy)) continue;
            all_spr[n++] = own[i];
        }
        memcpy(&all_spr[n], srp->last, sizeof(SrpSprite) * (size_t)srp->nlast);
        n += srp->nlast;
        /* 3.12: what changes in the table's map comes to the screen with its patterns, a frame later: until then it is the map
         * of the frame before (an enemy that changed its pose was in pieces for a frame) */
        uint8_t now[2][50 * 32];
        for (int b = 0; b < 2; b++) {
            memcpy(now[b], &g->s.wram[(2 + b) << 12], sizeof now[b]);
            memcpy(&g->s.wram[(2 + b) << 12], srp->map[b], sizeof now[b]);
        }
        srp_render_table(g, pic, SRP_TABLE_W, all_spr, n);
        for (int b = 0; b < 2; b++) memcpy(&g->s.wram[(2 + b) << 12], now[b], sizeof now[b]);
    }
    if (blank && *w > 0 && *h > 0) {
        /* 3.4: the console's screen blank between two others: all of the picture. 3.12: if the table drawn is not as plain (the
         * lowest point of a battle's red lights is nearly so, and the table is there) */
        uint32_t c = g->fb[72][80];
        int dark = darkness(c), other = 0, all_px = 0;
        for (int y = 0; y < th; y += 3) for (int x = 0; x < tw; x += 3, all_px++) other += abs(darkness(pic[(size_t)y * SRP_TABLE_W + x]) - dark) > 44;
        if (other * 50 > all_px || !(g->s.io[0x40] & 0x80)) {
            for (int y = 0; y < *h; y++) for (int x = 0; x < *w; x++) dst[(size_t)y * stride + x] = c;
            srp->held = 0;
            return;
        }
    }
    /* The game also draws over the table with changes of the scroll in the middle of the screen (the slot's
     * reels, the fades): a line of the real screen that is not the table's (many more pixels differ than
     * the sprites explain) goes into the picture as it is, at its place on the table. */
    int tx, ty;
    srp_viewport(g, &tx, &ty);
    long far = 0, all = 0;                               /* 3.4: how far the console's screen is from the picture there, of all they draw on white */
    for (int y = SRP_HUD_H; y < 144; y++) {
        int row = ty + y;
        if (row < 0 || row >= th) continue;
        const uint32_t *t = &pic[(size_t)row * SRP_TABLE_W + tx];
        for (int x = 0; x < 160 && tx + x < tw; x += 2) {
            int a = darkness(t[x]), b = darkness(g->fb[y][x]);
            far += abs(a - b);
            all += a > b ? a : b;
        }
    }
    bool fade = srp->hist_n > 1 && palette_moves(srp->bgpal_hist[1], srp->bgpal_hist[0]);
    SRP_TRACE(far, all, fade);
    if (!blank && all > 0 && far * 100 > all * SRP_OTHER && srp->held < SRP_HOLD && *w > 0) {
        /* the table's map with the pictures of another screen (they are loaded one after the other, while the console shows
         * something else): the last picture stays */
        srp->held++;
        return;
    }
    srp->held = 0;
    /* (in a fade the whole table is one step from the screen: a brighter box). 3.4: every line from the first to the last of
     * them: the slot's panel sliding in had holes, its lines that differ little */
    int l0 = 144, l1 = -1, c0 = 160, c1 = -1, n = tx + 160 <= tw ? 160 : tw - tx;
    uint8_t obj[144][160];                               /* 3.12: where the runtime's sprites are: the console's screen is without them */
    memset(obj, 0, sizeof obj);
    for (int i = 0; i < srp->nlast; i++)
        for (int y = 0, h = g->s.io[0x40] & 4 ? 16 : 8; y < h; y++)
            for (int x = 0; x < 8; x++) {
                int sx = srp->last[i].x + x - tx, sy = srp->last[i].y + y - ty;
                if (sx >= 0 && sx < 160 && sy >= 0 && sy < 144) obj[sy][sx] = 1;
            }
    if (clock_on) for (int y = 0; y < 42; y++) memset(&obj[y][128], 1, 32);            /* (the time and the bar are not shown there) */
    for (int y = SRP_HUD_H; y < 144 && !fade; y++) {
        int row = ty + y, diff = 0, a = 160, b = -1;
        if (row < 0 || row >= th) continue;
        const uint32_t *t = &pic[(size_t)row * SRP_TABLE_W + tx];
        for (int x = 0; x < n; x++)
            if (!obj[y][x] && ((t[x] ^ g->fb[y][x]) & 0xFFFFFF)) { diff++; if (a > x) a = x; b = x; }
        if (diff <= SRP_PATCH_PIXELS) continue;
        if (l0 > y) l0 = y;
        l1 = y;
        if (c0 > a) c0 = a;
        if (c1 < b) c1 = b;
    }
    if (clock_on && l0 < 42 && c1 > 127) c1 = 127;
    for (int y = l0; y <= l1; y++)
        if (ty + y >= 0 && ty + y < th && c1 >= c0)
            memcpy(&pic[(size_t)(ty + y) * SRP_TABLE_W + tx + c0], &g->fb[y][c0], (size_t)(c1 - c0 + 1) * sizeof(uint32_t));
    int x0 = (tw - 160) / 2;
    for (int y = 0; y < SRP_HUD_H; y++) {
        uint32_t *row = &pic[(size_t)(th + y) * SRP_TABLE_W];
        for (int x = 0; x < tw; x++) row[x] = x < tw / 2 ? g->fb[y][0] : g->fb[y][159];    /* black; white in a fade to white */
        memcpy(row + x0, g->fb[y], 160 * sizeof(uint32_t));
    }
    if (clock_on && tw >= 160 + 2 * 24) draw_clock(pic, tw, th, &clock);
    for (int y = 0; y < th + SRP_HUD_H; y++) memcpy(&dst[(size_t)y * stride], &pic[(size_t)y * SRP_TABLE_W], (size_t)tw * sizeof(uint32_t));
    *w = tw;
    *h = th + SRP_HUD_H;
}
