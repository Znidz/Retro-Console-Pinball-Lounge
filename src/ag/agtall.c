/* agtall.c - see agtall.h */
#include "agtall.h"
#include <stdlib.h>
#include <string.h>

/* the game's memory (the USA cartridge, BPPE) */
#define A_GAME   0x00000            /* the game in play: */
#define G_BASEX    0x4C             /*   the camera, */
#define G_BASEY    0x4E
#define G_CAMX     0x58             /*   and what is seen: with the tilt, the shakes, a scroll and a move of its own */
#define G_CAMY     0x5A
#define G_TILE     0x64             /*   its row of cells, for the patterns in the video memory */
#define G_VIEW     0x68             /*   what was seen in the frame before: the lights near there are drawn, into the rows it believes loaded */
#define G_ADJUST   0xE6
#define G_LOCKED   0x5FA            /*   the camera does not follow the ball */
#define G_SCROLL   0x5FC
#define G_POINTS   0x38             /*   the points: to be added (3), the score (2) */
#define G_BUMPS    0x308            /*   hits of the bumpers */
#define G_HIT      0x624            /*   a bumper hit: 2, then 1 */
#define G_HITS     0x625            /*   the cells of a creature to catch: those won at the bumpers, */
#define G_REVEAL   0x6C5            /*   being shown, */
#define G_SHOWN    0x6C6            /*   and those already shown, which the game looks at when its camera is under the row */
#define CELLS_SEEN 138
#define OPTION_RUMBLE 0x0200B201
#define PLAY_RUMBLE   0x080011B6
#define G_BALL     0x132C           /*   the ball: its place in pixels at +$10, +$12 */
#define A_MAIN   0x0B0C0            /* the program: +2 its state (2 a game, 3 the demo), +3 a step of it, +4 the table (0, 1; more: a bonus stage) */
#define M_CHANCE 0x48               /*   the number that chance is made of */
#define M_SCROLL   0x2F6            /*   where its layers are scrolled to: it goes after the camera, 8 lines a frame at most */
#define A_CELLS0 0x0FBB0            /* the patterns of the table's rows of cells, 32 x 32 bytes each: 0-31, */
#define A_CELLS1 0x030A0            /* 32-55 */

#define CELL_ROW 0x400              /* bytes of a row of patterns */
#define SLOTS    22                 /* rows of them in the video memory, from $8000: the row r at (r + 10) % 22 */
#define CAM_MAX  (AGT_ROWS - AG_H)
#define TWIN_X   8                  /* their camera's column: 256 are drawn, the console shows 240 */

static uint16_t g16(const uint8_t *m, uint32_t a) { uint16_t v; memcpy(&v, m + a, 2); return v; }
static void p16(uint8_t *m, uint32_t a, int v) { uint16_t w = (uint16_t)v; memcpy(m + a, &w, 2); }

/* The one game known so far, by its size and its code. A game in another language has other addresses: not taken */
int agt_id(const uint8_t *rom, size_t size)
{
    char code[5];
    return size == 0x800000 && ag_is_rom(rom, size, code) && !memcmp(code, "BPPE", 4) ? AGT_POKEMON : AGT_NONE;
}

/* on a table: the program's state, and the layers as it sets them there */
static bool on_table(const Ag *a)
{
    const uint8_t *m = ag_wram((Ag *)a) + A_MAIN;
    return (m[2] == 2 || m[2] == 3) && m[4] < 2 && (ag_reg(a, 0) & 0x1F87) == 0x1F00 && ag_reg(a, 0x0E) == 0x804B && ag_reg(a, 0x08) == 0x8404;
}

/* ---- the twins ---------------------------------------------------------------------------------------- */

/* Where the game's camera is now, and where it was a frame before (the picture shows that one) */
static void camera(AgtView *v)
{
    const uint8_t *g = ag_wram(v->ag) + A_GAME;
    v->was = v->cam;
    v->wasx = v->camx;
    v->cam = (int16_t)g16(g, G_CAMY);
    v->camx = (int16_t)g16(g, G_CAMX);
}

/* the camera of a twin, before a frame: held; what the game adds to it is taken off. (The ball is drawn at its place less the same numbers) */
static void hold(AgtView *v)
{
    uint8_t *g = ag_wram(v->ag) + A_GAME;
    g[G_LOCKED] = 1;
    p16(g, G_BASEX, TWIN_X);
    p16(g, G_BASEY, v->want - (int16_t)g16(g, G_SCROLL) - (int16_t)g16(g, G_ADJUST));
}

/* A frame of a twin, on one of the crew's threads: its camera held at its place, the game's rules left alone */
static void twin_run(void *job)
{
    AgtView *v = (AgtView *)job;
    hold(v);
    ag_run_frame(v->ag, false, false);
    camera(v);
}

/* What a machine does not do for a part of the table its camera is far from (a bumper's points), and what it does only once its camera is there: the
 * cells of a creature to catch are shown when the console's screen is back at them, not when a twin's is, which never left. So: a twin whose
 * screen is there has nothing to show before the game's is */
static void wait_for_game(const AgTall *t, AgtView *v)
{
    const uint8_t *a = ag_wram(t->view[0].ag) + A_GAME;
    uint8_t *b = ag_wram(v->ag) + A_GAME;
    if (v->want > CELLS_SEEN && (int16_t)g16(a, G_VIEW) <= CELLS_SEEN && !a[G_REVEAL] && (v->want >= 220 || a[G_HIT] != 2)) b[G_HITS] = b[G_SHOWN] = 0;
}

/* after a frame: the points, the counts and the next chance are the game's */
static void agree(const AgTall *t, AgtView *v)
{
    const uint8_t *a = ag_wram(t->view[0].ag);
    uint8_t *b = ag_wram(v->ag);
    memcpy(b + A_MAIN + M_CHANCE, a + A_MAIN + M_CHANCE, 4);
    a += A_GAME;
    b += A_GAME;
    memcpy(b + G_POINTS, a + G_POINTS, 20);
    memcpy(b + G_BUMPS, a + G_BUMPS, 2);
    b[G_HITS] = a[G_HITS];
    b[G_SHOWN] = a[G_SHOWN];
    if (a[G_HIT] < 2) b[G_HIT] = a[G_HIT];
}

/* the same game: where the ball is, the board's state, how far it is with a creature */
static bool same(const AgTall *t, const AgtView *v)
{
    const uint8_t *a = ag_wram(t->view[0].ag) + A_GAME, *b = ag_wram(v->ag) + A_GAME;
    uint32_t pa, pb;
    memcpy(&pa, a + G_BALL, 4);
    memcpy(&pb, b + G_BALL, 4);
    if (pa != pb || (pa >> 24) != 2) return pa == pb;
    pa &= 0x3FFFF;
    return a[0x13] == b[0x13] && !memcmp(a + 0x16, b + 0x16, 2) && a[G_REVEAL] == b[G_REVEAL] &&
           !memcmp(ag_wram(t->view[0].ag) + pa + 0x10, ag_wram(v->ag) + pa + 0x10, 4);
}

/* where the twins look: the whole table by three; a part of it (a handheld's CLOSE-UP) by two, that go with it */
static void places(AgTall *t)
{
    int y0 = t->row0, y1 = t->row1 > AGT_ROWS ? AGT_ROWS : t->row1;
    t->twins = AGT_TWINS;
    if (t->row1 > 0 && y1 - y0 + 16 <= 2 * AG_H - 16) {
        int a = y0 - 8, b = y1 + 8 - AG_H;
        a = a < 0 ? 0 : a > CAM_MAX ? CAM_MAX : a;
        b = b < a ? a : b > CAM_MAX ? CAM_MAX : b;
        t->twins = 2;
        t->view[1].want = a;
        t->view[2].want = b;
    } else if (t->row1 >= 0) for (int i = 0; i < AGT_TWINS; i++) t->view[1 + i].want = CAM_MAX * i / (AGT_TWINS - 1);
    else t->twins = t->view[3].on ? 3 : 2;                  /* (a frame that is not shown: as in the one before) */
}

/* A twin becomes the game as it is now, looking elsewhere */
static void copy_game(AgTall *t, AgtView *v)
{
    bool again = v->on;
    ag_state_load(v->ag, t->state);
    p16(ag_wram(v->ag) + A_GAME, G_VIEW, v->want);
    p16(ag_wram(v->ag) + A_GAME, G_CAMY, v->want);
    v->on = v->fresh = true;
    v->age = 0;
    v->cam = t->view[0].cam;
    v->camx = t->view[0].camx;
    v->was = t->view[0].was;
    v->wasx = t->view[0].wasx;
    memset(v->seen, 0, sizeof v->seen);
    if (!again) { v->nobj = 0; v->at = v->want; v->atx = TWIN_X; }
    /* at its place at once, with its rows as last seen. On its way there, a row of patterns a frame, the game put lights where others still were */
    uint8_t *m = ag_wram(v->ag), *vram = ag_vram_w(v->ag) + 0x8000;
    int first = v->want >> 3;
    p16(m, A_MAIN + M_SCROLL, v->want);
    p16(m, A_GAME + G_TILE, first);
    for (int r = first; r < first + SLOTS && r < AGT_CELLS; r++) memcpy(vram + (r + 10) % SLOTS * CELL_ROW, t->cells + r * CELL_ROW, CELL_ROW);
}

/* the rows of patterns that a machine's video memory has for sure: the 21 its screen shows; they are put there plain, their lights a frame later */
static void cells_keep(AgTall *t, AgtView *v)
{
    int first = (int16_t)g16(ag_wram(v->ag) + A_GAME, G_TILE);
    const uint8_t *vram = ag_vram(v->ag) + 0x8000;
    for (int r = 0; r < AGT_CELLS; r++) {
        if (r < first || r >= first + SLOTS - 1) { v->seen[r] = 0; continue; }
        if (++v->seen[r] > 3) memcpy(t->cells + r * CELL_ROW, vram + (r + 10) % SLOTS * CELL_ROW, CELL_ROW);
    }
}

/* another machine has this sprite of view k at the same place of the table */
static bool elsewhere(const AgTall *t, int k, const uint16_t *s)
{
    const AgtView *w = &t->view[k];
    for (int i = 0; i <= t->twins; i++) {
        const AgtView *v = &t->view[i];
        if (i == k || (i && (!v->on || v->fresh))) continue;
        const uint16_t *q = ag_oam(v->ag);
        for (int j = 0; j < 128; j++, q += 4)
            if (q[2] == s[2] && (((q[0] + v->was) ^ (s[0] + w->was)) & 255) == 0 && (((q[1] + v->wasx) ^ (s[1] + w->wasx)) & 511) == 0) return true;
    }
    return false;
}

/* A message that keeps to the middle of the screen as well as it can ("... WAS CAUGHT") is at another place of the table in a twin, neither fixed
 * nor of the table: the game's is the one. So: eight sprites or more in a row of the list, each in the game's own too, all as far from there */
static void strays(const AgTall *t, AgtView *v)
{
    const AgtView *me = &t->view[0];
    int run = 0, dx = 0, dy = 0, kept = 0;
    bool out[128] = { false };
    for (int i = 0; i < v->nobj; i++) {
        const uint16_t *s = v->obj[i];
        int x = 0, y = 0;
        bool found = false, here = false;
        /* A sprite's place counts 256 rows only: what the game puts anywhere on the table, whatever the camera shows (the ball thrown to catch,
         * EVOLUTION), is also on the screen of a machine 256 rows away. The game's own picture says which is the place */
        for (int j = 0; j < me->nobj && !out[i]; j++) {
            const uint16_t *q = me->obj[j];
            out[i] = q[2] == s[2] && abs(me->top[j] - v->top[i]) == 256 && !((q[1] ^ s[1]) & 0xC000) && me->end[j] > me->at &&
                     me->top[j] < me->at + AG_H && !(((q[1] + me->atx) - (s[1] + v->atx)) & 511);
        }
        for (int j = 0; j < me->nobj && !here; j++) {
            const uint16_t *q = me->obj[j];
            if (q[2] != s[2] || ((q[0] ^ s[0]) & 0xFF00) || ((q[1] ^ s[1]) & 0xFE00)) continue;
            int down = me->top[j] - v->top[i], along = ((q[1] + me->atx) - (s[1] + v->atx)) & 511;
            here = down == 0 && along == 0;
            if (!down || found) continue;
            y = down;
            x = along;
            found = true;
        }
        if (here || !found) { run = 0; continue; }
        if (!run || x != dx || y != dy) { run = 0; dx = x; dy = y; }
        run++;
        for (int j = run >= 8 ? (run == 8 ? i - 7 : i) : i + 1; j <= i; j++) out[j] = true;
    }
    for (int i = 0; i < v->nobj; i++) {
        if (out[i]) continue;
        if (kept != i) {
            memcpy(v->obj[kept], v->obj[i], sizeof v->obj[0]);
            memcpy(v->turn[kept], v->turn[i], sizeof v->turn[0]);
            v->top[kept] = v->top[i];
            v->end[kept] = v->end[i];
        }
        kept++;
    }
    v->nobj = kept;
}

/* the sprites that are at the same place of the screen for two cameras: not the table's (banners, the pause, what flies by with a banner) */
static void sprites_sort(AgTall *t)
{
    const AgtView *v = t->view;
    const uint16_t *o = ag_oam(v[0].ag);
    t->nfixed = 0;
    for (int i = 0; i < 128; i++) {
        const uint16_t *s = o + 4 * i;
        if ((s[0] >> 8 & 3) == 2) continue;                 /* not shown */
        int y = s[0] & 255;
        if (y >= AG_H && y < 192) continue;                 /* put away, under the screen */
        bool same_place = false;
        for (int k = 1; k <= t->twins && !same_place; k++) {
            if (!v[k].on || v[k].fresh || abs(v[k].was - v[0].was) < 2) continue;
            const uint16_t *q = ag_oam(v[k].ag);
            for (int j = 0; j < 128 && !same_place; j++) same_place = q[4 * j] == s[0] && q[4 * j + 1] == s[1] && q[4 * j + 2] == s[2];
        }
        if (same_place) t->fixed[t->nfixed++] = (uint8_t)i;
    }
    for (int k = 0; k <= t->twins; k++) {
        AgtView *w = &t->view[k];
        if (k && (!w->on || w->fresh)) continue;
        w->nobj = 0;
        w->at = w->was;
        w->atx = w->wasx;
        const uint16_t *q = ag_oam(w->ag);
        bool corner = false;
        for (int i = 0; i < 128; i++) {
            const uint16_t *s = q + 4 * i;
            /* an object made for a part of the table that this camera is far from (the lights the ball sets off as it is launched) is not put
             * in its place there: its sprites, from the corner of the screen on, stay at the corner */
            int x = s[1] & 511, y = s[0] & 255;
            corner = (x == 0 && y == 0) || (corner && x < 64 && y < 64);
            if (k && (corner || (x >= 448 && y >= 208)) && !elsewhere(t, k, s)) continue;       /* (or across the corner itself) */
            if ((s[0] >> 8 & 3) == 2 || ((s[0] & 255) >= AG_H && (s[0] & 255) < 192)) continue;
            bool f = false;
            for (int j = 0; j < t->nfixed && !f; j++) { const uint16_t *z = o + 4 * t->fixed[j]; f = z[0] == s[0] && z[1] == s[1] && z[2] == s[2]; }
            if (f) continue;
            memcpy(w->obj[w->nobj], s, 8);
            for (int j = 0; j < 4; j++) w->turn[w->nobj][j] = q[(s[1] >> 9 & 31) * 16 + 4 * j + 3];
            static const uint8_t TALL[3][4] = { { 8, 16, 32, 64 }, { 8, 8, 16, 32 }, { 16, 32, 32, 64 } };
            int high = s[0] >> 14 == 3 ? 0 : TALL[s[0] >> 14][s[1] >> 14] << ((s[0] & 0x300) == 0x300);
            w->top[w->nobj] = (int16_t)((y + high > 256 ? y - 256 : y) + w->was);
            w->end[w->nobj] = (int16_t)(w->top[w->nobj] + high);
            w->nobj++;
        }
        if (k) strays(t, w);
    }
}

/* ---- the picture: what the console's video chip does, a row at a time ------------------------------------- */

typedef struct {
    uint16_t c[2][AGT_W];           /* the colour in front, the one behind (their numbers in the palettes: 0-255 the layers', 256-511 the sprites') */
    uint8_t l[2][AGT_W];            /* their layers, a bit each: 1 2 4 8, 16 the sprites, 32 none */
    uint8_t semi[AGT_W];            /* the one in front is a sprite seen through */
} Line;
typedef struct { uint8_t c[AGT_W], pri[AGT_W], semi[AGT_W]; } ObjLine;      /* c: 0 none (its colour 0 of a palette is clear) */

/* A pixel on top of a line. The one under it is kept, for the colours that let it through */
static inline void put(Line *o, int x, int c, int l, int semi)
{
    o->c[1][x] = o->c[0][x];
    o->l[1][x] = o->l[0][x];
    o->c[0][x] = (uint16_t)c;
    o->l[0][x] = (uint8_t)l;
    o->semi[x] = (uint8_t)semi;
}

/* one row of a sprite of the list, at (dx, dy) from the screen, into the row y of the picture; turn: how it is turned (NULL: as the list says) */
static void obj_row(const Ag *a, const uint16_t *s, const uint16_t *turn, int y, int dx, int dy, ObjLine *o)
{
    static const uint8_t SIZE[3][4][2] = { { { 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 } }, { { 16, 8 }, { 32, 8 }, { 32, 16 }, { 64, 32 } },
                                           { { 8, 16 }, { 8, 32 }, { 16, 32 }, { 32, 64 } } };
    int shape = s[0] >> 14, mode = s[0] >> 10 & 3;
    if (shape == 3 || mode >= 2) return;
    int w = SIZE[shape][s[1] >> 14][0], h = SIZE[shape][s[1] >> 14][1], sy = s[0] & 255, sx = s[1] & 511;
    bool turned = s[0] >> 8 & 1, full = s[0] >> 13 & 1;
    int bw = turned && s[0] >> 9 & 1 ? w * 2 : w, bh = turned && s[0] >> 9 & 1 ? h * 2 : h;
    if (sy + bh > 256) sy -= 256;
    if (sx >= 256) sx -= 512;
    int r = y - (sy + dy);
    if (r < 0 || r >= bh) return;
    const uint8_t *vram = ag_vram(a) + 0x10000;
    int tile = s[2] & 0x3FF, pri = s[2] >> 10 & 3, pal = full ? 0 : s[2] >> 12 << 4, step = full ? 2 : 1;
    int wide = ag_reg(a, 0) & 0x40 ? w / 8 * step : 32;     /* tiles from a row of the sprite to the next */
    int x0 = sx + dx;
    if (!turned) {
        if (s[1] >> 13 & 1) r = h - 1 - r;
        bool hf = s[1] >> 12 & 1;
        for (int c = 0; c < w; c += 8) {
            if (x0 + c <= -8 || x0 + c >= AGT_W) continue;
            const uint8_t *p = vram + (((uint32_t)(tile + (r >> 3) * wide + (hf ? w - 8 - c : c) / 8 * step) * 32) & 0x7FFF) + (r & 7) * 4 * step;
            for (int i = 0; i < 8; i++) {
                int k = hf ? 7 - i : i, x = x0 + c + i, v = full ? p[k] : p[k >> 1] >> (k & 1) * 4 & 15;
                if (!v || x < 0 || x >= AGT_W || (o->c[x] && o->pri[x] <= pri)) continue;
                o->c[x] = (uint8_t)(pal + v);
                o->pri[x] = (uint8_t)pri;
                o->semi[x] = mode == 1;
            }
        }
        return;
    }
    int16_t m[4];
    for (int i = 0; i < 4; i++) m[i] = (int16_t)(turn ? turn[i] : ag_oam(a)[(s[1] >> 9 & 31) * 16 + 4 * i + 3]);
    int pa = m[0], pb = m[1], pc = m[2], pd = m[3], iy = r - bh / 2;
    for (int i = 0; i < bw; i++) {
        int x = x0 + i, ix = i - bw / 2;
        if (x < 0 || x >= AGT_W || (o->c[x] && o->pri[x] <= pri)) continue;
        int u = ((pa * ix + pb * iy) >> 8) + w / 2, q = ((pc * ix + pd * iy) >> 8) + h / 2;
        if (u < 0 || u >= w || q < 0 || q >= h) continue;
        const uint8_t *p = vram + (((uint32_t)(tile + (q >> 3) * wide + (u >> 3) * step) * 32) & 0x7FFF) + (q & 7) * 4 * step;
        int v = full ? p[u & 7] : p[(u & 7) >> 1] >> (u & 1) * 4 & 15;
        if (!v) continue;
        o->c[x] = (uint8_t)(pal + v);
        o->pri[x] = (uint8_t)pri;
        o->semi[x] = mode == 1;
    }
}

/* a row of one of the four layers, from its map's (mx, my); cells: the table's own patterns (NULL: the video memory's); only the columns x0-x1 */
static void bg_row(const Ag *a, int bg, int mx, int my, int x0, int x1, const uint8_t *cells, Line *o)
{
    uint16_t cnt = ag_reg(a, 0x08 + 2 * bg);
    const uint8_t *vram = ag_vram(a), *tiles = vram + (cnt >> 2 & 3) * 0x4000;
    bool full = cnt >> 7 & 1;
    int size = cnt >> 14, cols = size & 1 ? 64 : 32, rows = size & 2 ? 64 : 32, l = 1 << bg;
    my &= rows * 8 - 1;
    const uint8_t *map = vram + (cnt >> 8 & 31) * 0x800 + (my >> 3 & 31) * 64 + (my >> 8) * (cols == 64 ? 0x1000 : 0x800);
    for (int x = x0 - ((mx + x0) & 7); x < x1; x += 8) {
        int c = (mx + x) >> 3 & (cols - 1), r = my & 7;
        uint16_t n = g16(map, (uint32_t)(c & 31) * 2 + (c >> 5) * 0x800);
        if (n & 0x800) r = 7 - r;
        int tile = n & 0x3FF, pal = full ? 0 : n >> 12 << 4;
        const uint8_t *p;
        if (full) { p = tiles + tile * 64 + r * 8; if (p >= vram + 0x10000) continue; }
        else {
            p = tiles + tile * 32 + r * 4;
            if (cells && tiles == vram + 0x8000 && tile < SLOTS * 32) {     /* the row of cells of these patterns: the nearest that has them */
                int at = my >> 3, slot = tile >> 5, row = at + (slot - (at + 10) % SLOTS);
                if (row - at > SLOTS / 2) row -= SLOTS;
                if (row - at < -SLOTS / 2) row += SLOTS;
                if (row >= 0 && row < AGT_CELLS) p = cells + row * CELL_ROW + (tile & 31) * 32 + r * 4;
            }
            uint32_t four;
            memcpy(&four, p, 4);
            if (!four) continue;
        }
        for (int i = 0; i < 8; i++) {
            int k = n & 0x400 ? 7 - i : i, v = full ? p[k] : p[k >> 1] >> (k & 1) * 4 & 15;
            if (v && x + i >= x0 && x + i < x1) put(o, x + i, pal + v, l, 0);
        }
    }
}

static inline uint32_t rgb(unsigned r, unsigned g, unsigned b) { return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2); }

/* the colours of a row: one seen through another, a fade */
static void colours(const uint16_t *fx3, const uint16_t *pal, const uint16_t *obj_pal, const Line *l, uint32_t *out, int w)
{
    uint16_t cnt = fx3[0], ab = fx3[1];
    int fx = cnt >> 6 & 3, ea = ab & 31, eb = ab >> 8 & 31, ey = fx3[2] & 31;
    if (ea > 16) ea = 16;
    if (eb > 16) eb = 16;
    if (ey > 16) ey = 16;
#define COL(k) (l->c[k][x] < 256 ? pal[l->c[k][x]] : obj_pal[l->c[k][x] - 256])
    for (int x = 0; x < w; x++) {
        unsigned c = COL(0), r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
        bool under = (cnt >> 8 & l->l[1][x]) != 0;
        if (under && (l->semi[x] || (fx == 1 && (cnt & l->l[0][x])))) {
            unsigned d = COL(1);
            r = (r * ea + (d & 31) * eb) >> 4;
            g = (g * ea + (d >> 5 & 31) * eb) >> 4;
            b = (b * ea + (d >> 10 & 31) * eb) >> 4;
            if (r > 31) r = 31;
            if (g > 31) g = 31;
            if (b > 31) b = 31;
        } else if (fx == 2 && (cnt & l->l[0][x])) { r += (31 - r) * ey >> 4; g += (31 - g) * ey >> 4; b += (31 - b) * ey >> 4; }
        else if (fx == 3 && (cnt & l->l[0][x])) { r -= r * ey >> 4; g -= g * ey >> 4; b -= b * ey >> 4; }
        out[x] = rgb(r, g, b);
    }
#undef COL
}

/* layer 0's cells with a place of their own under the table, which are not drawn over it: the score's (rows 62, 63), the timer's (11, 12) */
#define TIMER_ROW 11
#define TIMER_COL 25
/* The game shows its timer: four cells of layer 0 */
static bool timer_on(const Ag *a)
{
    const uint8_t *map = ag_vram(a) + (ag_reg(a, 0x08) >> 8 & 31) * 0x800;
    int n = 0;                      /* its four cells and no others in the row: else they are a panel's */
    for (int c = 0; c < 32; c++) {
        bool set = (g16(map, (uint32_t)(TIMER_ROW * 32 + c) * 2) & 0x3FF) != 0x1FF;
        if (set && (c < TIMER_COL || c >= TIMER_COL + 4)) return false;
        n += set;
    }
    return n > 0;
}

/* which machine shows a row of the table: the one it is the furthest from the edges of */
static const AgtView *view_of(const AgTall *t, int y)
{
    const AgtView *best = &t->view[0];
    int far = -1000;
    for (int k = 1; k <= t->twins; k++) {
        const AgtView *v = &t->view[k];
        if (!v->on) continue;
        int l = y - v->at, d = l < AG_H - 1 - l ? l : AG_H - 1 - l;
        if (d > far) { far = d; best = v; }
    }
    return best;
}

/* a row of a layer of the table as bytes, 16 colours' palettes: 0 clear, else the colour. 8 pixels at once, as mdtall.c */
static void cells_row(const Ag *a, const uint8_t *cells, int bg, int my, uint8_t *out)
{
    uint16_t cnt = ag_reg(a, 0x08 + 2 * bg);
    const uint8_t *vram = ag_vram(a), *tiles = vram + (cnt >> 2 & 3) * 0x4000;
    const uint8_t *map = vram + (cnt >> 8 & 31) * 0x800 + (my >> 3 & 63) * 64;
    bool kept = tiles == vram + 0x8000;
    int at = my >> 3, own = (at + 10) % SLOTS;
    for (int c = 0; c < 32; c++, out += 8) {
        uint16_t n;
        memcpy(&n, map + c * 2, 2);
        int tile = n & 0x3FF, r = n & 0x800 ? 7 - (my & 7) : my & 7;
        const uint8_t *p = tiles + tile * 32 + r * 4;
        if (kept && tile < SLOTS * 32) {                    /* the row of cells of these patterns: the nearest that has them (bg_row) */
            int row = at + (tile >> 5) - own;
            if (row - at > SLOTS / 2) row -= SLOTS;
            if (row - at < -SLOTS / 2) row += SLOTS;
            if (row >= 0 && row < AGT_CELLS) p = cells + row * CELL_ROW + (tile & 31) * 32 + r * 4;
        }
        uint32_t four;
        memcpy(&four, p, 4);
        uint64_t y = four;                                  /* the first pixel in the low half of the first byte */
        y = (y | y << 16) & 0x0000FFFF0000FFFFull;
        y = (y | y << 8) & 0x00FF00FF00FF00FFull;
        y = (y & 0x000F000F000F000Full) | (y & 0x00F000F000F000F0ull) << 4;
        if (n & 0x400) y = __builtin_bswap64(y);
        uint64_t set = (y + 0x0F0F0F0F0F0F0F0Full) >> 4 & 0x0101010101010101ull;
        y |= set * (uint64_t)(n >> 12 << 4);
        memcpy(out, &y, 8);
    }
}

typedef uint8_t U8x16 __attribute__((vector_size(16)));

/* what a table is drawn from, the same for all its rows */
typedef struct {
    int n;
    struct { uint8_t bg, pri; } order[8];                   /* the layers from the back to the front; bg 4: the sprites of that priority */
    uint32_t bg[256];                                       /* the layers' colours, with a fade */
    int fade;                                               /* a fade of all, the sprites too: 2 to white, 3 to black */
    uint16_t effects[3];
    bool slow;                                              /* something else is asked for: colour by colour (table_row_slow) */
    bool timer;
    int over, under;                                        /* seen through: how much of each, of 16 */
    unsigned behind;                                        /* the layers a sprite can be seen through on, a bit each */
} Look;

/* A colour on its way to white (2) or to black (3), as the console's fade effect makes it */
static uint32_t faded(unsigned c, int fade, int ey)
{
    unsigned r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
    if (fade == 2) { r += (31 - r) * ey >> 4; g += (31 - g) * ey >> 4; b += (31 - b) * ey >> 4; }
    if (fade == 3) { r -= r * ey >> 4; g -= g * ey >> 4; b -= b * ey >> 4; }
    return rgb(r, g, b);
}

/* How the console mixes its layers at this frame: their order, the fade, the colours that let others through */
static void look_of(const AgTall *t, Look *k)
{
    const Ag *a = t->view[0].ag;
    const uint16_t *pal = ag_palette(a);
    uint16_t on = ag_reg(a, 0), cnt = ag_reg(a, 0x50), ab = ag_reg(a, 0x52);
    int fx = cnt >> 6 & 3, ey = ag_reg(a, 0x54) & 31;
    k->effects[0] = cnt;
    k->effects[1] = ab;
    k->effects[2] = (uint16_t)ey;
    k->n = 0;
    for (int p = 3; p >= 0; p--) {
        for (int bg = 3; bg >= 0; bg--)
            if (on >> (8 + bg) & 1 && (ag_reg(a, 0x08 + 2 * bg) & 3) == p) { k->order[k->n].bg = (uint8_t)bg; k->order[k->n++].pri = (uint8_t)p; }
        if (on >> 12 & 1) { k->order[k->n].bg = 4; k->order[k->n++].pri = (uint8_t)p; }
    }
    k->fade = fx >= 2 ? fx : 0;
    k->slow = fx == 1 || (fx >= 2 && (cnt & 0x3F) != 0x3F && ey);
    for (int bg = 1; bg < 4; bg++) k->slow |= (ag_reg(a, 0x08 + 2 * bg) & 0xC080) != 0x8000;
    k->timer = timer_on(a);
    k->over = (ab & 31) > 16 ? 16 : ab & 31;
    k->under = (ab >> 8 & 31) > 16 ? 16 : ab >> 8 & 31;
    k->behind = cnt >> 8 & 0x3F;
    for (int i = 0; i < 256; i++) k->bg[i] = faded(pal[i], k->fade, ey > 16 ? 16 : ey);
}

/* the sprites of the table in a row, and those that stay on the console's screen, which are there too (banners: over the others of their priority) */
static bool obj_rows(const AgTall *t, const AgtView *v, int y, ObjLine *tab, ObjLine *fix, bool *fixed)
{
    const AgtView *me = &t->view[0];
    bool any = false;
    for (int i = 0; i < v->nobj; i++) {
        if (y < v->top[i] || y >= v->end[i]) continue;
        if (!any) { memset(tab->c, 0, sizeof tab->c); any = true; }
        obj_row(v->ag, v->obj[i], v->turn[i], y, v->atx, v->at, tab);
    }
    *fixed = y >= me->was && y < me->was + AG_H && t->nfixed > 0;
    if (*fixed) {
        memset(fix->c, 0, sizeof fix->c);
        for (int i = 0; i < t->nfixed; i++) obj_row(me->ag, ag_oam(me->ag) + 4 * t->fixed[i], NULL, y, me->wasx, me->was, fix);
    }
    return any;
}

static void line_clear(Line *l) { for (int x = 0; x < AGT_W; x++) { l->c[0][x] = l->c[1][x] = 0; l->l[0][x] = l->l[1][x] = 32; l->semi[x] = 0; } }

/* layer 0 over a row of the table, where the console's screen is: what is written with it (panels); not what the bar has */
static bool panel_row(const AgTall *t, const Look *k, int y, Line *l, bool clear)
{
    const AgtView *me = &t->view[0];
    int sy = y - me->was, from = me->wasx, to = me->wasx + AG_W;
    if (sy < 0 || sy >= AG_H) return false;
    const uint16_t *at = ag_effects(me->ag)[sy];             /* (its place changes on the way down: the dark behind a message) */
    int my = sy + at[4], row = my >> 3 & 63;
    if (row >= 62 || (k->timer && (row == TIMER_ROW || row == TIMER_ROW + 1))) return false;
    const uint8_t *map = ag_vram(me->ag) + (ag_reg(me->ag, 0x08) >> 8 & 31) * 0x800 + row * 64;
    int c = 0;
    while (c < 32 && (g16(map, (uint32_t)c * 2) & 0x3FF) == 0x1FF) c++;
    if (c == 32) return false;                              /* clear cells alone: most of the time */
    if (clear) line_clear(l);
    from = from < 0 ? 0 : from;
    to = to > AGT_W ? AGT_W : to;
    bg_row(me->ag, 0, (int16_t)at[3] - me->wasx, my, from, to, NULL, l);
    int c0 = l->c[0][from], c1 = l->c[0][to - 1];           /* from a side of the screen to the other: to the sides of the table too */
    if (l->l[0][from] == 1 && l->l[0][to - 1] == 1 && c0 == c1) {
        for (int x = 0; x < from; x++) put(l, x, c0, 1, 0);
        for (int x = to; x < AGT_W; x++) put(l, x, c0, 1, 0);
    }
    return true;
}


/* a row where the console's screen is, with colour effects of its own there: what is behind a message ("... WAS CAUGHT") is dark for some lines */
static bool own_effects(const AgTall *t, int y)
{
    const AgtView *me = &t->view[0];
    int sy = y - me->was;
    if (sy < 0 || sy >= AG_H) return false;
    const uint16_t (*e)[5] = ag_effects(me->ag);
    return e[sy][0] >> 6 & 3 && memcmp(e[sy], e[0], 6);
}

/* a row as the chip makes it, colour by colour, two deep */
static void table_row_slow(const AgTall *t, const Look *k, int y)
{
    const AgtView *me = &t->view[0], *v = view_of(t, y);
    ObjLine tab, fix;
    Line l;
    bool fixed, any = obj_rows(t, v, y, &tab, &fix, &fixed);
    line_clear(&l);
    for (int i = 0; i < k->n; i++) {
        int bg = k->order[i].bg, p = k->order[i].pri;
        if (bg == 0) panel_row(t, k, y, &l, false);
        else if (bg < 4) bg_row(me->ag, bg, 0, y, 0, AGT_W, t->cells, &l);
        else {
            if (any) for (int x = 0; x < AGT_W; x++) if (tab.c[x] && tab.pri[x] == p) put(&l, x, 256 + tab.c[x], 16, tab.semi[x]);
            if (fixed) for (int x = 0; x < AGT_W; x++) if (fix.c[x] && fix.pri[x] == p) put(&l, x, 256 + fix.c[x], 16, fix.semi[x]);
        }
    }
    colours(own_effects(t, y) ? ag_effects(me->ag)[y - me->was] : k->effects, ag_palette(me->ag), ag_palette(v->ag) + 256, &l, t->pic + (size_t)y * AGT_W, AGT_W);
}

/* the same, 16 pixels at once: the colour in front of each; the one behind is looked for only where a sprite is seen through */
static void table_row(const AgTall *t, const Look *k, int y)
{
    const AgtView *me = &t->view[0], *v = view_of(t, y);
    const uint16_t *pal = ag_palette(me->ag), *op = ag_palette(v->ag) + 256;
    int ey = ag_reg(me->ag, 0x54) & 31;
    uint8_t lay[4][AGT_W] __attribute__((aligned(16))), top[AGT_W] __attribute__((aligned(16))), obj[AGT_W] __attribute__((aligned(16)));
    ObjLine tab, fix;
    bool fixed, any = obj_rows(t, v, y, &tab, &fix, &fixed), panel = false;
    memset(top, 0, sizeof top);
    memset(obj, 0, sizeof obj);
    for (int i = 0; i < k->n; i++) {
        int bg = k->order[i].bg;
        if (bg == 0) {
            Line l;
            panel = panel_row(t, k, y, &l, true);
            for (int x = 0; panel && x < AGT_W; x++) lay[0][x] = (uint8_t)l.c[0][x];
            if (!panel) continue;
        } else if (bg < 4) cells_row(me->ag, t->cells, bg, y, lay[bg]);
        if (bg < 4) {
            for (int x = 0; x < AGT_W; x += 16) {
                U8x16 a, b, o;
                memcpy(&a, lay[bg] + x, 16);
                memcpy(&b, top + x, 16);
                memcpy(&o, obj + x, 16);
                U8x16 m = (U8x16)(a != 0);
                b = (a & m) | (b & ~m);
                o &= ~m;
                memcpy(top + x, &b, 16);
                memcpy(obj + x, &o, 16);
            }
            continue;
        }
        for (int f = 0; f < 2; f++) {
            const ObjLine *q = f ? &fix : &tab;
            if (!(f ? fixed : any)) continue;
            uint8_t want = k->order[i].pri;
            for (int x = 0; x < AGT_W; x += 16) {
                U8x16 a, b, o, p;
                memcpy(&a, q->c + x, 16);
                memcpy(&p, q->pri + x, 16);
                memcpy(&b, top + x, 16);
                memcpy(&o, obj + x, 16);
                U8x16 m = (U8x16)(a != 0) & (U8x16)(p == want);
                b = (a & m) | (b & ~m);
                o = (m & (uint8_t)(f + 1)) | (o & ~m);
                memcpy(top + x, &b, 16);
                memcpy(obj + x, &o, 16);
            }
        }
    }
    uint32_t *out = t->pic + (size_t)y * AGT_W;
    if (!any && !fixed) { for (int x = 0; x < AGT_W; x++) out[x] = k->bg[top[x]]; return; }
    for (int x = 0; x < AGT_W; x++) {
        if (!obj[x]) { out[x] = k->bg[top[x]]; continue; }
        const ObjLine *q = obj[x] == 2 ? &fix : &tab;
        unsigned c = op[top[x]];
        if (q->semi[x]) {                                   /* what is behind: from the front, the first after it */
            int at = k->n - 1;
            while (at >= 0 && !(k->order[at].bg == 4 && k->order[at].pri == q->pri[x])) at--;
            unsigned d = pal[0], l = 32;
            if (obj[x] == 2 && any && tab.c[x] && tab.pri[x] == q->pri[x]) { d = op[tab.c[x]]; l = 16; }
            else for (at--; at >= 0; at--) {
                int bg = k->order[at].bg, p = k->order[at].pri;
                if (bg == 4) {
                    if (fixed && fix.c[x] && fix.pri[x] == p) { d = op[fix.c[x]]; l = 16; break; }
                    if (any && tab.c[x] && tab.pri[x] == p) { d = op[tab.c[x]]; l = 16; break; }
                } else if ((bg || panel) && lay[bg][x]) { d = pal[lay[bg][x]]; l = 1u << bg; break; }
            }
            if (k->behind & l) {
                unsigned r = ((c & 31) * k->over + (d & 31) * k->under) >> 4, g = ((c >> 5 & 31) * k->over + (d >> 5 & 31) * k->under) >> 4;
                unsigned b = ((c >> 10 & 31) * k->over + (d >> 10 & 31) * k->under) >> 4;
                out[x] = rgb(r > 31 ? 31 : r, g > 31 ? 31 : g, b > 31 ? 31 : b);
                continue;
            }
        }
        out[x] = faded(c, k->fade, ey > 16 ? 16 : ey);
    }
}

/* Rows of the table, by the quick way wherever the console does nothing special with their colours */
static void table_rows(const AgTall *t, const Look *k, int y0, int y1)
{
    for (int y = y0; y < y1; y++) if (k->slow || own_effects(t, y)) table_row_slow(t, k, y); else table_row(t, k, y);
}

/* the bar under the table: the score at the left, the timer in the middle, the coins and the balls at the right, on black */
static void bar(const AgTall *t)
{
    const Ag *a = t->view[0].ag;
    bool timer = timer_on(a);
    for (int y = 0; y < AGT_BAR; y++) {
        Line l;
        line_clear(&l);
        bg_row(a, 0, 8, 62 * 8 + y, 0, 120, NULL, &l);
        if (timer) bg_row(a, 0, TIMER_COL * 8 - 120, TIMER_ROW * 8 + y, 120, 152, NULL, &l);
        bg_row(a, 0, -16, 62 * 8 + y, 152, AGT_W, NULL, &l);
        uint32_t *o = t->pic + (size_t)(AGT_ROWS + y) * AGT_W;
        const uint16_t e[3] = { ag_reg(a, 0x50), ag_reg(a, 0x52), ag_reg(a, 0x54) };
        colours(e, ag_palette(a), ag_palette(a) + 256, &l, o, AGT_W);
        for (int x = 0; x < AGT_W; x++) if (l.l[0][x] == 32) o[x] = 0;
    }
}

/* the console's screen drawn from the memory (its own picture was not asked for: the first frame after a table) */
static void screen_rows(const AgTall *t)
{
    const Ag *a = t->view[0].ag;
    uint16_t on = ag_reg(a, 0);
    if ((on & 7) || on & 0x80) { for (int i = 0; i < AG_W * AG_H; i++) t->pic[i] = on & 0x80 ? 0xFFFFFF : 0; return; }
    for (int y = 0; y < AG_H; y++) {
        ObjLine o;
        Line l;
        memset(&o, 0, sizeof o);
        for (int i = 0; i < 128; i++) if (on >> 12 & 1) obj_row(a, ag_oam(a) + 4 * i, NULL, y, 0, 0, &o);
        line_clear(&l);
        for (int p = 3; p >= 0; p--) {
            for (int bg = 3; bg >= 0; bg--)
                if (on >> (8 + bg) & 1 && (ag_reg(a, 0x08 + 2 * bg) & 3) == p) bg_row(a, bg, ag_reg(a, 0x10 + 4 * bg), ag_reg(a, 0x12 + 4 * bg) + y, 0, AG_W, NULL, &l);
            for (int x = 0; x < AG_W; x++) if (o.c[x] && o.pri[x] == p) put(&l, x, 256 + o.c[x], 16, o.semi[x]);
        }
        const uint16_t e[3] = { ag_reg(a, 0x50), ag_reg(a, 0x52), ag_reg(a, 0x54) };
        colours(e, ag_palette(a), ag_palette(a) + 256, &l, t->pic + (size_t)y * AG_W, AG_W);
    }
}

/* the rows shared by three threads: each has its own, and only reads the rest */
typedef struct { const AgTall *t; const Look *k; int y0, y1; } Rows;
static void rows_job(void *job) { const Rows *r = (const Rows *)job; table_rows(r->t, r->k, r->y0, r->y1); }
/* Rows of the picture, shared by three threads */
static void draw(AgTall *t, int y0, int y1)
{
    Rows k[3];
    Look look;
    look_of(t, &look);
    int n = y1 - y0 < 24 ? 1 : 3;
    for (int i = 0; i < n; i++) k[i] = (Rows){ t, &look, y0 + (y1 - y0) * i / n, y0 + (y1 - y0) * (i + 1) / n };
    for (int i = 1; i < n; i++) crew_job(&t->hands, &k[i]);
    crew_start(&t->hands);
    rows_job(&k[0]);
    crew_finish(&t->hands);
}

/* 4.1: more rows of this frame's picture, when the view shown moves past those drawn */
void agt_rows(AgTall *t, int y0, int y1)
{
    if (!t->table) return;
    if (y0 < 0) y0 = 0;
    if (y1 > AGT_ROWS) y1 = AGT_ROWS;
    if (y1 <= y0) return;
    if (t->drawn1 <= t->drawn0) t->drawn0 = t->drawn1 = y0;
    if (y0 < t->drawn0) { draw(t, y0, t->drawn0); t->drawn0 = y0; }
    if (y1 > t->drawn1) { draw(t, t->drawn1, y1); t->drawn1 = y1; }
}

/* ---- */

/* The game's machine and its twins, each on the same ROM. -1: not enough memory */
int agt_init(AgTall *t, const uint8_t *rom, size_t size, uint32_t sample_rate)
{
    memset(t, 0, sizeof *t);
    t->id = agt_id(rom, size);
    t->pic = (uint32_t *)calloc((size_t)AGT_W * AGT_H, sizeof *t->pic);
    t->cells = (uint8_t *)calloc(AGT_CELLS, CELL_ROW);
    t->view[0].ag = ag_open(rom, size, sample_rate);
    if (t->view[0].ag) t->state = (uint8_t *)malloc(ag_state_size(t->view[0].ag));
    for (int i = 1; i <= AGT_TWINS && t->id; i++) t->view[i].ag = ag_open(rom, size, 22050);
    if (!t->pic || !t->cells || !t->view[0].ag || !t->state || (t->id && (!t->view[1].ag || !t->view[2].ag || !t->view[3].ag))) { agt_free(t); return -1; }
    for (int i = 1; i <= AGT_TWINS && t->id; i++) ag_mute(t->view[i].ag);
    if (t->id) ag_watch(t->view[0].ag, OPTION_RUMBLE, PLAY_RUMBLE);
    crew_open3(&t->crew, twin_run);
    crew_open(&t->hands, rows_job);
    t->w = AG_W;
    t->h = AG_H;
    t->focus = -1;
    return 0;
}

/* Everything freed; the structure can be used again */
void agt_free(AgTall *t)
{
    crew_close(&t->crew);
    crew_close(&t->hands);
    for (int i = 0; i <= AGT_TWINS; i++) ag_close(t->view[i].ag);
    free(t->pic);
    free(t->cells);
    free(t->state);
    memset(t, 0, sizeof *t);
}

/* After a saved game is loaded: the table is recognised again, the twins copied again */
void agt_reset(AgTall *t)
{
    t->table = t->stage = false;
    for (int i = 1; i <= AGT_TWINS; i++) t->view[i].on = false;
}

/* A frame of the game and of its twins at the same time, then the checks that keep them the same game, then the picture */
void agt_run_frame(AgTall *t, uint16_t pad)
{
    AgtView *me = &t->view[0];
    t->tick++;
    if (t->table) {
        places(t);
        for (int i = 1; i <= AGT_TWINS; i++) {
            AgtView *v = &t->view[i];
            if (i > t->twins) v->on = false;
            if (!v->on) continue;
            v->age++;
            v->fresh = v->age < 3;
            ag_set_pad(v->ag, pad);
            wait_for_game(t, v);
            crew_job(&t->crew, v);
        }
        crew_start(&t->crew);
    }
    ag_set_pad(me->ag, pad);
    ag_run_frame(me->ag, !t->table, true);
    bool had = !t->table;
    if (t->table) crew_finish(&t->crew);
    camera(me);
    bool table = t->id && on_table(me->ag);
    const uint8_t *mm = ag_wram(me->ag) + A_MAIN;
    t->stage = t->id && !table && mm[2] == 2 && mm[3] == 1 && mm[4] >= 2 && mm[4] < 8;
    if (!table) {
        t->table = false;
        for (int i = 1; i <= AGT_TWINS; i++) t->view[i].on = false;
        t->w = AG_W;
        t->h = AG_H;
        t->focus = -1;
        if (had) ag_screen(me->ag, t->pic, AG_W); else screen_rows(t);
        return;
    }
    const uint8_t *m = ag_wram(me->ag);
    if (!t->table || t->field != m[A_MAIN + 4]) {           /* a table: its rows of patterns, plain, as the game has them ready */
        t->field = m[A_MAIN + 4];
        memcpy(t->cells, m + A_CELLS0, 32 * CELL_ROW);
        memcpy(t->cells + 32 * CELL_ROW, m + A_CELLS1, (AGT_CELLS - 32) * CELL_ROW);
        me->was = me->cam;
        me->wasx = me->camx;
        memset(me->seen, 0, sizeof me->seen);
        for (int i = 1; i <= AGT_TWINS; i++) t->view[i].on = false;
        t->table = true;
        places(t);
    }
    /* the twins that are not the game any more, those that were not there; and each in turn now and then, for what is not looked at */
    bool saved = false;
    for (int i = 1; i <= t->twins; i++) {
        AgtView *v = &t->view[i];
        if (v->on) agree(t, v);
        if (v->on && same(t, v) && (v->age < 1200 || (t->tick + 200 * i) % 600)) continue;
        if (v->on) t->again++;
        if (!saved) ag_state_save(me->ag, t->state);
        saved = true;
        copy_game(t, v);
    }
    cells_keep(t, me);
    for (int i = 1; i <= t->twins; i++) if (!t->view[i].fresh) cells_keep(t, &t->view[i]);
    sprites_sort(t);
    uint32_t ball;
    memcpy(&ball, m + A_GAME + G_BALL, 4);
    t->focus = ball >> 24 == 2 ? (int16_t)g16(m, (ball & 0x3FFFF) + 0x12) : -1;
    if (t->focus < 0 || t->focus > AGT_ROWS + 40) t->focus = me->cam + AG_H / 2;
    t->w = AGT_W;
    t->h = AGT_H;
    t->drawn0 = t->drawn1 = 0;
    if (t->row1 == 0) agt_rows(t, 0, AGT_ROWS); else if (t->row1 > 0) agt_rows(t, t->row0, t->row1);
    if (t->row1 >= 0) bar(t);
}

void agt_layout_size(const AgTall *t, int *w, int *h) { *w = t->id ? AGT_W : AG_W; *h = t->id ? AGT_H : AG_H; }

/* The rows of the picture that scroll with the ball: the bar with the score, under them, stays */
bool agt_edges(const AgTall *t, int *y0, int *y1, bool *left, bool *right)
{
    if (!t->table) return false;
    *y0 = 0;
    *y1 = AGT_ROWS;
    *left = *right = true;
    return true;
}

int agt_focus_y(const AgTall *t) { return t->table ? t->focus : -1; }

/* Its vibration was for the GameCube's Game Boy Player: PlayRumble(pattern), called at each bumper, step of a boss, tilt. The routine first reads the
 * option RUMBLE, which is off without a Game Boy Player, and does no more: so it is seen as it reads it ($080011B6, the pattern in r1), and nothing
 * of the game is changed */
int agt_rumble(AgTall *t)
{
    int p = ag_watched(t->view[0].ag);
    return p > 0 && p < 15 ? p : 0;
}

/* The ball's place and speed in pixels, read from the game's memory (for the vibration). false: no ball in play */
bool agt_ball(const AgTall *t, float *x, float *y, float *vx, float *vy)
{
    const uint8_t *m = ag_wram(t->view[0].ag);
    uint32_t b;
    memcpy(&b, m + A_GAME + G_BALL, 4);
    if ((!t->table && !t->stage) || b >> 24 != 2 || m[b & 0x3FFFF]) return false;      /* (its first byte: hidden) */
    b &= 0x3FFFF;
    *x = (int16_t)g16(m, b + 0x10);
    *y = (int16_t)g16(m, b + 0x12);
    *vx = (float)(int16_t)g16(m, b + 0x30) * 3 / 256;       /* (moved three times a frame) */
    *vy = (float)(int16_t)g16(m, b + 0x32) * 3 / 256;
    return true;
}
