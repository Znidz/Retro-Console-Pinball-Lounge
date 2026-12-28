/*
 * mdwall.c - see mdwall.h
 *
 * Psycho Pinball's screens, told apart by the video chip's registers and by the palette line of the plane behind:
 *
 *   CHOOSE LANGUAGE   plane B, palette 3, colours 7 (the lightning), 8 (its edge), 9 (behind); the flags' places and
 *                     their shadows are holes in it
 *   the title         the same drawing at the same place on plane A, palette 1, colours 6, 7, 8; the name's a hole
 *   SELECT GAME       plane B, palette 0: the drawing in two colours, the lines come in as it scrolls; the game itself
 *                     repeats it every 224 lines
 *   the opening       plane B the name repeated, every 224 lines too; plane A the blots, over it
 *   HIGH SCORES       plane B, palette 1: the smoke
 *
 * Devil Crash's opening and its title: plane B is a wall of bricks, the same every 32 lines and
 * 64 columns, with two hands and a head on it; the lines 192 to 223 of the columns 256 to 319 are bricks alone.
 *
 * Its bonus stages: plane A over plane B; a piece of their floor (stage_floor).
 *
 * The drawings of Psycho Pinball are 224 lines tall and do not join their top (the lightning, the blots, the smoke): every other copy is
 * upside down, so that each edge meets itself.
 */
#include "mdwall.h"
#include "md.h"
#include <stdlib.h>
#include <string.h>

#define W 320
#define H 224
enum { PW = 96, PH = 40 };        /* the piece of a bonus stage's floor */

struct MdWall {
    bool on;
    int kind;                       /* what it is (below) */
    int h;                          /* the lines before it repeats */
    uint32_t pic[4 * H][W];
    uint8_t a[H][W], b[H][W];       /* the planes' colour numbers on the screen (0-63; the low 4 bits 0: nothing) */
    /* the lightning whole: 0 to 2 (the lightning, its edge, behind), 3 not seen yet, | 4 guessed */
    uint8_t bolt[H][W];
    bool some, filled;              /* a part of it is known; its holes are filled */
    uint32_t piece[PH][PW];         /* STAGE, BRICKS: the colours it was made from */
    unsigned made;                  /* the number of this picture (mdw_made) */
};

enum { NOTHING, LANGUAGE, TITLE, SELECT, OPENING, SCORES, BRICKS, STAGE, PILLARS };

/* the 8 pixels of a cell's line, its colours' numbers with its palette's (5.4: a call for each of 71,680 pixels was a third of a bonus stage's frame) */
static inline void cell(uint8_t *o, const uint8_t *vram, uint16_t n, int line)
{
    uint32_t t = (uint32_t)(n & 0x7FF) * 32 + (uint32_t)(n & 0x1000 ? 7 - line : line) * 4;
    uint8_t pal = (uint8_t)((n >> 13 & 3) << 4);
    for (int k = 0; k < 4; k++) {
        uint8_t v = vram[(t + (uint32_t)k) ^ 1];
        if (n & 0x800) { o[7 - 2 * k] = pal | v >> 4; o[6 - 2 * k] = pal | (v & 15); }
        else { o[2 * k] = pal | v >> 4; o[2 * k + 1] = pal | (v & 15); }
    }
}

/* the lines y0 to y1 of a plane as the screen shows it, scrolled as a whole (all these screens are) */
static void plane_lines(uint8_t m[H][W], bool a, int y0, int y1)
{
    const uint8_t *vram = md_vram();
    uint32_t base = a ? (uint32_t)(md_vdp_reg(2) & 0x38) << 10 : (uint32_t)(md_vdp_reg(4) & 7) << 13;
    int size = md_vdp_reg(16), pw = (size & 3) == 0 ? 256 : (size & 3) == 1 ? 512 : 1024, ph = (size >> 4 & 3) == 0 ? 256 : (size >> 4 & 3) == 1 ? 512 : 1024;
    int hs = md_vram16(((uint32_t)(md_vdp_reg(13) & 0x3F) << 10) + (a ? 0 : 2)) & 1023, vs = md_vsram16(a ? 0 : 1) & 1023;
    int first = -hs & (pw - 1), in = first & 7;
    for (int y = y0; y < y1; y++) {
        int py = (y + vs) & (ph - 1);
        uint32_t row = base + (uint32_t)(py >> 3) * (uint32_t)(pw >> 3) * 2;
        uint8_t line[W + 16];
        for (int k = 0; k * 8 < W + in; k++) cell(line + k * 8, vram, md_vram16(row + (uint32_t)(((first >> 3) + k) & ((pw >> 3) - 1)) * 2), py & 7);
        memcpy(m[y], line + in, W);
    }
}
static void plane(uint8_t m[H][W], bool a) { plane_lines(m, a, 0, H); }

/* the window, where it is the whole screen */
static void window(uint8_t m[H][W])
{
    const uint8_t *vram = md_vram();
    uint32_t base = (uint32_t)(md_vdp_reg(3) & 0x3C) << 10;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x += 8) cell(m[y] + x, vram, md_vram16(base + (uint32_t)((y >> 3) * 64 + (x >> 3)) * 2), y & 7);
}

/* the lines y0 to y1 of a plane are all colours lo to hi */
static bool only(uint8_t m[H][W], int y0, int y1, int lo, int hi)
{
    for (int y = y0; y < y1; y++) for (int x = 0; x < W; x++) if (m[y][x] < lo || m[y][x] > hi) return false;
    return true;
}

/* a plane all of one palette line */
static bool line_of(uint8_t m[H][W], int pal)
{
    for (int y = 1; y < H; y += 7) for (int x = 3; x < W; x += 9) if (m[y][x] >> 4 != pal) return false;
    return true;
}

/* the left of the lines 128 to 191 (no hand, no head there) is the lines 192 to 223 twice, and it is not one colour */
static bool bricks(MdWall *w)
{
    if (md_vdp_reg(16) != 0x01 || (md_vdp_reg(11) & 7) != 3) return false;
    plane(w->b, false);
    int other = 0;
    for (int y = 128; y < H; y++)
        for (int x = 0; x < 64; x++) {
            if (y < 192 && w->b[y][x] != w->b[192 + (y & 31)][x]) return false;
            other += x && w->b[y][x] != w->b[y][x - 1];
        }
    return other > 1000;
}

/* Which of Psycho Pinball's screens is shown, by the way its chip is set and by what is where in its planes */
static int which(MdWall *w)
{
    int size = md_vdp_reg(16), scroll = md_vdp_reg(11) & 7;
    plane(w->b, false);
    if (size == 0x11 && scroll == 4) {
        if (only(w->b, 200, H, 0x37, 0x39)) return LANGUAGE;
        if (line_of(w->b, 1)) return SCORES;
    } else if (size == 0x11 && scroll == 0) {
        if (line_of(w->b, 2)) { plane(w->a, true); return OPENING; }
        if (line_of(w->b, 0)) {
            int two = 0;
            for (int y = 0; y < H; y += 5) for (int x = 0; x < W; x += 7) { if (w->b[y][x] && w->b[y][x] != 0x0A) return NOTHING; two += w->b[y][x] != 0; }
            if (two > 200) return SELECT;
        }
    } else if (size == 0x01 && scroll == 2) {
        plane(w->a, true);
        if (only(w->a, 128, H, 0x16, 0x18)) return TITLE;
    }
    return NOTHING;
}

/* what a screen shows of the lightning */
static void learn(MdWall *w, uint8_t m[H][W], int first)
{
    enum { NEAR = 4 };
    bool more = false;
    if (!w->some) memset(w->bolt, 3, sizeof w->bolt);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int v = m[y][x] - first;
            if (w->bolt[y][x] < 3 || v < 0 || v >= 3) continue;
            bool clear = true;                              /* (near what stands on it: its edge, in the same colours) */
            for (int j = -NEAR; j <= NEAR && clear; j++)
                for (int i = -NEAR; i <= NEAR && clear; i++)
                    if (y + j >= 0 && y + j < H && x + i >= 0 && x + i < W && (uint8_t)(m[y + j][x + i] - first) >= 3) clear = false;
            if (clear) { w->bolt[y][x] = (uint8_t)v; more = true; }
        }
    w->some = true;
    if (more) w->filled = false;
}

/* a piece of the drawing, turned over sideways (1), upside down (2) or not */
static int piece(const MdWall *w, int x, int y, int u, int v, int turn, int bw, int bh)
{
    int X = x + (turn & 1 ? bw - 1 - u : u), Y = y + (turn & 2 ? bh - 1 - v : v);
    return X < 0 || X >= W || Y < 0 || Y >= H ? 3 : w->bolt[Y][X];
}

/* The holes left (where the flags stood on one screen and the name on the other; all of the name's when the first was not seen):
 * a large piece at a time, the part of the drawing whose surroundings are the most alike */
static void fill_holes(MdWall *w)
{
    enum { B = 60, R = 6 };                                 /* a piece at most, the surroundings compared */
    int x0 = W, y0 = H, x1 = 0, y1 = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (w->bolt[y][x] >= 3) {
                w->bolt[y][x] = 3;
                if (x < x0) x0 = x;
                if (x >= x1) x1 = x + 1;
                if (y < y0) y0 = y;
                if (y >= y1) y1 = y + 1;
            }
    w->filled = true;
    if (x1 <= x0) return;
    int nx = (x1 - x0 + B - 1) / B, ny = (y1 - y0 + B - 1) / B, bw = (x1 - x0 + nx - 1) / nx, bh = (y1 - y0 + ny - 1) / ny;
    int16_t pt[(60 + 12) * (60 + 12) / 2][3];
    for (int j = 0; j < ny; j++)
        for (int i = 0; i < nx; i++) {
            int bx = x0 + i * bw, by = y0 + j * bh, n = 0, hole = 0;
            for (int v = 0; v < bh; v++) for (int u = 0; u < bw; u++) hole += bx + u < W && by + v < H && w->bolt[by + v][bx + u] == 3;
            if (!hole) continue;
            for (int v = -R; v < bh + R; v++)               /* what is known of it and around it */
                for (int u = -R; u < bw + R; u++) {
                    int X = bx + u, Y = by + v;
                    if (X < 0 || X >= W || Y < 0 || Y >= H || w->bolt[Y][X] == 3 || ((u + v) & 1)) continue;
                    bool near_hole = false;
                    for (int d = 1; d <= R && !near_hole; d += 2)
                        near_hole = (X >= d && w->bolt[Y][X - d] == 3) || (X + d < W && w->bolt[Y][X + d] == 3) || (Y >= d && w->bolt[Y - d][X] == 3) || (Y + d < H && w->bolt[Y + d][X] == 3);
                    if (near_hole) { pt[n][0] = (int16_t)u; pt[n][1] = (int16_t)v; pt[n++][2] = w->bolt[Y][X] & 3; }
                }
            int sx = 0, sy = 0, turn = 0;
            for (int fine = 0; fine < 2; fine++) {          /* every other place by a fifth of the points, then around the best: a
                                                             * frame of the game is waiting */
                int least = 1 << 30, cx = sx, cy = sy, ct = turn, step = fine ? 1 : 2, skip = fine ? 1 : 5;
                for (int f = fine ? ct : 0; f <= (fine ? ct : 3); f++)
                    for (int y = fine ? cy - 1 : 0; y <= (fine ? cy + 1 : H - bh); y += step)
                        for (int x = fine ? cx - 1 : 0; x <= (fine ? cx + 1 : W - bw); x += step) {
                            if (x < 0 || y < 0 || x + bw > W || y + bh > H) continue;
                            if (w->bolt[y][x] >= 3 || w->bolt[y][x + bw - 1] >= 3 || w->bolt[y + bh - 1][x] >= 3 || w->bolt[y + bh - 1][x + bw - 1] >= 3 ||
                                w->bolt[y + bh / 2][x + bw / 2] >= 3) continue;
                            int e = 0;
                            for (int k = 0; k < n && e < least; k += skip) {
                                int q = piece(w, x, y, pt[k][0], pt[k][1], f, bw, bh);
                                e += q >= 3 ? 2 : abs(q - pt[k][2]) * 2;
                            }
                            if (e < least) { least = e; sx = x; sy = y; turn = f; }
                        }
            }
            for (int v = 0; v < bh; v++)
                for (int u = 0; u < bw; u++)
                    if (bx + u < W && by + v < H && w->bolt[by + v][bx + u] == 3) {
                        int q = piece(w, sx, sy, u, v, turn, bw, bh);
                        w->bolt[by + v][bx + u] = (uint8_t)(4 | (q >= 3 ? 2 : q));
                    }
        }
}

/* 3.16: Devil Crash's points after a bonus stage: a hall of six pillars, cut by the console's edge: they go on down. All of it
 * is in the window; known by the six being nearly the same there */
static const int16_t PILLAR[6] = { 0, 48, 112, 192, 256, 304 };
/* Devil Crash's title: the same pillar six times across the screen */
static bool pillars(MdWall *w)
{
    if (md_vdp_reg(16) != 0x30 || md_vdp_reg(17) != 0x80 || md_vdp_reg(18) != 0x80) return false;
    window(w->a);
    int same = 0, some = 0;
    for (int y = 160; y < H; y += 3)
        for (int x = 0; x < 16; x++) {
            some += (w->a[y][x] & 15) != 0;
            for (int i = 1; i < 6; i++) same += w->a[y][x] == w->a[y][PILLAR[i] + x];
        }
    return some > 250 && same > 22 * 16 * 5 * 7 / 10;
}

/* 3.16: around a bonus stage of Devil Crash: its own floor goes on, darker, and darker still away from it. A piece of the middle
 * of its planes (the creatures are sprites), 96 x 40, with its reflections: each edge meets itself. 5.4: made again only when that piece has
 * changed (a fade): for each frame it took more than the rest of the frame together, and an R36S was slow there. true: it was */
static bool stage_floor(MdWall *w, const uint32_t *col, bool old)
{
    enum { PX = 80, PY = 146 };
    uint32_t now[PH][PW];
    plane_lines(w->a, true, PY, PY + PH);
    plane_lines(w->b, false, PY, PY + PH);
    for (int v = 0; v < PH; v++)
        for (int u = 0; u < PW; u++) {
            uint8_t a = w->a[PY + PH - 1 - v][PX + u], b = w->b[PY + PH - 1 - v][PX + u];
            now[v][u] = col[a & 15 ? a : b];
        }
    if (old && !memcmp(now, w->piece, sizeof now)) return false;
    memcpy(w->piece, now, sizeof now);
    if (!old) memset(w->pic, 0, sizeof w->pic[0] * H);          /* (the stage is there) */
    static uint32_t line[PH][W];
    for (int v = 0; v < PH; v++)
        for (int x = 0; x < W; x++) { int u = x % (2 * PW); line[v][x] = now[v][u >= PW ? 2 * PW - 1 - u : u]; }
    for (int y = H; y < 4 * H; y++) {
        int d = y < 2 * H + H / 2 ? y - H : 4 * H - 1 - y;      /* lines away from the stage, below or above it */
        int v = (y < 2 * H + H / 2 ? d : d + H) % (2 * PH);
        uint32_t k = d > 192 ? 56 : 120 - (uint32_t)d / 3;      /* its light, of 256 */
        if (v >= PH) v = 2 * PH - 1 - v;
        const uint32_t *c = line[v];
        uint32_t *o = w->pic[y];
        for (int x = 0; x < W; x++) o[x] = ((c[x] & 0xFF00FF) * k >> 8 & 0xFF00FF) | ((c[x] & 0xFF00) * k >> 8 & 0xFF00);
    }
    return true;
}

static unsigned pictures;          /* made, by any game: each has a number of its own */

/* Makes the background again if this is a screen that has one. false: none, the usual surround is drawn */
bool mdw_frame(MdWall **pw, const MdTall *t)
{
    if (!t || t->table || (mdt_id(t->p) != MDT_PSYCHO && mdt_id(t->p) != MDT_DEVIL)) { if (*pw) (*pw)->on = false; return false; }
    if (!*pw && !(*pw = (MdWall *)calloc(1, sizeof **pw))) return false;
    MdWall *w = *pw;
    int kind = mdt_id(t->p) == MDT_PSYCHO ? which(w) : bricks(w) ? BRICKS : t->stage ? STAGE : pillars(w) ? PILLARS : NOTHING;
    bool old = w->on && w->kind == kind;                    /* what is in w->pic is of the same screen */
    w->on = kind != NOTHING;
    w->kind = kind;
    if (!w->on) return false;
    unsigned before = w->made;
    w->made = ++pictures ? pictures : ++pictures;           /* (0: none) */
    uint32_t col[64], none = md_cram_rgb(md_vdp_reg(7) & 63);
    for (int i = 0; i < 64; i++) col[i] = i & 15 ? md_cram_rgb(i) : none;
    w->h = kind == SELECT ? H : kind == PILLARS || kind == STAGE ? 4 * H : 2 * H;
    if (kind == PILLARS) {
        memset(w->pic, 0, sizeof w->pic);                   /* (above: black, the scores stand on it) */
        for (int y = H; y < 5 * H / 2; y++) {
            int v = (y - H) % 128, row = 223 - (v < 64 ? v : 127 - v);
            for (int i = 0; i < 6; i++) for (int x = PILLAR[i]; x < PILLAR[i] + 16; x++) w->pic[y][x] = col[w->a[row][x]];
        }
        return true;
    }
    if (kind == STAGE) { if (!stage_floor(w, col, old)) w->made = before; return true; }
    if (kind == LANGUAGE || kind == TITLE) {
        int first = kind == TITLE ? 0x16 : 0x37;
        learn(w, kind == TITLE ? w->a : w->b, first);
        if (!w->filled) fill_holes(w);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) w->pic[y][x] = col[first + (w->bolt[y][x] & 3)];
    } else if (kind == BRICKS) {
        uint32_t now[PH][PW] = { { 0 } };                   /* 5.4: the same bricks as before are left */
        for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) now[y][x] = col[w->b[192 + y][256 + x]];
        if (old && !memcmp(now, w->piece, sizeof now)) { w->made = before; return true; }
        memcpy(w->piece, now, sizeof now);
        for (int y = 0; y < 2 * H; y++) for (int x = 0; x < W; x += 64) memcpy(w->pic[y] + x, now[y & 31], 64 * sizeof(uint32_t));
        return true;
    } else {
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) w->pic[y][x] = col[w->b[y][x]];
    }
    if (kind == OPENING)                                    /* (the name repeats as it is, the blots upside down) */
        for (int y = 0; y < H; y++) memcpy(w->pic[H + y], w->pic[y], sizeof w->pic[0]);
    else if (kind != SELECT)
        for (int y = 0; y < H; y++) memcpy(w->pic[2 * H - 1 - y], w->pic[y], sizeof w->pic[0]);
    if (kind == OPENING)
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) if (w->a[y][x] & 15) w->pic[y][x] = w->pic[2 * H - 1 - y][x] = col[w->a[y][x]];
    return true;
}

/* The background made, and its size */
const uint32_t *mdw_picture(const MdWall *w, int *pw, int *ph)
{
    if (!w || !w->on) return NULL;
    *pw = W;
    *ph = w->h;
    return w->pic[0];
}

/* A number that changes with the picture; 0: there is none */
unsigned mdw_made(const MdWall *w) { return w && w->on ? w->made : 0; }

/* (the pattern is its own mirror every 96 columns; beside the stage, its lines from the bottom's up: they meet those above it) */
bool mdw_beside(const MdWall *w, uint32_t *out, int ow, int oh, int gx, int gy)
{
    if (!w || !w->on || w->kind != STAGE) return false;
    for (int Y = 0; Y < oh; Y++) {
        int y = Y - gy;
        const uint32_t *from = y >= 0 && y < H ? w->pic[H + (H - 1 - y) % 80] : w->pic[((y % w->h) + w->h) % w->h];
        for (int X = 0; X < ow;) {                          /* a stretch at once */
            int x = X - gx, u = ((x % 192) + 192) % 192, n = 192 - u < ow - X ? 192 - u : ow - X;
            if (y >= 0 && y < H) {
                if (x >= 0 && x < 256) { X = gx + 256; continue; }
                if (x < 0 && n > -x) n = -x;
            }
            memcpy(out + (size_t)Y * ow + X, from + u, (size_t)n * sizeof *out);
            X += n;
        }
    }
    return true;
}

void mdw_free(MdWall **w) { free(*w); *w = NULL; }
