/*
 * backdrop.c - see backdrop.h
 */
#include <stdlib.h>
#include "backdrop.h"
#include <math.h>
#include <string.h>

/* a bubble of the Little Mermaid's menus gone out of the console's screen, or on its way to it */
typedef struct {
    int x, y, age;                  /* y from the console's first line; age: its swing */
    uint8_t tile[32];
} Bubble;
#define BUBBLES 40

/* 4.0: what it is, for its sides (bd_beside) */
enum { NONE, TITLE, FLOOR, NIGHT, TILES, SEA, FLAT };

struct Backdrop {
    bool on;
    int kind;
    bool wide;                      /* bd_beside is asked for: what it alone needs is made too */
    int scy;                        /* TITLE: the line of its map at the top of the picture (the game has the next screen's sooner) */
    uint32_t two[2], air;           /* FLOOR, NIGHT: the floor's two colours, that of the air */
    uint32_t meadow[144][BD_W], sky[256][BD_W];     /* TITLE: the meadow without what stands on it; the sky over the console's, its last line the nearest */
    Bubble bub[BUBBLES];
    int nbub, wait, still;
    uint32_t dice, sea;
    uint8_t oam[0xA0];              /* the sprites of the frame before */
    /* Kirby's opening: what stood on the picture's lines when they left the console's view (0xFF000000: nothing), the
     * colours it was seen in */
    uint32_t stood[256][BD_W], seen[32];
    int king, king_x, king_y;       /* 3.16: Dedede in the opening (king_flies): 0 still to come, 1 come, 2 thrown out; his place then */
    uint8_t check[BD_H / 2 + 8][BD_W];  /* 3.16: Kirby's chequered floor, from the line where the art ends well enough (floor_on) */
    bool checked, floor;            /* (floor: it was there the frame before) */
    int grid;                       /* the tile of Super Robot's grid on this screen, 0: none (never tile 0) */
    uint32_t shot[24][20];          /* 3.16: a few points of the console's picture when this was last right (bd_kirby) */
    uint32_t pic[BD_H][BD_W];
};

/* Its memory, only once a screen needs it */
static bool made(Backdrop **b)
{
    if (!*b) *b = (Backdrop *)calloc(1, sizeof **b);
    return *b != NULL;
}

/* a line of a background tile, at x, y of the picture (y counted from the console's first line, less than 0 above it) */
static void tile_line(Backdrop *b, const GBC *g, int tile, int attr, int r, int x, int y, bool clear)
{
    const GBCPage *p = &g->s.page[0];
    int at = g->s.io[0x40] & 0x10 ? tile * 16 : 0x1000 + (int8_t)tile * 16;
    if (attr & 0x40) r = 7 - r;
    const uint8_t *v = p->vram[attr >> 3 & 1] + at + r * 2;
    const uint32_t *rgb = g->palc_rgb[0][0] + (attr & 7) * 4;
    uint32_t *o = b->pic[(y + BD_H) % BD_H];
    for (int c = 0; c < 8; c++, x++) {
        int k = attr & 0x20 ? c : 7 - c, ci = (v[0] >> k & 1) | (v[1] >> k & 1) << 1;
        if (x >= 0 && x < BD_W && (ci || !clear)) o[x] = rgb[ci];
    }
}

#define NOTHING 0xFF000000u

/* A colour between two, k / 256 of the way */
static uint32_t mix(uint32_t a, uint32_t b, int k)
{
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8) o |= (((a >> s & 255) * (uint32_t)(256 - k) + (b >> s & 255) * (uint32_t)k) >> 8) << s;
    return o;
}

/* 3.16: a tile of the background all over the picture, but on the console's own lines, in step with it */
static void tiled(Backdrop *b, const GBC *g, int tile, int above, int below)
{
    int scx = g->s.io[0x43], scy = g->s.io[0x42];
    for (int y = -BD_H / 2; y < BD_H / 2; y++)
        for (int x = -(scx & 7); x < BD_W && (y < 0 || y >= 144); x += 8) tile_line(b, g, tile, y < 0 ? above : below, (y + scy) & 7, x, y, false);
}

/* the cell of the background map at a place of the console's screen: its tile; its attributes */
static int cell(const GBC *g, int col, int row, int *attr)
{
    int at = (g->s.io[0x40] & 8 ? 0x1C00 : 0x1800) + ((row + g->s.io[0x42] / 8) & 31) * 32 + ((col + g->s.io[0x43] / 8) & 31);
    *attr = g->dmg ? 0 : g->s.page[0].vram[1][at];
    return g->s.page[0].vram[0][at];
}

/* a tile that repeats every 4 pixels both ways, or (odd) is its own negative that far on, in two colours (not in the tile's four
 * numbers: two of them can be the same black) */
static bool pattern(const GBC *g, int tile, int attr, bool odd)
{
    const uint8_t *v = g->s.page[0].vram[attr >> 3 & 1] + (g->s.io[0x40] & 0x10 ? tile * 16 : 0x1000 + (int8_t)tile * 16);
    const uint32_t *rgb = g->palc_rgb[0][0] + (attr & 7) * 4;
    uint32_t c[8][8], a = NOTHING, z = NOTHING;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            uint32_t k = c[y][x] = rgb[(v[y * 2] >> (7 - x) & 1) | (v[y * 2 + 1] >> (7 - x) & 1) << 1];
            if (a == NOTHING || k == a) a = k;
            else if (z == NOTHING || k == z) z = k;
            else return false;
        }
    if (z == NOTHING) return false;
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) if ((c[y][x] == c[y ^ 4][x]) == odd || (c[y][x] == c[y][x ^ 4]) == odd) return false;
    return true;
}

/* 3.16: Kirby's chequered floor in perspective, under his spring (the score between two balls: console's lines 112 to 143, and the
 * same upside down over it, lines 31 to 0) and under the ranking (8 lines lower, cut there). It is drawn as it would go on
 * towards the player: columns that meet 95 lines down, rows a little round, as fitted on the art (nine pixels in ten the same) */
#define FLOOR_FROM 119
/* Kirby's bonus stages: is the chequered floor there? If so it goes on to the horizon on both sides */
static bool floor_on(Backdrop *b, const GBC *g)
{
    if (!b->checked) {
        for (int i = 0; i < (int)(sizeof b->check / sizeof *b->check); i++)
            for (int x = 0; x < BD_W; x++) {
                float d = (float)(FLOOR_FROM + i - 95), u = ((float)x - 79.5f) / d, z = 126.0f / d;
                b->check[i][x] = ((int)floorf(u * 2.06f) + (int)floorf(sqrtf(z * z + u * u * 0.64f) + 0.6f)) & 1;
            }
        b->checked = true;
    }
    const int rows = (int)(sizeof b->check / sizeof *b->check);
    for (int low = 0; low <= 8; low += 8) {
        /* its two colours; is it there? (Kirby and the balls left stand on it) */
        uint32_t two[2] = { g->fb[143][0], NOTHING };
        for (int x = 1; x < BD_W && two[1] == NOTHING; x++) if (g->fb[143][x] != two[0]) two[1] = g->fb[143][x];
        int as = 0, not = 0, all = 0;
        for (int y = FLOOR_FROM + low; y < 144; y += 2)
            for (int x = 1; x < BD_W; x += 3, all++) {
                uint32_t c = g->fb[y][x];
                int k = b->check[y - low - FLOOR_FROM][x];
                as += c == two[k];
                not += c == two[!k];
            }
        int least = b->floor && b->on ? 50 : 72;            /* (all that bounces on it may hide a third) */
        if (as * 100 < all * least && not * 100 < all * least) continue;
        b->floor = true;
        if (not > as) { uint32_t t = two[0]; two[0] = two[1]; two[1] = t; }
        for (int y = 144; y < BD_H / 2; y++) {
            int i = y - low - FLOOR_FROM;
            for (int x = 0; x < BD_W; x++) b->pic[y][x] = two[b->check[i < rows ? i : rows - 1][x]];
        }
        b->kind = low ? NIGHT : FLOOR;
        b->two[0] = two[0];
        b->two[1] = two[1];
        b->air = g->fb[low ? 0 : 40][0];
        if (!low) {                                         /* the ceiling */
            for (int y = 1; y <= BD_H / 2; y++) memcpy(b->pic[BD_H - y], b->pic[143 + y < BD_H / 2 ? 143 + y : BD_H / 2 - 1], sizeof b->pic[0]);
            return true;
        }
        /* over the ranking, its night with more of its stars */
        static const uint8_t STAR[3] = { 0x1A, 0x0A, 0x1B };
        static const uint8_t SKY[][2] = { { 30, 14 }, { 118, 9 }, { 70, 26 }, { 146, 31 }, { 8, 40 }, { 98, 45 }, { 50, 57 }, { 132, 62 }, { 20, 75 }, { 84, 80 },
                                          { 112, 93 }, { 40, 98 }, { 150, 107 }, { 66, 116 }, { 6, 124 }, { 104, 131 }, { 34, 142 }, { 138, 150 }, { 78, 158 } };
        int attr;
        cell(g, 0, 1, &attr);
        uint32_t night = g->fb[0][0];
        for (int y = 1; y <= BD_H / 2; y++) for (int x = 0; x < BD_W; x++) b->pic[BD_H - y][x] = night;
        for (int i = 0; i < (int)(sizeof SKY / sizeof *SKY); i++)
            for (int y = 0; y < 8; y++) tile_line(b, g, STAR[i % 3], attr, y, SKY[i][0], y - 8 - SKY[i][1], false);
        return true;
    }
    return b->floor = false;
}

/* 3.16: the boards of one screen (the choice of the stage, the bosses, the games of a bonus): their chequered surround goes on */
static bool board_on(Backdrop *b, const GBC *g)
{
    int attr, other, t = cell(g, 0, 16, &attr);
    if (t != cell(g, 19, 16, &other) || !pattern(g, t, attr, true)) return false;
    tiled(b, g, t, attr, attr);
    b->kind = TILES;
    int same = 0;                                           /* the console shows it there */
    for (int x = 0; x < 8; x++) for (int y = 0; y < 8; y++) same += g->fb[128 + y][x] == b->pic[144 + y][x];
    return same > 56;
}

/* a sprite of 8 x 16, its lines above the console's screen */
static void sprite_above(Backdrop *b, const GBC *g, int tile, int attr, int x, int y)
{
    const uint8_t *v = g->s.page[0].vram[g->dmg ? 0 : attr >> 3 & 1] + (tile & 0xFE) * 16;
    const uint32_t *rgb = g->palc_rgb[0][1] + (g->dmg ? attr >> 4 & 1 : attr & 7) * 4;
    for (int r = 0; r < 16 && y + r < 0; r++) {
        if (y + r < -BD_H / 2) continue;
        for (int c = 0; c < 8; c++) {
            int k = attr & 0x20 ? c : 7 - c, ci = (v[r * 2] >> k & 1) | (v[r * 2 + 1] >> k & 1) << 1;
            if (ci && x + c >= 0 && x + c < BD_W) b->pic[y + r + BD_H][x + c] = rgb[ci];
        }
    }
}

/* 3.16: King Dedede drops into the opening from above the console's screen, and is thrown out through its top: here he is seen all the
 * way. He comes down three lines a frame, at column 32, as Kirby walks in a column a frame, and is first seen when Kirby is at 78: that says how
 * far up he is before. He leaves three lines a frame up, one column to the left */
static void king_flies(Backdrop *b, const GBC *g)
{
    static const struct { int8_t x, y; uint8_t tile, flip; } DROP[] = { { 0, 0, 0x0C, 0 }, { 8, 0, 0x1C, 0 }, { 16, 0, 0x1C, 0x20 }, { 24, 0, 0x0C, 0x20 },
                                                                        { 0, 16, 0x0E, 0 }, { 8, 16, 0x1E, 0 }, { 16, 16, 0x1E, 0x20 }, { 24, 16, 0x0E, 0x20 } },
                                                              FLUNG[] = { { 0, 0, 0x00, 0 }, { 8, 0, 0x10, 0 }, { 16, 0, 0x20, 0 }, { 0, 16, 0x02, 0 },
                                                                          { 8, 16, 0x12, 0 }, { 16, 16, 0x22, 0 }, { 24, 16, 0x32, 0 } };
    if (!b->on) b->king = 0;
    int walk = -1, attr = g->dmg ? 0 : 1;
    bool drop = false, flung = false;
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &g->s.page[0].oam[i * 4];
        int x = o[1] - 8, y = o[0] - 16;
        if (!o[0] || o[0] >= 160) continue;
        if (o[2] == 0x0E && !(o[3] & 0x20) && y < 16) { drop = true; b->king_x = x; b->king_y = y - 16; attr = o[3]; }
        if (o[2] == 0x02 && !(o[3] & 0x20) && y < 16) { flung = true; b->king_x = x; b->king_y = y - 16; attr = o[3]; }
        if (y == 113 && (o[2] & 0xC0) == 0x40 && (walk < 0 || x < walk)) walk = x;
    }
    if (drop) b->king = 1;
    else if (flung) b->king = 2;
    else if (b->king == 0 && walk >= 78 && walk < 160) { drop = true; b->king_x = 32; b->king_y = -29 - 3 * (walk - 78); }
    else if (b->king == 2 && b->king_y > -BD_H / 2) { flung = true; b->king_x--; b->king_y -= 3; }
    if (drop) for (int i = 0; i < 8; i++) sprite_above(b, g, DROP[i].tile, attr | DROP[i].flip, b->king_x + DROP[i].x, b->king_y + DROP[i].y);
    else if (flung) for (int i = 0; i < 7; i++) sprite_above(b, g, FLUNG[i].tile, attr | FLUNG[i].flip, b->king_x + FLUNG[i].x, b->king_y + FLUNG[i].y);
}

/* Kirby's Pinball Land. Its opening and its title are one picture, 160 x 256, the console looking at its lower part (SCY 112),
 * then at its top (0): the name and the menu, lines 0 to 143, the meadow under them. Under the title the rest of the meadow
 * is seen; under the meadow its ground goes on (the last row of tiles again); above, the sky, with clouds that keep still
 * while the console's view goes up. The name is not shown before its time: it comes out of the sky as the view starts to go
 * up, or the console's edge would cut it; and the bumpers stay on the meadow when they leave the view. */
static bool kirby_now(Backdrop **pb, const GBC *g)
{
    static const uint8_t GROUND[20] = { 0x7E, 0x7E, 0x7E, 0x8E, 0x6E, 0x5F, 0x4F, 0x7E, 0x7E, 0x7E, 0x7E, 0x7E, 0x5F, 0x4F, 0x7E, 0x8E, 0x6E, 0x7E, 0x7E, 0x7E };
    static const uint8_t NAME[10] = { 0xFF, 0x10, 0x06, 0x16, 0x26, 0x36, 0x46, 0x56, 0x66, 0x76 };
    static const uint8_t TREES[9] = { 0x69, 0x69, 0x0F, 0x31, 0x69, 0x1F, 0x0F, 0x1F, 0x0F };
    static const uint8_t CLOUD[2][3] = { { 0x2C, 0x3C, 0x4C }, { 0x5C, 0x6C, 0x7C } };
    static const struct { int16_t x, y; } SKY[] = { { 12, -36 }, { 98, -28 }, { 60, -60 }, { 126, -70 }, { 4, -84 }, { 82, -100 }, { 136, -122 },
                                                    { 34, -130 }, { 100, -152 }, { -8, -164 }, { 58, -186 }, { 128, -200 }, { 20, -226 }, { 90, -244 } };
    int map = g->s.io[0x40] & 8 ? 0x1C00 : 0x1800, scy = g->s.io[0x42], screen = g->s.wram[0x2ED];
    const uint8_t *t = g->s.page[0].vram[0] + map, *a = g->s.page[0].vram[1] + map;
    bool dmg = g->dmg;
    if (!(g->s.io[0x40] & 0x80)) return *pb && (*pb)->on;     /* the screen is off: the last picture is still shown, with its own */
    if (scy > 112 || g->s.io[0x43] || memcmp(t + 30 * 32, GROUND, sizeof GROUND) ||
        memcmp(t + 7 * 32, NAME, sizeof NAME) || memcmp(t + 26 * 32, TREES, sizeof TREES) || memcmp(t + 18 * 32 + 4, CLOUD[0], 3) || memcmp(t + 24 * 32 + 6, CLOUD[0], 3) ||
        (screen != 255 && screen != 4)) {
        if (!made(pb)) return false;
        return (*pb)->on = floor_on(*pb, g) || board_on(*pb, g);
    }
    if (!made(pb)) return false;
    Backdrop *b = *pb;
    b->kind = TITLE;
    for (int y = 0; y < 144 && b->wide; y++) {
        for (int x = 0; x < BD_W; x += 8) tile_line(b, g, t[(14 + y / 8) * 32 + x / 8], dmg ? 0 : a[(14 + y / 8) * 32 + x / 8], y & 7, x, y, false);
        memcpy(b->meadow[y], b->pic[y], sizeof b->pic[y]);
    }
    for (int y = -BD_H / 2; y < BD_H / 2; y++) {
        int row = scy + y;                                  /* of the picture of 256 lines */
        if (y < 0) row = 14 * 8 + (y & 7);                  /* the sky: a row of the picture with nothing on it */
        else if (row >= 256) row = 248 + (row & 7);
        int m = (row >> 3) * 32;
        for (int x = 0; x < BD_W; x += 8) tile_line(b, g, t[m + x / 8], dmg ? 0 : a[m + x / 8], row & 7, x, y, false);
    }
    /* the console must be showing it: the stage select keeps the last lines of this map, and there too 255 is a pause */
    int same = 0, all = 0;
    for (int y = 1; y < 144; y += 4) for (int x = 1; x < BD_W; x += 3, all++) same += g->fb[y][x] == b->pic[y][x];
    if (same * 10 < all * 7) return b->on = floor_on(b, g) || board_on(b, g);
    for (int i = 0; i < (int)(sizeof SKY / sizeof *SKY); i++)
        for (int y = 0; y < 16; y++)
            for (int c = 0; c < 3; c++) tile_line(b, g, CLOUD[y >> 3][c], dmg ? 0 : a[18 * 32 + 4 + c], y & 7, SKY[i].x + c * 8, SKY[i].y + y, false);
    b->scy = scy;
    if (b->wide) memcpy(b->sky, b->pic[BD_H - 256], sizeof b->sky);
    if (scy == 112) king_flies(b, g);
    if (scy < 112) {                                        /* the name, above the console's view */
        int in = (112 - scy) * 256 / 28;                    /* how much of it has come (of 256) */
        if (in > 256) in = 256;
        for (int row = 0; row < scy; row++)
            for (int x = 0; x < BD_W; x += 8) {
                int m = (row >> 3) * 32 + x / 8;
                if (row >= 11 * 8 || t[m] == 0xFF) continue;
                uint32_t *o = b->pic[row - scy + BD_H] + x, sky[8];
                memcpy(sky, o, sizeof sky);
                tile_line(b, g, t[m], dmg ? 0 : a[m], row & 7, x, row - scy, false);
                for (int c = 0; c < 8; c++) o[c] = mix(sky[c], o[c], in);
            }
    }
    bool fresh = !b->on || scy == 112 || memcmp(b->seen, g->palc_rgb[0][0], sizeof b->seen);
    if (fresh) {
        for (int y = 0; y < 256; y++) for (int x = 0; x < BD_W; x++) b->stood[y][x] = NOTHING;
        memcpy(b->seen, g->palc_rgb[0][0], sizeof b->seen);
    }
    for (int y = 0; y < 144; y++)
        for (int x = 0; x < BD_W; x++) b->stood[scy + y][x] = g->fb[y][x] != b->pic[y][x] ? g->fb[y][x] : NOTHING;
    if (!scy) {                                             /* the game puts out the sign that the edge cuts: the three of them */
        bool cut = false;
        for (int y = 136; y < 144; y++) for (int x = 60; x < 100; x++) if (g->fb[y][x] != b->pic[y][x]) cut = true;
        if (!cut) for (int y = 144; y < 162; y++) for (int x = 0; x < BD_W; x++) b->stood[y][x] = NOTHING;
    }
    for (int row = scy + 144; row < 256; row++)
        for (int x = 0; x < BD_W; x++) if (b->stood[row][x] != NOTHING) b->pic[row - scy][x] = b->stood[row][x];
    b->on = true;
    return true;
}

/* 3.16: Revenge of the 'Gator ($FFCE: the stop). 16, the gator that waits for the ball under the table: its walls of bricks go on, and
 * the shaft it falls through. 8 to 15, the bonus stages: a frame of small tiles in two colours, turn about, goes on */
bool bd_gator(Backdrop **pb, const GBC *g)
{
    if (!(g->s.io[0x40] & 0x80)) return *pb && (*pb)->on;   /* the screen is off: the last picture is still shown */
    int stop = g->s.hram[0x4E], a[2], t = cell(g, 0, 1, &a[0]);
    bool eater = stop == 16;
    if (eater) t = cell(g, 0, 16, &a[0]);
    bool same = t != 0x7F && (eater || (stop >= 8 && stop < 16));
    for (int r = eater ? 16 : 1; r < (eater ? 17 : 6) && same; r++) same = cell(g, 0, r, &a[1]) == t && cell(g, 19, r, &a[1]) == t;
    if (!same || !made(pb)) { bd_none(*pb); return false; }
    Backdrop *b = *pb;
    b->kind = TILES;
    if (!eater) { cell(g, 0, 1, &a[1]); cell(g, 0, 2, &a[0]); }
    int from = 0, to = 0;                                   /* the shaft at the top of the console's screen */
    uint32_t in = g->fb[0][80], edge = g->fb[14][64];
    if (eater) {
        for (from = 80; from > 0 && g->fb[0][from - 1] == in; from--) { }
        for (to = 80; to < BD_W && g->fb[0][to] == in; to++) { }
    }
    for (int y = -BD_H / 2; y < BD_H / 2; y++) {
        if (y >= 0 && y < 144) continue;
        int row = y + 1024, r = row >> 3;
        for (int c = 0; c < 20; c++) {
            int attr = a[(r + c) & 1];
            if (eater) cell(g, (c * 7 + r * 11) % 20, 16, &attr);       /* bricks of two reds, as they come */
            tile_line(b, g, t, attr, (y + g->s.io[0x42]) & 7, c * 8, y, false);
        }
        if (eater && y < 0 && to - from > 16 && to - from < 120) {
            uint32_t *o = b->pic[y + BD_H];
            for (int x = from; x < to; x++) o[x] = in;
            o[from] = o[to - 1] = edge;
        }
    }
    return b->on = true;
}

/* 3.16: the game gets the next screen ready a frame before it turns this one off, and off it stays for ten: while the console's picture is
 * still the same, so is what is around it (it went out with the title still there) */
bool bd_kirby(Backdrop **pb, const GBC *g)
{
    bool was = *pb && (*pb)->on, now = kirby_now(pb, g);
    Backdrop *b = *pb;
    if (!b || !(g->s.io[0x40] & 0x80) || (!now && !was)) return now;
    int same = 0;
    for (int y = 0; y < 24; y++)
        for (int x = 0; x < 20; x++) {
            uint32_t c = g->fb[y * 6][x * 8 + 3];
            same += b->shot[y][x] == c;
            if (now) b->shot[y][x] = c;
        }
    if (!now && same > 24 * 20 * 9 / 10) now = b->on = true;
    return now;
}

/* one colour from side to side on this line of the console's screen */
static bool plain(const GBC *g, int y)
{
    for (int x = 1; x < BD_W; x++) if (g->fb[y][x] != g->fb[y][0]) return false;
    return true;
}

/* One colour above the game's screen and one under it */
static void flat(Backdrop *b, uint32_t above, uint32_t below)
{
    b->kind = FLAT;
    for (int y = 0; y < BD_H; y++) for (int x = 0; x < BD_W; x++) b->pic[y][x] = y < BD_H / 2 ? below : above;
}

/* 3.16: Super Robot's score at the end of a ball and its high scores are written on a grid of thin lines, one tile again and again:
 * the one there most that is one. Its colours at the top and at the bottom are those of the nearest one there */
static bool grid(Backdrop **pb, const GBC *g)
{
    int n[256] = { 0 }, top[256], best = 0, a, was = *pb && (*pb)->on ? (*pb)->grid : 0;
    for (int r = 17; r >= 0; r--) for (int c = 0; c < 20; c++) { int t = cell(g, c, r, &a); n[t]++; top[t] = a; }
    if (was && n[was] >= 30) best = was;                    /* (in a fade its colours are not two any more) */
    if (!best) for (int i = 1; i < 256; i++) if (n[i] >= 30 && n[i] > n[best] * (best != 0) && pattern(g, i, top[i], false)) best = i;
    if (!best || !made(pb)) return false;
    int up = top[best], down = up;
    for (int r = 0; r < 18; r++) for (int c = 0; c < 20; c++) if (cell(g, c, r, &a) == best) down = a;
    (*pb)->grid = best;
    (*pb)->kind = TILES;
    tiled(*pb, g, best, up, down);
    return true;
}

/* Super Robot Pinball's title: white behind the name, black behind the robots; each goes on, up and down */
bool bd_srp(Backdrop **pb, const GBC *g)
{
    if (!(g->s.io[0x40] & 0x80)) return *pb && (*pb)->on;   /* the screen is off: the last picture is still shown */
    if (grid(pb, g)) return (*pb)->on = true;
    if (*pb) (*pb)->grid = 0;
    uint32_t up = g->fb[0][0], down = g->fb[143][0];
    bool on = *pb && (*pb)->on;
    if (down || !plain(g, 0) || !plain(g, 143) || (up != 0xFFFFFF && !(on && up)) || !made(pb)) { bd_none(*pb); return false; }
    flat(*pb, up, down);
    return (*pb)->on = true;
}

static uint32_t roll(Backdrop *b) { return (b->dice = b->dice * 1103515245u + 12345u) >> 16; }

/* One of the Little Mermaid's bubbles, going on past the console's screen */
static void bubble(Backdrop *b, const GBC *g, const uint8_t *tile, int x, int y)
{
    const uint32_t *rgb = g->palc_rgb[0][1];                /* the sprites' palette 0 */
    for (int r = 0; r < 16; r++) {
        if (y + r >= 0 && y + r < 144) continue;            /* the console's own screen */
        if (y + r < -BD_H / 2 || y + r >= BD_H / 2) continue;
        uint32_t *o = b->pic[(y + r + BD_H) % BD_H];
        for (int c = 0; c < 8; c++) {
            int ci = (tile[r * 2] >> (7 - c) & 1) | (tile[r * 2 + 1] >> (7 - c) & 1) << 1;
            if (ci && x + c >= 0 && x + c < BD_W) o[x + c] = rgb[ci];
        }
    }
}

/* a sprite of palette 0 at y, two columns away at most (the list is packed anew each time: a bubble has no place of its own) */
static int near_sprite(const uint8_t *oam, int x, int y)
{
    for (int i = 0; i < 40; i++) if (oam[i * 4] == y && !oam[i * 4 + 3] && abs(oam[i * 4 + 1] - x) <= 2) return i;
    return -1;
}

/* The Little Mermaid II's language screen, title and menus: blue, with bubbles that rise two lines every other frame (sprites of 8 x 16, palette
 * 0; the fish that points is palette 1). One that leaves the console's screen at its top goes on up the phone's; others come
 * from below, and burst before its edge, where the game has its own appear */
bool bd_mermaid(Backdrop **pb, const GBC *g)
{
    const GBCPage *p = &g->s.page[0];
    if (!made(pb)) return false;
    Backdrop *b = *pb;
    int rising = 0;
    uint8_t was[0xA0];
    memcpy(was, b->oam, sizeof was);
    memcpy(b->oam, p->oam, sizeof b->oam);
    /* the blue: most of the first line (bubbles cross it) */
    uint32_t sea = g->fb[0][0];
    int blue = 0;
    for (int x = 40; x < BD_W && blue < 100; x += 40) {
        blue = 0;
        for (int i = 0; i < BD_W; i++) blue += g->fb[0][i] == sea;
        if (blue < 100) sea = g->fb[0][x];
    }
    if (!(g->s.io[0x40] & 0x80)) return b->on;              /* the screen is off: the last picture still shown */
    if ((g->s.io[0x40] & 6) != 6 || blue < 100) { b->on = false; return false; }
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = p->oam + i * 4;
        if (o[0] && o[0] < 160 && !o[3]) rising += (near_sprite(was, o[1], o[0] + 1) >= 0 || near_sprite(was, o[1], o[0] + 2) >= 0) && near_sprite(was, o[1], o[0]) < 0;
    }
    b->still = rising ? 0 : b->still + 1;
    if (!b->on && (rising < 4 || sea != 0x0084FF)) return false;
    if (b->on && b->still > 4 && sea != b->sea) { b->on = false; return false; }         /* another screen */
    int any[40], n = 0;
    for (int i = 0; i < 40; i++) if (p->oam[i * 4] && p->oam[i * 4] < 160 && !p->oam[i * 4 + 3]) any[n++] = p->oam[i * 4 + 2] & 0xFE;
    if (!b->on) { b->nbub = 0; b->dice = b->dice * 31 + (uint32_t)g->s.frame_count + 7; b->wait = 0; }
    if (!b->on && n)                                        /* some there already */
        for (int k = 0; k < 16; k++) {
            Bubble *u = &b->bub[b->nbub++];
            memcpy(u->tile, p->vram[0] + any[roll(b) % (uint32_t)n] * 16, 32);
            u->x = (int)(roll(b) % 150);
            u->y = k & 1 ? -20 - (int)(roll(b) % 180) : 150 + (int)(roll(b) % 180);
            u->age = (int)(roll(b) & 63);
        }
    b->on = true;
    b->sea = sea;
    flat(b, sea, sea);
    b->kind = SEA;
    for (int i = 0; i < 40; i++) {                          /* the game's own, the parts of them out of its screen */
        const uint8_t *o = p->oam + i * 4, *q = was + i * 4;
        if (o[0] && o[0] < 176 && !o[3]) bubble(b, g, p->vram[0] + (o[2] & 0xFE) * 16, o[1] - 8, o[0] - 16);
        bool gone = q[0] && q[0] <= 2 && !q[3];
        for (int d = 0; gone && d < 3; d++) if (q[0] > d && near_sprite(p->oam, q[1], q[0] - d) >= 0) gone = false;
        if (gone && b->nbub < BUBBLES) {
            Bubble *u = &b->bub[b->nbub++];
            memcpy(u->tile, p->vram[0] + (q[2] & 0xFE) * 16, 32);
            u->x = q[1] - 8;
            u->y = q[0] - 16;
            u->age = 0;
        }
    }
    if (n && --b->wait <= 0 && b->nbub < BUBBLES) {
        Bubble *u = &b->bub[b->nbub++];
        memcpy(u->tile, p->vram[0] + any[roll(b) % (uint32_t)n] * 16, 32);
        u->x = (int)(roll(b) % 150);
        u->y = 340;
        u->age = (int)(roll(b) & 63);
        b->wait = 10 + (int)(roll(b) % 14);
    }
    for (int i = 0; i < b->nbub; i++) {
        Bubble *u = &b->bub[i];
        static const int8_t SWING[16] = { 0, 1, 2, 3, 3, 3, 2, 1, 0, -1, -2, -3, -3, -3, -2, -1 };
        u->y--;
        u->age++;
        if (u->y < -300 || (u->y >= 0 && u->y < 146)) { *u = b->bub[--b->nbub]; i--; continue; }
        bubble(b, g, u->tile, u->x + SWING[u->age >> 2 & 15] - SWING[0], u->y);
    }
    return true;
}

void bd_none(Backdrop *b) { if (b) b->on = false; }

/* The background made, and its size */
const uint32_t *bd_picture(const Backdrop *b, int *w, int *h)
{
    if (!b || !b->on) return NULL;
    *w = BD_W;
    *h = BD_H;
    return b->pic[0];
}

/* the edge of the console's picture is one colour, or one over another: it goes on outwards */
static bool still_edge(const GBC *g, int x)
{
    int turns = 0;
    for (int y = 1; y < 144; y++) turns += g->fb[y][x] != g->fb[y - 1][x];
    return turns <= 2;
}

/* The same around a screen shown smaller than the whole width. false: this one cannot, the usual surround is drawn */
bool bd_beside(Backdrop *b, const GBC *g, uint32_t *out, int w, int h, int gx, int gy)
{
    if (!b) return false;
    b->wide = true;                                         /* (TITLE: its parts are there from the next picture on) */
    if (!b->on || b->kind == NONE) return false;
    if (b->kind == TITLE && !b->meadow[0][0] && !b->meadow[143][0]) return false;
    if (b->kind == FLAT && (!still_edge(g, 0) || !still_edge(g, BD_W - 1))) return false;
    for (int Y = 0; Y < h; Y++) {
        int y = Y - gy;
        uint32_t *o = out + (size_t)Y * w;
        const uint32_t *own = b->pic[((y % BD_H) + BD_H) % BD_H], *from = own;
        bool beside = y >= 0 && y < 144;
        switch (b->kind) {
        case TITLE: {                                       /* by the lines of its map: the sky, to 143 (the makers' names stand there), the meadow */
            int m = b->scy + y;
            from = m < -256 ? b->sky[0] : m < 0 ? b->sky[256 + m] : m < 136 ? b->sky[120 + m] : m < 144 ? b->sky[255] :
                   m < 256 ? b->meadow[m - 112] : b->meadow[136 + (m & 7)];
            break;
        }
        case TILES: from = b->pic[144 + (y & 127)]; break;  /* (16 lines, 16 columns at most before it repeats) */
        case NIGHT: if (beside) from = b->pic[BD_H - 160 + y]; break;
        case SEA: if (beside) from = b->pic[BD_H / 2 - 1]; break;
        default: break;
        }
        for (int X = 0; X < w; X++) {
            int x = X - gx;
            if (x >= 0 && x < BD_W) {
                if (beside) { X = gx + BD_W - 1; continue; }
                o[X] = own[x];
            } else if (b->kind == FLOOR || (b->kind == NIGHT && y >= 120)) {
                int line = b->kind == NIGHT ? y - 8 : y > 71 ? y : 143 - y;         /* the ceiling is the floor upside down */
                if (line < 112) { o[X] = b->air; continue; }
                float d = (float)(line - 95), u = ((float)x - 79.5f) / d, z = 126.0f / d;
                o[X] = b->two[((int)floorf(u * 2.06f) + (int)floorf(sqrtf(z * z + u * u * 0.64f) + 0.6f)) & 1];
            } else if (b->kind == FLAT && beside) o[X] = g->fb[y][x < 0 ? 0 : BD_W - 1];
            else o[X] = from[((x % BD_W) + BD_W) % BD_W];
        }
    }
    return true;
}

void bd_free(Backdrop **b) { free(*b); *b = NULL; }
