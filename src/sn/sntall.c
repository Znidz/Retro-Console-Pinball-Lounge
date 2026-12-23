/* sntall.c - see sntall.h */
#include "sntall.h"
#include "snline.h"
#include "lakesnes/ppu.h"
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define W SNT_W_MAX
#define PARTS 4
#define EDGE 24                     /* lines near the edges of the view that may not be drawn yet */
#define SLOW 13000
#define ECHOES (PARTS + 1)

/* a game: where its table is, and what is not the table */
struct SntProfile {
    int id;
    const char *title;              /* the cartridge's name */
    /* the table's screen, by the first two backgrounds: where their maps and tiles are, on which screens (1 the main one,
     * 2 the other) */
    uint16_t map[2], tiles[2];
    uint8_t on[2];
    int slot_ram;                   /* the byte that names the table (0: one table) */
    int cam_ram, cam_plane;         /* the word with the camera's line, and what is added to it for the background's row (0:
                                     * the background's scroll is the line) */
    int wx;                         /* the table's columns: 0 to wx - 1 of the background */
    int wy0, wy1;                   /* and its lines, by the camera: line of the screen (1 the first) + camera */
    int line0, line1;               /* the screen's lines that show the table */
    unsigned layers;                /* the backgrounds that are the table (bits) */
    int hud_top, hud_bottom;        /* rows of fixed displays put above and under it */
    int settle;                     /* frames on the table before it is recorded */
    /* the echoes (see below): the flippers' keys, the plunger's, the ball's 16 x 16 sprites, where the ball is held: a column, and a line for
     * each part of the table with the camera's line that comes of it; the last line of the screen they show, and 1 */
    uint16_t flippers, plunger;
    uint8_t ball[4];
    int pin_x, parts, pin_y[PARTS], part[PARTS], echo1;
};

static const SntProfile PROFILES[] = {
    /* Battle Pinball (Banpresto, Japan). Boards of one screen, and one of two (Gundam's), all of it in the video memory: a
     * background of 512 rows, 64 to 287 the upper screen, 288 to 511 the lower. The bonus, the balls and the score are the
     * third background and sprites, over the board's last rows. */
    { SNT_BATTLE, "BATTLE PINBALL", { 0x4000, 0x4800 }, { 0x0000, 0x0000 }, { 1, 1 }, 0, 0, 0, 256, 65, 513, 1, 225, 3, 0, 32, 0,
      SN_LEFT | SN_A | SN_X | SN_Y | SN_B, SN_B, { 0x42, 0x42, 0x42, 0x42 }, 120, 3, { 120, 232, 440 }, { 68, 180, 288 }, 193 },
    /* Jaki Crush: 760 rows, drawn as the camera comes to them. $1C67 the camera (0 to 536), a frame ahead; the
     * scroll is that and 232, in 8 bits. The second background is the ogre's face, added to the picture. The score passes at
     * the top now and then: the first background's columns 32 to 63 */
    { SNT_JAKI, "JAKI CRUSH", { 0x1000, 0x0800 }, { 0x2000, 0x1000 }, { 1, 2 }, 0, 0x1C67, 232, 256, 1, 761, 1, 225, 3, 24, 0, 8,
      SN_LEFT | SN_A, SN_A, { 0x0C, 0x0E, 0x2C, 0x2E }, 120, 4, { 70, 260, 462, 606 }, { 0, 190, 392, 536 }, 225 },
    /* Pinball Dreams, Pinball Fantasies: four tables, 320 columns, the camera $0030 (-8 to 320, to 383), rows drawn as it
     * comes to them. The display is the third background, the screen's last rows */
    { SNT_DREAMS, "PINBALL DREAMS", { 0x7000, 0x7800 }, { 0x0000, 0x2000 }, { 1, 1 }, 0x0704, 0x0030, 0, 320, 1, 521, 1, 201, 3, 0, 24, 8,
      SN_LEFT | SN_A | SN_X | SN_Y, SN_B, { 0x02, 0x02, 0x02, 0x02 }, 110, 3, { 40, 281, 420 }, { -8, 192, 320 }, 201 },
    { SNT_FANTASIES, "PINBALL FANTASIES", { 0x7000, 0x7800 }, { 0x0000, 0x3000 }, { 1, 1 }, 0x03C6, 0x0030, 0, 320, 1, 575, 1, 192, 3, 0, 24, 8,
      SN_LEFT | SN_A | SN_X | SN_Y, SN_B, { 0x02, 0x02, 0x02, 0x02 }, 110, 3, { 40, 281, 480 }, { -8, 192, 383 }, 192 },
};

typedef struct { uint8_t *bg[2]; uint8_t *known; } Map;     /* a table's record: colour numbers, bit 7 the priority */

/*
 * The echoes: the parts of the table out of the console's view, alive.
 *
 * The console draws no more than its screen, and most games move nothing beyond it. So other machines play beside it, silent:
 * copies of the first, whose ball is taken to a part of the table and held there, still, the flippers' keys the player's. What
 * they show there is what the table does by itself: its lamps, its creatures, the flippers in step with the fingers. The ball
 * is left out of their pictures, and nothing goes back to the first machine: the game is the player's alone.
 *
 * An echo knows nothing of what the ball does after it was made. So one more is always on its way: a new copy, whose ball is
 * taken to the part whose echo is the oldest and that takes its place once the camera is there.
 */
typedef struct {
    SnTall *t;
    Sn *sn;
    int state, part;
    int age;                        /* frames since it was a copy */
    int push;                       /* the plunger held */
    int still, lost;                /* frames the camera has not moved; frames without the table */
    bool now, near;
    int cam, camx, cam_was;
    int skip0, skip1;               /* lines of the record in the first machine's view: not drawn */
    uint16_t pad;
    uint32_t *rgb;                  /* its lines, by the screen's */
    uint8_t *bg[2], *ob, *op, ok[240];
    SnlRow row;
} Echo;
enum { E_OFF, E_TRAVELS, E_LIVES };

/* two threads that run them while the first machine runs */
typedef struct {
    pthread_t th[2];
    int threads;
    pthread_mutex_t m;
    pthread_cond_t go, done;
    Echo *job[ECHOES];
    int jobs, next, left;
    bool quit, made;
} Crew;

struct SntWork {
    Map map[SNT_SLOTS];
    uint8_t *ob, *op, *okn;         /* the sprites last seen on each line of the table */
    SnlRow row;
    Ppu regs;                       /* the picture chip as it was in the middle of the view: its colours and its switches */
    bool now;                       /* this frame is a table's */
    int cam_was;
    bool fresh;                     /* a table just come to */
    bool two;                       /* Battle Pinball: a board of two screens */
    bool changed;                   /* recorded since the last snt_memo_save */
    bool jumped;
    bool drawn[240];                /* the screen's lines that are the table's, this frame */
    int moving;                     /* the camera moves, for some frames yet */
    int bx, by;                     /* the ball, in the table; its last places */
    Echo echo[ECHOES];              /* the parts', then the one on its way */
    bool echoes;                    /* there are */
    int wait;                       /* frames before the next is sent */
    bool tired;                     /* no echoes: too slow */
    int took;                       /* the time of a frame, averaged, in microseconds */
    uint16_t cgram[256];            /* the first machine's colours */
    uint8_t light;
    Crew crew;
};

const SntProfile *snt_profile(const uint8_t *rom, size_t size)
{
    char title[32];
    if (!sn_is_rom(rom, size, title)) return NULL;
    for (size_t i = 0; i < sizeof PROFILES / sizeof PROFILES[0]; i++) if (!strcmp(title, PROFILES[i].title)) return &PROFILES[i];
    return NULL;
}

int snt_id(const SntProfile *p) { return p ? p->id : SNT_NONE; }

static int lines(const SntProfile *p) { return p->wy1 - p->wy0; }

static int signed10(int v) { v &= 1023; return v >= 512 ? v - 1024 : v; }

/* the camera's line now */
static int camera(const SntProfile *p, Sn *sn, const Ppu *u)
{
    int v = u->bgLayer[0].vScroll & 1023;
    if (!p->cam_ram) return v;
    int c = sn_word(sn_ram(sn), (uint32_t)p->cam_ram);
    return c + (int8_t)(v - p->cam_plane - c);              /* the word may be a frame ahead of the scroll */
}

static bool on_table(const SntProfile *p, const Ppu *u)
{
    if (u->mode != 1 || u->forcedBlank) return false;
    for (int i = 0; i < 2; i++) {
        if (u->bgLayer[i].tilemapAdr != p->map[i]) return false;
        /* (Fantasies' second table: the two backgrounds' tiles the other way round) */
        if (u->bgLayer[i].tileAdr != p->tiles[i] && u->bgLayer[i].tileAdr != p->tiles[1 - i]) return false;
        if (p->id == SNT_JAKI && (u->bgLayer[0].hScroll & 0x100)) continue;         /* the score's lines */
        if (u->layer[i].mainScreenEnabled != (p->on[i] == 1) || u->layer[i].subScreenEnabled != (p->on[i] == 2)) return false;
    }
    if (p->id == SNT_BATTLE) {                              /* its boards alone are at these rows (and shake a little) */
        int v = u->bgLayer[0].vScroll & 1023;
        if (!u->bgLayer[0].tilemapHigher || v < 60 || v > 292) return false;
    }
    return true;
}

/* Battle Pinball: the upper screen is a part of the board when its first rows are drawn (a board of one screen keeps pieces of
 * its animations there, lower down) */
static bool two_screens(const Ppu *u)
{
    uint16_t none = u->vram[0x4000];
    int n = 0;
    for (int r = 9; r < 15; r++) for (int c = 0; c < 32; c++) n += u->vram[0x4000 + r * 32 + c] != none || u->vram[0x4800 + r * 32 + c] != u->vram[0x4800];
    return n > 60;
}

/* the ball's place in the machine's memory: its sprite's corner in the table */
static int ball_x(const SntProfile *p, const uint8_t *r)
{
    if (p->id == SNT_BATTLE) return r[0x423] - 8;
    if (p->id == SNT_JAKI) return sn_word(r, 0x598) - 6;
    return ((r[0x36] | r[0x37] << 8 | r[0x38] << 16) >> 10) - 7;
}

static int ball_y(const SntProfile *p, const uint8_t *r)
{
    if (p->id == SNT_BATTLE) return (r[0x421] | r[0x402] << 8) - 12;
    if (p->id == SNT_JAKI) return sn_word(r, 0x658) - 6;
    return ((r[0x39] | r[0x3A] << 8 | r[0x3B] << 16) >> 10) - 7;
}

/* a line of the table as the console draws it, all of its columns; recorded */
static void live_line(SnTall *t, Ppu *u, int line)
{
    const SntProfile *p = t->p;
    SntWork *k = t->k;
    int wl = t->cam + line - t->wy0;
    if (wl < 0 || wl >= t->wy1 - t->wy0) return;
    k->drawn[line] = true;
    int rl = t->cam + line - p->wy0;                        /* its line in the record */
    bool rec = t->settle > p->settle && t->steady > 1;
    /* the rows the camera comes to are drawn by the game a little late: near the edges, from the record */
    bool late = k->moving && (line >= p->line1 - EDGE || line < p->line0 + EDGE), edge = late && p->id != SNT_BATTLE && k->map[t->slot].known[rl];
    if (late) rec = false;
    Map *m = &k->map[t->slot];
    for (int b = 0; b < 3; b++) {
        if (!(p->layers >> b & 1) && t->k->two) continue;
        if (!(p->layers >> b & 1) && p->id != SNT_BATTLE) continue;
        if (edge && b < 2) {
            const uint8_t *q = m->bg[b] + (size_t)rl * W;
            for (int x = 0; x < p->wx; x++) { k->row.px[b][x] = q[x] & 0x7F; k->row.pr[b][x] = q[x] >> 7; }
            continue;
        }
        /* a background is where it is on the screen: the second one's own scroll beside the first's */
        int x0 = u->bgLayer[b].hScroll - t->camx, y = line + u->bgLayer[b].vScroll;
        snl_bg(u, b, x0, y, p->wx, k->row.px[b], k->row.pr[b]);
        if (b < 2 && rec && m->bg[b]) {
            uint8_t *o = m->bg[b] + (size_t)rl * W;
            for (int x = 0; x < p->wx; x++) o[x] = (uint8_t)(k->row.px[b][x] | (k->row.pr[b][x] ? 0x80 : 0));
        }
    }
    if (rec && !m->known[rl]) { m->known[rl] = 1; k->changed = true; }
    snl_obj(u, line - 1, t->camx, p->wx, k->row.ob, k->row.op, false);
    if (rec) {                                              /* the columns in sight: beside them, as last seen */
        int a = t->camx < 0 ? 0 : t->camx, e = t->camx + 256 > p->wx ? p->wx : t->camx + 256;
        int y = t->cam + line - 1;                          /* but the ball */
        bool ball = y >= k->by - 14 && y < k->by + 30;
        for (int x = a; x < e; x++) {
            if (ball && x >= k->bx - 14 && x < k->bx + 30) continue;
            k->ob[(size_t)rl * W + x] = k->row.ob[x];
            k->op[(size_t)rl * W + x] = k->row.op[x];
        }
        k->okn[rl] = 1;
    }
    if (k->okn[rl])
        for (int x = 0; x < p->wx; x++)
            if ((x < t->camx || x >= t->camx + 256) && !k->row.ob[x]) { k->row.ob[x] = k->ob[(size_t)rl * W + x]; k->row.op[x] = k->op[(size_t)rl * W + x]; }
    unsigned skip = p->id == SNT_BATTLE && !k->two ? 0 : ~p->layers & 15u;
    snl_mix(u, &k->row, -t->camx, p->wx, skip, t->pic + (size_t)(p->hud_top + wl) * t->w);
}

/* the console's line `line` is about to be drawn */
static bool on_line(void *arg, Ppu *u, int line)
{
    SnTall *t = (SnTall *)arg;
    const SntProfile *p = t->p;
    SntWork *k = t->k;
    if (line == 1) {
        k->now = on_table(p, u);
        if (!k->now) return false;
        memset(k->drawn, 0, sizeof k->drawn);
        int slot = p->slot_ram ? sn_ram(t->sn)[p->slot_ram] % SNT_SLOTS : 0;
        int cam = camera(p, t->sn, u), camx = signed10(u->bgLayer[0].hScroll);
        if (camx >= 256 || camx < -64) camx = t->camx;      /* Jaki Crush: the score over the first lines */
        if (!t->table || slot != t->slot) {                 /* a new table */
            t->settle = 0;
            t->slot = slot;
            memset(k->okn, 0, (size_t)lines(p));
            k->fresh = true;
            k->tired = false;
            k->took = 0;
        }
        k->jumped = t->settle == 0 || cam - t->cam > 40 || t->cam - cam > 40;
        if (k->jumped) t->steady = 0; else t->steady++;
        t->settle++;
        if (cam != t->cam && !k->jumped) k->moving = 6;
        else if (k->moving) k->moving--;
        int bx = ball_x(p, sn_ram(t->sn)), by = ball_y(p, sn_ram(t->sn));
        k->bx = bx;
        k->by = by;
        t->cam = cam;
        t->camx = camx;
        if (p->id == SNT_BATTLE) {
            k->two = two_screens(u) || cam < 280;
            t->wy0 = k->two ? p->wy0 : 289;
            t->wy1 = p->wy1;
        }
        t->w = p->wx;
        t->h = p->hud_top + t->wy1 - t->wy0 + (p->id == SNT_BATTLE && !k->two ? 0 : p->hud_bottom);
        if (t->camx < 0 && p->wx == 256) t->camx = 0;
    }
    if (!k->now) return false;
    if (line == (p->line0 + p->line1) / 2) memcpy((uint8_t *)&k->regs + sizeof k->regs.snes, (uint8_t *)u + sizeof u->snes, offsetof(Ppu, frame) - sizeof u->snes + sizeof u->frame);
    if (line < p->line0 || line >= p->line1) return false;  /* the display: the screen's own */
    if (p->id == SNT_JAKI && (u->bgLayer[0].hScroll & 0x100)) return true;      /* the score passing over the table: its place is above it, and theirs is drawn as if out of the view */
    live_line(t, u, line);
    return true;
}

/* ---- the echoes */

static void word(uint8_t *r, int a, int v) { r[a] = (uint8_t)v; r[a + 1] = (uint8_t)(v >> 8); }

/* the ball held, or taken to its part */
static void hold(Echo *e)
{
    const SntProfile *p = e->t->p;
    uint8_t *r = sn_ram(e->sn);
    int x = p->pin_x, y = p->pin_y[e->part];
    if (p->id == SNT_BATTLE) {                              /* 8.8, the line's page apart; the speeds */
        word(r, 0x422, (x + 8) << 8);
        word(r, 0x420, (y + 12) << 8);
        r[0x402] = (uint8_t)((y + 12) >> 8);
        word(r, 0x410, 0);
        word(r, 0x412, 0);
    } else if (p->id == SNT_JAKI) {
        /* the camera goes with the ball's speed once it is near the screen's top or bottom: so it is driven, 7 lines a frame */
        int d = p->part[e->part] - e->cam;
        if (abs(d) < 10 || e->state == E_LIVES) e->near = true;
        if (e->near) d = 0;
        int v = d > 7 ? 7 : d < -7 ? -7 : d;
        word(r, 0x598, x + 6);
        word(r, 0x658, e->cam + (v < 0 ? 4 : v > 0 ? 150 : 70) + 6);
        word(r, 0x718, 0);
        word(r, 0x7D8, v * 256);
    } else {                                                /* 1/1024 of a pixel, 24 bits; the speeds */
        int X = (x << 10) + 7424, Y = (y << 10) + 7424;
        word(r, 0x36, X); r[0x38] = (uint8_t)(X >> 16);
        word(r, 0x39, Y); r[0x3B] = (uint8_t)(Y >> 16);
        word(r, 0x3C, 0);
        word(r, 0x3E, 0);
    }
}

static bool echo_line(void *arg, Ppu *u, int line)
{
    Echo *e = (Echo *)arg;
    const SntProfile *p = e->t->p;
    SntWork *k = e->t->k;
    if (line == 1) {
        e->now = on_table(p, u) && (!p->slot_ram || sn_ram(e->sn)[p->slot_ram] % SNT_SLOTS == e->t->slot);
        if (!e->now) return true;
        e->cam = camera(p, e->sn, u);
        int x = signed10(u->bgLayer[0].hScroll);
        if (x < 256 && x >= -64) e->camx = x < 0 && p->wx == 256 ? 0 : x;
        int bx = ball_x(p, sn_ram(e->sn)) - e->camx, by = ball_y(p, sn_ram(e->sn)) - e->cam;
        for (int i = 0; i < 256; i += 2)                    /* its ball: off the screen */
            for (int j = 0; j < 4; j++)
                if ((u->oam[i + 1] & 0xFF) == p->ball[j] && abs((u->oam[i] & 0xFF) - bx) < 12 && abs((u->oam[i] >> 8) - by) < 12) u->oam[i] = (uint16_t)(240 << 8 | (u->oam[i] & 0xFF));
    }
    if (!e->now || e->state != E_LIVES || line < p->line0 || line >= p->echo1) return true;
    int rl = e->cam + line - p->wy0;
    if (rl < 0 || rl >= lines(p) || (rl >= e->skip0 && rl < e->skip1)) return true;
    if (p->id == SNT_JAKI && (u->bgLayer[0].hScroll & 0x100)) return true;
    for (int b = 0; b < 2; b++) {
        snl_bg(u, b, u->bgLayer[b].hScroll - e->camx, line + u->bgLayer[b].vScroll, p->wx, e->row.px[b], e->row.pr[b]);
        uint8_t *o = e->bg[b] + (size_t)line * W;
        for (int x = 0; x < p->wx; x++) o[x] = (uint8_t)(e->row.px[b][x] | (e->row.pr[b][x] ? 0x80 : 0));
    }
    snl_obj(u, line - 1, e->camx, p->wx, e->row.ob, e->row.op, false);
    memcpy(e->ob + (size_t)line * W, e->row.ob, (size_t)p->wx);
    memcpy(e->op + (size_t)line * W, e->row.op, (size_t)p->wx);
    if (k->okn[rl])                                         /* the columns out of its screen: as last seen */
        for (int x = 0; x < p->wx; x++)
            if ((x < e->camx || x >= e->camx + 256) && !e->row.ob[x]) { e->row.ob[x] = k->ob[(size_t)rl * W + x]; e->row.op[x] = k->op[(size_t)rl * W + x]; }
    snl_mix(u, &e->row, -e->camx, p->wx, ~p->layers & 15u, e->rgb + (size_t)line * W);
    e->ok[line] = 1;
    return true;
}

/* a frame of an echo (on any thread) */
static void echo_run(Echo *e)
{
    const SntProfile *p = e->t->p;
    SntWork *k = e->t->k;
    Ppu *u = sn_ppu(e->sn);
    memset(e->ok, 0, sizeof e->ok);
    e->cam_was = e->cam;
    e->age++;
    hold(e);
    memcpy(u->cgram, k->cgram, sizeof u->cgram);            /* the light is the first machine's: its flashes, its fades */
    u->brightness = k->light;
    u->palDirty = true;
    /* the ball waits on the plunger, where the game holds it: it is launched first (the key held, let go) */
    if (e->state == E_TRAVELS && !e->near && e->still > 8) e->push = 90;
    if (e->push > 0) { e->push--; e->pad = e->push > 10 ? p->plunger : 0; }
    sn_set_pad(e->sn, e->pad);
    sn_run_frame(e->sn);
    if (!e->now) { if (++e->lost > 8) e->state = E_OFF; return; }
    e->lost = 0;
    if (e->state != E_TRAVELS) return;
    e->still = e->cam == e->cam_was ? e->still + 1 : 0;
    if (abs(e->cam - p->part[e->part]) <= 20 && e->still >= 6) e->state = E_LIVES;
    else if (e->age > 400 || e->still > 250)                 /* the game holds the ball itself now: later */
        { e->state = E_OFF; e->t->k->wait = 120; }
}

static void work(Crew *c, bool wait)
{
    pthread_mutex_lock(&c->m);
    for (;;) {
        while (wait && !c->quit && c->next >= c->jobs) pthread_cond_wait(&c->go, &c->m);
        if (c->quit || c->next >= c->jobs) break;
        Echo *e = c->job[c->next++];
        pthread_mutex_unlock(&c->m);
        echo_run(e);
        pthread_mutex_lock(&c->m);
        if (--c->left == 0) pthread_cond_signal(&c->done);
    }
    pthread_mutex_unlock(&c->m);
}

static void *worker(void *arg) { work((Crew *)arg, true); return NULL; }

static bool echoes_open(SnTall *t)
{
    SntWork *k = t->k;
    for (int i = 0; i < ECHOES; i++) {
        Echo *e = &k->echo[i];
        e->t = t;
        if (i < PARTS && i >= t->p->parts) continue;
        size_t n = (size_t)226 * W;
        e->sn = sn_twin(t->sn);
        e->rgb = (uint32_t *)malloc(n * sizeof(uint32_t));
        e->bg[0] = (uint8_t *)malloc(n * 4);
        if (!e->sn || !e->rgb || !e->bg[0]) return false;   /* no memory: the table as last seen */
        e->bg[1] = e->bg[0] + n;
        e->ob = e->bg[1] + n;
        e->op = e->ob + n;
        sn_set_mute(e->sn, true);
        sn_ppu(e->sn)->lineFn = echo_line;
        sn_ppu(e->sn)->lineArg = NULL;                      /* set at each frame: an echo changes places */
    }
    Crew *c = &k->crew;
    pthread_mutex_init(&c->m, NULL);
    pthread_cond_init(&c->go, NULL);
    pthread_cond_init(&c->done, NULL);
    c->made = true;
    while (c->threads < 2 && pthread_create(&c->th[c->threads], NULL, worker, c) == 0) c->threads++;
    return true;
}

static void echoes_free(SnTall *t)
{
    SntWork *k = t->k;
    Crew *c = &k->crew;
    if (c->made) {
        pthread_mutex_lock(&c->m);
        c->quit = true;
        pthread_cond_broadcast(&c->go);
        pthread_mutex_unlock(&c->m);
        for (int i = 0; i < c->threads; i++) pthread_join(c->th[i], NULL);
        pthread_mutex_destroy(&c->m);
        pthread_cond_destroy(&c->go);
        pthread_cond_destroy(&c->done);
    }
    for (int i = 0; i < ECHOES; i++) { sn_close(k->echo[i].sn); free(k->echo[i].rgb); free(k->echo[i].bg[0]); }
}

/* before the first machine's frame: the echoes of this frame are started */
static void echoes_start(SnTall *t)
{
    const SntProfile *p = t->p;
    SntWork *k = t->k;
    Crew *c = &k->crew;
    Echo *way = &k->echo[PARTS];
    if (k->tired) for (int i = 0; i < ECHOES; i++) k->echo[i].state = E_OFF;
    if (!k->echoes || k->tired || !t->table || (p->id == SNT_BATTLE && !k->two)) return;
    if (way->state == E_LIVES) {                            /* arrived: it takes the place of the old one */
        Echo old = k->echo[way->part];
        k->echo[way->part] = *way;
        *way = old;
        way->state = E_OFF;
        k->wait = 10;
    }
    if (k->wait > 0) k->wait--;
    if (way->state == E_OFF && !k->wait && t->settle > 30 && t->steady > 20) {
        int best = -1;
        for (int i = 0; i < p->parts; i++) {
            if (t->cam + 24 >= p->part[i] && t->cam - 24 <= p->part[i]) continue;      /* in view */
            if (best < 0 || (k->echo[best].state == E_LIVES && (k->echo[i].state != E_LIVES || k->echo[i].age > k->echo[best].age))) best = i;
        }
        if (best >= 0) {
            sn_copy(way->sn, t->sn);
            way->state = E_TRAVELS;
            way->part = best;
            way->age = way->still = way->lost = 0;
            way->near = false;
            way->push = 0;
            way->cam = t->cam;
            way->camx = t->camx;
            k->wait = 30;
        }
    }
    const Ppu *u = sn_ppu(t->sn);
    memcpy(k->cgram, u->cgram, sizeof k->cgram);
    k->light = u->brightness;
    int n = 0;
    for (int i = 0; i < ECHOES; i++) {
        Echo *e = &k->echo[i];
        if (e->state == E_OFF) continue;
        sn_ppu(e->sn)->lineArg = e;
        e->pad = sn_pad(t->sn) & p->flippers;
        e->skip0 = t->cam + p->line0 - p->wy0 + 24;
        e->skip1 = t->cam + p->line1 - p->wy0 - 24;
        c->job[n++] = e;
    }
    if (!n) return;
    pthread_mutex_lock(&c->m);
    c->jobs = c->left = n;
    c->next = 0;
    pthread_cond_broadcast(&c->go);
    pthread_mutex_unlock(&c->m);
}

/* after it: help with those left, wait for all; what they show goes in the record */
static void echoes_end(SnTall *t)
{
    const SntProfile *p = t->p;
    SntWork *k = t->k;
    Crew *c = &k->crew;
    if (!c->jobs) return;
    work(c, false);
    pthread_mutex_lock(&c->m);
    while (c->left > 0) pthread_cond_wait(&c->done, &c->m);
    c->jobs = c->next = 0;
    pthread_mutex_unlock(&c->m);
    if (!k->now) return;
    Map *m = &k->map[t->slot];
    for (int i = 0; i < PARTS; i++) {
        const Echo *e = &k->echo[i];
        if (e->state != E_LIVES) continue;
        for (int line = p->line0; line < p->echo1; line++) {
            if (!e->ok[line]) continue;
            int rl = e->cam + line - p->wy0, at = rl + p->wy0 - t->cam;
            if (at >= p->line0 && at < p->line1) continue;
            size_t o = (size_t)rl * W, q = (size_t)line * W, a = (size_t)(e->camx < 0 ? 0 : e->camx), z = (size_t)(e->camx + 256 > p->wx ? p->wx : e->camx + 256);
            for (int b = 0; b < 2; b++) memcpy(m->bg[b] + o, e->bg[b] + q, (size_t)p->wx);
            memcpy(k->ob + o + a, e->ob + q + a, z - a);
            memcpy(k->op + o + a, e->op + q + a, z - a);
            k->okn[rl] = 1;
            if (!m->known[rl]) { m->known[rl] = 1; k->changed = true; }
        }
    }
}

/* the echo that shows a line of the record, the furthest from the edges of its screen */
static const uint32_t *echo_row(const SnTall *t, int rl)
{
    const SntProfile *p = t->p;
    const uint32_t *best = NULL;
    int far = -1;
    for (int i = 0; i < p->parts; i++) {
        const Echo *e = &t->k->echo[i];
        int line = rl + p->wy0 - e->cam;
        if (e->state != E_LIVES || line < p->line0 || line >= p->echo1 || !e->ok[line]) continue;
        int d = line - p->line0 < p->echo1 - 1 - line ? line - p->line0 : p->echo1 - 1 - line;
        if (d > far) { far = d; best = e->rgb + (size_t)line * W; }
    }
    return best;
}

int snt_init(SnTall *t, const SntProfile *p, Sn *sn)
{
    memset(t, 0, sizeof *t);
    t->p = p;
    t->sn = sn;
    t->pic = (uint32_t *)calloc((size_t)SNT_W_MAX * SNT_H_MAX, sizeof(uint32_t));
    t->k = (SntWork *)calloc(1, sizeof(SntWork));
    if (!t->pic || !t->k || !p) return -1;
    size_t n = (size_t)lines(p) * W;
    SntWork *k = t->k;
    for (int i = 0; i < SNT_SLOTS; i++) {
        if (i && !p->slot_ram) break;
        for (int b = 0; b < 2; b++) if (!(k->map[i].bg[b] = (uint8_t *)calloc(n, 1))) return -1;
        if (!(k->map[i].known = (uint8_t *)calloc((size_t)lines(p), 1))) return -1;
    }
    k->ob = (uint8_t *)calloc(n, 1);
    k->op = (uint8_t *)calloc(n, 1);
    k->okn = (uint8_t *)calloc((size_t)lines(p), 1);
    if (!k->ob || !k->op || !k->okn) return -1;
    t->wy0 = p->wy0;
    t->wy1 = p->wy1;
    t->w = 256;
    t->h = 224;
    sn_ppu(sn)->lineFn = on_line;
    sn_ppu(sn)->lineArg = t;
    k->echoes = echoes_open(t);
    return 0;
}

void snt_free(SnTall *t)
{
    if (t->k) {
        echoes_free(t);
        for (int i = 0; i < SNT_SLOTS; i++) { free(t->k->map[i].bg[0]); free(t->k->map[i].bg[1]); free(t->k->map[i].known); }
        free(t->k->ob); free(t->k->op); free(t->k->okn);
        free(t->k);
    }
    free(t->pic);
    memset(t, 0, sizeof *t);
}

void snt_reset(SnTall *t)
{
    t->table = false;
    t->settle = t->steady = 0;
    for (int i = 0; t->k && i < ECHOES; i++) t->k->echo[i].state = E_OFF;
}

/* the table's lines out of the view */
static void far_lines(SnTall *t)
{
    const SntProfile *p = t->p;
    SntWork *k = t->k;
    Ppu *live = sn_ppu(t->sn);
    const Map *m = &k->map[t->slot];
    k->regs.palDirty = true;
    unsigned skip = p->id == SNT_BATTLE && !k->two ? 0 : ~p->layers & 15u;
    for (int wl = 0; wl < t->wy1 - t->wy0; wl++) {
        int line = wl + t->wy0 - t->cam;
        if (line >= p->line0 && line < p->line1 && k->drawn[line]) continue;
        uint32_t *o = t->pic + (size_t)(p->hud_top + wl) * t->w;
        int rl = wl + t->wy0 - p->wy0;
        const uint32_t *echo = echo_row(t, rl);
        if (echo) { memcpy(o, echo, (size_t)p->wx * sizeof *o); continue; }
        bool whole = p->id == SNT_BATTLE;                   /* the whole board in the video memory */
        if (!whole && !m->known[rl]) { memset(o, 0, (size_t)t->w * sizeof *o); continue; }
        for (int b = 0; b < 2; b++) {
            if (whole) { snl_bg(live, b, 0, wl + t->wy0, p->wx, k->row.px[b], k->row.pr[b]); continue; }
            const uint8_t *s = m->bg[b] + (size_t)rl * W;
            for (int x = 0; x < p->wx; x++) { k->row.px[b][x] = s[x] & 0x7F; k->row.pr[b][x] = s[x] >> 7; }
        }
        if (k->okn[rl]) { memcpy(k->row.ob, k->ob + (size_t)rl * W, (size_t)p->wx); memcpy(k->row.op, k->op + (size_t)rl * W, (size_t)p->wx); }
        else memset(k->row.ob, 0, (size_t)p->wx);
        snl_mix(&k->regs, &k->row, -t->camx, p->wx, skip, o);
    }
}

/* the fixed displays: rows of the screen, in the middle, their edges' colour beside them */
static void screen_rows(SnTall *t, int line, int n, int y)
{
    const uint32_t *s = sn_screen(t->sn);
    int x0 = (t->w - 256) / 2;
    for (int i = 0; i < n; i++) {
        uint32_t *o = t->pic + (size_t)(y + i) * t->w;
        const uint32_t *q = s + (size_t)(line - 1 + i) * 256;
        for (int x = 0; x < t->w; x++) o[x] = x < x0 ? q[0] : x < x0 + 256 ? q[x - x0] : q[255];
    }
}

static void displays(SnTall *t)
{
    const SntProfile *p = t->p;
    SntWork *k = t->k;
    Ppu *live = sn_ppu(t->sn);
    if (p->id == SNT_JAKI) {                                /* the score's place in the map, whether it is on the screen or not */
        for (int y = 0; y < p->hud_top; y++) {
            snl_bg(live, 0, 256, y + 7, 256, k->row.px[0], k->row.pr[0]);
            uint32_t *o = t->pic + (size_t)y * t->w;
            for (int x = 0; x < 256; x++) o[x] = k->row.px[0][x] ? k->regs.pal[k->row.px[0][x]] : 0;
        }
    } else if (p->id == SNT_BATTLE) {
        if (!k->two) return;
        for (int y = 0; y < p->hud_bottom; y++) {           /* the third background's last rows, and the sprites of the score */
            int line = 193 + y;
            snl_bg(live, 2, k->regs.bgLayer[2].hScroll, line + k->regs.bgLayer[2].vScroll, 256, k->row.px[2], k->row.pr[2]);
            uint32_t *o = t->pic + (size_t)(t->h - p->hud_bottom + y) * t->w;
            for (int x = 0; x < 256; x++) o[x] = k->row.px[2][x] ? k->regs.pal[k->row.px[2][x]] : 0;
        }
    } else screen_rows(t, p->line1, p->hud_bottom, t->h - p->hud_bottom);
}

static int64_t now_us(void)
{
    struct timespec s;
    clock_gettime(CLOCK_MONOTONIC, &s);
    return (int64_t)s.tv_sec * 1000000 + s.tv_nsec / 1000;
}

void snt_run_frame(SnTall *t)
{
    SntWork *k = t->k;
    int64_t from = now_us();
    k->now = false;
    echoes_start(t);
    sn_run_frame(t->sn);
    echoes_end(t);
    if (k->fresh || !k->now) for (int i = 0; i < ECHOES; i++) k->echo[i].state = E_OFF;
    k->fresh = false;
    if (k->now) {
        t->table = true;
        far_lines(t);
        displays(t);
        /* a phone too slow for the echoes does without: the game's speed first (until the next table) */
        int us = (int)(now_us() - from);
        k->took += ((us < 40000 ? us : 40000) - k->took) / 64;
        if (k->took > SLOW) k->tired = true;
        return;
    }
    t->table = false;
    t->settle = 0;
    t->w = 256;
    t->h = 224;
    memcpy(t->pic, sn_screen(t->sn), 256 * 224 * sizeof(uint32_t));
}

void snt_layout_size(const SnTall *t, int *w, int *h)
{
    const SntProfile *p = t->p;
    *w = p->wx;
    *h = p->hud_top + lines(p) + p->hud_bottom;
}

bool snt_edges(const SnTall *t, int *y0, int *y1, bool *left, bool *right)
{
    if (!t->table) return false;
    *y0 = t->p->hud_top;
    *y1 = *y0 + t->wy1 - t->wy0;
    *left = *right = true;
    return true;
}

int snt_focus_y(const SnTall *t)
{
    if (!t->table) return -1;
    int y = t->p->hud_top + t->cam + (t->p->line0 + t->p->line1) / 2 - t->wy0;
    return y < 0 ? 0 : y >= t->h ? t->h - 1 : y;
}

/* ---- the records in a file: "SNTM", lines, columns, then each table: its lines known, their pixels in runs */
static size_t rle(const uint8_t *s, size_t n, uint8_t *o)
{
    size_t k = 0;
    for (size_t i = 0; i < n;) {
        size_t j = i + 1;
        while (j < n && j - i < 255 && s[j] == s[i]) j++;
        if (o) { o[k] = (uint8_t)(j - i); o[k + 1] = s[i]; }
        k += 2;
        i = j;
    }
    return k;
}

uint8_t *snt_memo_save(SnTall *t, size_t *size, bool always)
{
    const SntProfile *p = t->p;
    SntWork *k = t->k;
    if (!p || p->id == SNT_BATTLE || (!always && !k->changed)) return NULL;
    size_t cap = 8, n = (size_t)lines(p), w = (size_t)p->wx;
    for (int pass = 0; pass < 2; pass++) {
        static uint8_t *o;
        size_t at = 8;
        if (pass) {
            o = (uint8_t *)malloc(cap);
            if (!o) return NULL;
            memcpy(o, "SNTM", 4);
            o[4] = (uint8_t)(n >> 8); o[5] = (uint8_t)n; o[6] = (uint8_t)(w / 8); o[7] = 1;
        }
        for (int i = 0; i < SNT_SLOTS && k->map[i].known; i++) {
            if (pass) memcpy(o + at, k->map[i].known, n);
            at += n;
            for (size_t l = 0; l < n; l++)
                for (int b = 0; k->map[i].known[l] && b < 2; b++) at += rle(k->map[i].bg[b] + l * W, w, pass ? o + at : NULL);
        }
        cap = at;
        if (pass) { k->changed = false; *size = at; return o; }
    }
    return NULL;
}

void snt_memo_load(SnTall *t, const uint8_t *d, size_t size)
{
    const SntProfile *p = t->p;
    SntWork *k = t->k;
    size_t n = p ? (size_t)lines(p) : 0, w = p ? (size_t)p->wx : 0, at = 8;
    if (!p || size < 8 || memcmp(d, "SNTM", 4) || (size_t)(d[4] << 8 | d[5]) != n || d[6] != w / 8 || d[7] != 1) return;
    for (int i = 0; i < SNT_SLOTS && k->map[i].known; i++) {
        if (at + n > size) return;
        const uint8_t *kn = d + at;
        at += n;
        for (size_t l = 0; l < n; l++) {
            if (!kn[l]) continue;
            uint8_t row[2][W];
            for (int b = 0; b < 2; b++)
                for (size_t x = 0; x < w;) {
                    if (at + 2 > size || !d[at] || x + d[at] > w) return;
                    memset(row[b] + x, d[at + 1], d[at]);
                    x += d[at];
                    at += 2;
                }
            if (k->map[i].known[l]) continue;               /* seen since: as it is now */
            for (int b = 0; b < 2; b++) memcpy(k->map[i].bg[b] + l * W, row[b], w);
            k->map[i].known[l] = 1;
        }
    }
}
