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

/* Kirby's Pinball Land, original or coloured by a patch (the title stays) */
bool kirby_rom_ok(const uint8_t *rom, size_t size)
{
    return size >= 0x40000 && !memcmp(rom + 0x134, "KIRBY'S PINBALL", 15);
}

/* Which of the two games it is, with its places in memory */
const KbProfile *kb_profile(const uint8_t *rom, size_t size)
{
    static const uint8_t zeros[8] = { 0 };
    if (kirby_rom_ok(rom, size)) return &PROFILES[KB_KIRBY];
    if (size >= 0x8000 && size <= 0x40000 && (!memcmp(rom + 0x134, "GATOR GOLD", 10) ||
        (!memcmp(rom + 0x134, "PINBALL", 7) && !memcmp(rom + 0x13B, zeros, 8)))) return &PROFILES[KB_GATOR];
    return NULL;
}

/* 3.16: Kirby shot up from the bottom (the spring screen's A at the very end of its travel), or by a star: up to the top in one
 * flight, by a script ($C32E is 1; the object in the slot at $DE70: its column in $DE75, its row in $DE77), over the floors and
 * past what is on them. The ball's own place means nothing meanwhile */
#define W_FLIGHT   0x032E
#define W_FLIGHT_X 0x1E75
#define W_FLIGHT_Y 0x1E77
static bool in_flight(const Kirby *k, const GBC *g) { return k->p->id == KB_KIRBY && g->s.wram[W_FLIGHT]; }

/* a copy of the game made in the middle of one: it is over there, its stars gone (as the game does at $01:5B87), and the ball in
 * play again. Else it flies on through the copy's floors, and no floor can be held in view */
static void end_flight(const Kirby *k, GBC *g)
{
    if (!in_flight(k, g)) return;
    static const uint16_t OFF[] = { W_FLIGHT, 0x00B4, 0x044B, 0x044C, 0x02E6, 0x0482 };
    for (int i = 0; i < (int)(sizeof OFF / sizeof OFF[0]); i++) g->s.wram[OFF[i]] = 0;
    g->s.hram[0x12] = g->s.hram[0x16] = 0;
}

/* No echo is any good now: another table, or a saved game */
static void echoes_end(Kirby *k)
{
    k->kept_age = k->kept_floor = -1;
    for (int i = 0; i < 4; i++) { KbEcho *e = &k->echo[i]; e->live = e->has_place = false; e->seek = e->wait = 0; }
}

/* Nothing seen yet */
void kirby_init(Kirby *k, GBC *g)
{
    memset(k, 0, sizeof *k);
    k->g = g;
    k->p = kb_profile(g->rom, g->rom_size);
    if (!k->p) k->p = &PROFILES[KB_KIRBY];
    k->h = k->p->play + KB_BAR;
    k->id = k->canvas_scr = -1;
    echoes_end(k);
}

/* All of it freed */
void kirby_free(Kirby *k)
{
    crew_close(&k->crew);
    free(k->tmp);
    free(k->tmp_fb);
    free(k->kept);
    k->kept = NULL;
    for (int i = 0; i < 4; i++) free(k->echo[i].g);
    k->tmp = NULL;
    k->tmp_fb = NULL;
    memset(k->echo, 0, sizeof k->echo);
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
    k->settle = 0;
    k->retry = 0;
    k->rides = 0;
    memset(k->trail, 0, sizeof k->trail);
}

/* A saved game loaded: the floors are gathered again */
void kirby_reset(Kirby *k)
{
    memset(k->have, 0, sizeof k->have);
    memset(k->clean, 0, sizeof k->clean);
    k->canvas_scr = -1;
    k->id = -1;
    k->on = 8;                                          /* no wait: the screen may stay on */
    k->loaded = true;
    k->nobj = 0;
    k->stale = k->waited = k->nlast = 0;
    k->trail_there = 0;
    memset(k->trail, 0, sizeof k->trail);
    k->corner_ok = false;
    echoes_end(k);
    memset(k->age, 0, sizeof k->age);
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
/* For how many pictures each sprite has been there, followed from one to the next: only what has stayed a while is kept as
 * part of a floor */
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

/* 3.15: Kirby's score bar is in two halves, and between them, under the flippers, the floor's last 8 rows are seen: the lower half
 * of the Maxim Tomato that closes the drain (background) is there. They were taken for the bar's, and it was cut in two */
#define KB_GAP 64
#define KB_GAP_W 32

static void capture(Kirby *k, GBC *g, int vt)       /* g: the game, or an echo */
{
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
    for (int r = 0; r < KB_BAR && k->p->id == KB_KIRBY && view_rows(vt) == 136; r++) {
        int row = vt + 136 + r - k->p->top;
        uint32_t line[KB_W];
        gbc_render_band_line(g, 0, 136 + r, line, KB_W, 0, 0);
        memcpy(row < k->p->play ? &k->canvas[row][KB_GAP] : &k->gap[r][KB_GAP], &line[KB_GAP], KB_GAP_W * sizeof(uint32_t));
        if (row >= k->p->play) k->gap_ok = true;
    }
    g->s.io[0x40] = lcdc;
    int stop = (vt + 36) / 72;
    if (stop >= 0 && stop < 8) k->have[stop] = true;
}

/* ---- 3.4: the floors out of the view go on (kirby.h) ---- */

#define W_BALL    0x047A         /* Kirby's ball in work RAM, 16 bytes; $FF8A..: the copy the game works on */

/* the ball of an echo as it was when the echo started, but beside the screen (3.10): nothing meets it there. In the open, a
 * creature that passed fought it again and again (Scarfy, on the clouds' bottom floor), and Kirby hurt, or on his star, is
 * drawn with other tiles than the ball's: a second one was seen */
#define PIN_X 200
#define PIN_Y 70
/* An echo's ball held where nothing meets it, without speed, in both places the game keeps it */
static void pin_ball(const Kirby *k, KbEcho *e)
{
    e->ball[H_BALL_Y - 0x0A - 2] = e->ball_w[H_BALL_Y - 0x0A - 2] = PIN_X;
    e->ball[H_BALL_Y - 0x0A] = e->ball_w[H_BALL_Y - 0x0A] = PIN_Y;
    memcpy(&e->g->s.hram[0x0A], e->ball, 16);
    if (k->p->wram_ball) memcpy(&e->g->s.wram[W_BALL], e->ball_w, 16);
    e->g->s.hram[H_BALL_VY] = e->g->s.hram[H_BALL_VY + 1] = 0;
    if (k->p->wram_ball) e->g->s.wram[W_BALL_VY] = e->g->s.wram[W_BALL_VY + 1] = 0;
}

/* the floor's echo from the game as it was at that floor's stop */
static void echo_start(Kirby *k, int floor, const GBCState *from)
{
    KbEcho *e = &k->echo[floor];
    if (!e->g) {
        e->g = (GBC *)malloc(sizeof(GBC));
        if (!e->g) return;
        if (gbc_init(e->g, k->g->rom, k->g->rom_size, 44100) != 0) { free(e->g); e->g = NULL; return; }
    }
    e->g->s = *from;
    end_flight(k, e->g);
    memcpy(e->ball, &e->g->s.hram[0x0A], sizeof e->ball);
    memcpy(e->ball_w, &e->g->s.wram[W_BALL], sizeof e->ball_w);
    e->live = true;
    e->seek = 0;
    e->off = 0;
    e->frames = 0;
    e->behind = 0;
}

/* 3.14: the creatures in the middle of the bottom floor (table 0: Mr. Frosty; table 1: Scarfy) are dropped by the game as soon as
 * the ball is over that floor, with the letters lit; new ones come a second after it is back. Each is a script in a slot of 16
 * bytes from $DE00: its place, and frames waited. The first one is that second. An echo went on with its old ones, and they
 * vanished as the ball came back: now it is made from the game once they are dropped, and that wait held */
static const struct { int id; uint16_t slot, wait; } CENTRE[] = { { 0, 0x1E10, 0x68AF }, { 1, 0x1E20, 0x6833 } };
#define CENTRE_FLOOR 3

/* The creature in the middle of this table's bottom floor: its place in CENTRE, or -1 */
static int centre_of(const Kirby *k)
{
    if (k->p->id != KB_KIRBY) return -1;
    for (int i = 0; i < (int)(sizeof CENTRE / sizeof CENTRE[0]); i++) if (CENTRE[i].id == k->id) return i;
    return -1;
}

/* table 1's red ball, on the middle floor, is the same: off (bit 4 of $C3F6) when the ball comes there from another floor */
#define W_RED 0x03F6
/* An echo's table without what the game itself has thrown away when the ball left the floor */
static void drop_red(const Kirby *k, GBC *g)
{
    int stop = k->g->s.hram[k->p->stop_h];
    if (k->p->id == KB_KIRBY && k->id == 1 && (stop < 3 || stop > 4)) g->s.wram[W_RED] &= (uint8_t)~0x10;
}

/* 3.15: the time left of floor f's tomato ($C325 the top's, $C326, $C327 the bottom's; about 16 frames each): the bottom's waits
 * while the ball is away, the others are gone as soon as it falls past them. An echo's own went down, or stayed */
#define W_TOMATO 0x0324
/* An echo's tomato goes when the game's does */
static void follow_tomato(const Kirby *k, GBC *g, int f)
{
    if (k->p->id != KB_KIRBY || f < 1 || f > 3) return;
    uint8_t now = k->g->s.wram[W_TOMATO + f], *mine = &g->s.wram[W_TOMATO + f];
    if (now) *mine = now;
    else if (*mine) *mine = 1;                          /* the game takes it off the table when it comes to 0 */
}

/* An echo does not bring that creature back before the game does: its wait never ends there */
static void hold_centre(const Kirby *k, GBC *g)
{
    int c = centre_of(k);
    if (c < 0) return;
    uint8_t *s = &g->s.wram[CENTRE[c].slot];
    if ((s[0] | s[1] << 8) == CENTRE[c].wait) s[2] = 0;
}

/* one frame of an echo; it ends if it leaves its floor */
static void echo_frame(Kirby *k, int f)
{
    KbEcho *e = &k->echo[f];
    GBC *g = e->g;
    pin_ball(k, e);
    if (f == CENTRE_FLOOR) hold_centre(k, g);
    if (f == 2) drop_red(k, g);
    follow_tomato(k, g, f);
    gbc_set_buttons(g, k->g->s.buttons & (GBC_LEFT | GBC_A));
    gbc_run_frame(g);
    e->frames++;
    g->s.apu.ring_r = g->s.apu.ring_w;                     /* its sound: not heard */
    if (!(g->s.io[0x40] & 0x80)) { if (++e->off > 8) e->live = false; return; }
    e->off = 0;
    int id = k->p->id == KB_KIRBY ? g->s.wram[W_SCREEN] : g->s.hram[0x57];
    if (g->s.hram[k->p->stop_h] != 2 * f || g->s.io[0x42] != (uint8_t)(144 * f) || id != (k->p->id == KB_KIRBY ? k->id : 0)) {
        KDBG("echo of floor %d ends after %u frames: stop %d scy %d id %d\n", f, e->frames, g->s.hram[k->p->stop_h], g->s.io[0x42], id);
        e->live = false;
        e->wait = 30;
    }
}

/* a floor without its echo (never visited, or one that ended): a copy of the game as it is now goes there, its ball put
 * under or over the view until the camera is at the floor's stop, a few frames at a time, not shown until it is there */
static void echo_seek(Kirby *k, int f)
{
    KbEcho *e = &k->echo[f];
    if (e->seek == 0) {
        if (k->settle < 30 || e->wait-- > 0) return;
        echo_start(k, f, &k->g->s);
        e->live = false;
        if (!e->g) return;
        e->seek = 1;
        e->still = 0;
    }
    GBC *g = e->g;
    for (int n = 0; n < 6; n++) {
        int stop = g->s.hram[k->p->stop_h];
        uint8_t y = stop < 2 * f ? 140 : stop > 2 * f ? 2 : 100, vhi = stop > 2 * f ? 0xFF : 0;
        g->s.hram[H_BALL_Y - 2] = PIN_X;                /* 3.14: beside the table: it rolled over a star, and one more was lit there */
        g->s.hram[H_BALL_Y] = y;
        g->s.hram[H_BALL_VY] = 0;
        g->s.hram[H_BALL_VY + 1] = vhi;
        if (k->p->wram_ball) { g->s.wram[W_BALL_Y - 2] = PIN_X; g->s.wram[W_BALL_Y] = y; g->s.wram[W_BALL_VY] = 0; g->s.wram[W_BALL_VY + 1] = vhi; }
        if (f == CENTRE_FLOOR) hold_centre(k, g);
        gbc_set_buttons(g, 0);
        g->quick_off = true;
        gbc_run_frame(g);
        g->quick_off = false;
        g->s.apu.ring_r = g->s.apu.ring_w;
        int id = k->p->id == KB_KIRBY ? g->s.wram[W_SCREEN] : g->s.hram[0x57];
        bool lcd = g->s.io[0x40] & 0x80;
        if (++e->seek > 400 || stop > k->p->stop_hi || (lcd && id != (k->p->id == KB_KIRBY ? k->id : 0))) { e->seek = 0; e->wait = 120; return; }
        if (lcd && stop == 2 * f && g->s.hram[k->p->stop_h] == stop && g->s.io[0x42] == (uint8_t)(144 * f)) {
            if (++e->still < 4) continue;
            if (e->has_place) { memcpy(&g->s.hram[0x0A], e->place, 16); memcpy(&g->s.wram[W_BALL], e->place_w, 16); }
            memcpy(e->ball, &g->s.hram[0x0A], sizeof e->ball);
            memcpy(e->ball_w, &g->s.wram[W_BALL], sizeof e->ball_w);
            e->seek = 0;
            e->live = true;
            KDBG("echo of floor %d there\n", f);
            return;
        }
        e->still = 0;
    }
}

/* the game at a whole floor's stop is kept from time to time; the floor's echo starts from what was kept ECHO_BACK frames
 * before at least (as the ball leaves, the game has already begun to move the view), and catches up when it is first shown */
#define ECHO_BACK 12
#define ECHO_CATCH 8
static int e_y(const GBCState *st) { return st->hram[H_BALL_Y]; }

/* 4.3: a floor's own: each on a processor. The game's frame is over, and what it left is only read; a floor writes its machine and its rows */
static void floor_run(void *job)
{
    KbEcho *e = (KbEcho *)job;
    Kirby *k = e->k;
    int f = (int)(e - k->echo);
    if (!e->live) { echo_seek(k, f); return; }
    /* 3.13: a few frames at a time, the floor as last seen meanwhile (all at once, up to 24: a third of a frame's time) */
    if (e->behind > 60) e->behind = 60;
    for (int n = 0; n < ECHO_CATCH && e->behind > 0 && e->live; n++, e->behind--) echo_frame(k, f);
    if (e->behind > 0) { e->behind++; return; }
    if (e->live) echo_frame(k, f);
    if (e->live && !e->off) capture(k, e->g, f * 144);
}

/* The other floors, alive: their machines started, brought to their floor and run beside the game */
static void echoes_run(Kirby *k, int vt)
{
    int stop = (vt + 36) / 72, here = !(stop & 1) && vt == 72 * stop ? stop / 2 : -1;
    if (here < 0 || k->settle < 8 || here != k->kept_floor) k->kept_age = -1;
    if (here >= 0 && k->settle >= 8) {
        if (!k->kept) k->kept = (GBCState *)malloc(sizeof(GBCState));
        k->kept_floor = here;
        if (k->kept && ++k->kept_age >= ECHO_BACK) {
            echo_start(k, here, k->kept);
            k->echo[here].behind = k->kept_age;
            /* where a ball has been in the open on this floor: the place of the next echo that goes there by itself */
            if (!(k->p->id == KB_KIRBY && k->kept->wram[W_FLIGHT]) && e_y(k->kept) >= 40 && e_y(k->kept) <= 104) {
                memcpy(k->echo[here].place, k->echo[here].ball, 16);
                memcpy(k->echo[here].place_w, k->echo[here].ball_w, 16);
                k->echo[here].has_place = true;
            }
            k->kept_age = 0;
        } else if (k->echo[here].live) k->echo[here].behind++;
        if (k->kept && k->kept_age == 0) *k->kept = k->g->s;
    }
    if (stop < 2 * CENTRE_FLOOR - 1 && k->stop_was >= 2 * CENTRE_FLOOR - 1 && centre_of(k) >= 0) {      /* what is there is dropped now */
        KbEcho *e = &k->echo[CENTRE_FLOOR];
        e->live = false;
        e->seek = e->wait = 0;
    }
    k->stop_was = stop;
    for (int f = 0; f < 4; f++) {
        KbEcho *e = &k->echo[f];
        if (f == here) { e->seek = 0; continue; }
        if (!e->live && 72 * 2 * f < 72 * k->p->stop_lo) continue;
        e->k = k;
        if (!k->crew.open) crew_open(&k->crew, floor_run);
        crew_job(&k->crew, e);
    }
    crew_start(&k->crew);
    crew_finish(&k->crew);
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
    end_flight(k, g);
    memcpy(k->tmp_fb, g->fb, sizeof g->fb);              /* else the ride's last picture showed for a frame (up to 3.2) */
    int phase = 0, prev = -1, still = 0;               /* 0: down to the bottom floor, 1: up */
    const KbProfile *p = k->p;
    for (int f = 0; f < 700; f++) {
        int stop = g->s.hram[p->stop_h];
        uint8_t y = 60, vhi = 0;                        /* held in the middle of the view */
        if (phase == 0 && stop < p->stop_hi) y = 140;   /* just under the view: the camera goes down */
        else if (phase == 1 && stop > p->stop_lo && stop < 8 && k->have[stop]) { y = 2; vhi = 0xFF; }   /* just over it, going up */
        g->s.hram[H_BALL_Y] = y;
        g->s.hram[H_BALL_VY] = 0;
        g->s.hram[H_BALL_VY + 1] = vhi;
        if (p->wram_ball) {
            g->s.wram[W_BALL_Y] = y;
            g->s.wram[W_BALL_VY] = 0;
            g->s.wram[W_BALL_VY + 1] = vhi;
        }
        /* 3.4: a ball waiting on the plunger does not take the view along: launched first (the table was not shown until the
         * ball was, and never if that took ten seconds) */
        gbc_set_buttons(g, f < 60 && f % 20 < 10 ? GBC_A : 0);
        gbc_run_frame(g);
        int vt = view_top(k);
        still = vt >= 0 && vt == prev ? still + 1 : 0;
        prev = vt;
        if (still >= 2 && g->s.hram[p->stop_h] == (vt + 36) / 72 && !k->have[(vt + 36) / 72]) {
            capture(k, g, vt);
            keep_objects(k, vt, 0);
            if (!(((vt + 36) / 72) & 1) && !k->echo[vt / 144].live) echo_start(k, vt / 144, &g->s);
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

/* Every floor of this table has been seen */
static bool all_floors(const Kirby *k)
{
    for (int s = k->p->stop_lo; s <= k->p->stop_hi; s++) if (!k->have[s]) return false;
    return true;
}

/* The console shows flippers now: a table, not a screen between two */
static bool flippers_there(const GBC *g)
{
    for (int i = 0; i < 40; i++) { const uint8_t *o = &g->s.page[0].oam[i * 4]; if (o[0] && o[0] < 160 && is_flipper(o)) return true; }
    return false;
}

/* the sprites are still placed for the view before: the ball's is not where the game has the ball. n: pictures since it moved;
 * n if they are, else 0 */
static int sprites_late(const Kirby *k, int n)
{
    const GBC *g = k->g;
    int x = g->s.hram[H_BALL_Y - 2], y = g->s.hram[H_BALL_Y], seen = 0;
    if (n > 4) return 0;
    if (in_flight(k, g)) { x = g->s.wram[W_FLIGHT_X]; y = g->s.wram[W_FLIGHT_Y]; }   /* 3.16: up to 3.15, 72 rows too low for three frames at each floor */
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &g->s.page[0].oam[i * 4];
        int t = o[2] & 0xFE;
        if (!o[0] || o[0] >= 160 || !(t <= 0x02 || (k->p->id == KB_KIRBY && (t == 0x20 || t == 0x22 || t == 0x28)))) continue;
        if (abs(o[1] - 4 - x) > 20) continue;
        if (abs(o[0] - 10 - y) <= 30 || abs(o[0] - 10 - k->ball_was) <= 30) return 0;   /* (the row changes a frame before the view) */
        seen = 1;
    }
    return seen || (k->p->id == KB_GATOR && n <= 2) ? n : 0;
}

/* 3.16: the little stars Kirby leaves behind in his flight: the game forgets them when the view moves (its screen went off then).
 * Here nothing goes off, and they went out all at once at each floor: they fall on for the rest of their time (a third of a
 * second). Four at most: which are there in the bits of $C44C, columns from $C452, rows from $C45A, speeds from $C462 and $C46A (all
 * 8.8), frames left from $C472 */
#define W_STARS 0x044C
/* The stars behind the ball as it goes from a floor to the next: they go on at their own speed where they were, on the whole
 * table */
static void trail_run(Kirby *k)
{
    const GBC *g = k->g;
    const uint8_t *w = g->s.wram;
    for (int i = 0; i < KB_TRAIL; i++)
        if (k->trail[i].left > 0) { k->trail[i].x += k->trail[i].vx; k->trail[i].y += k->trail[i].vy; k->trail[i].left--; }
    if (g->quick_did && k->stale && in_flight(k, g)) {
        int vt = 72 * g->s.hram[k->p->stop_h];
        for (int i = 0; i < 4; i++) {
            if (!(k->trail_there >> i & 1)) continue;
            KbStar *t = &k->trail[k->trail_n++ % KB_TRAIL];
            t->x = (w[0x0452 + i * 2] | w[0x0453 + i * 2] << 8) - (4 << 8);
            t->y = (w[0x045A + i * 2] | w[0x045B + i * 2] << 8) + (vt - k->p->top - 4) * 256;     /* (moved to the new view already) */
            t->vx = (int16_t)(w[0x0462 + i * 2] | w[0x0463 + i * 2] << 8);
            t->vy = (int16_t)(w[0x046A + i * 2] | w[0x046B + i * 2] << 8);
            t->left = w[0x0472 + i];
            t->h = sprite_pixels(g, 0xFE, k->trail_attr, t->px);
        }
    }
    k->trail_there = in_flight(k, g) ? w[W_STARS] : 0;
    for (int i = 0; i < 40; i++) if (g->s.page[0].oam[i * 4 + 2] == 0xFE && g->s.page[0].oam[i * 4]) k->trail_attr = g->s.page[0].oam[i * 4 + 3];
}

/* the sprites of the picture just drawn (but the flippers: draw_flippers), for the frames after the view moves */
static void keep_last(Kirby *k)
{
    const GBC *g = k->g;
    k->nlast = 0;
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &g->s.page[0].oam[i * 4];
        if (!o[0] || o[0] >= 160 || is_flipper(o)) continue;
        KbObj *b = &k->last[k->nlast];
        k->last_id[k->nlast][0] = o[2];
        k->last_id[k->nlast++][1] = o[3];
        b->h = (uint8_t)sprite_pixels(g, o[2], o[3], b->px);
    }
}

/* A frame: is this a table, on which floor, was it seen before? The floors never seen are gathered at the start */
void kirby_run_frame(Kirby *k)
{
    GBC *g = k->g;
    g->quick_off = k->table;                            /* 3.13: from a floor to the next at once (gbc.h) */
    gbc_run_frame(g);
    k->lcd_was_off = !(g->s.io[0x40] & 0x80);
    if (k->lcd_was_off) {                               /* moving between stops, another screen to come: the last picture stays */
        k->on = 0;
        return;
    }
    /* 3.13: the view moved within this frame. This picture still has the sprites of the view before ('Gator: the next one too,
     * or two when the game is late, but for its ball alone): they are drawn there (kirby_compose). Another screen: as when it comes on */
    if (k->stale > 0) k->stale = sprites_late(k, k->stale + 1);
    if (g->quick_did) {
        k->stale = 1;
        k->stale_vt = k->vt;
        if (!on_table(k) || (k->p->id == KB_KIRBY && g->s.wram[W_SCREEN] != k->id)) k->on = 0;
    }
    if (k->p->id == KB_KIRBY) trail_run(k);
    k->ball_was = in_flight(k, g) ? g->s.wram[W_FLIGHT_Y] : g->s.hram[H_BALL_Y];
    if (++k->on == 1) {
        k->stale = 0;
        k->id = g->s.wram[W_SCREEN];
        /* the first picture after the screen comes on still has the sprites of the view before (the game copies its list
         * after it): flippers and enemies in the wrong places for a frame (up to 3.2). Not shown */
        return;
    }
    if (k->on > 100000) k->on = 1000;
    bool tab = on_table(k);
    if (k->on == 2 && tab && !flippers_there(g) && k->waited < 6) { k->on = 1; k->waited++; return; }   /* 3.13: its sprites are still to come */
    k->waited = 0;
    k->entering = tab && !k->table ? k->entering + 1 : 0;
    if (!tab || k->table) k->loaded = false;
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
        if (k->canvas_scr == id && all_floors(k)) k->table = true;   /* back to the same table */
        else if (k->canvas_scr != id) {                                         /* another one: nothing kept */
            memset(k->have, 0, sizeof k->have);
            memset(k->clean, 0, sizeof k->clean);
            k->nobj = 0;
            k->corner_ok = false;
            echoes_end(k);
        }
    }
    k->canvas_scr = id;
    if (!k->stale) age_objects(k, vt);
    if (++k->settle < 8 && !k->table) return;
    if (k->retry > 0) k->retry--;
    if (!k->table && k->retry == 0) {  /* the floors not seen yet */
        ride(k);
        k->rides++;
        if (all_floors(k)) k->table = true;
        else k->retry = k->rides < 20 ? 30 : 180;
        KDBG("kirby ride %d: table %d stops %d%d%d%d%d%d%d\n", k->rides, id, k->have[0], k->have[1], k->have[2], k->have[3], k->have[4], k->have[5], k->have[6]);
    }
    if (k->stale != 1) capture(k, g, vt);               /* (in the first picture the numbers of its background are still to come) */
    if (!k->stale) {
        keep_objects(k, vt, OBJ_AGE);
        keep_last(k);
    }
    echoes_run(k, vt);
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
/* The flippers of every floor from their tiles, in step with the keys, but where the console draws them itself */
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

/* the floor's echo is as late as the game (or the view has only just come to its floor): shown */
static bool echo_shown(const Kirby *k, int f) { return k->echo[f].live && k->echo[f].behind <= (k->stale ? 3 : 0); }

/* a machine's sprites (its view's top at row top of the picture), but in the rows live0 to live1; its flippers left out
 * (draw_flippers), and an echo's ball */
/* 3.13: the sprites placed for the view before, their pixels as they were in it: all of them in its first picture, then only the
 * ball ('Gator: the ball reaches the list a picture later than the rest) */
static void draw_stale(const Kirby *k, uint32_t *dst, int stride)
{
    const GBC *g = k->g;
    if (!(g->s.io[0x40] & 0x02)) return;
    for (int i = 39; i >= 0; i--) {
        const uint8_t *o = &g->s.page[0].oam[i * 4];
        if (!o[0] || o[0] >= 160 || !o[1] || o[1] >= 168 || is_flipper(o)) continue;
        uint32_t px[16][8];
        int h = 0;
        bool before = k->stale == 1 || (o[2] & 0xFE) <= 0x02;
        for (int j = 0; j < k->nlast && !h && before; j++)
            if (k->last_id[j][0] == o[2] && k->last_id[j][1] == o[3]) { memcpy(px, k->last[j].px, sizeof px); h = k->last[j].h; }
        if (!h) h = sprite_pixels(g, o[2], o[3], px);
        draw_pixels(dst, stride, k->p->play, o[1] - 8, (before ? k->stale_vt : k->vt) - k->p->top + o[0] - 16, h, px, 0, 0);
    }
}

/* The sprites of a machine (the game's or an echo's) at their place on the table */
static void draw_objects(const GBC *g, const Kirby *k, uint32_t *dst, int stride, int top, int live0, int live1, bool echo)
{
    const uint8_t *oam = g->s.page[0].oam;
    bool half = echo && view_rows(k->vt) == 144;        /* the view is on a part of this floor: what crosses its edge is the game's to draw */
    if (!(g->s.io[0x40] & 0x02)) return;
    for (int i = 39; i >= 0; i--) {
        const uint8_t *o = &oam[i * 4];
        if (!o[0] || o[0] >= 160 || !o[1] || o[1] >= 168 || is_flipper(o) || (echo && passing(k->p, o[2]))) continue;
        uint32_t px[16][8];
        int h = sprite_pixels(g, o[2], o[3], px), y = top + o[0] - 16;
        if (half && y < live1 && y + h > live0) continue;
        draw_pixels(dst, stride, k->p->play, o[1] - 8, y, h, px, live0, live1);
    }
}

/* 5.7: the ball over the shadows of the creatures (the user: they were on it). The game's list has every creature before the ball, its
 * shadow with it, in the same sprites. A shadow is told by its look: one colour, wide and low, nothing of the creature under it, where
 * bodies have a black line around them. The view's top is at row top of the picture, which has rows rows */
static void ball_over_shadows(const Kirby *k, uint32_t *dst, int stride, int top, int rows)
{
    enum { MW = 176, MH = 192 };                        /* (a sprite's own places: 8 and 16 more than the screen's) */
    const GBC *g = k->g;
    const uint8_t *oam = g->s.page[0].oam;
    if ((g->s.io[0x40] & 0x06) != 0x06) return;
    bool other[40], meet = false;
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &oam[i * 4];
        int t = o[2] & 0xFE;
        other[i] = o[0] && o[0] < 160 && o[1] && o[1] < 168 && !is_flipper(o) && !passing(k->p, o[2]) && t != 0x2A && t != 0x2E;  /* (+B) */
    }
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &oam[i * 4];
        if (!o[0] || o[0] >= 160 || (o[2] & 0xFE) > 2) continue;
        for (int j = 0; j < i; j++) meet |= other[j] && abs(oam[j * 4] - o[0]) < 16 && abs(oam[j * 4 + 1] - o[1]) < 8;
    }
    if (!meet) return;
    uint32_t map[MH][MW];                               /* what the creatures have at each place: a colour, KB_NONE */
    uint8_t done[MH][MW];                               /* 1: looked at; 2: a shadow */
    memset(done, 0, sizeof done);
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) map[y][x] = KB_NONE;
    uint32_t px[16][8];
    for (int i = 39; i >= 0; i--)
        if (other[i]) {
            sprite_pixels(g, oam[i * 4 + 2], oam[i * 4 + 3], px);
            for (int r = 0; r < 16; r++) for (int c = 0; c < 8; c++) if (px[r][c] != KB_NONE) map[oam[i * 4] + r][oam[i * 4 + 1] + c] = px[r][c];
        }
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &oam[i * 4];
        if (!o[0] || o[0] >= 160 || !o[1] || o[1] >= 168 || (o[2] & 0xFE) > 2 || (o[3] & 0x80)) continue;
        sprite_pixels(g, o[2], o[3], px);
        for (int r = 0; r < 16; r++)
            for (int c = 0; c < 8; c++) {
                int y = o[0] + r, x = o[1] + c, py = top + y - 16, qx = x - 8;
                uint32_t colour = map[y][x];
                if (px[r][c] == KB_NONE || colour == KB_NONE || py < 0 || py >= rows || qx < 0 || qx >= KB_W) continue;
                if (!done[y][x]) {                      /* the patch of that colour around it: is it a shadow? */
                    uint16_t at[256];
                    int n = 1, x0 = x, x1 = x, y0 = y, y1 = y, low[MW] = { 0 }, cols = 0, clear = 0;
                    at[0] = (uint16_t)(y * MW + x);
                    done[y][x] = 1;
                    for (int q = 0; q < n; q++) {
                        int Y = at[q] / MW, X = at[q] % MW;
                        if (Y > low[X]) low[X] = Y;
                        x0 = X < x0 ? X : x0; x1 = X > x1 ? X : x1; y0 = Y < y0 ? Y : y0; y1 = Y > y1 ? Y : y1;
                        static const int8_t STEP[4][2] = { { 0, 1 }, { 0, -1 }, { 1, 0 }, { -1, 0 } };
                        for (int e = 0; e < 4; e++) {
                            int V = Y + STEP[e][0], U = X + STEP[e][1];
                            if (V < 0 || U < 0 || V >= MH || U >= MW || done[V][U] || map[V][U] != colour || n >= 256) continue;
                            done[V][U] = 1;
                            at[n++] = (uint16_t)(V * MW + U);
                        }
                    }
                    for (int X = x0; X <= x1; X++) if (low[X]) { cols++; clear += low[X] + 1 >= MH || map[low[X] + 1][X] == KB_NONE; }
                    int wide = x1 - x0 + 1, high = y1 - y0 + 1;
                    if (n < 256 && wide >= 10 && high <= 10 && wide * 2 >= high * 3 && clear * 10 >= cols * 8)
                        for (int q = 0; q < n; q++) done[at[q] / MW][at[q] % MW] = 2;
                }
                uint32_t *d = &dst[(size_t)py * stride + qx];
                if (done[y][x] == 2 && *d == colour) *d = px[r][c];
            }
    }
}

/* The picture: the floors one above the other, what is alive on each, the ball, then the status bar */
void kirby_compose(Kirby *k, uint32_t *dst, int stride, int *w, int *h)
{
    GBC *g = k->g;
    /* the screen off, or just on (kirby_run_frame): the last picture, if there is one */
    if (k->on < 2 && *w == KB_W && (*h == 144 || *h == k->h)) return;
    /* 3.4: on a table whose floors are still being seen (kirby_run_frame): blank, not one of its screens for a moment
     * (nor the last picture, whose tiles are being replaced). But a game come back to is played at once: its own screen (4.3) */
    if (!k->loaded && !k->table && k->entering > 0 && k->entering < 90 && *w == KB_W && *h > 0) {
        for (int y = 0; y < *h; y++) for (int x = 0; x < KB_W; x++) dst[(size_t)y * stride + x] = dst[0];
        return;
    }
    if (!k->table) {                                    /* the game's own screen */
        *w = KB_W;
        *h = 144;
        for (int y = 0; y < 144; y++) memcpy(&dst[(size_t)y * stride], g->fb[y], KB_W * sizeof(uint32_t));
        if (k->p->id == KB_KIRBY && k->id >= 0 && k->id != 4 && k->id != 5 && k->id != 6 && k->id != 255) ball_over_shadows(k, dst, stride, 0, 144);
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
        const uint32_t *src = live && !k->stale ? g->fb[r - live0] : k->canvas[r];
        memcpy(&dst[(size_t)r * stride], src, KB_W * sizeof(uint32_t));
        if ((!live || k->stale) && !k->clean[r])                       /* rows only ever seen under the balls left: */
            for (int x = 0; x < KB_CORNER_W; x++)        /* the corner from the other side (the tables are symmetric) */
                dst[(size_t)r * stride + x] = src[KB_W - 1 - x];
    }
    if (rows == 136 && k->stale) { }                     /* (not written yet) */
    else if (rows == 136 && vt == 72 * p->stop_hi) for (int r = 0; r < KB_BAR; r++) memcpy(k->bar[r], g->fb[136 + r], sizeof k->bar[r]);
    else if (rows == 136) {                              /* 3.13: without the ball leaving that floor: the bar is elsewhere here */
        uint8_t lcdc = g->s.io[0x40];
        g->s.io[0x40] = (uint8_t)(lcdc & ~0x22);
        for (int r = 0; r < KB_BAR; r++) {
            uint32_t line[KB_W];
            gbc_render_band_line(g, 0, 136 + r, line, KB_W, 0, 0);
            memcpy(k->bar[r], line, (p->id == KB_GATOR ? 64 : KB_W) * sizeof(uint32_t));   /* ('Gator: the balls left are on the bottom floor's only) */
        }
        g->s.io[0x40] = lcdc;
    }
    for (int r = 0; r < KB_BAR; r++) {
        memcpy(&dst[(size_t)(p->play + r) * stride], k->bar[r], sizeof k->bar[r]);
        if (k->gap_ok && (k->stale || vt != 72 * p->stop_hi))        /* the ball elsewhere: the bottom floor's, as it is now */
            memcpy(&dst[(size_t)(p->play + r) * stride + KB_GAP], &k->gap[r][KB_GAP], KB_GAP_W * sizeof(uint32_t));
    }
    if (rows == 136 && !k->stale) {                      /* the balls left: always at the table's top (3.4: they followed the view) */
        k->corner_ok = p->id == KB_KIRBY;
        for (int r = 0; r < KB_CORNER_H; r++) memcpy(k->corner[r], g->fb[r], sizeof k->corner[r]);
    }
    if (k->corner_ok) {
        for (int r = 0; r < KB_CORNER_H && live0 > 0 && !k->stale; r++)
            for (int x = 0; x < KB_CORNER_W; x++) dst[(size_t)(live0 + r) * stride + x] = g->fb[r][KB_W - 1 - x];
        for (int r = 0; r < KB_CORNER_H; r++) memcpy(&dst[(size_t)r * stride], k->corner[r], sizeof k->corner[r]);
    }
    if (k->stale) live0 = live1 = 0;
    if (k->stale == 1) { vt = k->stale_vt; rows = view_rows(vt); }
    for (int i = 0; i < k->nobj; i++)                    /* the objects of the other floors, as last seen there */
        if ((k->obj[i].wy + k->obj[i].h <= vt || k->obj[i].wy >= vt + rows) && !echo_shown(k, k->obj[i].wy / 144 & 3))
            draw_pixels(dst, stride, p->play, k->obj[i].x, k->obj[i].wy - p->top, k->obj[i].h, k->obj[i].px, live0, live1);
    for (int f = 0; f < 4; f++)                          /* those of the floors that go on, as they are now */
        if (echo_shown(k, f) && f * 144 != vt) draw_objects(k->echo[f].g, k, dst, stride, f * 144 - p->top, live0, live1, true);
    draw_flippers(k, dst, stride, live0, live1);
    for (int i = 0; i < KB_TRAIL; i++)
        if (k->trail[i].left > 0 && k->stale != 1)
            draw_pixels(dst, stride, p->play, k->trail[i].x >> 8, k->trail[i].y >> 8, k->trail[i].h, k->trail[i].px, 0, 0);
    if (k->stale) draw_stale(k, dst, stride);
    else {
        draw_objects(g, k, dst, stride, live0, live0, live1, false);    /* the sprites now: the part the edge of the view cuts off */
        if (p->id == KB_KIRBY) ball_over_shadows(k, dst, stride, live0, p->play);
    }
}
