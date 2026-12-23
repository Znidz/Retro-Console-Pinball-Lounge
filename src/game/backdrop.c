/*
 * backdrop.c - see backdrop.h
 */
#include "backdrop.h"
#include <stdlib.h>
#include <string.h>

struct Backdrop {
    bool on;
    /* Kirby's opening: what stood on the picture's lines when they left the console's view (0xFF000000: nothing), the
     * colours it was seen in */
    uint32_t stood[256][BD_W], seen[32];
    uint32_t pic[BD_H][BD_W];
};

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

static uint32_t mix(uint32_t a, uint32_t b, int k)
{
    uint32_t o = 0;
    for (int s = 0; s < 24; s += 8) o |= (((a >> s & 255) * (uint32_t)(256 - k) + (b >> s & 255) * (uint32_t)k) >> 8) << s;
    return o;
}

/* Kirby's Pinball Land. Its opening and its title are one picture, 160 x 256, the console looking at its lower part (SCY 112),
 * then at its top (0): the name and the menu, lines 0 to 143, the meadow under them. Under the title the rest of the meadow
 * is seen; under the meadow its ground goes on (the last row of tiles again); above, the sky, with clouds that keep still
 * while the console's view goes up. The name is not shown before its time: it comes out of the sky as the view starts to go
 * up, or the console's edge would cut it; and the bumpers stay on the meadow when they leave the view. */
bool bd_kirby(Backdrop **pb, const GBC *g)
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
        bd_none(*pb);
        return false;
    }
    if (!made(pb)) return false;
    Backdrop *b = *pb;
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
    if (same * 10 < all * 7) { b->on = false; return false; }
    for (int i = 0; i < (int)(sizeof SKY / sizeof *SKY); i++)
        for (int y = 0; y < 16; y++)
            for (int c = 0; c < 3; c++) tile_line(b, g, CLOUD[y >> 3][c], dmg ? 0 : a[18 * 32 + 4 + c], y & 7, SKY[i].x + c * 8, SKY[i].y + y, false);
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

void bd_none(Backdrop *b) { if (b) b->on = false; }

const uint32_t *bd_picture(const Backdrop *b, int *w, int *h)
{
    if (!b || !b->on) return NULL;
    *w = BD_W;
    *h = BD_H;
    return b->pic[0];
}

void bd_free(Backdrop **b) { free(*b); *b = NULL; }
