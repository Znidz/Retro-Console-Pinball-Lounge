/* battle.c - see battle.h */
#include "battle.h"
#include "snline.h"
#include "lakesnes/ppu.h"
#include "../core/crew.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/*
 * $0431 is the board: 0 to 3 Kamen Rider's, 4 to 7 Gundam's, 8 to 11 Ultraman's, 12 to 15 Loa's, from the bottom up, the last
 * of each the enemy's; from 16 the bonus boards and the end of a ball. A board of one screen is at scroll 288 of the background
 * (two of Loa's sway by 2 or 3 lines); board 4 goes from 64 to 288. The ball above the line 262 (40 on board 4) is taken to the
 * board above, under 500 to the one below: $0431 changes, two or three frames are black, two dark, then the board is there.
 *
 * The ball goes on through these frames, in the same column and as fast, its line 9 to 17 rows behind where it would be. But
 * between two boards the console's screen does not show it: it is past the edge of one, then of the other (it was seen to go
 * out, and to come back elsewhere: the user's video). So there it is drawn here, on the tower, at the place the game's memory
 * has for it, the rows it lost given back little by little (3.11).
 */
#define STAGES 4
#define FLOORS 3
#define SCR 224                     /* rows of a screen */
#define HUD 32                      /* the display under the table: the screen's last lines, from HUD_LINE */
#define HUD_LINE 191
#define PLACES 4                    /* where an echo's ball is held: each floor, and the upper half of Gundam's first */
#define SLOW 13000                  /* microseconds a frame: a phone too slow for the echoes */
#define GUNDAM 4
#define LEAD 56                     /* rows from the next board where the view starts to go there */
#define BALL 16                     /* its sprite */

enum { E_OFF, E_TRAVELS, E_LIVES };

typedef struct {
    Bat *b;
    Sn *sn;
    int state, board, age;
    int hold_y;                     /* the ball's line there */
    bool now;                       /* this frame shows its board */
    bool far;                       /* 4.3: out of the part shown: it takes its turn, and is then drawn whole */
    bool over;                      /* on its way: it has been on the board above */
    int cam;
    uint16_t pad;
    uint32_t *rgb;                  /* its lines */
    bool ok[SCR];
    uint64_t was[SCR + 1];          /* 4.3: what each line was made of (draw_line) */
    bool same[SCR];                 /* it is as the frame before */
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
    /* the ball in this frame's picture (its place in memory as the frame begins): its board, its corner on the board */
    int ball_board, ball_x, ball_y, ball_dy;
    float lag;                      /* rows it is drawn away from there, for a while after a change of board */
    bool mine;                      /* it is drawn here, not by the console */
    int kept;                       /* the sprite moved off the screen for this frame, -1: none */
    uint16_t kept_y;
    uint32_t ball[BALL * BALL];     /* its look; NONE: clear */
    bool ball_ok;
    bool stack;                     /* the picture is the tower */
    bool tired;
    int took;
    uint64_t was[SCR + 1];
    int was_seen;
    SnlRow row;
    Crew crew;
    int shown;                      /* the light the picture was made with */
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

/* 4.3: the picture's row is one of those to show */
static bool wanted(const Bat *b, int row) { return b->t->row1 == 0 || (row >= b->t->row0 && row < b->t->row1); }
/* a board (its first screen, Gundam's second too) has rows to show */
static bool wanted_any(const Bat *b, int row, int n) { return b->t->row1 == 0 || (row < b->t->row1 && row + n > b->t->row0); }

/* the board's row that the screen's line shows: a board that sways does so in its own place, as on the console */
static int board_row(int board, int cam, int line) { return screens(board) == 2 ? cam - 64 + line - 1 : line - 1; }

/* a line of the board as the console draws it, at full light; the display (the third background's last lines) left out */
/* 4.3: a line without sprites whose registers, patterns, maps and colours are those of the last time is there already: *was. True: so it was */
static uint64_t mixed(uint64_t h, const void *d, size_t n)
{
    const uint8_t *p = (const uint8_t *)d;
    for (; n >= 8; p += 8, n -= 8) { uint64_t w; memcpy(&w, p, 8); h = (h ^ w) * 1099511628211u; h ^= h >> 29; }
    uint64_t w = 0;
    memcpy(&w, p, n);
    return (h ^ w) * 1099511628211u;
}

/* A line of a board without its sprites, or with them. `was`: what this line was made of the last time; if nothing changed
 * it is not drawn again (4.3) */
static bool draw_line(Ppu *u, SnlRow *r, int line, bool tall, bool third, uint32_t *out, uint64_t *was)
{
    if (!snl_obj(u, line - 1, 0, 256, r->ob, r->op, false)) {
        uint64_t k = mixed((uint64_t)(uintptr_t)out, &u->bgLayer, sizeof u->bgLayer);
        k = mixed(k, &u->layer, sizeof u->layer);
        k = mixed(k, &u->windowLayer, offsetof(Ppu, evenFrame) - offsetof(Ppu, windowLayer));
        k = ((k ^ u->changes) * 1099511628211u ^ (uint64_t)(line * 4 + tall * 2 + third)) | 1;
        if (*was == k) return true;
        *was = k;
    } else *was = 0;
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
    snl_mix(u, r, 0, 256, third ? 8u : 12u, out);
    if (light != 15) { u->brightness = (uint8_t)light; u->palDirty = true; }
    return false;
}

/* ---- the ball between two boards */

#define NONE 0x01000000u

/* its place as the frame begins: the one this frame's sprites have */
static void ball_read(Bat *b)
{
    const uint8_t *r = sn_ram(b->t->sn);
    int board = r[0x431], x = r[0x423] - 8, y = (r[0x421] | r[0x402] << 8) - 12 - (screens(board) == 2 ? 60 : 284);
    if (in_tower(board) && in_tower(b->ball_board) && b->stack && board / 4 == b->ball_board / 4) {
        int was = row_of(b->ball_board) + b->ball_y, now = row_of(board) + y;
        if (board != b->ball_board) {                       /* where it would be, had it gone on */
            b->lag += (float)(was + b->ball_dy - now);
            if (b->lag > 32 || b->lag < -32) b->lag = 0;    /* sent somewhere else */
        } else {
            b->ball_dy = now - was;
            b->lag *= 0.9f;
            if (b->lag < 0.5f && b->lag > -0.5f) b->lag = 0;
        }
    } else b->lag = 0;
    b->ball_board = board;
    b->ball_x = x;
    b->ball_y = y;
}

/* its rows in the picture */
static int ball_row(const Bat *b) { return row_of(b->ball_board) + b->ball_y + (int)(b->lag < 0 ? b->lag - 0.5f : b->lag + 0.5f); }

/* the sprite's look, from the video memory */
static void ball_look(Bat *b, const Ppu *u, uint16_t attr)
{
    for (int y = 0; y < BALL; y++)
        for (int x = 0; x < BALL; x++) {
            int c = attr & 0x4000 ? BALL - 1 - x : x, l = attr & 0x8000 ? BALL - 1 - y : y;
            uint16_t a = (uint16_t)((attr & 0x100 ? u->objTileAdr2 : u->objTileAdr1) + ((attr & 0xFF) + (l >> 3) * 16 + (c >> 3)) * 16 + (l & 7));
            uint16_t p = u->vram[a & 0x7FFF], q = u->vram[(a + 8) & 0x7FFF];
            int s = 7 - (c & 7), v = (p >> s & 1) | (p >> (8 + s) & 1) << 1 | (q >> s & 1) << 2 | (q >> (8 + s) & 1) << 3;
            uint16_t k = u->cgram[128 + (attr >> 9 & 7) * 16 + v];
            int R = k & 31, G = k >> 5 & 31, B = k >> 10 & 31;
            b->ball[y * BALL + x] = v ? (uint32_t)(R << 3 | R >> 2) << 16 | (uint32_t)(G << 3 | G >> 2) << 8 | (uint32_t)(B << 3 | B >> 2) : NONE;
        }
    b->ball_ok = true;
}

/* near an edge of its board, or still behind: the console's own is left out of the board's lines, for this frame */
static void ball_take(Bat *b, Ppu *u)
{
    int edge = screens(b->ball_board) * SCR - BALL, sy = b->ball_y - (screens(b->ball_board) == 2 ? b->cam - 64 : 0);
    b->kept = -1;
    b->mine = false;
    if (b->ball_board != b->seen) return;
    int best = -1, near = 15;
    for (int i = 0; i < 256; i += 2) {                      /* (a frame the game was too slow for has the sprites of the one before) */
        if ((u->oam[i + 1] & 0xFF) != 0x42) continue;
        int dx = abs((u->oam[i] & 0xFF) - b->ball_x), dy = abs((int8_t)((u->oam[i] >> 8) - sy)), d = dx > dy ? dx : dy;
        if (d < near) { near = d; best = i; }
    }
    if (best < 0) return;
    if (u->brightness == 15) ball_look(b, u, u->oam[best + 1]);
    b->ball_x = u->oam[best] & 0xFF;
    b->ball_y += (int8_t)((u->oam[best] >> 8) - sy);        /* (a board that sways: its sprites with it) */
    if (b->ball_y >= 0 && (b->ball_y <= edge || b->ball_board % 4 == 0) && b->lag == 0) return;     /* (below the lowest: the end of the ball) */
    b->kept = best;
    b->kept_y = u->oam[best];
    u->oam[best] = (uint16_t)(240 << 8 | (u->oam[best] & 0xFF));
    b->mine = true;
}

/* The ball over the whole tower, so that it is seen between two boards too, as dark as the screen is */
static void ball_draw(const Bat *b, int light)
{
    int y0 = ball_row(b);
    for (int y = 0; y < BALL; y++)
        for (int x = 0; x < BALL; x++) {
            uint32_t c = b->ball[y * BALL + x];
            if (c == NONE || y0 + y < 0 || y0 + y >= stage_rows(b->stage) || b->ball_x + x < 0 || b->ball_x + x >= 256) continue;
            b->t->pic[(size_t)(y0 + y) * 256 + b->ball_x + x] = ((c >> 16 & 255) * (uint32_t)light / 15) << 16 | ((c >> 8 & 255) * (uint32_t)light / 15) << 8 | (c & 255) * (uint32_t)light / 15;
        }
}

/* ---- the first machine */

/* Called at each line the console draws for the player: the board he is on goes in the tower */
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
        if (in_tower(b->seen)) ball_take(b, u);
    }
    if (b->seen == -2) return true;
    if (!in_tower(b->seen)) return false;                   /* the enemy's, a bonus: the screen's own */
    uint32_t *f = b->floor[b->seen / 4][b->seen % 4], none[256];
    int r = board_row(b->seen, b->cam, line);
    if (line == 1 && b->was_seen != b->seen) { memset(b->was, 0, sizeof b->was); b->was_seen = b->seen; }
    if (r < 0 || r >= screens(b->seen) * SCR) b->was[line <= SCR ? line : 0] = 0;
    if (line <= SCR && b->stack && r >= 0 && r < screens(b->seen) * SCR && !wanted(b, row_of(b->seen) + r)) b->was[line] = 0;
    else draw_line(u, &b->row, line, screens(b->seen) == 2, line < HUD_LINE, r >= 0 && r < screens(b->seen) * SCR ? f + (size_t)r * 256 : none, &b->was[line <= SCR ? line : 0]);
    if (line >= HUD_LINE && line < HUD_LINE + HUD) {
        snl_bg(u, 2, u->bgLayer[2].hScroll, line + u->bgLayer[2].vScroll, 256, b->row.px[2], b->row.pr[2]);
        const uint8_t *q = b->row.px[2];
        uint32_t *o = b->hud + (size_t)(line - HUD_LINE) * 256;
        for (int x = 0; x < 256; x++) o[x] = q[x] ? u->pal[q[x]] : 0;
    }
    if (line == SCR && b->kept >= 0) { u->oam[b->kept] = b->kept_y; b->kept = -1; }          /* the machine as it was */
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

/* The same for an echo: its board goes in the tower, without its ball */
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
    int at = board_row(e->board, e->cam, line);
    if (at < 0 || at >= screens(e->board) * SCR || (!e->far && !wanted(e->b, row_of(e->board) + at))) return true;       /* 4.3 */
    e->same[line - 1] = draw_line(u, &e->row, line, screens(e->board) == 2, false, e->rgb + (size_t)(line - 1) * 256, &e->was[line]);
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
    if (e->state != E_LIVES) memset(e->was, 0, sizeof e->was);         /* (its lines were not taken) */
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
        /* 4.3: what is far from the part shown, once in four frames: nobody sees it, and it is there when the view comes */
        int at = row_of(board) + (i == 3 || screens(board) == 1 ? 0 : SCR);
        e->far = !wanted_any(b, at - 40, SCR + 80);
        if (e->far && e->state == E_LIVES && (b->settle + i) % 4) { e->now = false; continue; }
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
            if (!e->ok[l] || (e->same[l] && e->board != b->board) || r < 0 || r >= screens(e->board) * SCR) continue;
            if (e->board == b->seen && r >= board_row(b->seen, b->cam, 1) && r <= board_row(b->seen, b->cam, SCR)) continue;     /* the game's own */
            memcpy(b->floor[b->stage][e->board % 4] + (size_t)r * 256, e->rgb + (size_t)l * 256, 256 * sizeof(uint32_t));
        }
    }
}

/* ---- a frame */

/* A clock, to see whether the echoes make the phone late */
static int64_t now_us(void)
{
    struct timespec s;
    clock_gettime(CLOCK_MONOTONIC, &s);
    return (int64_t)s.tv_sec * 1000000 + s.tv_nsec / 1000;
}

/* Rows copied into the picture, darkened when the console's screen is */
static void rows_out(uint32_t *o, const uint32_t *s, int rows, int light)
{
    if (light >= 15) { memcpy(o, s, (size_t)rows * 256 * sizeof *o); return; }
    for (int i = 0; i < rows * 256; i++) {
        uint32_t c = s[i];
        o[i] = ((c >> 16 & 255) * (uint32_t)light / 15) << 16 | ((c >> 8 & 255) * (uint32_t)light / 15) << 8 | (c & 255) * (uint32_t)light / 15;
    }
}

/* rows of the tower, from y0 to y1, and the ball that is drawn here */
static void rows_made(Bat *b, int y0, int y1)
{
    SnTall *t = b->t;
    for (int f = 0; f < FLOORS; f++) {
        int at = row_of(b->stage * 4 + f), n = screens(b->stage * 4 + f) * SCR, a = y0 > at ? y0 - at : 0, e = y1 < at + n ? y1 - at : n;
        if (a < e) rows_out(t->pic + (size_t)(at + a) * 256, b->floor[b->stage][f] + (size_t)a * 256, e - a, b->shown);
    }
    if (b->ball_ok && (b->mine || (b->seen < 0 && in_tower(b->ball_board)))) ball_draw(b, b->shown);
}

/* 4.3: more rows of this frame, when the view jumps to a part that was not made */
void bat_more_rows(Bat *b, int y0, int y1)
{
    if (!b->stack) return;
    int top = stage_rows(b->stage);
    if (y0 < 0) y0 = 0;
    if (y1 > top) y1 = top;
    rows_made(b, y0, y1);
    b->t->drawn0 = y0;
    b->t->drawn1 = y1;
}

/* A frame of the game, of its echoes beside it, and the tower made from both */
void bat_run_frame(Bat *b)
{
    SnTall *t = b->t;
    int64_t from = now_us();
    b->seen = -1;
    b->mine = false;
    b->kept = -1;
    if (b->quiet < 99) b->quiet++;
    ball_read(b);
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
    t->h = stage_rows(b->stage) + HUD;
    b->shown = light;
    if (t->row1 == 0) bat_more_rows(b, 0, t->h);
    else if (t->row1 > 0) bat_more_rows(b, t->row0, t->row1);
    else t->drawn0 = t->drawn1 = 0;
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

/* The row the view follows: the ball's board, and the next one before the ball gets there */
int bat_focus_y(const Bat *b)
{
    if (!b->stack) return SCR / 2;
    int f = row_of(b->board) + (screens(b->board) == 2 ? b->cam - 64 : 0) + SCR / 2;
    if (!in_tower(b->ball_board) || b->ball_board / 4 != b->stage) return f;
    /* the middle of its board; near another board, on the way to that one's (3.11: the view set off once the ball was there) */
    int y = ball_row(b) + BALL / 2, top = row_of(b->ball_board), end = top + screens(b->ball_board) * SCR;
    f = row_of(b->ball_board) + (screens(b->ball_board) == 2 ? b->cam - 64 : 0) + SCR / 2;
    if (y < top + LEAD && b->ball_board % 4 < FLOORS - 1) f -= SCR / 2 * (top + LEAD - y) / LEAD;
    else if (y > end - LEAD && b->ball_board % 4 > 0) f += SCR / 2 * (y - end + LEAD) / LEAD;
    return f;
}

/* The state of the echoes in words, for the tools. Returns how many are alive */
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

/* A saved game loaded: nothing recorded holds any more */
void bat_reset(Bat *b)
{
    for (int i = 0; i < PLACES; i++) b->e[i].state = E_OFF;
    b->stack = b->t->table = false;
    b->snap_n = b->settle = 0;
    b->board = -1;
    b->quiet = 99;
}

/* The pictures of every board, the machines of the echoes and those of the copies kept a few frames */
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

/* All of it freed (made only in part: what there is) */
void bat_free(Bat *b)
{
    if (!b) return;
    crew_close(&b->crew);
    for (int i = 0; i < PLACES; i++) { if (b->e[i].sn) sn_close(b->e[i].sn); free(b->e[i].rgb); }
    for (int i = 0; i < 2; i++) if (b->snap[i]) sn_close(b->snap[i]);
    for (int s = 0; s < STAGES; s++) for (int f = 0; f < FLOORS; f++) free(b->floor[s][f]);
    free(b);
}
