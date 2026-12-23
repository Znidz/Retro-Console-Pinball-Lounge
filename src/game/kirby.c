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

#define W_SCREEN  0x02ED      /* $C2ED (work RAM offset): the screen */
#define W_MUSIC   0x1E11      /* $DE11 */
#define W_BALL_Y  0x047D      /* $C47D */
#define W_BALL_VY 0x0480      /* $C480-$C481 */
#define H_BALL_Y  0x0D        /* $FF8D */
#define H_BALL_VY 0x10        /* $FF90-$FF91 */

static bool table_screen(int id) { return id == 0 || id == 1 || id == 12; }

/* flippers on the game's own screens too: the hub (108), the bosses (102 to 127), the Warp Star's room (101) */
static bool flippers_screen(uint8_t music) { return music >= 101 && music <= 127; }

static const KbProfile PROFILES[2] = {
    { KB_KIRBY, 0x4D, 2, 6, 144, 424, true,  { 0, 49, 49, 49 } },
    { KB_GATOR, 0x4E, 0, 6, 0,   568, false, { 49, 49, 41, 41 } },
};

bool kirby_rom_ok(const uint8_t *rom, size_t size)
{
    return size >= 0x40000 && !memcmp(rom + 0x134, "KIRBY'S PINBALL", 15);
}

const KbProfile *kb_profile(const uint8_t *rom, size_t size)
{
    static const uint8_t zeros[8] = { 0 };
    if (kirby_rom_ok(rom, size)) return &PROFILES[KB_KIRBY];
    if (size >= 0x8000 && size <= 0x40000 && (!memcmp(rom + 0x134, "GATOR GOLD", 10) ||
        (!memcmp(rom + 0x134, "PINBALL", 7) && !memcmp(rom + 0x13B, zeros, 8)))) return &PROFILES[KB_GATOR];
    return NULL;
}

void kirby_init(Kirby *k, GBC *g)
{
    memset(k, 0, sizeof *k);
    k->g = g;
    k->p = kb_profile(g->rom, g->rom_size);
    if (!k->p) k->p = &PROFILES[KB_KIRBY];
    k->h = k->p->play + KB_BAR;
    k->id = k->canvas_scr = -1;
}

/* the screen shows the table (a stop or between two) */
static bool on_table(const Kirby *k)
{
    const GBC *g = k->g;
    if (k->p->id == KB_GATOR) return g->s.hram[0x57] == 0 && g->s.hram[k->p->stop_h] <= k->p->stop_hi;
    return table_screen(k->id < 0 ? g->s.wram[W_SCREEN] : k->id);
}

/* off the table (the score between balls, a bonus screen): the floors seen are kept, for a return to the same table */
static void leave_table(Kirby *k)
{
    k->table = false;
    k->refresh = false;
    k->settle = 0;
    k->retry = 0;
    k->rides = 0;
}

void kirby_reset(Kirby *k)
{
    memset(k->have, 0, sizeof k->have);
    memset(k->clean, 0, sizeof k->clean);
    k->canvas_scr = -1;
    k->id = -1;
    k->on = 8;                                          /* no wait: the screen may stay on */
    k->nobj = 0;
    memset(k->age, 0, sizeof k->age);
    k->refresh = false;
    k->table = false;
    k->settle = 0;
    k->retry = 0;
    k->rides = 0;
}

/* the world row of the view's top when the screen shows a table at one of its stops, else -1 */
static int view_top(const Kirby *k)
{
    const GBC *g = k->g;
    if (!(g->s.io[0x40] & 0x80) || !on_table(k)) return -1;
    int stop = g->s.hram[k->p->stop_h];
    if (stop < k->p->stop_lo || stop > k->p->stop_hi) return -1;
    int want = 72 * stop, scy = g->s.io[0x42], best = -1;
    for (int n = 0; n < 3; n++) {
        int v = scy + 256 * n;
        if (best < 0 || abs(v - want) < abs(best - want)) best = v;
    }
    return abs(best - want) <= 4 ? best : -1;
}

/* the rows of table in the view: without the score bar's at the stops of whole floors */
static int view_rows(int vt) { return ((vt + 36) / 72) % 2 ? 144 : 136; }

/* a sprite's pixels (8 x 16: the game's mode), KB_NONE where it is clear; its height */
static int sprite_pixels(const GBC *g, uint8_t tile, uint8_t attr, uint32_t px[16][8])
{
    const GBCPage *pg = &g->s.page[0];
    int bank = g->dmg ? 0 : (attr >> 3) & 1, pal = g->dmg ? (attr >> 4) & 1 : attr & 7;
    int h = (g->s.io[0x40] & 0x04) ? 16 : 8;
    if (h == 16) tile &= 0xFE;
    for (int r = 0; r < h; r++) {
        int row = (attr & 0x40) ? h - 1 - r : r;
        const uint8_t *td = &pg->vram[bank][tile * 16 + row * 2];
        for (int c = 0; c < 8; c++) {
            int bit = (attr & 0x20) ? c : 7 - c;
            int ci = ((td[0] >> bit) & 1) | (((td[1] >> bit) & 1) << 1);
            const uint8_t *p = &pg->obpal[pal * 8 + ci * 2];
            uint16_t v = (uint16_t)(p[0] | p[1] << 8);
            int rr = v & 31, gg = (v >> 5) & 31, bb = (v >> 10) & 31;
            px[r][c] = !ci ? KB_NONE : ((uint32_t)((rr * 255 + 15) / 31) << 16) | ((uint32_t)((gg * 255 + 15) / 31) << 8) |
                                       (uint32_t)((bb * 255 + 15) / 31);
        }
    }
    return h;
}

/* a flipper's sprite: tiles 04-15, nothing else's */
static bool is_flipper(const uint8_t *o) { return o[2] >= 0x04 && o[2] <= 0x15; }

/* a sprite that is not kept out of the view: the ball (tiles 00-02, Kirby's also 20, 22, 28); in Kirby's the points won (the digits
 * 16-1E, 3A-3E, "00" 34) and the little stars (FE) */
static bool passing(const KbProfile *p, uint8_t tile)
{
    tile &= 0xFE;
    if (tile <= 0x02) return true;
    return p->id == KB_KIRBY && ((tile >= 0x16 && tile <= 0x22) || tile == 0x28 || tile == 0x34 || (tile >= 0x3A && tile <= 0x3E) || tile == 0xFE);
}

/* 3.3: the objects of the view kept for when the camera is elsewhere: the ones seen before in these rows replaced by the
 * ones there now. min_age: only those there for that many frames (not what shows for a moment) */
static void keep_objects(Kirby *k, int vt, int min_age)
{
    const GBC *g = k->g;
    int n = 0, rows = view_rows(vt);
    for (int i = 0; i < k->nobj; i++)                      /* out of these rows: kept */
        if (k->obj[i].wy + k->obj[i].h <= vt || k->obj[i].wy >= vt + rows) k->obj[n++] = k->obj[i];
    k->nobj = n;
    if (!(g->s.io[0x40] & 0x02)) return;
    for (int i = 39; i >= 0 && k->nobj < KB_MAX_OBJ; i--) {
        const uint8_t *o = &g->s.page[0].oam[i * 4];
        if (o[0] == 0 || o[0] >= 160 || o[1] == 0 || o[1] >= 168 || k->age[i] < min_age) continue;
        if (is_flipper(o) || passing(k->p, o[2])) continue;
        KbObj *b = &k->obj[k->nobj++];
        b->x = (int16_t)(o[1] - 8);
        b->wy = (int16_t)(vt + o[0] - 16);
        b->h = (uint8_t)sprite_pixels(g, o[2], o[3], b->px);
    }
}

/* how long each sprite has been there: one of the frame before within a few pixels of it on the table (its tile can change,
 * the view can have moved), or one kept from the last time these rows were seen */
#define OBJ_AGE 60
static void age_objects(Kirby *k, int vt)
{
    int dv = vt - k->oam_vt;
    const uint8_t *oam = k->g->s.page[0].oam;
    uint8_t age[40];
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &oam[i * 4];
        age[i] = 0;
        if (o[0] == 0 || o[0] >= 160) continue;
        for (int j = 0; j < 40; j++) {
            const uint8_t *q = &k->oam[j * 4];
            if (q[0] && abs(q[0] - o[0] - dv) <= 3 && abs(q[1] - o[1]) <= 3 && k->age[j] >= age[i]) age[i] = k->age[j] < 255 ? k->age[j] + 1 : 255;
        }
        if (!dv || age[i] >= OBJ_AGE) continue;
        for (int j = 0; j < k->nobj; j++)
            if (abs(k->obj[j].x - (o[1] - 8)) <= 12 && abs(k->obj[j].wy - (vt + o[0] - 16)) <= 12) age[i] = OBJ_AGE;
    }
    k->oam_vt = vt;
    memcpy(k->age, age, sizeof age);
    memcpy(k->oam, oam, sizeof k->oam);
}

/* the background of the view (without the score bar) into the canvas */
#define KB_CORNER_W 24                                  /* the balls left (see capture) */
#define KB_CORNER_H 8

static void capture(Kirby *k, int vt)
{
    GBC *g = k->g;
    uint8_t lcdc = g->s.io[0x40];
    g->s.io[0x40] = (uint8_t)(lcdc & ~0x22);           /* no sprites, no window */
    /* The game writes the balls left into the background, in the top left corner of the view: kept there, it would be
     * copied at the top of every floor. That corner is taken from another view of those rows when there was one. */
    for (int ly = 0, n = view_rows(vt); ly < n; ly++) {
        int row = vt + ly - k->p->top;
        if (row < 0 || row >= k->p->play) continue;
        if (ly < KB_CORNER_H && k->clean[row]) {
            uint32_t line[KB_W];
            gbc_render_band_line(g, 0, ly, line, KB_W, 0, 0);
            memcpy(&k->canvas[row][KB_CORNER_W], &line[KB_CORNER_W], (KB_W - KB_CORNER_W) * sizeof(uint32_t));
            continue;
        }
        gbc_render_band_line(g, 0, ly, k->canvas[row], KB_W, 0, 0);
        if (ly >= KB_CORNER_H) k->clean[row] = true;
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
    if (!k->tmp_fb) k->tmp_fb = (uint32_t *)malloc(sizeof g->fb);
    if (!k->tmp || !k->tmp_fb) return;
    gbc_state_save(g, k->tmp);
    memcpy(k->tmp_fb, g->fb, sizeof g->fb);              /* else the ride's last picture showed for a frame (up to 3.2) */
    int phase = 0, prev = -1, still = 0;               /* 0: down to the bottom floor, 1: up */
    const KbProfile *p = k->p;
    for (int f = 0; f < 700; f++) {
        int stop = g->s.hram[p->stop_h];
        uint8_t y = 60, vhi = 0;                        /* held in the middle of the view */
        if (phase == 0 && stop < p->stop_hi) y = 140;   /* just under the view: the camera goes down */
        else if (phase == 1 && stop > p->stop_lo && k->have[stop]) { y = 2; vhi = 0xFF; }   /* just over it, going up */
        g->s.hram[H_BALL_Y] = y;
        g->s.hram[H_BALL_VY] = 0;
        g->s.hram[H_BALL_VY + 1] = vhi;
        if (p->wram_ball) {
            g->s.wram[W_BALL_Y] = y;
            g->s.wram[W_BALL_VY] = 0;
            g->s.wram[W_BALL_VY + 1] = vhi;
        }
        gbc_set_buttons(g, 0);
        gbc_run_frame(g);
        int vt = view_top(k);
        still = vt >= 0 && vt == prev ? still + 1 : 0;
        prev = vt;
        if (still >= 2 && g->s.hram[p->stop_h] == (vt + 36) / 72 && !k->have[(vt + 36) / 72]) {
            capture(k, vt);
            keep_objects(k, vt, 0);
            if (!k->table && view_rows(vt) == 136) for (int y = 0; y < KB_BAR; y++) memcpy(k->bar[y], g->fb[136 + y], sizeof k->bar[y]);
            if (phase == 0 && g->s.hram[p->stop_h] == p->stop_hi) phase = 1;
        }
        if (phase == 0 && g->s.hram[p->stop_h] == p->stop_hi && k->have[p->stop_hi]) phase = 1;
        bool all = true;
        for (int s = p->stop_lo; s <= p->stop_hi; s++) all = all && k->have[s];
        if (all) break;
        if ((g->s.io[0x40] & 0x80) && (!on_table(k) || (k->p->id == KB_KIRBY && g->s.wram[W_SCREEN] != k->id))) break;   /* out of the table */
    }
    KDBG("  ride end: stop %d screen %d lcdc %02x\n", g->s.hram[k->p->stop_h], k->id, g->s.io[0x40]);
    gbc_state_load(g, k->tmp, sizeof(GBCState));
    memcpy(g->fb, k->tmp_fb, sizeof g->fb);
}

static bool all_floors(const Kirby *k)
{
    for (int s = k->p->stop_lo; s <= k->p->stop_hi; s++) if (!k->have[s]) return false;
    return true;
}

void kirby_run_frame(Kirby *k)
{
    GBC *g = k->g;
    gbc_run_frame(g);
    k->lcd_was_off = !(g->s.io[0x40] & 0x80);
    if (k->lcd_was_off) {                               /* moving between stops, another screen to come: the last picture stays */
        k->on = 0;
        return;
    }
    if (++k->on == 1) {
        k->id = g->s.wram[W_SCREEN];
        /* the first picture after the screen comes on still has the sprites of the view before (the game copies its list
         * after it): flippers and enemies in the wrong places for a frame (up to 3.2). Not shown */
        return;
    }
    if (k->on > 1000) k->on = 1000;
    bool tab = on_table(k);
    if (!tab && (k->table || k->settle)) leave_table(k);   /* another screen */
    int stop = g->s.hram[k->p->stop_h];                 /* Gator's bonus stages: stops 7 to 15 (8: the first) */
    k->field = tab || (k->p->id == KB_KIRBY ? flippers_screen(g->s.wram[W_MUSIC]) : g->s.hram[0x57] == 0 && stop > k->p->stop_hi && stop < 16);
    int vt = view_top(k);
    if (vt < 0) {
        if (tab) k->settle = 0;
        return;
    }
    k->vt = vt;
    int id = k->p->id == KB_KIRBY ? k->id : 0;
    if (!k->table) {
        if (k->canvas_scr == id && all_floors(k)) { k->table = true; k->refresh = true; }   /* back to the same table */
        else if (k->canvas_scr != id) {                                         /* another one: nothing kept */
            memset(k->have, 0, sizeof k->have);
            memset(k->clean, 0, sizeof k->clean);
            k->nobj = 0;
        }
    }
    k->canvas_scr = id;
    age_objects(k, vt);
    if (++k->settle < 8 && !k->table) return;
    if (k->refresh && k->settle >= 60) {               /* the floors kept, taken again (the shown ones stay meanwhile) */
        k->refresh = false;
        memset(k->have, 0, sizeof k->have);
        ride(k);
        for (int s = k->p->stop_lo; s <= k->p->stop_hi; s++) k->have[s] = true;
    }
    if (k->retry > 0) k->retry--;
    if (!k->table && k->retry == 0 && k->rides < 20) {  /* the floors not seen yet */
        ride(k);
        k->rides++;
        if (all_floors(k)) k->table = true;
        else k->retry = 30;
        KDBG("kirby ride %d: table %d stops %d%d%d%d%d%d%d\n", k->rides, id, k->have[0], k->have[1], k->have[2], k->have[3], k->have[4], k->have[5], k->have[6]);
    }
    capture(k, vt);
    keep_objects(k, vt, OBJ_AGE);
}

/* pixels of a sprite at x, y of the picture, but in its rows live0 to live1 (the view: the game's own picture) */
static void draw_pixels(uint32_t *dst, int stride, int hmax, int x, int y, int h, uint32_t px[16][8], int live0, int live1)
{
    for (int r = 0; r < h; r++) {
        int yy = y + r;
        if (yy < 0 || yy >= hmax || (yy >= live0 && yy < live1)) continue;
        for (int c = 0; c < 8; c++)
            if (x + c >= 0 && x + c < KB_W && px[r][c] != KB_NONE) dst[(size_t)yy * stride + x + c] = px[r][c];
    }
}

/* 3.3: the flippers of every floor, but in the rows of the view (the game's own). Each is three sprites from its column on:
 * tiles 04 06 08 at rest, 0A 0C 0E, 10 12 14 up, the right one turned over, its first column 38 after the left one's. All
 * of them move with the two buttons: as the pair in the view (there is always one). Up to 3.2 the sprites of that pair were
 * copied 144 rows away: Gator's upper floors have theirs 8 columns further, and got half a flipper */
#define FLIP_RIGHT 38
static void draw_flippers(Kirby *k, uint32_t *dst, int stride, int live0, int live1)
{
    static const uint8_t DY[3][3] = { { 116, 116, 120 }, { 116, 119, 119 }, { 116, 113, 105 } };   /* rows in the floor */
    const uint8_t *oam = k->g->s.page[0].oam;
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &oam[i * 4];
        if (!o[0] || o[0] >= 160 || !is_flipper(o)) continue;
        int side = (o[3] & 0x20) != 0;
        k->look[side] = (uint8_t)((o[2] - 4) / 6);
        k->look_attr[side] = o[3];
    }
    for (int f = 0; f < 4; f++) {
        if (!k->p->flip_x[f]) continue;
        for (int s = 0; s < 2; s++)
            for (int c = 0; c < 3; c++) {
                uint32_t px[16][8];
                int n = s ? 2 - c : c, look = k->look[s];
                int h = sprite_pixels(k->g, (uint8_t)(4 + look * 6 + n * 2), (uint8_t)((k->look_attr[s] & ~0x20) | (s ? 0x20 : 0)), px);
                draw_pixels(dst, stride, k->p->play, k->p->flip_x[f] + (s ? FLIP_RIGHT : 0) + c * 8, f * 144 + DY[look][n] - k->p->top, h, px,
                            live0, live1);
            }
    }
}

void kirby_compose(Kirby *k, uint32_t *dst, int stride, int *w, int *h)
{
    GBC *g = k->g;
    /* the screen off, or just on (kirby_run_frame): the last picture, if there is one */
    if (k->on < 2 && *w == KB_W && (*h == 144 || *h == k->h)) return;
    if (!k->table) {                                    /* the game's own screen */
        *w = KB_W;
        *h = 144;
        for (int y = 0; y < 144; y++) memcpy(&dst[(size_t)y * stride], g->fb[y], KB_W * sizeof(uint32_t));
        return;
    }
    const KbProfile *p = k->p;
    bool shown = *w == KB_W && *h == k->h;              /* a picture of the table there already */
    *w = KB_W;
    *h = k->h;
    if (view_top(k) < 0 && shown) return;               /* between stops: the last picture */
    int vt = k->vt, rows = view_rows(vt), live0 = vt - p->top, live1 = live0 + rows;
    for (int r = 0; r < p->play; r++) {
        bool live = r >= live0 && r < live1;
        const uint32_t *src = live ? g->fb[r - live0] : k->canvas[r];
        memcpy(&dst[(size_t)r * stride], src, KB_W * sizeof(uint32_t));
        if (!live && !k->clean[r])                       /* rows only ever seen under the balls left: */
            for (int x = 0; x < KB_CORNER_W; x++)        /* the corner from the other side (the tables are symmetric) */
                dst[(size_t)r * stride + x] = src[KB_W - 1 - x];
    }
    if (rows == 136) for (int r = 0; r < KB_BAR; r++) memcpy(k->bar[r], g->fb[136 + r], sizeof k->bar[r]);
    for (int r = 0; r < KB_BAR; r++) memcpy(&dst[(size_t)(p->play + r) * stride], k->bar[r], sizeof k->bar[r]);
    for (int i = 0; i < k->nobj; i++)                    /* the objects of the other floors, as last seen there */
        if (k->obj[i].wy + k->obj[i].h <= vt || k->obj[i].wy >= vt + rows)
            draw_pixels(dst, stride, p->play, k->obj[i].x, k->obj[i].wy - p->top, k->obj[i].h, k->obj[i].px, live0, live1);
    draw_flippers(k, dst, stride, live0, live1);
    /* the sprites now: the part the edge of the view cuts off */
    const uint8_t *oam = g->s.page[0].oam;
    if (!(g->s.io[0x40] & 0x02)) return;
    for (int i = 39; i >= 0; i--) {
        const uint8_t *o = &oam[i * 4];
        if (!o[0] || o[0] >= 160 || !o[1] || o[1] >= 168 || is_flipper(o)) continue;
        uint32_t px[16][8];
        int h16 = sprite_pixels(g, o[2], o[3], px);
        draw_pixels(dst, stride, p->play, o[1] - 8, live0 + o[0] - 16, h16, px, live0, live1);
    }
}
