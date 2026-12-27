/*
 * design.c - "New Design": the screen of the Android version as one picture (see design.h).
 *
 * Everything is drawn in game pixels. The parts drawn here take the colours and the art of the
 * game: the frame of the Red table (red, yellow-green lines, its rivets), the walls of the Blue
 * table (its screws, the wall of the launch lane), the flippers of the game in the flipper keys,
 * the lane guides in the TILT pad (blue on the Red table, green on the Blue one), the lavender
 * and dark grey of the menus for their keys. The bonus stages and the menus go on below the
 * game with what the game itself shows (its tiles, its palettes, its background colour).
 */
#include <stdio.h>
#include "design.h"
#include "shell.h"
#include "../../src/front/font5x7.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define C_BLACK   0x000000u
#define C_WHITE   0xFFFFFFu
#define C_RED     0xFF0000u
#define C_YELLOW  0xC5FF00u          /* lines of the Red table */
#define C_RIVET   0x190000u          /* its rivets */
#define C_BLUE    0x005AFFu          /* the Blue table, the guides of the Red one */
#define C_LBLUE   0x5ACEFFu
#define C_GREEN   0x21BD6Bu          /* the guides of the Blue table */
#define C_DGREEN  0x006B21u
#define C_SHADE   0xADADDEu          /* lavender shading of the flippers and keys */
#define C_INK     0x31294Au          /* letters of the keys */
#define C_LAV     0x7B7BADu          /* the keys of the menus */
#define C_DARK    0x292929u          /* the dark grey of the high scores */
#define C_HINT    0x635273u

/* the frame of the tables built like the Red one (its colour, its lines, its rivets) and the
 * background of those built like the Blue one (its blue, the light blue of its launch lane),
 * measured on the tables of Generations: Gold 733A00 / C58400, Silver 525263 / 9494AD */
typedef struct { uint32_t frame, line, rivet; } RedFrame;
typedef struct { uint32_t back, lane; } BlueBack;
/* The colours of the frame around the Red table, or around Generations' Gold one */
static RedFrame red_frame(int table)
{
    if (table == PB_TABLE_GOLD) return (RedFrame){ 0x733A00u, 0xC58400u, C_RIVET };
    return (RedFrame){ C_RED, C_YELLOW, C_RIVET };
}
/* The colours behind the Blue table, or Generations' Silver one */
static BlueBack blue_back(int table)
{
    if (table == PB_TABLE_SILVER) return (BlueBack){ 0x525263u, 0x9494ADu };
    return (BlueBack){ C_BLUE, C_LBLUE };
}

#define CTL_W     220                /* the controls' design (3.1): this many of its pixels across a phone's screen */
#define CTL_H     60                 /* its rows, from the bottom of the screen up */
/* the funnels under the status bar: half width, depth, bands of lines under the outline */
#define RED_HV     13
#define RED_DEPTH  9
#define RED_BANDS  3
#define BLUE_HV    11
#define BLUE_DEPTH 8
#define BLUE_BANDS 7
#define HIDDEN_H  20                 /* the controls hidden: the room of MENU and START */
#define PILL_W    28
#define PILL_H    12
#define PILL_GAP  12                 /* between MENU and START, the controls hidden */
#define PILL_SLOP 5                  /* rows above and below them that press them too */
#define PAD_W     48
#define KEY_W     52                 /* the flipper keys */
#define CTL_EDGE  4                  /* the room under them, and beside the keys */

/* ------------------------------------------------------------------ drawing on the canvas */

typedef struct { uint32_t *p; int w, h; int to_white, to_black; } Canvas;

static uint32_t mix(uint32_t a, uint32_t b, int num, int den)  /* a + (b - a) * num / den */
{
    int r = (int)((a >> 16) & 255), g = (int)((a >> 8) & 255), bl = (int)(a & 255);
    r += (((int)((b >> 16) & 255) - r) * num) / den;
    g += (((int)((b >> 8) & 255) - g) * num) / den;
    bl += (((int)(b & 255) - bl) * num) / den;
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

/* the drawn parts follow the fades of the game */
static uint32_t faded(const Canvas *c, uint32_t col)
{
    if (c->to_white) col = mix(col, C_WHITE, c->to_white, 256);
    if (c->to_black) col = mix(col, C_BLACK, c->to_black, 256);
    return col;
}

/* A pixel, its colour as it is */
static inline void put_raw(Canvas *c, int x, int y, uint32_t col)
{
    if ((unsigned)x < (unsigned)c->w && (unsigned)y < (unsigned)c->h) c->p[y * c->w + x] = col;
}

static inline void put(Canvas *c, int x, int y, uint32_t col) { put_raw(c, x, y, faded(c, col)); }

/* A rectangle; it fades with the game's screen */
static void fill(Canvas *c, int x, int y, int w, int h, uint32_t col)
{
    col = faded(c, col);
    for (int j = y < 0 ? 0 : y; j < y + h && j < c->h; j++)
        for (int i = x < 0 ? 0 : x; i < x + w && i < c->w; i++) c->p[j * c->w + i] = col;
}

/* small pictures: one character per pixel, '.' transparent; mirror: flipped left-right */
static void sprite(Canvas *c, int x, int y, const char *const *rows, int n, const uint32_t *pal, bool mirror)
{
    for (int j = 0; j < n; j++) {
        int w = (int)strlen(rows[j]);
        for (int i = 0; i < w; i++) {
            char ch = rows[j][i];
            if (ch >= '0' && ch <= '9') put(c, mirror ? x + w - 1 - i : x + i, y + j, pal[ch - '0']);
        }
    }
}

static int text_w(const char *s) { int n = utf8_len(s); return n > 0 ? n * FONT_CELL_W - 1 : 0; }

/* A line of text in the 5 x 7 letters */
static void text(Canvas *c, int x, int y, const char *s, uint32_t col)
{
    while (*s) {
        const FontGlyph *g = font_glyph(utf8_next(&s));
        for (int r = 0; r < FONT_ROWS; r++)
            for (int k = 0; k < FONT_W; k++)
                if (g->rows[r] & (0x10 >> k)) put(c, x + k, y + r, col);
        x += FONT_CELL_W;
    }
}

/* letters with an outline, as the menus of the title screen */
static void text_outlined(Canvas *c, int x, int y, const char *s, uint32_t col, uint32_t outline)
{
    static const int d[8][2] = { { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
    for (int k = 0; k < 8; k++) text(c, x + d[k][0], y + d[k][1], s, outline);
    text(c, x, y, s, col);
}

/* a bitmap ('X' set), with an outline when outline != col */
static void bitmap(Canvas *c, int x, int y, const char *const *rows, int n, uint32_t col, uint32_t outline, bool outlined)
{
    int w = (int)strlen(rows[0]);
    if (outlined)
        for (int j = -1; j <= n; j++)
            for (int i = -1; i <= w; i++) {
                bool on = false;
                for (int dy = -1; dy <= 1 && !on; dy++)
                    for (int dx = -1; dx <= 1 && !on; dx++) {
                        int jj = j + dy, ii = i + dx;
                        if (jj >= 0 && jj < n && ii >= 0 && ii < w && rows[jj][ii] == 'X') on = true;
                    }
                if (on) put(c, x + i, y + j, outline);
            }
    for (int j = 0; j < n; j++)
        for (int i = 0; rows[j][i]; i++)
            if (rows[j][i] == 'X') put(c, x + i, y + j, col);
}

/* rounded box (pill): rows shortened near the corners */
static int corner_cut(int r, int dy)       /* pixels cut at a row dy (0 = first) of a corner of radius r */
{
    if (dy >= r) return 0;
    float yy = r - dy - 0.5f;
    return (int)floorf(r - sqrtf((float)r * r - yy * yy) + 0.5f);
}

/* A rectangle with round corners */
static void round_box(Canvas *c, int x, int y, int w, int h, int r, uint32_t col)
{
    for (int j = 0; j < h; j++) {
        int dy = j < h - 1 - j ? j : h - 1 - j;
        int cut = corner_cut(r, dy);
        fill(c, x + cut, y + j, w - 2 * cut, 1, col);
    }
}

/* ------------------------------------------------------------------ the letters of the keys */

/* MENU / START: a small font, 5 rows */
static const struct { char ch; const char *rows[5]; } SMALL[] = {
    { 'M', { "X...X", "XX.XX", "X.X.X", "X...X", "X...X" } },
    { 'E', { "XXX", "X..", "XX.", "X..", "XXX" } },
    { 'N', { "X..X", "XX.X", "X.XX", "X..X", "X..X" } },
    { 'U', { "X.X", "X.X", "X.X", "X.X", "XXX" } },
    { 'S', { "XXX", "X..", "XXX", "..X", "XXX" } },
    { 'T', { "XXX", ".X.", ".X.", ".X.", ".X." } },
    { 'A', { ".X.", "X.X", "XXX", "X.X", "X.X" } },
    { 'R', { "XX.", "X.X", "XX.", "X.X", "X.X" } },
};

static const char *const *small_glyph(char ch)
{
    for (size_t i = 0; i < sizeof SMALL / sizeof SMALL[0]; i++) if (SMALL[i].ch == ch) return SMALL[i].rows;
    return NULL;
}

/* The width of a text in the small letters */
static int small_w(const char *s)
{
    int w = 0;
    for (; *s; s++) { const char *const *g = small_glyph(*s); if (g) w += (int)strlen(g[0]) + 1; }
    return w > 0 ? w - 1 : 0;
}

/* A line of text in the small letters (MENU, START) */
static void small_text(Canvas *c, int x, int y, const char *s, uint32_t col)
{
    for (; *s; s++) {
        const char *const *g = small_glyph(*s);
        if (!g) continue;
        bitmap(c, x, y, g, 5, col, col, false);
        x += (int)strlen(g[0]) + 1;
    }
}

/* the small font at twice the size (MENU and START on the wider canvases: 3.0) */
static void small_text2(Canvas *c, int x, int y, const char *s, uint32_t col)
{
    for (; *s; s++) {
        const char *const *g = small_glyph(*s);
        if (!g) continue;
        int w = (int)strlen(g[0]);
        for (int j = 0; j < 5; j++)
            for (int i = 0; i < w; i++)
                if (g[j][i] == 'X') fill(c, x + 2 * i, y + 2 * j, 2, 2, col);
        x += 2 * (w + 1);
    }
}

/* TILT, in the strokes of the game's big letters (two pixels) */
static const char *const BIG_T[9] = { "XXXXXX", "XXXXXX", "..XX..", "..XX..", "..XX..", "..XX..", "..XX..", "..XX..", "..XX.." };
static const char *const BIG_I[9] = { "XXXXXX", "XXXXXX", "..XX..", "..XX..", "..XX..", "..XX..", "..XX..", "XXXXXX", "XXXXXX" };
static const char *const BIG_L[9] = { "XX....", "XX....", "XX....", "XX....", "XX....", "XX....", "XX....", "XXXXXX", "XXXXXX" };
/* B and A of the keys of the menus */
static const char *const BIG_B[10] = { "XXXXX..", "XXXXXX.", "XX..XX.", "XX..XX.", "XXXXX..", "XXXXXX.", "XX...XX", "XX...XX", "XXXXXXX", "XXXXXX." };
static const char *const BIG_A[10] = { "..XXX..", ".XXXXX.", "XXX.XXX", "XX...XX", "XX...XX", "XXXXXXX", "XXXXXXX", "XX...XX", "XX...XX", "XX...XX" };

/* ------------------------------------------------------------------ the art of the tables */

/* a screw of the Blue table (its top corners), and a rivet of the Red table's frame */
static const char *const SCREW[13] = {
    ".....0000....",
    "..2...00000..",
    ".22.21112000.",
    ".2.110001100.",
    "2.21021101200",
    "2.10220110100",
    "2.10200010100",
    "2.10..02201.0",
    "1.210.22012..",
    ".1.1100011...",
    ".11.21112.22.",
    "..11.....22..",
    "....12222....",
};
static const char *const RIVET[4] = { ".00.", "0120", "02.0", ".00." };

/* The game's own flipper in the flipper keys (2.9, the user's design): its three positions as the
 * game draws them, from its tiles in the ROM played (nd_set_flipper; nothing of the game's art is
 * in this program). The right flipper, as the OAM frames of DrawFlippers make it (rest, half way,
 * up: three 8 x 16 sprites each, y, x, first tile - $60); the left one is its mirror image. The three
 * share one box, so that the pivot stays put. */
#define FLIP_MAX 32
static const int8_t FLIP_OAM[3][3][3] = {
    { { 0x0C, 5, 4 }, { 0x0A, -3, 2 }, { 0x14, -11, 0 } },
    { { 0x0C, 5, 10 }, { 0x04, -3, 8 }, { 0x0C, -11, 6 } },
    { { 0x0A, 5, 16 }, { 0x03, -3, 14 }, { -3, -11, 12 } },
};
static uint8_t flip_px[3][FLIP_MAX][FLIP_MAX];  /* colour numbers (0: transparent) */
static int flip_w, flip_h;                      /* the box of the three, 0: no sprite */

/* The game's own flipper, taken from its tiles, for the icon */
void nd_set_flipper(const uint8_t *tiles)
{
    flip_w = flip_h = 0;
    if (!tiles) return;
    int x0 = 99, y0 = 99, x1 = -99, y1 = -99;
    static int8_t px[3][48][40];
    memset(px, 0, sizeof px);
    for (int f = 0; f < 3; f++)
        for (int s = 0; s < 3; s++)
            for (int r = 0; r < 16; r++) {
                const uint8_t *row = tiles + (FLIP_OAM[f][s][2] + r / 8) * 16 + (r % 8) * 2;
                for (int b = 0; b < 8; b++) {
                    int c = ((row[0] >> (7 - b)) & 1) | (((row[1] >> (7 - b)) & 1) << 1);
                    int x = FLIP_OAM[f][s][1] + b + 12, y = FLIP_OAM[f][s][0] + r + 4;
                    if (!c || x < 0 || x >= 40 || y < 0 || y >= 48) continue;
                    px[f][y][x] = (int8_t)c;
                    if (x < x0) x0 = x;
                    if (x > x1) x1 = x;
                    if (y < y0) y0 = y;
                    if (y > y1) y1 = y;
                }
            }
    if (x1 < x0 || x1 - x0 + 1 > FLIP_MAX || y1 - y0 + 1 > FLIP_MAX) return;
    flip_w = x1 - x0 + 1;
    flip_h = y1 - y0 + 1;
    for (int f = 0; f < 3; f++)
        for (int y = 0; y < flip_h; y++)
            for (int x = 0; x < flip_w; x++) flip_px[f][y][x] = (uint8_t)px[f][y0 + y][x0 + x];
}

/* ------------------------------------------------------------------ layout */

static int floor_div(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

/* the last row of a funnel's lines, under the status bar (its tip) */
static int funnel_bottom(int hv, int depth, int nb) { return -1 + floor_div((hv - 1) * depth, hv) + nb; }

/* Screen pixels a pixel of the controls takes (3.1), from the screen alone: a phone's width is CTL_W of them. On a short
 * screen a little less (to 72%), as much as the Pokemon tables (290 rows, as wide as the screen) leave above them; on a
 * wide one (a tablet, an open foldable) at most a fifth of its height for all of them. */
static float ctl_scale(int sw, int sh, int inset_b, bool hidden)
{
    float cs = (float)sw / CTL_W, least = cs * 0.72f, cap = (hidden ? 0.4f : 0.2f) * sh / CTL_H;
    if (!hidden) {
        float left = ((float)(sh - inset_b) - 290.0f * sw / ND_W) / CTL_H;
        if (cs > left) cs = left;
        if (cs < least) cs = least;
    }
    if (cs > cap) cs = cap;
    return cs < 0.05f ? 0.05f : cs;
}

/* How many rows of a table `lw` pixels wide fit above the controls at FULL WIDTH */
int nd_full_width_rows(int sw, int sh, int inset_t, int inset_b, int lw, bool hidden)
{
    if (sw < 1 || lw < 1) return 0;
    float s = (float)sw / lw;
    return (int)floorf((sh - inset_t - inset_b - (hidden ? HIDDEN_H : CTL_H) * ctl_scale(sw, sh, inset_b, hidden)) / s - 0.01f);
}

/* Where everything is, in the game's pixels: the game, the controls, how many screen pixels one takes */
void nd_layout(NdLayout *L, int sw, int sh, int inset_t, int inset_b, int corner, int gw, int gh, int scene, bool tee, bool hidden, int lw, int lh)
{
    memset(L, 0, sizeof *L);
    L->scene = scene;
    L->tee = tee;
    L->hidden = hidden;
    if (sw < 1) sw = 1;
    if (sh < 1) sh = 1;
    if (gw < 1) gw = ND_W;
    if (gh < 1) gh = 144;
    bool wide = lw > 0 && lh > 0;
    if (wide && lw < gw) lw = gw;
    if (wide && lh < gh) lh = gh;
    L->sw = sw;
    L->sh = sh;

    /* the controls first (3.1): their size and their places come from the screen alone, so that nothing of them moves from
     * a game to another, from a table to a menu. The flipper keys at the sides, where the thumbs rest, the pad in the
     * middle, MENU and START between them, all on one line (the user's design) */
    float cs = ctl_scale(sw, sh, inset_b, hidden);
    L->cs = cs;
    L->dw = (int)ceilf(sw / cs - 0.01f);
    L->db = (int)floorf((sh - inset_b) / cs + 0.01f);
    int pcx = L->dw / 2, m = CTL_EDGE + (int)lroundf(corner / cs) / 6;
    int cy = L->db - CTL_EDGE - KEY_W / 2, ctl_top = cy - KEY_W / 2 - 3;
    L->btn[ND_LFLIP] = (NdRect){ m, cy - KEY_W / 2, KEY_W, KEY_W };
    L->btn[ND_RFLIP] = (NdRect){ L->dw - m - KEY_W, cy - KEY_W / 2, KEY_W, KEY_W };
    L->btn[ND_PAD] = (NdRect){ pcx - PAD_W / 2, cy - PAD_W / 2, PAD_W, PAD_W };
    int room = pcx - PAD_W / 2 - (m + KEY_W), gap = (room - PILL_W) / 2;       /* between a key and the pad */
    if (gap > 6) gap = 6;                                                      /* near the pad */
    if (gap < 1) gap = 1;
    L->btn[ND_MENU] = (NdRect){ pcx - PAD_W / 2 - gap - PILL_W, cy - PILL_H / 2, PILL_W, PILL_H };
    L->btn[ND_START] = (NdRect){ pcx + PAD_W / 2 + gap, cy - PILL_H / 2, PILL_W, PILL_H };
    if (hidden) {
        /* the controls hidden (2.9): MENU and START only, at the bottom (the pad and the keys keep their places, neither
         * drawn nor touched); the whole screen is the game's */
        int py = L->db - CTL_EDGE - PILL_H;
        L->btn[ND_MENU] = (NdRect){ pcx - PILL_GAP / 2 - PILL_W, py, PILL_W, PILL_H };
        L->btn[ND_START] = (NdRect){ pcx + PILL_GAP / 2, py, PILL_W, PILL_H };
        ctl_top = py - 3;
    }
    float ctl = (hidden ? HIDDEN_H : CTL_H) * cs;                              /* their room, in screen pixels */

    /* the game: as wide as the screen; a screen too short for the table over the controls gets a smaller picture. wide: one
     * scale for all the game's screens (that of its table), so that nothing moves from one board to another */
    float s = (float)sw / (wide ? lw : ND_W), smax = (sh - inset_b - ctl) / (wide ? lh : gh);
    if (s > smax) s = smax;
    if (s < 0.01f) s = 0.01f;
    int cw = (int)ceilf(sw / s - 0.01f), ch = (int)ceilf(sh / s - 0.01f);
    if (cw > ND_MAX_W) cw = ND_MAX_W;
    if (ch > ND_MAX_H - ND_STRIP_H) ch = ND_MAX_H - ND_STRIP_H;
    L->scale = s;
    L->cw = cw;
    L->ch = ch;
    L->vh = (int)floorf(sh / s + 0.01f);
    if (L->vh > ch) L->vh = ch;
    L->gw = gw;
    L->gh = gh;
    L->gx = (cw - gw) / 2;
    int it = (int)ceilf(inset_t / s - 0.01f), ib = (int)ceilf(inset_b / s - 0.01f);
    L->bottom = L->vh - ib;
    /* under the camera cut-out when there is room above the controls, else higher (the table then goes under it: its top is
     * the frame) */
    int left = (int)floorf((sh - inset_b - ctl) / s + 0.01f) - gh;
    L->gy = left <= 0 ? 0 : left < it ? left : it;
    L->corner = (int)lroundf(corner / s);
    bool table = scene == ND_SCENE_RED || scene == ND_SCENE_BLUE;
    int top = (int)floorf(ctl_top * cs / s);                                   /* the top of the controls on the canvas */
    /* the screens of the Game Boy's size, and (3.0) any other screen shorter than the table the layout is made for (a
     * title, a cutscene, a menu: the Mega Drive's 224 rows): centred between the top and the controls, never under the
     * camera cut-out; what they show continues above and below them */
    if (!table ? gh <= PB_STAGE_H || (wide && gh < lh) || gh * 4 < top * 3 :
        wide && gh * 4 < lh * 3) {                                             /* (3.5) and a board of one screen (Battle Pinball) */
        int y = (top - gh) / 2;
        if (y > L->gy) L->gy = y;
    }
    L->play_h = table || L->gy + gh > top ? L->gy + gh : top;
    if (hidden) L->play_h = L->vh;
}

/* The first row of the screen the controls use */
float nd_controls_top(const NdLayout *L)
{
    return (L->hidden ? L->btn[ND_MENU].y - 3 : L->btn[ND_LFLIP].y - 3) * L->cs;
}

/* The part of the screen that belongs to the game */
void nd_play_rect(const NdLayout *L, float *x, float *y, float *w, float *h)
{
    *x = L->gx * L->scale;
    *y = 0;
    *w = L->gw * L->scale;
    *h = L->play_h * L->scale;
}

/* The part its picture takes */
void nd_game_rect(const NdLayout *L, float *x, float *y, float *w, float *h)
{
    *x = L->gx * L->scale;
    *y = L->gy * L->scale;
    *w = L->gw * L->scale;
    *h = L->gh * L->scale;
}

/* The shapes of the controls as they are drawn (draw_pill, draw_key, draw_pad), shadows included,
 * at a pixel of the canvas: a pill (rounded box), a flipper key (key_out), the pad (the cross: the arm,
 * ND_DIR_*; 0 its centre; -1 outside). */
static bool in_pill(const NdRect *r0, int px, int py)
{
    /* (3.1) a little above and below its picture too: it is small for a finger */
    NdRect R = { r0->x, r0->y - PILL_SLOP, r0->w, r0->h + 2 * PILL_SLOP }, *r = &R;
    for (int s = 0; s <= 1; s++) {                                  /* the pill, its shadow a row lower */
        int j = py - (r->y + s);
        if (j < 0 || j >= r->h) continue;
        int cut = corner_cut(3, j < r->h - 1 - j ? j : r->h - 1 - j);
        if (px >= r->x + cut && px < r->x + r->w - cut) return true;
    }
    return false;
}

static float key_out(int sys, float half, float x, float y, bool mirror);
/* A point is on a round flipper key (its outline: key_out) */
static bool in_key(const NdRect *r, int px, int py, int sys, bool mirror)
{
    float half = r->w / 2.0f;
    return key_out(sys, half, px - r->x + 0.5f - half, py - r->y + 0.5f - half, mirror) < 0;
}

static int pad_part(int n, int x, int y, bool tee)               /* x, y from the centre */
{
    int a = n / 3 + ((n / 3) % 2 == 0 ? 1 : 0), half = n / 2, ha = a / 2;
    if (tee && y > ha) return -1;                                   /* the T: no down arm */
    if (x < -half || x >= half || y < -half || y >= half) return -1;
    int X = x < 0 ? -x - 1 : x, Y = y < 0 ? -y - 1 : y;
    if (!((X <= ha && Y < half) || (Y <= ha && X < half))) return -1;
    if (Y <= ha && X > ha) return x < 0 ? ND_DIR_LEFT : ND_DIR_RIGHT;
    if (X <= ha && Y > ha) return y < 0 ? ND_DIR_UP : ND_DIR_DOWN;
    return 0;
}

/* the disc under the cross of a Mega Drive's or a Super Nintendo's pad (4.4), from the centre: none under the bar of the T */
static bool on_disc(int sys, int half, int x, int y, bool tee, int ha)
{
    float fx = x + 0.5f, fy = y + 0.5f;
    return (sys == PB_SYS_MD || sys == PB_SYS_SNES) && fx * fx + fy * fy < (float)half * half && !(tee && y > ha);
}

/* A point is on the directional pad: which arm, or -1 */
static int in_pad(const NdRect *r, int px, int py, bool tee, int sys)
{
    int x = px - (r->x + r->w / 2), y = py - (r->y + r->w / 2);
    int d = pad_part(r->w, x, y, tee);
    if (d < 0) d = pad_part(r->w, x, y - 1, tee);                 /* its shadow, a row lower (2.9: all of it) */
    int n = r->w, ha = (n / 3 + ((n / 3) % 2 == 0 ? 1 : 0)) / 2;
    if (d < 0 && on_disc(sys, n / 2, x, y, tee, ha)) {            /* between two arms: the nearer one */
        int X = x < 0 ? -x - 1 : x, Y = y < 0 ? -y - 1 : y;
        d = X >= Y || (tee && y > 0) ? (x < 0 ? ND_DIR_LEFT : ND_DIR_RIGHT) : y < 0 ? ND_DIR_UP : ND_DIR_DOWN;
    }
    return d;
}

/*
 * The control under a point of the screen, below the game only: on the pixels of their pictures
 * only (2.9, as in 2.7): the shape of a flipper key, the cross or the T of the pad (its arm, one
 * direction: a tilt never comes with another one), the rounded box of a pill, their shadows
 * included. Up to 2.6 margins around the controls, in 2.8 the whole quarter of the screen beside
 * the pad for the flipper keys. With the controls hidden, MENU and START only.
 */
/* The corners of the screen belong to the flipper keys: a thumb comes down anywhere in a large area around each key
 * (to the middle of the screen across, as far as the pad, and two keys and a bit up from the key, over the lower
 * part of the table too) and flips. The pad and the MENU and START keys are checked first. */
static int flip_zone(const NdLayout *L, int px, int py)
{
    const NdRect *l = &L->btn[ND_LFLIP], *r = &L->btn[ND_RFLIP], *p = &L->btn[ND_PAD];
    if (l->w <= 0 || r->w <= 0) return -1;
    for (int i = 0; i < 2; i++) {
        const NdRect *k = i ? r : l;
        int n = k->w, top = k->y - n * 23 / 10;
        /* its half of the bottom of the screen (3.0: every game, the Mega Drive's wider canvas too): from the side
         * of the screen to the pad (MENU and START, checked first, keep theirs) */
        int lo = i == 0 ? 0 : L->dw / 2, hi = i == 0 ? L->dw / 2 : L->dw;
        if (p->w > 0 && !L->hidden) {
            if (i == 0) hi = p->x - 2;
            else lo = p->x + p->w + 2;
        }
        if (py >= top && px >= lo && px < hi) return i ? ND_RFLIP : ND_LFLIP;
    }
    return -1;
}

/* The control under a point of the screen, or -1. `zones`: with the controls hidden, the bottom corners are the flippers */
int nd_hit_zones(const NdLayout *L, float sx, float sy, uint8_t *dirs, bool zones)
{
    float play = L->play_h * L->scale;
    *dirs = 0;
    int px = (int)floorf(sx / L->cs), py = (int)floorf(sy / L->cs);      /* in the controls' pixels */
    if (in_pill(&L->btn[ND_MENU], px, py)) return ND_MENU;
    if (in_pill(&L->btn[ND_START], px, py)) return ND_START;
    if (L->hidden) return zones && L->corners ? flip_zone(L, px, py) : -1;     /* (up to 4.3 none: a table as tall as the screen had no flippers) */
    const NdRect *p = &L->btn[ND_PAD];
    if (sy >= play && p->w > 0) {
        int d0 = in_pad(p, px, py, L->tee, L->sys);
        if (d0 >= 0) { *dirs = (uint8_t)d0; return ND_PAD; }
    }
    int z = zones ? flip_zone(L, px, py) : -1;
    if (z >= 0) return z;
    if (sy < play) return -1;
    if (p->w <= 0) return -1;
    int d = in_pad(p, px, py, L->tee, L->sys);
    if (d >= 0) { *dirs = (uint8_t)d; return ND_PAD; }
    if (in_key(&L->btn[ND_LFLIP], px, py, L->sys, false)) return ND_LFLIP;
    if (in_key(&L->btn[ND_RFLIP], px, py, L->sys, true)) return ND_RFLIP;
    return -1;
}

/* The console's buttons of a control: on a table the pad tilts, elsewhere it is the pad */
uint8_t nd_key_buttons(int key, uint8_t dirs, bool field, bool tee)
{
    switch (key) {
    case ND_LFLIP: return field ? ND_GB_LEFT : ND_GB_B;
    case ND_RFLIP: return ND_GB_A;
    case ND_START: return ND_GB_START;
    case ND_PAD: {
        uint8_t m = 0;
        if (field) {
            if (dirs & ND_DIR_LEFT) m |= ND_GB_DOWN;
            if (dirs & ND_DIR_RIGHT) m |= ND_GB_B;
            if (!dirs || (dirs & ND_DIR_UP)) m |= ND_GB_SELECT;    /* the up arm and TILT itself */
        } else if (tee) {                                 /* the game's menus: SAVE over CANCEL */
            if (dirs & ND_DIR_LEFT) m |= ND_GB_LEFT | ND_GB_UP;
            if (dirs & ND_DIR_RIGHT) m |= ND_GB_RIGHT | ND_GB_DOWN;
            if (dirs & ND_DIR_UP) m |= ND_GB_UP;
        } else {
            if (!dirs) m |= ND_GB_SELECT;                 /* the centre of the directional pad */
            if (dirs & ND_DIR_LEFT) m |= ND_GB_LEFT;
            if (dirs & ND_DIR_RIGHT) m |= ND_GB_RIGHT;
            if (dirs & ND_DIR_UP) m |= ND_GB_UP;
            if (dirs & ND_DIR_DOWN) m |= ND_GB_DOWN;
        }
        return m;
    }
    default: return 0;
    }
}

/* The other way round: the controls to show pressed for the buttons held, a gamepad's too */
void nd_targets(uint8_t on, bool field, bool tee, bool menu_open, float target[ND_NBTN], uint8_t *dirs)
{
    if (menu_open) on = 0;
    uint8_t d = 0;
    if (field) {
        if (on & ND_GB_DOWN) d |= ND_DIR_LEFT;
        if (on & ND_GB_B) d |= ND_DIR_RIGHT;
        if (on & ND_GB_SELECT) d |= ND_DIR_UP;
    } else if (tee) {                                     /* (no down arm: DOWN is the right arrow) */
        if (on & ND_GB_LEFT) d |= ND_DIR_LEFT;
        if (on & (ND_GB_RIGHT | ND_GB_DOWN)) d |= ND_DIR_RIGHT;
        if ((on & ND_GB_UP) && !(on & ND_GB_LEFT)) d |= ND_DIR_UP;
    } else {
        if (on & ND_GB_LEFT) d |= ND_DIR_LEFT;
        if (on & ND_GB_RIGHT) d |= ND_DIR_RIGHT;
        if (on & ND_GB_UP) d |= ND_DIR_UP;
        if (on & ND_GB_DOWN) d |= ND_DIR_DOWN;
    }
    *dirs = d;
    target[ND_LFLIP] = (field ? (on & ND_GB_LEFT) : (on & ND_GB_B)) ? 1.0f : 0.0f;
    target[ND_RFLIP] = (on & ND_GB_A) ? 1.0f : 0.0f;
    target[ND_PAD] = (d || (!field && !tee && (on & ND_GB_SELECT))) ? 1.0f : 0.0f;
    target[ND_START] = (on & ND_GB_START) ? 1.0f : 0.0f;
    target[ND_MENU] = menu_open ? 1.0f : 0.0f;
}

/* A key goes down at once and comes up over three pictures */
void nd_animate(float press[ND_NBTN], const float target[ND_NBTN])
{
    for (int i = 0; i < ND_NBTN; i++) {
        if (target[i] > press[i]) press[i] = target[i];
        else press[i] = fmaxf(target[i], press[i] - 0.34f);
    }
}

/* ------------------------------------------------------------------ under the tables */

/* The funnel of the drain under the status bar, centred between columns cx-1 and cx: white
 * from the status bar down, outlined in black, the lines of the table under the outline (bands,
 * from the outline down). The lines go up along the funnel to the status bar. */
static void funnel(Canvas *c, int cx, int y0, int hv, int depth, const uint32_t *bands, int nb, int x0, int x1)
{
    for (int x = x0; x < x1; x++) {
        int dxv = x < cx ? cx - x : x - cx + 1;
        int e = y0 - 1 + floor_div((hv - dxv) * depth, hv);      /* the outline */
        for (int y = y0; y < e; y++) put(c, x, y, C_WHITE);
        if (e >= y0) put(c, x, e, dxv <= hv ? C_BLACK : bands[0]);
        for (int k = 0; k < nb; k++) if (e + 1 + k >= y0) put(c, x, e + 1 + k, bands[k]);
        /* steep steps of the outline: no hole between the columns */
        int dn = (x < cx ? dxv - 1 : dxv + 1), en = y0 - 1 + floor_div((hv - dn) * depth, hv);
        if (dxv <= hv && en < e - 1)
            for (int y = en + 1; y < e; y++) put(c, x, y, C_BLACK);
    }
}

/* distance of a pixel to the left, right and bottom edges of the panel, its bottom corners
 * rounded as the screen's */
static int frame_dist(int x, int y, int x0, int x1, int yb, int r)
{
    int dx = 0, dy = 0;
    if (x < x0 + r) dx = x0 + r - x; else if (x > x1 - 1 - r) dx = x - (x1 - 1 - r);
    if (y > yb - 1 - r) dy = y - (yb - 1 - r);
    if (dx && dy) return r - (int)lroundf(sqrtf((float)(dx * dx + dy * dy)));
    int d = x - x0;
    if (x1 - 1 - x < d) d = x1 - 1 - x;
    if (yb - 1 - y < d) d = yb - 1 - y;
    return d;
}

/* the frame of the Red table goes on and closes under it: red, the yellow-green line (two
 * pixels, one from the edge), its rivets, the funnel of the drain */
static void panel_red(Canvas *c, const NdLayout *L, int table)
{
    /* across the whole screen, also where the table is narrower (3.1); its funnel under the table's */
    int x0 = 0, x1 = c->w, y0 = L->gy + L->gh, yb = L->vh, mid = L->gx + ND_W / 2;
    int r = L->corner > 3 ? L->corner : 3;
    RedFrame fr = red_frame(table);
    uint32_t red = faded(c, fr.frame), yel = faded(c, fr.line), blk = faded(c, C_BLACK);
    for (int y = y0; y < c->h; y++)
        for (int x = x0; x < x1; x++) {
            uint32_t col = red;
            if (y < yb) {
                int d = frame_dist(x, y, x0, x1, yb, r);
                col = d < 0 ? blk : (d == 1 || d == 2) ? yel : red;
            }
            put_raw(c, x, y, col);
        }
    fill(c, x0 + 1, y0 + 2, x1 - x0 - 2, 2, fr.line);         /* the top line, under the status bar */
    const uint32_t bands[RED_BANDS] = { fr.frame, fr.line, fr.line };
    funnel(c, mid, y0, RED_HV, RED_DEPTH, bands, RED_BANDS, x0 + 3, x1 - 3);
    const uint32_t rpal[] = { fr.rivet, C_WHITE, fr.line };
    int ty = y0 + 5;
    sprite(c, x0 + 4, ty, RIVET, 4, rpal, false);
    sprite(c, x1 - 8, ty, RIVET, 4, rpal, false);
    sprite(c, mid - 22, ty, RIVET, 4, rpal, false);
    sprite(c, mid + 18, ty, RIVET, 4, rpal, false);
    /* the bottom ones stay inside the line when the corners are round */
    int o = (int)ceilf(r - (r - 4) / 1.4142f);
    if (o < 4) o = 4;
    if (yb - o - 4 > ty + 8) {
        sprite(c, x0 + o, yb - o - 4, RIVET, 4, rpal, false);
        sprite(c, x1 - o - 4, yb - o - 4, RIVET, 4, rpal, false);
    }
}

/* the Blue table: blue, the funnel in the lines of its walls, the wall of the launch lane on the
 * right (as the table shows it at its original width), its screws */
static void panel_blue(Canvas *c, const NdLayout *L, int table)
{
    int x0 = L->gx, x1 = L->gx + ND_W, y0 = L->gy + L->gh, yb = L->vh;
    BlueBack bk = blue_back(table);
    fill(c, 0, y0, c->w, c->h - y0, bk.back);               /* (3.1: across the whole screen) */
    /* the lane wall: black, blue, four light blue, blue; the lane widens at the bottom (its wall
     * turns left), the blue edge of the table goes on down to the bottom */
    int bend = yb - 28;
    for (int y = y0; y < c->h; y++) {
        int k = y >= bend ? (y - bend) / 4 + 1 : 0;
        int xk = x1 - 8 - k;
        put(c, xk, y, C_BLACK);
        put(c, xk + 1, y, bk.back);
        for (int x = xk + 2; x < x1; x++) put(c, x, y, x >= x1 - 2 ? bk.back : bk.lane);
    }
    const uint32_t bands[BLUE_BANDS] = { bk.back, C_WHITE, C_WHITE, C_WHITE, bk.back, bk.lane, bk.lane };
    funnel(c, x0 + ND_W / 2, y0, BLUE_HV, BLUE_DEPTH, bands, BLUE_BANDS, x0 + 50, x1 - 50);
    const uint32_t spal[] = { C_BLACK, C_WHITE, bk.lane };
    /* the screws: beside the up arm of the pad, over MENU and START (the user's design), when they have the room; else, and
     * with the controls hidden, in the top corners */
    float k = L->cs / L->scale;                                     /* the controls' pixels to the canvas's */
    const NdRect *p = &L->btn[ND_PAD], *kl = &L->btn[ND_LFLIP], *kr = &L->btn[ND_RFLIP], *mn = &L->btn[ND_MENU];
    int ha = p->w / 6 + 2, cx = p->x + p->w / 2;
    int l0 = (int)ceilf((kl->x + kl->w) * k), l1 = (int)floorf((cx - ha) * k), r0 = (int)ceilf((cx + ha) * k), r1 = (int)floorf(kr->x * k);
    int sy = (int)floorf(mn->y * k) - 16;
    if (!L->hidden && l1 - l0 >= 15 && r1 - r0 >= 15 && sy >= y0 + 2) {
        sprite(c, (l0 + l1) / 2 - 6, sy, SCREW, 13, spal, false);
        sprite(c, (r0 + r1) / 2 - 6, sy, SCREW, 13, spal, true);
    } else {
        sprite(c, x0 + 4, y0 + 3, SCREW, 13, spal, false);
        sprite(c, x1 - 23, y0 + 3, SCREW, 13, spal, true);
    }
}

/* ------------------------------------------------------------------ around the bonus stages */

/*
 * A stage goes on above and below with its own tiles. Its background pattern repeats every
 * pat_n rows of its map (from row pat0: in phase with the stage, upwards as well), and every two
 * columns: it is taken from the columns 0-1 on the left half and 18-19 on the right one (the
 * right half of some stages is the mirror image of the left). Below the stage, its drain lane
 * goes on: the rows lane0 .. lane0 + lane_n - 1 of its map in turn, but only across the columns
 * where they differ from the pattern (the walls and the floor of the lane): the tiles of the walls
 * also show a part of the pattern, in the phase of their own row, which must not be repeated.
 * Gengar's grass keeps its grass tiles only (no walls, no lane).
 */
typedef struct {
    uint8_t bonus;                   /* PB_BONUS_* */
    int8_t pat0, pat_n;              /* the rows of the pattern */
    int8_t lane0, lane_n;            /* the rows of the drain lane (lane_n 0: none) */
    bool grass;
} StageExt;

static const StageExt STAGES[] = {
    { PB_BONUS_DIGLETT, 16, 2, 16, 2, false },
    { PB_BONUS_MEWTWO, 14, 4, 16, 2, false },
    { PB_BONUS_MEOWTH, 12, 4, 16, 2, false },
    { PB_BONUS_SEEL, 12, 6, 15, 3, false },
    { PB_BONUS_GENGAR, 14, 4, 0, 0, true },
};

/* the extension of a stage of the ROM played (its numbers differ in Generations) */
static const StageExt *stage_ext(const Pinball *pb, int stage)
{
    int kind = pb ? pb_stage_bonus(pb, stage) : PB_BONUS_NONE;
    for (size_t i = 0; kind && i < sizeof STAGES / sizeof STAGES[0]; i++) if (STAGES[i].bonus == kind) return &STAGES[i];
    return NULL;
}

/* Pokemon Pinball: what surrounds this screen: a table's frame, a stage's own ground, or nothing */
int nd_scene(const Pinball *pb, int gh)
{
    const PbView *v = pb ? pb_view(pb) : NULL;          /* what the game showed with its picture */
    if (!v || v->screen != SCREEN_PINBALL_GAME) return ND_SCENE_SCREEN;
    int stage = v->stage, table = pb_stage_table(pb, stage);
    if (gh == PB_FIELD_H) return table < 0 ? ND_SCENE_SCREEN : PB_TABLE_RED_LIKE(table) ? ND_SCENE_RED : ND_SCENE_BLUE;
    if ((gh == 144 || gh == PB_STAGE_H) && stage_ext(pb, stage) && v->lcd_on) return ND_SCENE_STAGE;
    return ND_SCENE_SCREEN;
}

/* A Game Boy Color colour as 0x00RRGGBB */
static uint32_t rgb555(const uint8_t *pal, int idx)
{
    uint16_t v = (uint16_t)(pal[idx * 2] | (pal[idx * 2 + 1] << 8));
    int r = v & 31, g = (v >> 5) & 31, b = (v >> 10) & 31;
    return ((uint32_t)((r * 255 + 15) / 31) << 16) | ((uint32_t)((g * 255 + 15) / 31) << 8) | (uint32_t)((b * 255 + 15) / 31);
}

/* pal: the background palettes the picture was drawn with (gbc_frame_bgpal) */
typedef struct { const GBCPage *pg; uint16_t map; bool udata; const StageExt *e; const uint8_t *pal; } StageMap;

static int fmod_pos(int a, int n) { int m = a % n; return m < 0 ? m + n : m; }

/* A pixel of a tile of the game's background map */
static uint32_t tile_px(const StageMap *m, uint8_t t, uint8_t a, int px, int py)
{
    int r = (a & 0x40) ? 7 - py : py;
    int taddr = m->udata ? t * 16 : 0x1000 + (int8_t)t * 16;
    const uint8_t *td = &m->pg->vram[(a >> 3) & 1][taddr + r * 2];
    int bit = (a & 0x20) ? px : 7 - px;
    int ci = ((td[0] >> bit) & 1) | (((td[1] >> bit) & 1) << 1);
    return rgb555(m->pal, (a & 7) * 4 + ci);
}

/* a pixel of the map: tile (row, col), pixel (px, py) of it */
static uint32_t map_px(const StageMap *m, int row, int col, int px, int py)
{
    row &= 31;
    col &= 31;
    return tile_px(m, m->pg->vram[0][m->map + row * 32 + col], m->pg->vram[1][m->map + row * 32 + col], px, py);
}

/* Gengar's grass: its plain tile (217), and here and there its tile with a tuft (218), as in the
 * stage (about one tile in six), never two side by side or one above the other; the same tiles
 * at the same places from one frame to the next */
static bool tuft_at(int row, int col)
{
    uint32_t h = (uint32_t)(row + 64) * 73856093u ^ (uint32_t)(col + 64) * 19349663u;
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    h ^= h >> 15;
    return h % 100 < 24;
}

/* The grass of a stage goes on under it: tufts here and there as in the game */
static uint32_t grass_px(const StageMap *m, int row, int col, int px, int py)
{
    bool tuft = tuft_at(row, col) && !tuft_at(row, col - 1) && !tuft_at(row - 1, col);
    return tile_px(m, tuft ? 218 : 217, m->pg->vram[1][m->map + 17 * 32], px, py);
}

/* the pattern at canvas column x (0..159) in map row row */
static uint32_t pattern_px(const StageMap *m, int x, int vx, int row, int py)
{
    int col = (vx >> 3) & 1;
    return map_px(m, row, x < ND_W / 2 ? col : 18 + col, vx & 7, py);
}

/* A bonus stage goes on under the console's screen with its own tiles. false: this one cannot */
static bool ext_stage(Canvas *c, const NdLayout *L, const Pinball *pb, int stage)
{
    const StageExt *e = stage_ext(pb, stage);
    if (!e) return false;
    const GBCState *s = &pb->g.s;
    uint8_t lcdc = s->io[0x40];
    if (!(lcdc & 0x80)) return false;                       /* screen off: its colour */
    StageMap m = { &s->page[PB_PAGE_MAIN], (uint16_t)((lcdc & 0x08) ? 0x1C00 : 0x1800), (lcdc & 0x10) != 0, e,
                   gbc_frame_bgpal(&pb->g, PB_PAGE_MAIN) };
    int scx = s->io[0x43], scy = s->io[0x42];

    /* the columns of the lane: where its rows differ from the pattern */
    int band_l = ND_W, band_r = -1;
    for (int k = 0; k < e->lane_n; k++)
        for (int py = 0; py < 8; py++)
            for (int x = 0; x < ND_W; x++) {
                int vx = (x + scx) & 255;
                if (map_px(&m, e->lane0 + k, vx >> 3, vx & 7, py) != pattern_px(&m, x, vx, e->lane0 + k, py)) {
                    if (x < band_l) band_l = x;
                    if (x > band_r) band_r = x;
                }
            }

    int yb = L->gy + L->gh;
    for (int y = 0; y < c->h; y++) {
        if (y == L->gy) { y = yb - 1; continue; }           /* the game itself */
        int vy = y - L->gy + scy, row = vy >> 3, py = vy & 7;
        if (vy < 0) { row = -((-vy + 7) >> 3); py = vy - row * 8; }
        int prow = e->pat0 + fmod_pos(row - e->pat0, e->pat_n);
        int lrow = e->lane_n ? e->lane0 + fmod_pos(row - e->lane0, e->lane_n) : 0;
        bool lane = e->lane_n && y >= yb;
        for (int x = 0; x < ND_W; x++) {
            int vx = (x + scx) & 255;
            uint32_t col = e->grass ? grass_px(&m, row, vx >> 3, vx & 7, py)
                         : lane && x >= band_l && x <= band_r ? map_px(&m, lrow, vx >> 3, vx & 7, py)
                                                               : pattern_px(&m, x, vx, prow, py);
            put_raw(c, L->gx + x, y, col);
        }
    }
    return true;
}

/*
 * Diglett: the striped band of the top of the stage goes up around the dome of its big Diglett,
 * cut by the top of the screen. Its outline is a circle (radius 16, centre on column 80 between
 * pixels, row 7.83 of the stage: it fits the outline the stage shows on its rows 0-6); above the
 * stage the arch closes on that circle: the stripes of the stage's row 0 inside, its black
 * outline, a white rim outside as the band's top edge. Drawn over the pattern, in the stage's own
 * colours (read on its picture: they fade with it).
 */
static bool in_arch(int x, int r) { float dx = x + 0.5f - 80.0f, dy = r - 7.83f; return dx * dx + dy * dy <= 256.0f; }

/* The arch over Diglett's stage finished, above the console's screen */
static void diglett_arch(Canvas *c, const NdLayout *L, const uint32_t *game, int stride)
{
    if (!game) return;
    uint32_t k = game[66] & 0xFFFFFFu, w = game[64] & 0xFFFFFFu;
    /* the arch as the stage shows it: its outline at columns 66 and 93 of row 0, white beside */
    if (k != (game[93] & 0xFFFFFFu) || k == w || (game[65] & 0xFFFFFFu) == k || (game[stride * 4 + 64] & 0xFFFFFFu) != k) return;
    for (int r = -1; r >= -10; r--) {
        int y = L->gy + r;
        if (y < 0) break;
        for (int x = 56; x < 104; x++) {
            uint32_t col;
            if (in_arch(x, r)) {
                bool edge = !in_arch(x - 1, r) || !in_arch(x + 1, r) || !in_arch(x, r - 1) || !in_arch(x, r + 1);
                col = edge ? k : game[x] & 0xFFFFFFu;               /* the stripes of row 0 */
            } else if (in_arch(x - 1, r) || in_arch(x + 1, r) || in_arch(x, r + 1) || in_arch(x, r - 1)) {
                col = w;                                            /* the rim */
            } else {
                continue;
            }
            put_raw(c, L->gx + x, y, col);
        }
    }
}

/*
 * The Pokedex: its list sits in a box with a bevel (dark top and left, light bottom and right)
 * inside a frame, which the bottom of the screen cuts (its last row is still the list). Below the
 * game, the box and the frame close as their top and sides show: the light bottom of the box (two rows, mitred with its dark
 * left side), a row of red, the light bottom line of the frame, then red down to the bottom; the
 * light and dark edges of the screen (columns 0 and 159) go on above and below. Only when the
 * picture is that list (its columns checked on row 140); colours read on the picture.
 */
static bool dex_list(const uint32_t *g, int stride)
{
    const uint32_t *row = g + 140 * stride;
    uint32_t p = row[0] & 0xFFFFFFu, rd = row[2] & 0xFFFFFFu, k = row[6] & 0xFFFFFFu;
    #define PX(x) (row[x] & 0xFFFFFFu)
    bool ok = p != rd && k != rd && k != p && PX(7) == rd && PX(8) == k && PX(9) == k && PX(134) == p && PX(135) == p &&
              PX(136) == rd && PX(137) == p && PX(159) == k && PX(12) != k && (g[143 * stride + 9] & 0xFFFFFFu) == k;
    #undef PX
    return ok;
}

/* The frame of the Pokedex goes on above and under it */
static void dex_frame(Canvas *c, const NdLayout *L, const uint32_t *g, int stride)
{
    const uint32_t *t = g + 143 * stride;                      /* the last row of the list: the template */
    uint32_t p = t[0] & 0xFFFFFFu, rd = t[2] & 0xFFFFFFu, k = t[6] & 0xFFFFFFu;
    for (int y = 0; y < c->h; y++) {
        int r = y - L->gy;                                     /* row of the game */
        if (r >= 0 && r < 144) continue;
        for (int x = 0; x < ND_W; x++) {
            uint32_t col = x == 0 ? p : x == ND_W - 1 ? k : rd;
            int b = r - 144;
            if (b >= 0 && b <= 3) {
                col = t[x] & 0xFFFFFFu;
                if (b <= 1 && x >= 8 && x <= 135) col = x == 8 || (b == 0 && x == 9) ? k : p;   /* the box */
                else if (b == 2 && x >= 8 && x <= 135) col = rd;
                else if (b == 3 && x >= 7 && x <= 137) col = p;                                   /* the frame */
            }
            put_raw(c, L->gx + x, y, col);
        }
    }
}

/* ------------------------------------------------------------------ under the other screens */

/* their background colour, read on the game's picture (so it fades with it): near the top above
 * them (the third row: the top one of the Pokedex is a light line), the bottom row below; the white over the black band of the options (above as well: their
 * black title bar stays a bar), the red frame of the Pokedex. The high scores
 * move their bars out of the screen when they change table (the bottom row turns white, back
 * and forth): their dark grey is read in their palette instead (BG palette 0, colour 3), which
 * stays the same during the change and fades with the screen. */
static bool side_colour(const uint32_t *game, int stride, int gw, int gh, bool right, uint32_t *col);
/* The colour a screen ends with at its top or bottom: the surround takes it */
static uint32_t screen_colour(const Pinball *pb, const uint32_t *game, int stride, int gw, int gh, bool top)
{
    if (!game || gw <= 0 || gh <= 0) return C_BLACK;
    int y = top ? 2 : gh - 1, xs[5] = { gw / 20, gw / 4, gw / 2, gw * 3 / 4, gw - 1 - gw / 20 }, n = 5;
    int scr = pb ? pb_view(pb)->screen : -1;
    int e0, e1;
    bool l0, r0;
    bool table = pb && pb_table_edges(pb, &e0, &e1, &l0, &r0);
    /* 3.0: a whole table's top and bottom are its art or its status bar (Dragon's Revenge: a blue rail under sprites; Gator:
     * a white bar, a strip as wide as the table behind the controls): black, steady */
    if (table) return C_BLACK;
    if (scr == 7 && pb_view(pb)->lcd_on) return rgb555(gbc_frame_bgpal(&pb->g, PB_PAGE_MAIN), 3);
    if (scr == 6 && gh > 132) y = 130;                      /* options: the white, above and below */
    if (scr == 5) { xs[0] = 2; xs[1] = 3; xs[2] = 4; n = 3; }   /* Pokedex */
    uint32_t v[5];
    for (int i = 0; i < n; i++) v[i] = game[y * stride + xs[i]] & 0xFFFFFFu;
    /* the most frequent one (a cursor or a sprite over one of the points does not count) */
    int best = 0, bn = 0;
    for (int i = 0; i < n; i++) {
        int k = 0;
        for (int j = 0; j < n; j++) k += v[j] == v[i];
        if (k > bn) { bn = k; best = i; }
    }
    /* 3.0: an edge of artwork (a title's flames) is no colour to continue: its majority changes as it moves, a band that
     * flashes. The edge must be mostly one colour along its whole length */
    if (scr < 0)                                            /* 3.4: nor a line of colour along the edge (Devil Crash's score bar) */
        for (int k = 1; k < 4; k++)
            for (int i = 0; i < n; i++)
                if (v[i] == v[best] && (game[(top ? y + k : y - k) * stride + xs[i]] & 0xFFFFFFu) != v[best] && i != 2) return C_BLACK;
    if (scr != 5 && scr != 6) {
        int same = 0, ends = 0;
        for (int i = 0; i < 16; i++) {
            bool is = (game[y * stride + (gw - 1) * i / 15] & 0xFFFFFFu) == v[best];
            same += is;
            ends += is && (i < 5 || i > 10);
        }
        /* a cursor over one point at most; or (3.3) a box that comes in through the middle of the edge (Gator's BONUS on its
         * score screen: the whole surround went black while it passed), on a screen of that colour down both its sides */
        uint32_t lc, rc;
        if (same < 15 && !(ends == 10 && side_colour(game, stride, gw, gh, false, &lc) && side_colour(game, stride, gw, gh, true, &rc) &&
                           lc == v[best] && rc == v[best])) return C_BLACK;
    }
    return v[best];
}

/* 3.0: a screen's left or right column, when it is one colour (a plain background: it continues to the sides) */
static bool side_colour(const uint32_t *game, int stride, int gw, int gh, bool right, uint32_t *col)
{
    if (!game || gw <= 0 || gh < 16) return false;
    int x = right ? gw - 1 : 0;
    uint32_t v[24];
    for (int i = 0; i < 24; i++) v[i] = game[(size_t)((gh - 1) * i / 23) * stride + x] & 0xFFFFFFu;
    /* the most frequent colour, on two thirds of it at least (a character walking past the edge does not count) */
    int best = 0, bn = 0;
    for (int i = 0; i < 24; i++) {
        int k = 0;
        for (int j = 0; j < 24; j++) k += v[j] == v[i];
        if (k > bn) { bn = k; best = i; }
    }
    if (bn < 16) return false;
    *col = v[best];
    return true;
}

/* ---- 3.7: a screen on a gradient (Battle Pinball's title: from deep blue to light and back, a colour a line) goes on above and
 * below it, instead of one colour, which made an edge */

/* the background of a line: the same at both ends */
static bool line_ends(const uint32_t *game, int stride, int gw, int y, uint32_t *col)
{
    const uint32_t *r = game + (size_t)y * stride;
    *col = r[0] & 0xFFFFFFu;
    return ((r[gw - 1] ^ r[0]) & 0xFFFFFFu) == 0;
}

static int chan(uint32_t c, int k) { return (int)(c >> (16 - 8 * k)) & 255; }

/* it goes from colour to colour by small steps, all the way down its sides; each line's in rows (at least gh of them) */
static bool gradient(const uint32_t *game, int stride, int gw, int gh, uint32_t *rows)
{
    if (gh < 64 || gh > ND_MAX_H) return false;
    int odd = 0, lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 }, range = 0;
    for (int y = 0; y < gh; y++) {
        uint32_t c;
        bool ok = line_ends(game, stride, gw, y, &c);
        for (int k = 0; ok && y && k < 3; k++) ok = abs(chan(c, k) - chan(rows[y - 1], k)) <= 64;
        if (!ok) {                                          /* something passes there: the line before's */
            if (!y || ++odd > gh / 12) return false;
            c = rows[y - 1];
        }
        rows[y] = c;
        for (int k = 0; k < 3; k++) {
            if (chan(c, k) < lo[k]) lo[k] = chan(c, k);
            if (chan(c, k) > hi[k]) hi[k] = chan(c, k);
        }
    }
    for (int k = 0; k < 3; k++) if (hi[k] - lo[k] > range) range = hi[k] - lo[k];
    return range >= 40;
}

/* the same standing: a beam of light on black, a colour a column, from the top of the picture to its bottom (Battle Pinball's
 * opening), whatever flies in it. Each column's colour, the one it has most */
static bool beam(const uint32_t *game, int stride, int gw, int gh, uint32_t *cols)
{
    enum { N = 28 };
    if (gh < 64 || gw < 64 || gw > ND_MAX_W) return false;
    int lit = 0, weak = 0, x0 = gw, x1 = 0, lo = 255, hi = 0;
    for (int x = 0; x < gw; x++) {
        uint32_t v[N];
        int best = 0, bn = 0;
        for (int i = 0; i < N; i++) v[i] = game[(size_t)((gh - 1) * i / (N - 1)) * stride + x] & 0xFFFFFFu;
        for (int i = 0; i < N && bn <= N / 2; i++) {
            int n = 0;
            for (int j = 0; j < N; j++) n += v[j] == v[i];
            if (n > bn) { bn = n; best = i; }
        }
        cols[x] = v[best];
        if (!cols[x]) { if (bn < N) return false; continue; }           /* beside it: nothing but black */
        lit++;
        weak += bn < N / 3;
        if (x < x0) x0 = x;
        x1 = x + 1;
        for (int k = 0; k < 3; k++) { if (chan(cols[x], k) < lo) lo = chan(cols[x], k); if (chan(cols[x], k) > hi) hi = chan(cols[x], k); }
        if (x > x0) for (int k = 0; k < 3; k++) if (abs(chan(cols[x], k) - chan(cols[x - 1], k)) > 40) { weak++; break; }
    }
    return lit >= gw / 4 && lit == x1 - x0 && x0 > 0 && x1 < gw && weak * 8 <= lit && hi - lo >= 40;
}

/* the colour d lines past the end of the picture: as it was going there, slower and slower */
static uint32_t gradient_on(const uint32_t *rows, int gh, bool top, int d)
{
    enum { N = 32 };
    const float slow = 90;
    float x = slow * (1 - expf(-(float)d / slow));
    uint32_t c = 0;
    for (int k = 0; k < 3; k++) {
        int a = 0, b = 0;                                   /* the last 8 lines, and 8 others before them */
        for (int i = 0; i < 8; i++) {
            a += chan(rows[top ? i : gh - 1 - i], k);
            b += chan(rows[top ? N - 1 - i : gh - N + i], k);
        }
        float v = chan(rows[top ? 0 : gh - 1], k) + (a - b) / 8.0f / (N - 8) * x;
        c = c << 8 | (uint32_t)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f);
    }
    return c;
}

/* ------------------------------------------------------------------ the controls */

/* The buttons (4.4, the user's design): those of the console played (PbTheme: pb_theme), of shapes and colours of our own, no copy of a pad that
 * exists. Each is the same box in every game, so that nothing moves under the thumbs. In play the flipper buttons are plain; in the game's
 * menus they say B and A. The light comes from the top left. */
static uint32_t lit(uint32_t c, float k)                                /* k: -1 black, 0 as it is, 1 white */
{
    if (k > 1) k = 1;
    if (k < -1) k = -1;
    return k < 0 ? mix(c, C_BLACK, (int)(-k * 256), 256) : mix(c, C_WHITE, (int)(k * 256), 256);
}
static int luma(uint32_t c) { return (int)((2 * ((c >> 16) & 255) + 5 * ((c >> 8) & 255) + (c & 255)) / 8); }

/* how far a point is outside a button's shape (under 0: in it), x and y from the middle of its box, half: half the box. A Game Boy Advance's is
 * a shoulder button: its outer top corner is the round one */
static float key_out(int sys, float half, float x, float y, bool mirror)
{
    if (sys != PB_SYS_GBA) return sqrtf(x * x + y * y) - half;
    if (mirror) x = -x;
    float r = x < 0 && y < 0 ? half * 0.86f : half * 0.36f, hy = half * 0.86f;
    float dx = fabsf(x) - half + r, dy = fabsf(y) - hy + r, ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0, in = dx > dy ? dx : dy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

/* A flipper key in the shape of the console's own buttons, in the game's colours */
static void draw_key(Canvas *c, const NdRect *r, const PbTheme *t, bool mirror, float press, const char *const *letter)
{
    const int n = r->w;
    const float half = n / 2.0f;
    const bool down = press > 0.5f;
    const uint32_t col = mirror ? t->right : t->left;
    const float sink = down ? 1.0f : 0.0f;
    uint32_t ink = C_WHITE, edge = C_BLACK;
    for (int py = 0; py < n; py++)
        for (int px = 0; px < n; px++) {
            float x = px + 0.5f - half, y = py + 0.5f - half, d = key_out(t->sys, half, x, y, mirror);
            if (d >= 0) continue;
            float e = -d, u = (x + y) / (1.4142f * half);               /* from the edge inwards; -1 the lit side .. 1 the shaded one */
            uint32_t o;
            if (e < 1.2f) o = C_BLACK;
            else if (t->sys == PB_SYS_GB) {
                /* a hollow, and a round button in four tones, as that console's pictures */
                float by = y - sink, q = sqrtf(x * x + by * by), R = half - 5;
                if (q >= R + 1) o = down ? t->trim : e < 2.4f ? lit(t->pad, 0.25f) : lit(t->pad, -0.45f);
                else if (q >= R) o = C_BLACK;
                else {
                    float hx = x + 2.4f, hy = by + 2.4f, sx = x - 1.6f, sy = by - 1.6f;     /* two crescents: the light, the shade */
                    o = down ? lit(col, -0.28f) : col;
                    if (sqrtf(sx * sx + sy * sy) < R - 2.2f && !down) o = col;
                    if (sqrtf((x + 1.8f) * (x + 1.8f) + (by + 1.8f) * (by + 1.8f)) > R - 1.4f) o = lit(col, -0.42f);
                    if (!down && q < R - 2.5f && q > R - 5.0f && x + by < -R * 0.75f) o = lit(col, 0.62f);
                    (void)hx; (void)hy;
                }
            } else if (t->sys == PB_SYS_MD) {
                /* a coloured ring, and a dark button, hollow: its light is at the bottom */
                float by = y - sink, q = sqrtf(x * x + by * by), R = half - 6.5f;
                uint32_t face = mix(0x24242Au, t->pad, 5, 16);
                if (e < 4.4f) o = down ? lit(col, 0.45f) : lit(col, -u * 0.38f);
                else if (q >= R) o = 0x08080Au;
                else if (q >= R - 1.6f) o = lit(face, u < -0.1f ? 0.34f : -0.1f);
                else {
                    o = lit(face, (down ? 0.10f : 0.0f) + u * 0.30f);
                    if (q > R * 0.60f && q < R * 0.72f && x - by * 0.4f > -R * 0.25f && by > R * 0.28f) o = lit(face, 0.42f);       /* a glint in the hollow */
                }
                ink = down ? lit(col, 0.5f) : col;
            } else if (t->sys == PB_SYS_SNES) {
                /* a pale rim, and a glossy dome */
                float by = y - sink, q = sqrtf(x * x + by * by), R = half - 6;
                if (e < 4.6f) o = down ? C_WHITE : lit(t->trim, -0.10f - u * 0.24f);
                else if (q >= R) o = lit(t->trim, -0.78f);
                else {
                    float k = q / R, shade = -0.42f * k * k * k + (-u) * 0.30f;
                    float gx = (x + R * 0.30f) / (R * 0.42f), gy = (by + R * 0.44f) / (R * 0.26f), g = gx * gx + gy * gy;
                    if (g < 1 && !down) shade += 0.62f * (1 - g);
                    o = lit(col, down ? shade - 0.18f : shade);
                }
            } else {
                /* a shoulder button: clear plastic, lit along its top */
                float v = (y - sink) / half;
                o = lit(col, down ? -0.22f : 0.16f - 0.42f * (v + 0.86f) / 1.72f);
                if (e < 2.8f) o = down ? t->trim : lit(col, v < -0.1f ? 0.50f : -0.50f);
                else if (!down && e > 4.5f && e < 9.5f && v < -0.25f) o = lit(col, 0.46f - 0.05f * e);
                else if (e > 4.5f && e < 5.8f && v > 0.35f) o = lit(col, -0.12f);
            }
            put(c, r->x + px, r->y + py, o);
        }
    if (letter) bitmap(c, r->x + (n - 7) / 2, r->y + (n - 10) / 2 + (down ? 1 : 0), letter, 10, ink, edge, true);
}

/* MENU and START: rubber lozenges, leaning on the Super Nintendo's; hard and square on the Mega Drive's */
static void draw_pill(Canvas *c, const NdRect *r, const PbTheme *t, float press, const char *label)
{
    const bool down = press > 0.5f;
    const int sink = down ? 1 : 0, w = r->w, h = r->h, round = t->sys == PB_SYS_MD ? 2 : h / 2;
    const int lean = t->sys == PB_SYS_SNES ? 2 : t->sys == PB_SYS_GB ? 1 : 0;       /* pixels, from its middle row to the top one */
    uint32_t face = t->sys == PB_SYS_MD ? mix(0x30303Au, t->pad, 5, 16) : t->sys == PB_SYS_GB ? mix(0xB8B4C0u, t->pad, 5, 16) :
                    t->sys == PB_SYS_SNES ? lit(t->trim, -0.12f) : mix(0xD0D0DCu, t->pad, 5, 16);
    if (down) face = t->sys == PB_SYS_MD ? t->left : lit(face, 0.4f);
    const uint32_t ink = luma(face) > 110 ? 0x14141Cu : C_WHITE;
    for (int pass = 0; pass < 2; pass++)
        for (int j = 0; j < h; j++) {
            int cut = corner_cut(round, j < h - 1 - j ? j : h - 1 - j), at = lean ? (h - 1 - 2 * j) * lean / (h - 1) : 0;
            int x0 = r->x + lean + at + cut, x1 = r->x + w - lean + at - cut, y = r->y + j + (pass ? sink : 1);
            for (int x = x0; x < x1; x++) {
                bool edge = j == 0 || j == h - 1 || x == x0 || x == x1 - 1 || (j == 1 && cut && (x < x0 + 2 || x >= x1 - 2));
                put(c, x, y, !pass || edge ? C_BLACK : j == 1 && !down ? lit(face, 0.45f) : j == h - 2 && !down ? lit(face, -0.35f) : face);
            }
        }
    small_text(c, r->x + w / 2 - small_w(label) / 2, r->y + (h - 6) / 2 + sink, label, ink);
}

/* the pad: a cross, on a disc on the Mega Drive's and the Super Nintendo's */
static void draw_pad(Canvas *c, const NdRect *r, const PbTheme *t, uint8_t dirs, bool tilt, bool centre, bool tee)
{
    int n = r->w, a = n / 3 + ((n / 3) % 2 == 0 ? 1 : 0);      /* arm width, odd: centred */
    int cx = r->x + n / 2, cy = r->y + n / 2, half = n / 2, ha = a / 2;
    const uint32_t face = t->sys == PB_SYS_MD ? mix(0x34343Cu, t->pad, 9, 16) : t->pad, dark = lit(face, -0.55f), light = lit(face, 0.5f), on = t->left;
    for (int y = -half; y < half; y++)
        for (int x = -half; x < half; x++) {
            if (!on_disc(t->sys, half, x, y, tee, ha)) continue;
            float q = half - sqrtf((x + 0.5f) * (x + 0.5f) + (y + 0.5f) * (y + 0.5f)), u = (x + y) / (1.4142f * half);
            uint32_t base = t->sys == PB_SYS_MD ? mix(0x1C1C22u, t->pad, 4, 16) : lit(t->trim, -0.30f);
            put(c, cx + x, cy + y, q < 1.2f || (tee && y == ha) ? C_BLACK : q < 2.6f ? lit(base, 0.25f - u * 0.4f) : lit(base, -0.12f + u * 0.12f));
        }
    /* the cross: shadow, outline, face, then the pressed arms */
    for (int pass = 0; pass < 3; pass++)
        for (int y = -half; y < half; y++)
            for (int x = -half; x < half; x++) {
                int X = x < 0 ? -x - 1 : x, Y = y < 0 ? -y - 1 : y;          /* symmetric about the centre */
                bool in = (X <= ha && Y < half) || (Y <= ha && X < half);
                if (!in || (tee && y > ha)) continue;                    /* the T: no down arm */
                int far = X > Y ? X : Y, side = X > Y ? Y : X;             /* its arms' ends are round (4.4) */
                if (far == half - 1 && side >= ha - 1) continue;
                bool edge = X == half - 1 || Y == half - 1 || (X == ha && Y > ha) || (Y == ha && X > ha) || (tee && y == ha) || (far == half - 2 && side >= ha - 1);
                if (pass == 0) { put(c, cx + x, cy + y + 1, C_BLACK); continue; }
                if (pass == 1) { put(c, cx + x, cy + y, C_BLACK); continue; }
                if (edge) continue;
                int dir = 0;
                if (Y <= ha && X > ha) dir = x < 0 ? ND_DIR_LEFT : ND_DIR_RIGHT;
                if (X <= ha && Y > ha) dir = y < 0 ? ND_DIR_UP : ND_DIR_DOWN;
                bool pressed = dir ? (dirs & dir) != 0 : (centre && dirs == 0xFF);
                uint32_t col = pressed ? on : face;
                bool top = (Y == half - 2 && y < 0 && X < ha) || (Y == ha - 1 && y < 0 && X > ha && X < half - 1);
                bool left = (X == half - 2 && x < 0 && Y < ha) || (X == ha - 1 && x < 0 && Y > ha && Y < half - 1);
                bool bot = (Y == half - 2 && y >= 0 && X < ha) || (Y == ha - 1 && y >= 0 && X > ha && X < half - 1) ||
                           (tee && y == ha - 1 && X < half - 1);
                bool right = (X == half - 2 && x >= 0 && Y < ha) || (X == ha - 1 && x >= 0 && Y > ha && Y < half - 1);
                if (!pressed && (top || left)) col = light;
                else if (!pressed && (bot || right)) col = dark;
                else if (!pressed && !tilt && dir == 0) {                  /* a hollow in the middle, for the thumb */
                    float q = sqrtf((x + 0.5f) * (x + 0.5f) + (y + 0.5f) * (y + 0.5f));
                    if (q < ha - 1.5f) col = q > ha - 3 ? (x + y < 0 ? dark : light) : lit(face, -0.2f);
                }
                put(c, cx + x, cy + y, col);
            }
    /* arrows near the ends of the arms */
    int al = ha - 1 > 1 ? ha - 1 : 1, off = half - 3 - al;
    if (al > 4) { off += al - 4; al = 4; }
    for (int d = 0; d < (tee ? 3 : 4); d++) {
        int bit = d == 0 ? ND_DIR_LEFT : d == 1 ? ND_DIR_RIGHT : d == 2 ? ND_DIR_UP : ND_DIR_DOWN;
        uint32_t col = (dirs & bit) ? C_WHITE : tilt ? t->trim : dark;
        for (int q = 0; q <= al; q++)
            for (int j = -q; j < q; j++) {
                int px = 0, py = 0;
                switch (d) {
                case 0: px = -off - al + q - 1; py = j; break;
                case 1: px = off + al - q; py = j; break;
                case 2: px = j; py = -off - al + q - 1; break;
                default: px = j; py = off + al - q; break;
                }
                put(c, cx + px, cy + py, col);
            }
    }
    if (tilt) {
        /* TILT in the big letters, outlined in the dark of the pad */
        int tw = 6 * 4 + 2 * 3;
        if (a >= 13 && tw + 4 <= n) {
            int tx = cx - tw / 2, ty = cy - 5;
            const char *const *of[4] = { BIG_T, BIG_I, BIG_L, BIG_T };
            for (int i = 0; i < 4; i++) bitmap(c, tx + 8 * i, ty, of[i], 9, C_WHITE, lit(face, -0.75f), true);
        } else if (text_w("TILT") + 2 <= n) {
            text_outlined(c, cx - text_w("TILT") / 2, cy - FONT_H / 2 - 1, "TILT", C_WHITE, dark);
        }
    }
}

/* the app's icon: an octagon (black, the rim, black, the inside) with a flipper in it (up to 4.3, the flipper keys were like it) */
static void draw_icon_key(Canvas *c, const NdRect *r, bool mirror, float up)
{
    int n = r->w, cut = n / 4;
    int sink = up > 0.5f ? 1 : 0;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int dx = x < n - 1 - x ? x : n - 1 - x, dy = y < n - 1 - y ? y : n - 1 - y;
            int d = dx + dy - cut;                       /* < 0: the cut corners */
            int e = dx < dy ? dx : dy;
            if (d < 0) continue;
            int rim = e < d ? e : d;
            uint32_t col;
            if (rim == 0) col = C_BLACK;
            else if (rim <= 2) col = C_GREEN;
            else if (rim == 3) col = C_BLACK;
            else col = C_DGREEN;
            put(c, r->x + x, r->y + y, col);
        }
    if (flip_w && flip_w + 6 <= n && flip_h + 6 <= n) {
        /* the game's flipper: rest, half way, up, as the key goes down */
        int f = up < 0.34f ? 0 : up < 0.67f ? 1 : 2;
        static const uint32_t pal[4] = { 0, C_WHITE, C_SHADE, C_BLACK };
        int ox = r->x + (n - flip_w) / 2, oy = r->y + (n - flip_h) / 2 + sink;
        for (int y = 0; y < flip_h; y++)
            for (int x = 0; x < flip_w; x++) {
                int ci = flip_px[f][y][mirror ? x : flip_w - 1 - x];
                if (ci) put(c, ox + x, oy + y, pal[ci]);
            }
        return;
    }
    /* without the game's tiles (the icon): a tapered bar from the pivot, rotating about it */
    float len = n * 0.56f, r1 = n * 0.15f, r2 = n * 0.075f;
    float rest = 0.42f, raised = -0.42f, ang = rest + (raised - rest) * up;
    float px = n * 0.27f, py = n * 0.45f + sink;
    float dx = cosf(ang), dy = sinf(ang);
    uint8_t m[64][64];
    int nn = n < 64 ? n : 64;
    memset(m, 0, sizeof m);
    for (int y = 0; y < nn; y++)
        for (int x = 0; x < nn; x++) {
            float qx = x + 0.5f - px, qy = y + 0.5f - py;
            float tt = (qx * dx + qy * dy) / len;
            if (tt < 0) tt = 0;
            if (tt > 1) tt = 1;
            float ex = qx - dx * len * tt, ey = qy - dy * len * tt;
            float rr = r1 + (r2 - r1) * tt;
            if (sqrtf(ex * ex + ey * ey) <= rr) m[y][x] = (ex * -dy + ey * dx) > rr * 0.30f ? 2 : 1;   /* 2: the lower side */
        }
    for (int y = 0; y < nn; y++)
        for (int x = 0; x < nn; x++) {
            if (!m[y][x]) continue;
            bool edge = x == 0 || y == 0 || x == nn - 1 || y == nn - 1 || !m[y - 1][x] || !m[y + 1][x] || !m[y][x - 1] || !m[y][x + 1];
            uint32_t col = edge ? C_BLACK : m[y][x] == 2 ? C_SHADE : C_WHITE;
            put(c, mirror ? r->x + n - 1 - x : r->x + x, r->y + y, col);
        }
    /* the pivot: the "+" of the game's flippers */
    int ppx = (int)px, ppy = (int)py;
    int X = mirror ? r->x + n - 1 - ppx : r->x + ppx;
    put(c, X, r->y + ppy, C_BLACK);
    put(c, X - 1, r->y + ppy, C_BLACK); put(c, X + 1, r->y + ppy, C_BLACK);
    put(c, X, r->y + ppy - 1, C_BLACK); put(c, X, r->y + ppy + 1, C_BLACK);
}

/* ------------------------------------------------------------------ the picture */

/*
 * The fades of the game: its palettes go to white (every channel raised by the same amount)
 * and, on the copyright screens, to black. Measured on its picture: an image always has black
 * outlines and white or saturated colours, so its darkest channel tells how far it went to
 * white, its brightest one how far to black. 0..256.
 */
static void game_fade(const uint32_t *game, int stride, int w, int h, int *to_white, int *to_black)
{
    if (h == PB_FIELD_H || h == PB_STAGE_H) h -= PB_HUD_ROWS;   /* the status bar keeps its black */
    /* the darkest and brightest channel of the picture: the extremes of each channel (simple
     * reductions, made vector instructions by the compiler), then of the three */
    uint32_t mn[3] = { 255, 255, 255 }, mx[3] = { 0, 0, 0 };
    for (int y = 0; y < h; y++) {
        const uint32_t *row = game + (size_t)y * stride;
        uint32_t r0 = 255, g0 = 255, b0 = 255, r1 = 0, g1 = 0, b1 = 0;
        for (int x = 0; x < w; x++) {
            uint32_t p = row[x], r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            r0 = r < r0 ? r : r0; g0 = g < g0 ? g : g0; b0 = b < b0 ? b : b0;
            r1 = r > r1 ? r : r1; g1 = g > g1 ? g : g1; b1 = b > b1 ? b : b1;
        }
        if (r0 < mn[0]) mn[0] = r0;
        if (g0 < mn[1]) mn[1] = g0;
        if (b0 < mn[2]) mn[2] = b0;
        if (r1 > mx[0]) mx[0] = r1;
        if (g1 > mx[1]) mx[1] = g1;
        if (b1 > mx[2]) mx[2] = b1;
    }
    int lo = (int)(mn[0] < mn[1] ? (mn[0] < mn[2] ? mn[0] : mn[2]) : (mn[1] < mn[2] ? mn[1] : mn[2]));
    int hi = (int)(mx[0] > mx[1] ? (mx[0] > mx[2] ? mx[0] : mx[2]) : (mx[1] > mx[2] ? mx[1] : mx[2]));
    /* below one step of the fade (1/31 of the range), nothing */
    *to_white = lo <= 8 ? 0 : (lo - 8) * 256 / (255 - 8);
    *to_black = hi >= 247 ? 0 : (247 - hi) * 256 / 247;
}

/* a row's wall at the side of the picture (0 left, 1 right) is a texture when its outermost three tiles are alike: then
 * its outermost tile continues it. Otherwise (the table's outline, a rail, the plunger's lane, the balls left touch the side)
 * the nearest row that is one, a multiple of 8 rows away (the texture's lines in step), anywhere on the table; else the row
 * itself. */
static bool wall_texture(const uint32_t *row, int gw, int side)
{
    int a = side == 0 ? 0 : gw - 8, b = side == 0 ? 8 : gw - 16, c = side == 0 ? 16 : gw - 24;
    for (int x = 0; x < 8; x++) {
        uint32_t p = row[a + x] & 0xFFFFFFu;
        if ((row[b + x] & 0xFFFFFFu) != p || (row[c + x] & 0xFFFFFFu) != p) return false;
    }
    return true;
}

/* The nearest row whose edge has the wall's texture (a hole in it, a sign: not that) */
static int wall_row(const uint32_t *game, int stride, int gw, int y0, int y1, int y, int side)
{
    for (int d = 0; d <= y1 - y0; d += 8)
        for (int s = 0; s < 2; s++) {
            int r = s ? y + d : y - d;
            if ((s && !d) || r < y0 || r >= y1) continue;
            if (wall_texture(game + (size_t)r * stride, gw, side)) return r;
        }
    return y;
}

/* SIDES: WALLS (3.4). A wall of bricks is one tile, or a few in turn, in several colours: brown on one floor, green on the
 * next. The shape of a tile (which of its pixels are its darkest) that comes most often beside itself along the edge is the wall's; each
 * row of tiles goes on outwards with tiles of that shape from the same height of the table, or the nearest that has one, so
 * in the colours that are there. (Up to 3.3 one row had to have the same tile three times: Gator's had none for floors on
 * end, and got a brown from far away beside its green.) False: no such shape; the rows as before. */
#define WALL_COLS 4                                         /* of the picture, that are looked at */
#define WALL_BANDS (ND_MAX_H / 8 + 2)
/* A tile's light and dark as 64 bits: two tiles of the same wall in other colours are alike */
static uint64_t tile_shape(const uint32_t *game, int stride, int x, int y)
{
    int lum[64], lo = 9999;
    for (int i = 0; i < 64; i++) {
        uint32_t p = game[(size_t)(y + (i >> 3)) * stride + x + (i & 7)];
        lum[i] = (int)(2 * (p >> 16 & 255) + 5 * (p >> 8 & 255) + (p & 255));
        if (lum[i] < lo) lo = lum[i];
    }
    uint64_t m = 0;
    int n = 0;
    for (int i = 0; i < 64; i++) if (lum[i] == lo) { m |= 1ull << i; n++; }
    return n < 4 || n > 56 ? 0 : m;                         /* 0: plain */
}

/* The bricks at the table's edge go on beside it. false: its edge is not made of bricks */
static bool wall_bricks(Canvas *c, const NdLayout *L, const uint32_t *game, int stride, int y0, int y1, int side)
{
    static uint64_t shape[WALL_BANDS][WALL_COLS];
    int phase = 0, bands = 0, best = 0;
    for (int ph = 0; ph < 8; ph++) {                        /* where the tiles start: the most neighbours alike */
        int n = 0, bn = (y1 - y0 - ph) / 8;
        for (int b = 0; b < bn && b < WALL_BANDS; b += 2) {
            int x = side ? L->gw - 8 : 0;
            uint64_t m = tile_shape(game, stride, x, y0 + ph + b * 8);
            n += m && m == tile_shape(game, stride, side ? x - 8 : 8, y0 + ph + b * 8);
        }
        if (n > best) { best = n; phase = ph; }
    }
    bands = (y1 - y0 - phase) / 8;
    if (bands > WALL_BANDS) bands = WALL_BANDS;
    if (bands < 8) return false;
    for (int b = 0; b < bands; b++)
        for (int k = 0; k < WALL_COLS; k++) shape[b][k] = tile_shape(game, stride, side ? L->gw - 8 - 8 * k : 8 * k, y0 + phase + b * 8);
    uint64_t wall = 0;                                      /* the shape most often beside itself (a rail along the edge is not) */
    int most = 0;
    for (int b = 0; b < bands; b++)
        for (int k = 0; k + 1 < WALL_COLS; k++) {
            if (!shape[b][k] || shape[b][k] != shape[b][k + 1] || shape[b][k] == wall) continue;
            int n = 0;
            for (int d = 0; d < bands; d++) for (int e = 0; e + 1 < WALL_COLS; e++) n += shape[d][e] == shape[b][k] && shape[d][e + 1] == shape[b][k];
            if (n > most) { most = n; wall = shape[b][k]; }
        }
    if (most * 8 < bands) return false;
    int from = side ? L->gx + L->gw : 0, to = side ? c->w : L->gx, tiles = (to - from + 7) / 8;
    for (int b = -1; b <= bands; b++) {
        /* the tiles to choose from: those of the row, or of the nearest rows that have some */
        int cy[WALL_COLS * 2], ck[WALL_COLS * 2], cn = 0;
        for (int d = 0; d <= bands + 1 && !cn; d++)
            for (int s = 0; s < (d ? 2 : 1); s++) {
                int t = s ? b + d : b - d;
                if (t < 0 || t >= bands) continue;
                for (int k = 0; k < WALL_COLS; k++) if (shape[t][k] == wall) { cy[cn] = t; ck[cn++] = k; }
            }
        for (int n = 1; n <= tiles && cn; n++) {
            uint32_t h = (uint32_t)(b + 2) * 2654435761u ^ (uint32_t)n * 40503u;
            int i = (int)((h >> 13) % (uint32_t)cn);
            int sx = side ? L->gw - 8 - 8 * ck[i] : 8 * ck[i], sy = y0 + phase + cy[i] * 8;
            int dx = side ? from + (n - 1) * 8 : to - n * 8, dy = L->gy + y0 + phase + b * 8;
            for (int y = 0; y < 8; y++) {
                if (dy + y < L->gy + y0 || dy + y >= L->gy + y1 || dy + y < 0 || dy + y >= c->h) continue;
                if (dx >= from && dx + 8 <= to && dx >= 0 && dx + 8 <= c->w) {          /* a whole row of it (4.3) */
                    const uint32_t *s = game + (size_t)(sy + y) * stride + sx;
                    uint32_t *o = c->p + (size_t)(dy + y) * c->w + dx;
                    for (int x = 0; x < 8; x++) o[x] = s[x] & 0xFFFFFFu;
                    continue;
                }
                for (int x = 0; x < 8; x++)
                    if (dx + x >= from && dx + x < to && dx + x >= 0 && dx + x < c->w)
                        c->p[(size_t)(dy + y) * c->w + dx + x] = game[(size_t)(sy + y) * stride + sx + x] & 0xFFFFFFu;
            }
        }
    }
    return true;
}

/* SIDES: BLUR (3.0). Beside a picture narrower than the screen, the picture again, enlarged to cover the screen's width
 * (its middle on the picture's), blurred and dimmed: its averages over 4 x 4 pixels, smoothed twice over 3 of them each
 * way, sampled between them. Only the picture's own rows. 4.4 (the user's wish): in pixels as large as the console's (L->block), and in as few
 * colours as it had, the ones between made of two in a pattern (nd_coarse): it was as smooth as the phone's screen. Its box is
 * smaller too: with neighbours all alike no pixel is seen. */
#define BLUR_B 4
#define BLUR_GW (ND_MAX_W / BLUR_B + 2)
#define BLUR_GH (1200 / BLUR_B + 2)
/* Beside a table: itself, blurred, in pixels as large as the console's */
static void blur_sides(Canvas *c, const NdLayout *L, const uint32_t *game, int stride)
{
    if (L->holes) return;
    static float g[3][BLUR_GH][BLUR_GW], tmp[3][BLUR_GH][BLUR_GW];
    int gw = (L->gw + BLUR_B - 1) / BLUR_B, gh = (L->gh + BLUR_B - 1) / BLUR_B;
    if (gw < 1 || gh < 1 || gw > BLUR_GW || gh > BLUR_GH) return;
    for (int by = 0; by < gh; by++)
        for (int bx = 0; bx < gw; bx++) {
            float s[3] = { 0, 0, 0 };
            int n = 0;
            for (int y = by * BLUR_B; y < by * BLUR_B + BLUR_B && y < L->gh; y++)
                for (int x = bx * BLUR_B; x < bx * BLUR_B + BLUR_B && x < L->gw; x++) {
                    uint32_t p = game[(size_t)y * stride + x];
                    s[0] += (p >> 16) & 255; s[1] += (p >> 8) & 255; s[2] += p & 255;
                    n++;
                }
            for (int k = 0; k < 3; k++) g[k][by][bx] = n ? s[k] / n : 0;
        }
    for (int pass = 0; pass < 2; pass++) {                 /* a box of 3 across, then down (of 5 up to 4.3) */
        for (int k = 0; k < 3; k++)
            for (int y = 0; y < gh; y++)
                for (int x = 0; x < gw; x++) {
                    float s = 0; int n = 0;
                    for (int d = -1; d <= 1; d++) { int xx = x + d; if (xx >= 0 && xx < gw) { s += g[k][y][xx]; n++; } }
                    tmp[k][y][x] = s / n;
                }
        for (int k = 0; k < 3; k++)
            for (int y = 0; y < gh; y++)
                for (int x = 0; x < gw; x++) {
                    float s = 0; int n = 0;
                    for (int d = -1; d <= 1; d++) { int yy = y + d; if (yy >= 0 && yy < gh) { s += tmp[k][yy][x]; n++; } }
                    g[k][y][x] = s / n;
                }
    }
    /* 4.4: it follows the table gently: what flashes there does not flash here, and the pattern of its shades keeps still as the ball goes by */
    static float kept[3][BLUR_GH][BLUR_GW];
    static int kw, kh;
    const float follow = kw == gw && kh == gh ? 0.12f : 1;
    kw = gw;
    kh = gh;
    for (int k = 0; k < 3; k++)
        for (int y = 0; y < gh; y++)
            for (int x = 0; x < gw; x++) g[k][y][x] = kept[k][y][x] += (g[k][y][x] - kept[k][y][x]) * follow;
    float k = (float)c->w / L->gw;                         /* covers the width */
    float mx = c->w / 2.0f, my = L->gy + L->gh / 2.0f;
    const float dim = 0.42f;
    int y0 = L->gy < 0 ? 0 : L->gy, y1 = L->gy + L->gh > c->h ? c->h : L->gy + L->gh;
    /* 3.1: a picture much shorter than the screen (Kirby's boards of one screen): behind all of it, not a band across it */
    bool all = L->gh < L->play_h * 3 / 4;
    if (all) {
        if (k < (float)c->h / L->gh) k = (float)c->h / L->gh;
        my = c->h / 2.0f;
        y0 = 0;
        y1 = c->h;
    }
    const int B = L->block > 1 ? L->block : 1, ax = ((L->gx % B) + B) % B, ay = ((L->gy % B) + B) % B;     /* its pixels in line with the picture's */
    const uint32_t *above = NULL;
    int above_b = -1;
    for (int y = y0; y < y1; y++) {
        const int by = (y + B - ay) / B;
        const float yc = (by - 1) * B + ay + B * 0.5f;
        float fy = (yc - my) / k + L->gh / 2.0f;
        float gyf = fy / BLUR_B - 0.5f;
        int iy = (int)floorf(gyf);
        float ty = gyf - iy;
        int iy0 = iy < 0 ? 0 : iy >= gh ? gh - 1 : iy, iy1 = iy + 1 < 0 ? 0 : iy + 1 >= gh ? gh - 1 : iy + 1;
        uint32_t *row = c->p + (size_t)y * c->w;
        if (by == above_b && above && ((y >= L->gy && y < L->gy + L->gh) == (y - 1 >= L->gy && y - 1 < L->gy + L->gh))) {      /* the same as the row above */
            bool in = y >= L->gy && y < L->gy + L->gh;
            int l = in ? L->gx > 0 ? L->gx : 0 : c->w, r = in ? L->gx + L->gw : c->w;
            memcpy(row, above, (size_t)l * sizeof *row);
            if (r < c->w) memcpy(row + r, above + r, (size_t)(c->w - r) * sizeof *row);
            continue;
        }
        above = row;
        above_b = by;
        int was = -1;
        uint32_t last = 0;
        for (int x = 0; x < c->w; x++) {
            if (x == L->gx && y >= L->gy && y < L->gy + L->gh) { x = L->gx + L->gw - 1; continue; }   /* the picture itself */
            const int bx = (x + B - ax) / B;
            if (bx == was) { row[x] = last; continue; }
            was = bx;
            float fx = ((bx - 1) * B + ax + B * 0.5f - mx) / k + L->gw / 2.0f;
            float gxf = fx / BLUR_B - 0.5f;
            int ix = (int)floorf(gxf);
            float tx = gxf - ix;
            int ix0 = ix < 0 ? 0 : ix >= gw ? gw - 1 : ix, ix1 = ix + 1 < 0 ? 0 : ix + 1 >= gw ? gw - 1 : ix + 1;
            float v[3];
            for (int ch = 0; ch < 3; ch++) {
                float a = g[ch][iy0][ix0] + (g[ch][iy0][ix1] - g[ch][iy0][ix0]) * tx;
                float b = g[ch][iy1][ix0] + (g[ch][iy1][ix1] - g[ch][iy1][ix0]) * tx;
                v[ch] = (a + (b - a) * ty) * dim;
            }
            uint32_t out = nd_coarse(v, bx, by);
            row[x] = last = out;
        }
    }
}

/* SIDES: FRAME (3.0). A frame made for the table, in its own colours and at its own pixels: the colours it uses most
 * (a histogram of 16 levels a channel), from which a deep one (outlines), a base (the panel), an accent (the rail, the
 * inlays) and a light one (the highlights); then, from the playfield outwards, a bevelled rail, a pinstripe and a panel
 * dithered darker towards the edge of the screen, studs and diamond inlays along it. The colours are kept a few seconds
 * (the table's flashes and fades do not move the frame). */
typedef struct { uint32_t deep, base, base2, accent, accent2, light, mid; } FramePal;

static int luma8(uint32_t c) { return (int)((2 * ((c >> 16) & 255) + 5 * ((c >> 8) & 255) + (c & 255)) / 8); }
/* How much of a colour a colour has, 0 to 255 */
static int sat8(uint32_t c)
{
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    return mx ? (mx - mn) * 255 / mx : 0;
}
/* How far two colours are from each other */
static int cdist(uint32_t a, uint32_t b)
{
    int d = 0;
    for (int s = 0; s < 24; s += 8) { int x = (int)((a >> s) & 255) - (int)((b >> s) & 255); d += x < 0 ? -x : x; }
    return d;
}

/* The colours a game is mostly made of, for the frame drawn around it */
static FramePal frame_palette(const uint32_t *game, int stride, int gw, int gh)
{
    static uint32_t cnt[4096];
    static uint32_t sum[4096][3];
    memset(cnt, 0, sizeof cnt);
    memset(sum, 0, sizeof sum);
    for (int y = 0; y < gh; y += 2)
        for (int x = 0; x < gw; x += 2) {
            uint32_t p = game[(size_t)y * stride + x];
            int r = (p >> 16) & 255, g = (p >> 8) & 255, b = p & 255;
            int i = (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4);
            cnt[i]++; sum[i][0] += r; sum[i][1] += g; sum[i][2] += b;
        }
    /* the 24 most used colours, most used first */
    int top[24], nt = 0;
    for (int k = 0; k < 24; k++) {
        int best = -1;
        for (int i = 0; i < 4096; i++) {
            if (!cnt[i]) continue;
            bool used = false;
            for (int j = 0; j < nt; j++) if (top[j] == i) used = true;
            if (!used && (best < 0 || cnt[i] > cnt[best])) best = i;
        }
        if (best < 0) break;
        top[nt++] = best;
    }
    uint32_t col[24];
    for (int j = 0; j < nt; j++) {
        int i = top[j];
        col[j] = (sum[i][0] / cnt[i]) << 16 | (sum[i][1] / cnt[i]) << 8 | (sum[i][2] / cnt[i]);
    }
    FramePal f;
    int deep = -1, base = -1, accent = -1, light = -1;
    for (int j = 0; j < nt; j++) {
        int y = luma8(col[j]), s = sat8(col[j]);
        if (deep < 0 || y < luma8(col[deep])) deep = j;
        if (base < 0 && y >= 20 && y <= 100) base = j;
        if (accent < 0 && s >= 90 && y >= 60 && y <= 220) accent = j;
        if (light < 0 && y >= 170) light = j;
    }
    f.deep = deep >= 0 ? col[deep] : 0x000000u;
    if (luma8(f.deep) > 40) f.deep = mix(f.deep, C_BLACK, 3, 4);
    f.accent = accent >= 0 ? col[accent] : light >= 0 ? col[light] : 0x9098A8u;
    f.base = base >= 0 && cdist(col[base], f.accent) > 60 ? col[base] : mix(f.accent, C_BLACK, 13, 20);
    f.light = light >= 0 && cdist(col[light], f.accent) > 60 ? col[light] : mix(f.accent, C_WHITE, 1, 2);
    f.base2 = mix(f.base, f.deep, 11, 20);
    f.accent2 = mix(f.accent, f.deep, 1, 2);
    f.mid = mix(f.accent, f.base, 1, 2);
    return f;
}

/* Beside a table: a plain frame in the game's own colours */
static void frame_sides(Canvas *c, const NdLayout *L, const uint32_t *game, int stride)
{
    static FramePal pal;
    static int pw = -1, ph = -1, age = 0;
    if (pw != L->gw || ph != L->gh || ++age >= 240) {      /* a new picture size, or a few seconds: its colours again */
        pal = frame_palette(game, stride, L->gw, L->gh);
        pw = L->gw; ph = L->gh; age = 0;
    }
    static const int bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    int y0 = L->gy < 0 ? 0 : L->gy, y1 = L->gy + L->gh > c->h ? c->h : L->gy + L->gh;
    for (int side = 0; side < 2; side++) {
        int w = side == 0 ? L->gx : c->w - (L->gx + L->gw);
        if (w <= 0) continue;
        int dc = (9 + w - 1) / 2;                           /* the inlays' column: between the pinstripe and the edge */
        int r = (w - 12) / 2 < 5 ? (w - 12) / 2 : 5;
        for (int y = y0; y < y1; y++) {
            int ry = y - L->gy;
            uint32_t *row = c->p + (size_t)y * c->w;
            for (int d = 0; d < w; d++) {
                int x = side == 0 ? L->gx - 1 - d : L->gx + L->gw + d;
                if (x < 0 || x >= c->w) continue;
                uint32_t col;
                if (d == 0 || d == 4) col = pal.deep;       /* the rail: outlined, lit, coloured, shaded */
                else if (d == 1) col = pal.light;
                else if (d == 2) col = pal.accent;
                else if (d == 3) col = pal.accent2;
                else if (d == w - 1) col = pal.deep;         /* the edge of the screen */
                else {
                    float tt = (float)(d - 5) / (w - 6 > 1 ? w - 6 : 1);
                    col = tt * 16.0f > bayer[y & 3][x & 3] + 0.5f ? pal.base2 : pal.base;
                    if (d == 7 && w >= 12) col = pal.mid;    /* a pinstripe */
                }
                /* studs along the rail, every 32 rows */
                if (w >= 16) {
                    int sy = ((ry % 32) + 32) % 32 - 15, sx = d - 10;
                    if (sx >= -1 && sx <= 1 && sy >= -1 && sy <= 1) {
                        int ox = side == 0 ? -sx : sx;          /* the light from the top left on both sides */
                        col = (ox < 0 && sy < 0) || (ox + sy == -1) ? pal.light : (ox > 0 && sy > 0) || ox + sy == 1 ? pal.deep : pal.accent;
                    }
                }
                /* diamond inlays between the studs */
                if (w >= 24 && r >= 2) {
                    int iy = ((ry + 16) % 32 + 32) % 32 - 15, ix = d - dc;
                    int ox = side == 0 ? -ix : ix;
                    int m = (ox < 0 ? -ox : ox) + (iy < 0 ? -iy : iy);
                    if (m <= r) col = m == r ? pal.deep : (ox + iy < -(r / 2)) ? pal.light : pal.accent;
                }
                row[x] = col;
            }
        }
    }
}

/* What surrounds the game, in one picture; drawn again only when something in it changes */
void nd_render_game(const NdLayout *L, const Pinball *pb, const uint32_t *game, int game_stride, uint32_t *bg, int fade[2])
{
    Canvas c = { bg, L->cw, L->ch, 0, 0 };
    font_init();
    for (int i = 0; i < c.w * c.h; i++) bg[i] = L->holes ? ND_HOLE : C_BLACK;
    if (game) game_fade(game, game_stride, L->gw, L->gh, &c.to_white, &c.to_black);
    fade[0] = c.to_white;
    fade[1] = c.to_black;

    if (game && nd_shell(L)) {                              /* CONSOLE (4.0): drawn once for a layout, under the controls too */
        static uint32_t *shell;
        static int key[7];
        int now[7] = { c.w, c.h, L->gx, L->gy, L->gw, L->gh, L->old };
        if (!shell || memcmp(key, now, sizeof key)) {
            uint32_t *n = realloc(shell, (size_t)c.w * c.h * sizeof *shell);
            if (n) { shell = n; shell_draw(shell, c.w, c.h, L->gx, L->gy, L->gw, L->gh, 1, L->old); memcpy(key, now, sizeof key); }
        }
        if (shell) memcpy(bg, shell, (size_t)c.w * c.h * sizeof *bg);
        for (int y = 0; y < L->gh; y++)
            if (L->gy + y >= 0 && L->gy + y < c.h && L->gx >= 0 && L->gx + L->gw <= c.w)
                for (int x = 0; x < L->gw; x++) bg[(size_t)(L->gy + y) * c.w + L->gx + x] = game[(size_t)y * game_stride + x] & 0xFFFFFFu;
        return;
    }

    /* what continues the game around it */
    const PbView *v = pb ? pb_view(pb) : NULL;
    int y0 = L->gy + L->gh;
    uint32_t fill = C_BLACK;
    bool graded = false;                                    /* a gradient around it, its sides too */
    if (L->scene == ND_SCENE_RED) panel_red(&c, L, v ? v->table : PB_TABLE_RED);
    else if (L->scene == ND_SCENE_BLUE) panel_blue(&c, L, v ? v->table : PB_TABLE_BLUE);
    else if (L->scene == ND_SCENE_STAGE && v && ext_stage(&c, L, pb, v->stage)) {
        if (pb_stage_bonus(pb, v->stage) == PB_BONUS_DIGLETT) diglett_arch(&c, L, game, game_stride);
    } else if (game && v && v->screen == 5 && L->gh == 144 && dex_list(game, game_stride)) {
        dex_frame(&c, L, game, game_stride);
    } else {
        uint32_t below = screen_colour(pb, game, game_stride, L->gw, L->gh, false);
        uint32_t above = screen_colour(pb, game, game_stride, L->gw, L->gh, true);
        /* 3.0: off a table (a cutscene, a title), the whole width: the sides beside the picture (SIDES) are its rows alone,
         * a black corner beside the colour continued above it was a band */
        int e0, e1;
        bool l0, r0;
        bool off = !(pb && pb_table_edges(pb, &e0, &e1, &l0, &r0)), all = L->sides != ND_SIDES_BLANK && off;
        /* 3.4: one colour all around a cutscene or a menu (the user's wish: not violet above and black under it): the top's,
         * else the bottom's */
        if (off) above = below = fill = above != C_BLACK ? above : below != C_BLACK || !L->holes ? below : ND_HOLE;
        uint32_t rows[ND_MAX_H > ND_MAX_W ? ND_MAX_H : ND_MAX_W];
        int bw, bh;
        const uint32_t *back = off && game && pb ? pb_backdrop(pb, &bw, &bh) : NULL;
        if (back) {                                         /* 3.8: the background of a title, all over the screen */
            for (int y = 0; y < c.h; y++) {
                const uint32_t *r = back + (size_t)(((y - L->gy) % bh + bh) % bh) * bw;
                uint32_t *d = bg + (size_t)y * c.w;
                for (int x = 0, u = (-L->gx % bw + bw) % bw; x < c.w; u = 0) {       /* a stretch of the row at once (3.10) */
                    int n = bw - u < c.w - x ? bw - u : c.w - x;
                    memcpy(d + x, r + u, (size_t)n * sizeof *d);
                    x += n;
                }
            }
            graded = true;
        } else if (off && game && gradient(game, game_stride, L->gw, L->gh, rows)) {
            for (int y = 0; y < c.h; y++) {
                uint32_t col = y < L->gy ? gradient_on(rows, L->gh, true, L->gy - y) : y < y0 ? rows[y - L->gy] : gradient_on(rows, L->gh, false, y - y0 + 1);
                for (int x = 0; x < c.w; x++) put_raw(&c, x, y, col);
            }
            graded = true;
        } else if (off && game && beam(game, game_stride, L->gw, L->gh, rows)) {
            for (int y = 0; y < c.h; y++)
                for (int x = 0; (y < L->gy || y >= y0) && x < L->gw; x++)
                    if (L->gx + x >= 0 && L->gx + x < c.w) put_raw(&c, L->gx + x, y, rows[x]);
            graded = true;
        } else {
        int xa = all ? 0 : L->gx, xb = all ? c.w : L->gx + L->gw;
        for (int y = 0; y < c.h; y++) {
            if (y == L->gy) { y = y0 - 1; continue; }
            for (int x = xa; x < xb; x++) put_raw(&c, x, y, y < L->gy ? above : below);
        }
        }
    }

    /* the game itself: its rows clipped to the canvas */
    int x0 = L->gx < 0 ? 0 : L->gx, x1 = L->gx + L->gw > c.w ? c.w : L->gx + L->gw;
    if (game)
        for (int y = 0; y < L->gh && x1 > x0; y++) {
            int Y = L->gy + y;
            if (Y < 0 || Y >= c.h) continue;
            const uint32_t *src = game + (size_t)y * game_stride + (x0 - L->gx);
            uint32_t *dst = bg + (size_t)Y * c.w + x0;
            for (int x = 0; x < x1 - x0; x++) dst[x] = src[x] & 0xFFFFFFu;
        }

    /* 3.8: a board of one screen at the screen's full width (Battle Pinball; the user's wish): the black above and below it is
     * filled too, with its own colours blurred, moving with it (SIDES: BLANK leaves it black) */
    if (game && !graded && L->sides != ND_SIDES_BLANK && L->gw >= c.w - 2 && L->gh < L->play_h * 3 / 4) {
        int e0, e1;
        bool l0, r0;
        if (pb && pb_table_edges(pb, &e0, &e1, &l0, &r0)) { blur_sides(&c, L, game, game_stride); return; }
    }

    /* SIDES (3.0), beside a picture narrower than the screen (not in the split layout: its zoomed view is on the left):
     * BLUR, FRAME, BLANK (black); WALLS below */
    if (game && !graded && L->gw >= 32 && L->gw < c.w - 2) {
        /* off a table, a screen of one colour at its sides (a high score list on white): that colour, all the way up
         * and down, as above and below it (a blur of its rows alone would be a band) */
        int e0, e1;
        bool l0, r0;
        uint32_t lc, rc;
        if (L->sides != ND_SIDES_BLANK && L->scene != ND_SCENE_RED && L->scene != ND_SCENE_BLUE && !(pb && pb_table_edges(pb, &e0, &e1, &l0, &r0)) &&
            side_colour(game, game_stride, L->gw, L->gh, false, &lc) && side_colour(game, game_stride, L->gw, L->gh, true, &rc)) {
            if (L->holes && fill == ND_HOLE && lc != rc) return;    /* (a table's walls cut by the edge: white on one side, grey on the other) */
            if (fill != C_BLACK && fill != ND_HOLE) lc = rc = fill;             /* 3.4: the colour above and below it */
            for (int y = L->gy; y < L->gy + L->gh; y++)
                for (int x = 0; x < c.w; x++)
                    if (x < L->gx || x >= L->gx + L->gw) put_raw(&c, x, y, x < L->gx ? lc : rc);
            return;
        }
        if (L->sides == ND_SIDES_BLUR) { blur_sides(&c, L, game, game_stride); return; }
        if (L->sides == ND_SIDES_FRAME) { frame_sides(&c, L, game, game_stride); return; }
        if (L->sides == ND_SIDES_BLANK) return;
    }
    /* a whole table: its walls continued to the sides of the screen (not beside the zoomed view of the split layout, on
     * its left) */
    int ty0, ty1;
    bool el, er;
    if (game && pb && pb_table_edges(pb, &ty0, &ty1, &el, &er) && L->gw >= 32) {
        if (ty1 > L->gh) ty1 = L->gh;
        for (int side = 0; side < 2; side++) {
            if (side == 0 ? !el : !er) continue;
            if (wall_bricks(&c, L, game, game_stride, ty0, ty1, side)) continue;
            int sx = side == 0 ? 0 : L->gw - 8;                 /* the outermost tile of the row */
            for (int y = ty0; y < ty1; y++) {
                int Y = L->gy + y;
                if (Y < 0 || Y >= c.h) continue;
                int from = wall_row(game, game_stride, L->gw, ty0, ty1, y, side);
                const uint32_t *src = game + (size_t)from * game_stride + sx;
                uint32_t *dst = bg + (size_t)Y * c.w;
                if (side == 0) for (int x = 0; x < L->gx && x < c.w; x++) dst[x] = src[((x - L->gx) % 8 + 8) % 8] & 0xFFFFFFu;
                else for (int x = L->gx + L->gw; x < c.w; x++) if (x >= 0) dst[x] = src[(x - L->gx - L->gw) % 8] & 0xFFFFFFu;
            }
        }
    }
}

/* the controls' pictures in the strip: the two keys and the pad side by side (each with its shadow's row), MENU and START
 * under them */
static NdRect strip_rect(int i)
{
    switch (i) {
    case ND_LFLIP: return (NdRect){ 0, 0, KEY_W, KEY_W + 1 };
    case ND_RFLIP: return (NdRect){ KEY_W + 1, 0, KEY_W, KEY_W + 1 };
    case ND_PAD: return (NdRect){ 2 * (KEY_W + 1), 0, PAD_W, PAD_W + 1 };
    case ND_MENU: return (NdRect){ 0, KEY_W + 3, PILL_W, PILL_H + 1 };
    default: return (NdRect){ PILL_W + 1, KEY_W + 3, PILL_W, PILL_H + 1 };
    }
}
_Static_assert(2 * (KEY_W + 1) + PAD_W <= ND_W, "the controls' pictures fit the narrowest canvas");
_Static_assert(KEY_W + 3 + PILL_H + 1 < ND_STRIP_H, "and their rows");

/* Where a control's drawing is in the picture, and where it goes on the screen */
bool nd_sprite(const NdLayout *L, int i, NdRect *src, float *x, float *y, float *w, float *h)
{
    if (L->hidden && i != ND_MENU && i != ND_START) return false;
    *src = strip_rect(i);
    *x = L->btn[i].x * L->cs;
    *y = L->btn[i].y * L->cs;
    *w = src->w * L->cs;
    *h = src->h * L->cs;
    src->y += L->ch + 1;
    return true;
}

/* The surround and, under it in the same picture, the drawings of the controls */
void nd_render_controls(const NdLayout *L, const NdState *st, const uint32_t *bg, uint32_t *out)
{
    font_init();
    size_t cw = (size_t)L->cw;
    memcpy(out, bg, cw * L->ch * sizeof *out);
    memcpy(out + cw * L->ch, bg + cw * (L->ch - 1), cw * sizeof *out);
    uint32_t *strip = out + cw * (L->ch + 1);
    memset(strip, 0, cw * (ND_STRIP_H - 1) * sizeof *out);

    const PbTheme *t = &st->theme;
    bool field = !st->letters;
    uint8_t dirs = st->pad_dirs;
    if (!field && !dirs && st->press[ND_PAD] > 0.5f) dirs = 0xFF;     /* SELECT: the centre */

    enum { KEY = 0x00010203 };                         /* a colour no control has: nothing drawn there */
    static uint32_t tmp[(KEY_W + 1) * (KEY_W + 1)];
    for (int i = 0; i < ND_NBTN; i++) {
        if (L->hidden && i != ND_MENU && i != ND_START) continue;
        NdRect r = strip_rect(i), b = { 0, 0, L->btn[i].w, L->btn[i].h };
        for (int q = 0; q < r.w * r.h; q++) tmp[q] = KEY;
        Canvas c = { tmp, r.w, r.h, 0, 0 };            /* never faded: always in sight (the user's choice) */
        switch (i) {
        case ND_LFLIP: draw_key(&c, &b, t, false, st->press[i], field ? NULL : BIG_B); break;
        case ND_RFLIP: draw_key(&c, &b, t, true, st->press[i], field ? NULL : BIG_A); break;
        case ND_PAD: draw_pad(&c, &b, t, dirs == 0xFF ? 0 : dirs, field, dirs == 0xFF, L->tee); break;
        default: draw_pill(&c, &b, t, st->press[i], i == ND_MENU ? "MENU" : "START"); break;
        }
        for (int y = 0; y < r.h; y++)
            for (int x = 0; x < r.w; x++) {
                uint32_t v = tmp[y * r.w + x];
                if (v != KEY) strip[(size_t)(r.y + y) * cw + r.x + x] = v | 0xFF000000u;
            }
    }
}

/* The app's icon, `n` pixels wide */
void nd_icon(uint32_t *out, int n)
{
    if (n < 8) n = 8;
    if (n > 64) n = 64;
    /* drawn over a value no colour has, which becomes the transparent outside of the octagon */
    const uint32_t none = 0xFF000000u;
    for (int i = 0; i < n * n; i++) out[i] = none;
    Canvas c = { out, n, n, 0, 0 };
    NdRect r = { 0, 0, n, n };
    draw_icon_key(&c, &r, true, 0);
    for (int i = 0; i < n * n; i++) out[i] = out[i] == none ? 0 : (out[i] | 0xFF000000u);
}

int nd_hit(const NdLayout *L, float sx, float sy, uint8_t *dirs) { return nd_hit_zones(L, sx, sy, dirs, false); }
