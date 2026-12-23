/* battle.c - see battle.h */
#include "battle.h"
#include "snline.h"
#include "lakesnes/ppu.h"
#include "../core/crew.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/*
 * $0431 is the board: 0 to 3 Kamen Rider's, 4 to 7 Gundam's, 8 to 11 Ultraman's, 12 to 15 Loa's, from the bottom up, the last
 * of each the enemy's; from 16 the bonus boards and the end of a ball. A board of one screen is at scroll 288 of the background
 * (two of Loa's sway by 2 or 3 lines); board 4 goes from 64 to 288. The ball above the line 262 (40 on board 4) is taken to the
 * board above, under 500 to the one below: $0431 changes, two or three frames are black, two dark, then the board is there.
 */
#define STAGES 4
#define FLOORS 3
#define SCR 224                     /* rows of a screen */
#define HUD 32                      /* the display under the table: the screen's last lines, from HUD_LINE */
#define HUD_LINE 191
#define PLACES 4                    /* where an echo's ball is held: each floor, and the upper half of Gundam's first */
#define SLOW 13000                  /* microseconds a frame: a phone too slow for the echoes */
#define GUNDAM 4

enum { E_OFF, E_TRAVELS, E_LIVES };

typedef struct {
    Bat *b;
    Sn *sn;
    int state, board, age;
    int hold_y;                     /* the ball's line there */
    bool now;                       /* this frame shows its board */
    bool over;                      /* on its way: it has been on the board above */
    int cam;
    uint16_t pad;
    uint32_t *rgb;                  /* its lines */
    bool ok[SCR];
    SnlRow row;
} Echo;

struct Bat {
    SnTall *t;
    Echo e[PLACES];
    Sn *snap[2];                    /* the machine a few frames ago, and a few more: the board the ball leaves goes on from there */
    int snap_n, snap_at;
    uint32_t *floor[STAGES][FLOORS];        /* the boards as last seen, at full light */
    uint32_t hud[HUD * 256];
    int board;                      /* where the ball is (-1: none yet) */
    int seen;                       /* this frame: the board drawn (-1: another picture) */
    int cam, stage;
    int quiet;                      /* frames since the ball went from a board to another */
    int settle, wait;
    int light;                      /* the screen's, 0 to 15 */
    bool stack;                     /* the picture is the tower */
    bool tired;
    int took;
    SnlRow row;
    Crew crew;
};

static bool in_tower(int board) { return board >= 0 && board < STAGES * 4 && board % 4 < FLOORS; }
static int screens(int board) { return board == GUNDAM ? 2 : 1; }
static int stage_rows(int stage) { return (FLOORS + (stage == GUNDAM / 4)) * SCR; }

/* the first row of a board in the picture */
static int row_of(int board)
{
    int y = 0;
    for (int f = FLOORS - 1; f > board % 4; f--) y += screens(board / 4 * 4 + f) * SCR;
    return y;
}

/* one of the boards is on the screen */
static bool is_board(const Ppu *u)
{
    int v = u->bgLayer[0].vScroll & 1023;
    return u->mode == 1 && !u->forcedBlank && u->bgLayer[0].tilemapAdr == 0x4000 && u->bgLayer[1].tilemapAdr == 0x4800 &&
           u->bgLayer[2].tilemapAdr == 0x5C00 && u->bgLayer[0].tilemapHigher && v >= 56 && v <= 300;
}

/* the board's row that the screen's line shows: a board that sways does so in its own place, as on the console */
static int board_row(int board, int cam, int line) { return screens(board) == 2 ? cam - 64 + line - 1 : line - 1; }

/* a line of the board as the console draws it, at full light; the display (the third background's last lines) left out */
static void draw_line(Ppu *u, SnlRow *r, int line, bool tall, bool third, uint32_t *out)
{
    int light = u->brightness;
    if (light != 15) { u->brightness = 15; u->palDirty = true; }
    for (int k = 0; k < (third ? 3 : 2); k++) {
        int y = line + u->bgLayer[k].vScroll;
        /* a board that sways (its rows are 289 to 511): past its edges, the rows beside them again; on the console that is the
         * edge of the screen, here a dark line between two boards */
        if (k < 2 && y >= 512 && y < 520) y = 1023 - y;
        if (k < 2 && y < 289 && y > 280 && !tall) y = 577 - y;
        snl_bg(u, k, k < 2 ? 0 : u->bgLayer[k].hScroll, y, 256, r->px[k], r->pr[k]);
    }
    snl_obj(u, line - 1, 0, 256, r->ob, r->op, false);
    snl_mix(u, r, 0, 256, third ? 8u : 12u, out);
    if (light != 15) { u->brightness = (uint8_t)light; u->palDirty = true; }
}

/* ---- the first machine */

static bool on_line(void *arg, Ppu *u, int line)
{
    Bat *b = (Bat *)arg;
    if (line == 1) {
        int board = sn_ram(b->t->sn)[0x431];
        b->seen = -1;
        if (!is_board(u)) return false;
        if (board != b->board) b->quiet = in_tower(board) && in_tower(b->board) && b->stack && board / 4 == b->board / 4 ? 0 : 99;
        b->cam = u->bgLayer[0].vScroll & 1023;
        b->light = u->brightness;
        b->seen = board;
        /* a board just come to is dark for two frames: as it was seen, until it is lit */
        if (in_tower(board) && b->quiet < 10 && u->brightness < 15) b->seen = -2;
    }
    if (b->seen == -2) return true;
    if (!in_tower(b->seen)) return false;                   /* the enemy's, a bonus: the screen's own */
    uint32_t *f = b->floor[b->seen / 4][b->seen % 4], none[256];
    int r = board_row(b->seen, b->cam, line);
    draw_line(u, &b->row, line, screens(b->seen) == 2, line < HUD_LINE, r >= 0 && r < screens(b->seen) * SCR ? f + (size_t)r * 256 : none);
    if (line >= HUD_LINE && line < HUD_LINE + HUD) {
        snl_bg(u, 2, u->bgLayer[2].hScroll, line + u->bgLayer[2].vScroll, 256, b->row.px[2], b->row.pr[2]);
        const uint8_t *q = b->row.px[2];
        uint32_t *o = b->hud + (size_t)(line - HUD_LINE) * 256;
        for (int x = 0; x < 256; x++) o[x] = q[x] ? u->pal[q[x]] : 0;
    }
    return true;
}

/* ---- the echoes */

static void word(uint8_t *r, int a, int v) { r[a] = (uint8_t)v; r[a + 1] = (uint8_t)(v >> 8); }

/* the ball: 8.8, its line's page apart, 8 and 12 from its sprite's corner; its speeds */
static void put_ball(uint8_t *r, int x, int y, int vy)
{
    word(r, 0x422, (x + 8) << 8);
    word(r, 0x420, (y + 12) << 8);
    r[0x402] = (uint8_t)((y + 12) >> 8);
    word(r, 0x410, 0);
    word(r, 0x412, vy);
}

static bool echo_line(void *arg, Ppu *u, int line)
{
    Echo *e = (Echo *)arg;
    if (!e) return true;
    if (line == 1) {
        const uint8_t *r = sn_ram(e->sn);
        e->now = is_board(u) && u->brightness == 15 && r[0x431] == e->board;
        if (!e->now) return true;
        e->cam = u->bgLayer[0].vScroll & 1023;
        int bx = r[0x423] - 8, by = (r[0x421] | r[0x402] << 8) - 12 - e->cam;
        for (int i = 0; i < 256; i += 2)                    /* its ball: off the screen (at first the list still has it where it was) */
            if ((u->oam[i + 1] & 0xFF) == 0x42 && (e->age < 5 || (abs((u->oam[i] & 0xFF) - bx) < 12 && abs((u->oam[i] >> 8) - by) < 12))) u->oam[i] = (uint16_t)(240 << 8 | (u->oam[i] & 0xFF));
    }
    if (!e->now || line > SCR) return true;
    draw_line(u, &e->row, line, screens(e->board) == 2, false, e->rgb + (size_t)(line - 1) * 256);
    e->ok[line - 1] = true;
    return true;
}

/* a frame of an echo (on any thread): its ball goes to its board, then stays between the flippers, where nothing passes */
static void echo_run(void *job)
{
    Echo *e = (Echo *)job;
    uint8_t *r = sn_ram(e->sn);
    int board = r[0x431];
    memset(e->ok, 0, sizeof e->ok);
    e->now = false;
    e->age++;
    if (board / 4 != e->board / 4 || !in_tower(board)) { e->state = E_OFF; return; }
    /* Gundam's first, its upper half: come into from above, as the camera does not follow a ball that is on the plunger */
    if (e->state == E_TRAVELS && e->hold_y < 200 && board == GUNDAM && !e->over) put_ball(r, 120, 38, -0x300);
    else if (e->state == E_TRAVELS && e->hold_y < 200 && board == GUNDAM + 1) { e->over = true; put_ball(r, 120, 508, 0x300); }
    else if (board == e->board) put_ball(r, 120, e->hold_y, 0);
    else if (e->state == E_LIVES) { e->state = E_OFF; return; }                /* something took its ball */
    else if (board < e->board) put_ball(r, 120, board == GUNDAM ? 38 : 262, -0x300);
    else put_ball(r, 120, 508, 0x300);
    sn_set_pad(e->sn, e->pad);
    sn_run_frame(e->sn);
    if (e->now && (e->hold_y > 200 || e->over)) e->state = E_LIVES;
    else if (e->age > 90) e->state = E_OFF;
}

/* the place `i` of a stage: its board, or -1 */
static int place(int stage, int i, int *hold_y)
{
    *hold_y = i == 3 ? 112 : 486;
    if (i == 3) return stage == GUNDAM / 4 ? GUNDAM : -1;
    return stage * 4 + i;
}

static bool in_view(const Bat *b, int i) { return b->board % 4 == (i == 3 ? 0 : i) && (screens(b->board) == 1 || (i == 3) == (b->cam < 176)); }

/* before the first machine's frame */
static void echoes_start(Bat *b)
{
    if (b->tired || !b->stack || !in_tower(b->board)) return;
    if (b->wait > 0) b->wait--;
    for (int i = 0; i < PLACES; i++) {
        Echo *e = &b->e[i];
        int y, board = place(b->stage, i, &y);
        if (board < 0 || in_view(b, i)) continue;           /* the one in view waits, as it is */
        /* Gundam's first: the half out of view is of the ball's own board, its creatures go on without the echo: made again */
        bool old = board == b->board && e->state == E_LIVES && e->age > 240;
        if (e->state == E_OFF || e->board != board || old) {
            if (b->wait || b->settle < 4 || b->quiet < 20) { if (!old || e->board != board) continue; }
            else {
                sn_copy(e->sn, b->t->sn);
                e->state = E_TRAVELS;
                e->board = board;
                e->hold_y = y;
                e->age = 0;
                e->over = false;
                b->wait = 4;
            }
        }
        sn_ppu(e->sn)->lineArg = e;
        e->pad = sn_pad(b->t->sn) & (SN_LEFT | SN_A | SN_X | SN_Y | SN_START);          /* (a pause: theirs too) */
        crew_job(&b->crew, e);
    }
    crew_start(&b->crew);
}

/* the ball has left a board: its echo is the machine as it was just before */
static void leave(Bat *b, int board)
{
    Sn **s = &b->snap[b->snap_at];                          /* the older of the two */
    if (b->tired || b->snap_n < 2 || sn_ram(*s)[0x431] != board) return;
    for (int i = 0; i < PLACES; i++) {
        Echo *e = &b->e[i];
        int y;
        if (place(b->stage, i, &y) != board) continue;
        sn_copy(e->sn, *s);
        e->state = E_LIVES;
        e->board = board;
        e->hold_y = y;
        e->age = 0;
    }
}

/* what the echoes show, in the boards' pictures */
static void echoes_end(Bat *b)
{
    if (!crew_finish(&b->crew)) return;
    for (int i = 0; i < PLACES; i++) {
        const Echo *e = &b->e[i];
        if (e->state != E_LIVES || !e->now || e->board / 4 != b->stage) continue;
        for (int l = 0; l < SCR; l++) {
            int r = board_row(e->board, e->cam, l + 1);
            if (!e->ok[l] || r < 0 || r >= screens(e->board) * SCR) continue;
            if (e->board == b->seen && r >= board_row(b->seen, b->cam, 1) && r <= board_row(b->seen, b->cam, SCR)) continue;     /* the game's own */
            memcpy(b->floor[b->stage][e->board % 4] + (size_t)r * 256, e->rgb + (size_t)l * 256, 256 * sizeof(uint32_t));
        }
    }
}

/* ---- a frame */

static int64_t now_us(void)
{
    struct timespec s;
    clock_gettime(CLOCK_MONOTONIC, &s);
    return (int64_t)s.tv_sec * 1000000 + s.tv_nsec / 1000;
}

static void rows_out(uint32_t *o, const uint32_t *s, int rows, int light)
{
    if (light >= 15) { memcpy(o, s, (size_t)rows * 256 * sizeof *o); return; }
    for (int i = 0; i < rows * 256; i++) {
        uint32_t c = s[i];
        o[i] = ((c >> 16 & 255) * (uint32_t)light / 15) << 16 | ((c >> 8 & 255) * (uint32_t)light / 15) << 8 | (c & 255) * (uint32_t)light / 15;
    }
}

void bat_run_frame(Bat *b)
{
    SnTall *t = b->t;
    int64_t from = now_us();
    b->seen = -1;
    if (b->quiet < 99) b->quiet++;
    echoes_start(b);
    sn_run_frame(t->sn);
    echoes_end(b);
    int board = b->seen >= 0 ? b->seen : sn_ram(t->sn)[0x431];
    /* on its way from a board to another: some frames without a picture, the tower stays */
    bool between = b->stack && b->seen < 0 && in_tower(board) && board / 4 == b->stage && (b->quiet < 12 || board != b->board);
    if (b->seen < 0 && !between) {                          /* another screen */
        b->stack = t->table = false;
        b->settle = b->snap_n = 0;
        b->quiet = 99;
        t->w = 256;
        t->h = SCR;
        memcpy(t->pic, sn_screen(t->sn), 256 * SCR * sizeof(uint32_t));
        return;
    }
    if (board != b->board) {
        if (between || (b->stack && b->quiet < 10)) { leave(b, b->board); b->quiet = 0; }
        else if (board / 4 != b->board / 4 && board < STAGES * 4) for (int i = 0; i < PLACES; i++) b->e[i].state = E_OFF;
        b->snap_n = 0;
        b->board = board;
    }
    if (!t->table) { b->tired = false; b->took = 0; }
    t->table = true;
    t->w = 256;
    if (!in_tower(board)) {                                 /* a board alone */
        b->stack = false;
        b->settle = 0;
        t->h = SCR;
        memcpy(t->pic, sn_screen(t->sn), 256 * SCR * sizeof(uint32_t));
        return;
    }
    if (!b->stack) b->settle = 0;
    b->stack = true;
    b->settle++;
    if (b->stage != board / 4) for (int i = 0; i < PLACES; i++) b->e[i].state = E_OFF;
    b->stage = board / 4;
    int light = b->quiet < 12 ? 15 : b->light;
    for (int f = 0; f < FLOORS; f++) rows_out(t->pic + (size_t)row_of(b->stage * 4 + f) * 256, b->floor[b->stage][f], screens(b->stage * 4 + f) * SCR, light);
    t->h = stage_rows(b->stage) + HUD;
    rows_out(t->pic + (size_t)(t->h - HUD) * 256, b->hud, HUD, light);
    if (b->seen >= 0 && b->quiet > 20 && b->settle % 4 == 0 && !b->tired) {
        sn_copy(b->snap[b->snap_at], t->sn);
        b->snap_at ^= 1;
        if (b->snap_n < 2) b->snap_n++;
    }
    int us = (int)(now_us() - from);                        /* a phone too slow does without the echoes: the game's speed first */
    b->took += ((us < 40000 ? us : 40000) - b->took) / 64;
    if (b->took > SLOW) b->tired = true;
}

int bat_rows(const Bat *b) { return b->stack ? stage_rows(b->stage) : SCR; }
int bat_height(const Bat *b) { return stage_rows(b->stage) + HUD; }

int bat_focus_y(const Bat *b)
{
    return !b->stack ? SCR / 2 : row_of(b->board) + (screens(b->board) == 2 ? b->cam - 64 : 0) + SCR / 2;
}

int bat_info(const Bat *b, char *out, size_t n)
{
    int alive = 0;
    size_t k = (size_t)snprintf(out, n, "board %d stack %d quiet %d light %d tired %d |", b->board, b->stack, b->quiet, b->light, b->tired);
    for (int i = 0; i < PLACES; i++) {
        alive += b->e[i].state == E_LIVES;
        if (k < n) k += (size_t)snprintf(out + k, n - k, " %d:%d/%d age %d cam %d", i, b->e[i].state, b->e[i].board, b->e[i].age, b->e[i].cam);
    }
    return alive;
}

void bat_reset(Bat *b)
{
    for (int i = 0; i < PLACES; i++) b->e[i].state = E_OFF;
    b->stack = b->t->table = false;
    b->snap_n = b->settle = 0;
    b->board = -1;
    b->quiet = 99;
}

Bat *bat_init(SnTall *t)
{
    Bat *b = (Bat *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->t = t;
    bool ok = true;
    for (int s = 0; s < STAGES; s++)
        for (int f = 0; f < FLOORS; f++) ok = (b->floor[s][f] = (uint32_t *)calloc((size_t)screens(s * 4 + f) * SCR * 256, sizeof(uint32_t))) && ok;
    for (int i = 0; i < PLACES; i++) {
        ok = (b->e[i].sn = sn_twin(t->sn)) && (b->e[i].rgb = (uint32_t *)calloc((size_t)SCR * 256, sizeof(uint32_t))) && ok;
        b->e[i].b = b;
    }
    for (int i = 0; i < 2; i++) ok = (b->snap[i] = sn_twin(t->sn)) && ok;
    if (!ok) { bat_free(b); return NULL; }
    for (int i = 0; i < PLACES; i++) {
        sn_set_mute(b->e[i].sn, true);
        sn_ppu(b->e[i].sn)->lineFn = echo_line;
    }
    sn_ppu(t->sn)->lineFn = on_line;
    sn_ppu(t->sn)->lineArg = b;
    crew_open(&b->crew, echo_run);
    bat_reset(b);
    return b;
}

void bat_free(Bat *b)
{
    if (!b) return;
    crew_close(&b->crew);
    for (int i = 0; i < PLACES; i++) { if (b->e[i].sn) sn_close(b->e[i].sn); free(b->e[i].rgb); }
    for (int i = 0; i < 2; i++) if (b->snap[i]) sn_close(b->snap[i]);
    for (int s = 0; s < STAGES; s++) for (int f = 0; f < FLOORS; f++) free(b->floor[s][f]);
    free(b);
}
