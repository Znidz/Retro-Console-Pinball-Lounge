/* The Little Mermaid II: Pinball Frenzy, its whole table (mermaid.h). */
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "mermaid.h"

/* Little Mermaid II: Pinball Frenzy, by the title in its header */
bool mer_is_rom(const uint8_t *rom, size_t size)
{
    return size >= 0x150 && !memcmp(rom + 0x134, "PNBALFRENZY", 11);
}

/* The game's camera (00:1A32: DE the x, HL the y it wants, in tiles and 256ths of one): it sets the scroll, a row of tiles
 * a frame at most, and draws the rows it comes to. During the sweep, where the sweep wants it. */
#define MER_CAMERA 0x1A32
/* Hook on the game's camera: during a sweep, and in the echoes, it goes where we want it */
static bool camera_hook(GBC *g, void *user)
{
    Mermaid *m = (Mermaid *)user;
    if (m->forced) {
        g->s.d = (uint8_t)(m->force_x >> 3); g->s.e = (uint8_t)((m->force_x & 7) << 5);
        g->s.h = (uint8_t)(m->force_y >> 3); g->s.l = (uint8_t)((m->force_y & 7) << 5);
    }
    return false;                                        /* the game's routine runs */
}

/* Nothing seen yet; the hook, if the camera's routine is where it is known to be */
void mer_init(Mermaid *m, GBC *g)
{
    memset(m, 0, sizeof *m);
    m->g = g;
    m->last_x = m->last_y = -1000;
    static const uint8_t code[8] = { 0x7A, 0xFE, 0xE0, 0x38, 0x03, 0x11, 0x00, 0x00 };
    if (g->rom_size > MER_CAMERA + 8 && !memcmp(g->rom + MER_CAMERA, code, 8)) gbc_add_hook(g, 0, MER_CAMERA, camera_hook, m);
    else m->swept = true;                                /* another version: no sweep */
}

/* 3.6: the parts of the table out of the view, alive. The game's camera only draws: the table goes on the same wherever it
 * looks. So the echoes here are not other games with their ball held, but the same one, looking elsewhere: copies of the
 * machine that get the same keys, their camera at another height, their ball going the same way at the same moment. A new one is
 * sent in turn, in case one had drifted: it takes the old one's place once its camera is there. */
#define MER_PARTS 3
#define ECHO_LIFE 240
static void frame(Mermaid *m);
typedef struct MerEcho {
    GBC *g;
    Mermaid m;                  /* what it has recorded of its part */
    int part, age;
    bool on, there;
    uint8_t keys;
    bool at;                    /* this frame: its camera is at its place */
} MerEcho;
static const uint8_t PART_Y[MER_PARTS] = { 0, 88, 176 };

/* No echo is any good now */
static void echoes_off(Mermaid *m)
{
    for (int i = 0; i <= MER_PARTS; i++) if (m->echo[i]) m->echo[i]->on = false;
}

/* All of it freed */
void mer_free(Mermaid *m)
{
    crew_close(&m->crew);
    for (int i = 0; i <= MER_PARTS; i++) {
        if (m->echo[i]) free(m->echo[i]->g);
        free(m->echo[i]);
        m->echo[i] = NULL;
    }
}

/* An echo made the game as it is now, looking at another part of the table */
static bool echo_copy(const Mermaid *m, MerEcho *e, int part)
{
    if (!e->g) {
        e->g = (GBC *)malloc(sizeof(GBC));
        if (!e->g) return false;
        if (gbc_init(e->g, m->g->rom, m->g->rom_size, 44100) != 0) { free(e->g); e->g = NULL; return false; }
        gbc_add_hook(e->g, 0, MER_CAMERA, camera_hook, &e->m);
    }
    e->g->s = m->g->s;
    memset(&e->m, 0, offsetof(Mermaid, bg));
    memset(e->m.known, 0, sizeof e->m.known);
    e->m.g = e->g;
    e->m.swept = e->m.forced = true;
    e->m.settle = 20;
    e->m.table = true;
    e->m.last_x = e->m.force_x = m->last_x;
    e->m.last_y = e->m.force_y = m->last_y;
    e->part = part;
    e->age = 0;
    e->on = true;
    e->there = false;
    return true;
}

/* 3.16: the balls out of the view. An echo goes its own way after a while (about one chance in the game is enough), and its ball was then a
 * second one, a ghost. Its ball is not shown: every ball is drawn where the game itself has it. The game keeps two, 12 bytes
 * each from $D600: bit 7, in play; its place in 1/32 pixel; the sprite is there a frame later, 5 pixels up and to the left.
 * What is neither on the console's screen nor in an echo's (8 columns at the sides, and a part whose echo has just been given up)
 * is the background as last seen, with the other moving things on it as whole sprites. Up to 3.15 they were pixels kept row by row,
 * some rows older than others: slices of a ball stayed there, and half a starfish was blue, half red */
#define W_BALLS 0x1600
#define BALL_AT 5
static int ball_x(const uint8_t *w) { return (w[1] | w[2] << 8) >> 5; }
static int ball_y(const uint8_t *w) { return (w[3] | w[4] << 8) >> 5; }
/* A ball as the game has it: there or not, its place, its look */
static void ball_read(const GBC *g, int i, uint8_t *w)
{
    const uint8_t *b = &g->s.wram[W_BALLS + i * 12];
    w[0] = b[0]; w[1] = b[1]; w[2] = b[2]; w[3] = b[5]; w[4] = b[6]; w[5] = 0;
}

/* an echo whose ball is not where the game's is: the next one to be replaced */
static bool astray(const Mermaid *m, const GBC *g)
{
    for (int i = 0; i < 2; i++) {
        uint8_t w[6];
        ball_read(g, i, w);
        if ((w[0] ^ m->at[i][0]) & 0x80) return true;
        if ((w[0] & 0x80) && (abs(ball_x(w) - ball_x(m->at[i])) > 4 || abs(ball_y(w) - ball_y(m->at[i])) > 4)) return true;
    }
    return false;
}

static bool is_ball(const uint8_t *o) { return (o[3] & 7) == 0; }                 /* the only things in the sprites' palette 0 */

/* The 16 rows of a sprite in its colours now */
static void sprite_pixels(const GBC *g, const uint8_t *o, uint32_t px[16][8])
{
    const GBCPage *pg = &g->s.page[g->s.cpu_page];
    for (int r = 0; r < 16; r++) {
        const uint8_t *v = pg->vram[o[3] >> 3 & 1] + (o[2] & 0xFE) * 16 + (o[3] & 0x40 ? 15 - r : r) * 2;
        for (int c = 0; c < 8; c++) {
            int k = o[3] & 0x20 ? c : 7 - c, ci = (v[0] >> k & 1) | (v[1] >> k & 1) << 1;
            px[r][c] = ci ? g->palc_rgb[g->s.cpu_page][1][(o[3] & 7) * 4 + ci] & 0xFFFFFF : MER_NONE;
        }
    }
}

/* 4.3: an echo's frame, on any thread: only its own machine and its own record */
static void echo_job(void *job)
{
    MerEcho *e = (MerEcho *)job;
    int tx = 16, ty = PART_Y[e->part];                  /* its camera goes to its place, 6 lines a frame at most */
    e->m.force_x += e->m.force_x < tx ? 1 : e->m.force_x > tx ? -1 : 0;
    e->m.force_y += ty - e->m.force_y > 6 ? 6 : ty - e->m.force_y < -6 ? -6 : ty - e->m.force_y;
    gbc_set_buttons(e->g, e->keys);
    gbc_run_frame(e->g);
    e->g->s.apu.ring_r = e->g->s.apu.ring_w;            /* its sound: not heard */
    e->at = e->g->s.io[0x42] == ty;
    e->m.hold = !e->at;
    frame(&e->m);
}

/* The echoes run their frame on other threads, with the same buttons, beside the game's */
void mer_start(Mermaid *m)
{
    if (!m->table || m->forced) return;
    for (int i = 0; i <= MER_PARTS; i++) {
        MerEcho *e = m->echo[i];
        if (!e || !e->on) continue;
        if (!m->crew.open) crew_open(&m->crew, echo_job);
        e->keys = m->g->s.buttons;
        crew_job(&m->crew, e);
    }
    crew_start(&m->crew);
}

/* After the frame: echoes too old or no longer the same game are made again, their lines go in the picture */
static void echoes_run(Mermaid *m)
{
    if (!m->table || m->forced) { if (!m->table) echoes_off(m); return; }
    if (memcmp(m->g->rom + MER_CAMERA, "\x7A\xFE\xE0", 3) != 0) return;             /* another version: its camera is not known */
    for (int i = 0; i <= MER_PARTS; i++) {
        if (!m->echo[i] && (m->settle < 30 || !(m->echo[i] = (MerEcho *)calloc(1, sizeof(MerEcho))))) return;
        MerEcho *e = m->echo[i];
        if (!e->on) continue;
        int ty = PART_Y[e->part];
        bool at = e->at;
        e->age++;
        if (!e->m.table || e->age > 4 * ECHO_LIFE) { e->on = false; continue; }
        if (e->there && e->age < ECHO_LIFE && astray(m, e->g)) e->age = ECHO_LIFE;
        if (e->age % 8 == 0) {                              /* not the same game any more (about 100 bytes of the camera's differ) */
            int n = 0;
            for (int a = 0; a < 0x1000; a++) n += e->g->s.wram[a] != m->g->s.wram[a];
            if (n > 260) { e->on = false; continue; }
        }
        e->there = at && e->m.known[ty + 24][80] && e->m.known[ty + 4][80] && e->m.known[ty + 130][80] && e->age > 12;
        if (i == MER_PARTS && !e->there && e->age > 200) { e->on = false; m->echo_wait = 60; }
    }
    MerEcho *way = m->echo[MER_PARTS];
    if (way->on && way->there) {                            /* there: it takes the old one's place */
        m->echo[MER_PARTS] = m->echo[way->part];
        m->echo[way->part] = way;
        way = m->echo[MER_PARTS];
        way->on = false;
    }
    if (m->echo_wait > 0) { m->echo_wait--; return; }
    if (way->on || m->settle < 30 || m->steady < 8) return;
    int best = -1;
    for (int i = 0; i < MER_PARTS; i++) {
        if (m->echo[i]->on && m->echo[i]->age < ECHO_LIFE) continue;
        if (best < 0 || !m->echo[i]->on) best = i;
    }
    if (best >= 0 && !echo_copy(m, way, best)) m->echo_wait = 600;
}

/* the echo that shows the table's line y, the furthest from the edges of its view */
static const MerEcho *echo_of(const Mermaid *m, int y)
{
    const MerEcho *best = NULL;
    int far = -1;
    for (int i = 0; i < MER_PARTS; i++) {
        const MerEcho *e = m->echo[i];
        int l = y - PART_Y[i], d = l < MER_VIEW_H - 1 - l ? l : MER_VIEW_H - 1 - l;
        if (e && e->on && e->there && d > far) { far = d; best = e; }
    }
    return best;
}

/* Whether all these rows are moving now, not kept from before */
bool mer_alive(const Mermaid *m, int y0, int y1)
{
    if (!m->table || y0 < 0 || y1 > MER_TABLE_H) return false;
    for (int y = y0; y < y1; y++) if (!echo_of(m, y)) return false;
    return true;
}

/* Another table: what was recorded of the last one is of no use */
static void forget(Mermaid *m)
{
    memset(m->known, 0, sizeof m->known);
    m->nobj = 0;
    m->light = 0;
    if (memcmp(m->g->rom + MER_CAMERA, "\x7A\xFE\xE0", 3) == 0) m->swept = false;
}

/* A saved game loaded */
void mer_reset(Mermaid *m)
{
    m->table = false;
    m->miss = 0;
    m->settle = 0;
    m->steady = 0;
    m->last_x = m->last_y = -1000;
    echoes_off(m);
    forget(m);
}

/* the table's screen: the status bar in the window at line 136, the screen and the window on */
static bool on_table(const GBC *g)
{
    const uint8_t *io = g->s.io;
    return (io[0x40] & 0xA0) == 0xA0 && io[0x4A] == MER_VIEW_H && io[0x4B] == 7;
}

/* a line of the background as the screen drew it, without the sprites or the window */
static void bg_line(GBC *g, int ly, uint32_t *out)
{
    uint8_t lcdc = g->s.io[0x40];
    g->s.io[0x40] = (uint8_t)(lcdc & ~0x02);
    gbc_render_band_line(g, g->s.cpu_page, ly, out, 160, GBC_BAND_NO_WINDOW, 0);
    g->s.io[0x40] = lcdc;
}

/* the moving things in the view but the balls, with those kept of the rest of the table; the look of a ball */
static void keep_objects(Mermaid *m, int sx, int sy)
{
    const GBC *g = m->g;
    const uint8_t *oam = g->s.page[g->s.cpu_page].oam;
    if (!(g->s.io[0x40] & 0x02)) return;
    int n = 0;
    for (int i = 0; i < m->nobj; i++) {
        const MerObj *b = &m->obj[i];
        int cx = b->x + 4 + MER_X0 - sx, cy = b->y + 8 - sy;
        bool gone = cx >= 0 && cx < 160 && cy >= 0 && cy < MER_VIEW_H;       /* in view: as it is now */
        for (int j = 0; j < 40 && !gone; j++) {         /* cut by the view's edge, and there now */
            const uint8_t *o = &oam[j * 4];
            gone = o[0] && o[0] < 160 && abs(o[1] - 8 + sx - MER_X0 - b->x) < 8 && abs(o[0] - 16 + sy - b->y) < 16;
        }
        if (!gone) m->obj[n++] = *b;
    }
    m->nobj = n;
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &oam[i * 4];
        if (!o[0] || o[0] >= 16 + MER_VIEW_H || !o[1] || o[1] >= 168) continue;
        uint32_t px[16][8];
        sprite_pixels(g, o, px);
        if (is_ball(o)) {                               /* two sprites side by side */
            const uint8_t *q = o + 4;
            if (i == 39 || !is_ball(q) || q[0] != o[0] || q[1] != o[1] + 8) continue;
            uint32_t p2[16][8];
            sprite_pixels(g, q, p2);
            for (int r = 0; r < 16; r++) { memcpy(m->ball[r], px[r], sizeof px[r]); memcpy(m->ball[r] + 8, p2[r], sizeof p2[r]); }
            m->ball_seen = true;
            i++;
        } else if (m->nobj < MER_MAX_OBJ) {
            MerObj *b = &m->obj[m->nobj++];
            b->x = (int16_t)(o[1] - 8 + sx - MER_X0);
            b->y = (int16_t)(o[0] - 16 + sy);
            memcpy(b->px, px, sizeof px);
        }
    }
}

/* the moving things over the pixels that are nobody's (m->still) */
static void draw_still(const Mermaid *m, uint32_t *dst, int stride)
{
    for (int i = m->nobj - 1; i >= 0; i--)
        for (int r = 0; r < 16; r++)
            for (int c = 0; c < 8; c++) {
                int x = m->obj[i].x + c, y = m->obj[i].y + r;
                if (x >= 0 && x < MER_W && y >= 0 && y < MER_TABLE_H && m->still[y][x] == 1 && m->obj[i].px[r][c] != MER_NONE) dst[(size_t)y * stride + x] = m->obj[i].px[r][c];
            }
    for (int i = 0; i < 2 && m->ball_seen; i++) {
        const uint8_t *w = m->was[i];
        if (!(w[0] & 0x80) || (w[0] == 0x80 && m->rest[i] > 2)) continue;    /* at rest: held in a hole, not seen ($81: on the plunger) */
        int bx = ball_x(w) - BALL_AT - MER_X0, by = ball_y(w) - BALL_AT;
        for (int r = 0; r < 16; r++)
            for (int c = 0; c < 16; c++) {
                int x = bx + c, y = by + r;
                if (x >= 0 && x < MER_W && y >= 0 && y < MER_TABLE_H && m->still[y][x] && m->ball[r][c] != MER_NONE) dst[(size_t)y * stride + x] = m->ball[r][c];
            }
    }
}

static void sweep(Mermaid *m);

/* After each frame of the console: its table, then the balls and the echoes */
void mer_frame(Mermaid *m)
{
    crew_finish(&m->crew);
    frame(m);
    for (int i = 0; i < 2; i++) {
        memcpy(m->was[i], m->at[i], sizeof m->at[i]);
        ball_read(m->g, i, m->at[i]);
        if (memcmp(m->at[i] + 1, m->was[i] + 1, 4) != 0) m->rest[i] = 0; else if (m->rest[i] < 255) m->rest[i]++;
    }
    echoes_run(m);
}

/* What the console shows goes in the table's record, at its place */
static void frame(Mermaid *m)
{
    GBC *g = m->g;
    if (!(g->s.io[0x40] & 0x80)) return;                 /* the screen off: nothing shown */
    bool t = on_table(g);
    if (!t) {
        if (++m->miss >= 3) { m->table = false; m->settle = 0; }
        return;
    }
    if (!m->table && m->miss >= 30) forget(m);   /* back after another screen: maybe the other table */
    m->miss = 0;
    m->table = true;
    m->settle++;
    int sx = g->s.io[0x43], sy = g->s.io[0x42];
    int dx = sx - m->last_x, dy = sy - m->last_y;
    if (m->last_y > -1000 && (dy > 64 || dy < -64 || dx > 32 || dx < -32)) {   /* a jump: another place, another table */
        forget(m);
        m->settle = 1;
    }
    /* the rows at the edge the view moves towards are written a little after it shows them: not taken for a moment (3.1: a
     * strip of old tiles stayed across the table) */
    if (m->last_y > -1000 && dy < 0) m->up = 5; else if (m->up) m->up--;
    if (m->last_y > -1000 && dy > 0) m->down = 5; else if (m->down) m->down--;
    m->steady = (dx <= 16 && dx >= -16 && dy <= 16 && dy >= -16) ? m->steady + 1 : 0;
    m->last_x = sx;
    m->last_y = sy;
    if (m->settle < 8 || m->steady < 2 || m->hold) return;          /* the screen just came, or flies past: not taken */
    keep_objects(m, sx, sy);
    uint32_t line[160];
    for (int ly = 0; ly < MER_VIEW_H; ly++) {
        int wy = sy + ly;
        if (wy < 0 || wy >= MER_TABLE_H) continue;
        if ((m->up && ly < 20) || (m->down && ly >= MER_VIEW_H - 20)) continue;
        if (ly < (m->down ? 10 : 2) && sy > 0) continue;                  /* its tiles may have been written over since it was shown (3.1) */
        bg_line(g, ly, line);
        const uint32_t *fb = g->fb[ly];
        int diff = 0;
        for (int x = 0; x < 160; x++) diff += (fb[x] & 0xFFFFFF) != (line[x] & 0xFFFFFF);
        bool raster = diff > 96;                         /* not the background redrawn: an effect of the scroll in the line */
        int at = sx - MER_X0, x0 = at < 0 ? -at : 0, x1 = at + 160 > MER_W ? MER_W - at : 160, n = x1 - x0;      /* (4.3: a row at once) */
        if (n <= 0) continue;
        uint32_t *bg = &m->bg[wy][at + x0], *spr = &m->spr[wy][at + x0];
        memcpy(bg, (raster && !m->no_spr ? fb : line) + x0, (size_t)n * sizeof *bg);
        if (m->no_spr || raster) for (int i = 0; i < n; i++) spr[i] = MER_NONE;
        else for (int i = 0; i < n; i++) spr[i] = ((fb[x0 + i] ^ line[x0 + i]) & 0xFFFFFF) != 0 ? fb[x0 + i] : MER_NONE;
        memset(&m->known[wy][at + x0], 1, (size_t)n);
    }
    const uint8_t *oam = g->s.page[g->s.cpu_page].oam;      /* not the balls (draw_still) */
    for (int i = 0; i < 40; i++) {
        const uint8_t *o = &oam[i * 4];
        if (!o[0] || o[0] >= 16 + MER_VIEW_H || !is_ball(o)) continue;
        uint32_t px[16][8];
        sprite_pixels(g, o, px);
        for (int r = 0; r < 16; r++)
            for (int c = 0; c < 8; c++) {
                int wy = sy + o[0] - 16 + r, wx = sx + o[1] - 8 + c - MER_X0;
                if (px[r][c] != MER_NONE && wy >= 0 && wy < MER_TABLE_H && wx >= 0 && wx < MER_W) m->spr[wy][wx] = MER_NONE;
            }
    }
    if (!m->swept && !m->forced && m->settle >= 20 && m->steady >= 12) sweep(m);
}

/* 3.1: the table's parts not seen yet, fetched: the machine saved, the camera moved up the whole table (the game draws the
 * rows it comes to), the machine and its picture put back: the next frame is the game's again. Once each time the table
 * comes (about 130 frames, a moment); the objects too, unless the ball is in
 * play (it would be left drawn where the sweep passed it). */
static void sweep(Mermaid *m)
{
    GBC *g = m->g;
    m->swept = true;
    bool all = true;
    for (int y = 0; y < MER_TABLE_H && all; y += 8) all = m->known[y][0] && m->known[y][MER_W - 1];
    if (all) return;
    size_t n = gbc_state_size();
    uint8_t *st = (uint8_t *)malloc(n);
    uint32_t *fb = (uint32_t *)malloc(sizeof g->fb);
    int settle = m->settle, steady = m->steady, lx = m->last_x, ly = m->last_y;
    if (st && fb) {
        gbc_state_save(g, st);
        memcpy(fb, g->fb, sizeof g->fb);
        uint8_t keys = g->s.buttons;
        gbc_set_buttons(g, 0);
        m->no_spr = steady < 60;
        m->forced = true;
        m->force_x = lx;
        m->force_y = ly;
        int16_t snd[1024];
        /* three heights that show it all, each at the camera's far left, then its far right: recorded once the scroll has
         * stood there a few frames (the rows come a little after it) */
        static const uint8_t STOP[6][2] = { { 23, 176 }, { 8, 176 }, { 8, 88 }, { 23, 88 }, { 23, 0 }, { 8, 0 } };
        for (int i = 0, still = 0, k = 0; i < 6 && k < 400; k++) {
            int tx = STOP[i][0], ty = STOP[i][1];
            m->force_x += m->force_x < tx ? 1 : m->force_x > tx ? -1 : 0;
            if (m->force_y < ty) m->force_y = m->force_y + 4 > ty ? ty : m->force_y + 4;
            else if (m->force_y > ty) m->force_y = m->force_y - 4 < ty ? ty : m->force_y - 4;
            gbc_run_frame(g);
            while (gbc_audio_read(g, snd, 512) > 0) {}
            still = g->s.io[0x43] == tx && g->s.io[0x42] == ty ? still + 1 : 0;
            m->hold = still < 6;
            frame(m);
            if (!m->table) break;                        /* the ball lost meanwhile: what was seen is kept */
            if (still >= 6) { i++; still = 0; }
        }
        m->hold = false;
        m->forced = m->no_spr = false;
        gbc_state_load(g, st, n);
        gbc_set_buttons(g, keys);
        memcpy(g->fb, fb, sizeof g->fb);
        m->swept = true;
        m->table = true;
        m->miss = 0;
        m->settle = settle;
        m->steady = steady;
        m->last_x = lx;
        m->last_y = ly;
    }
    free(st);
    free(fb);
}

/* The picture: the record, then what is alive now, then the balls */
void mer_compose(Mermaid *m, uint32_t *dst, int stride, int *w, int *h)
{
    GBC *g = m->g;
    if (!m->table) {                                      /* the game's own screen */
        *w = g->s.fw ? g->s.fw : 160;
        *h = g->s.fh ? g->s.fh : 144;
        for (int y = 0; y < *h; y++) memcpy(&dst[(size_t)y * stride], g->fb[y], (size_t)*w * sizeof(uint32_t));
        return;
    }
    int sx = g->s.io[0x43], sy = g->s.io[0x42];
    for (int y = 0; y < MER_TABLE_H; y++) {
        uint32_t *o = &dst[(size_t)y * stride];
        int ly = y - sy;
        bool live_row = ly >= 0 && ly < MER_VIEW_H;
        const MerEcho *e = live_row ? NULL : echo_of(m, y);
        int ex = e ? e->g->s.io[0x43] - MER_X0 : 0;     /* the columns it sees */
        const uint32_t *bg = m->bg[y];
        const uint8_t *known = m->known[y];
        uint8_t *still = m->still[y];
        int x0 = live_row ? sx - MER_X0 : ex, x1 = x0 + 160;          /* the columns of the screen, or of the echo (4.3: a stretch at a time) */
        if (x0 < 0) x0 = 0;
        if (x0 > MER_W) x0 = MER_W;
        if (x1 > MER_W) x1 = MER_W;
        if (!live_row && !e) x0 = x1 = MER_W;
        if (x1 < x0) x1 = x0;
        const size_t wide = x1 > x0 ? (size_t)(x1 - x0) : 0;
        for (int side = 0; side < 2; side++)
            for (int x = side ? x1 : 0; x < (side ? MER_W : x0); x++) {
                o[x] = known[x] ? bg[x] : e && e->m.known[y][x] ? e->m.bg[y][x] : 0;
                still[x] = 1;
            }
        if (live_row) {                                                /* the screen, as it is */
            memcpy(o + x0, &g->fb[ly][x0 + MER_X0 - sx], wide * sizeof *o);
            memset(still + x0, 0, wide);
        } else if (e) {
            const uint32_t *es = e->m.spr[y], *eb = e->m.bg[y];
            const uint8_t *ek = e->m.known[y];
            bool all = true;
            for (int x = x0; x < x1; x++) o[x] = es[x] != MER_NONE ? es[x] : eb[x];
            for (int x = x0; x < x1; x++) all &= ek[x] != 0;
            memset(still + x0, 2, wide);
            for (int x = x0; x < x1 && !all; x++) if (!ek[x]) { o[x] = known[x] ? bg[x] : 0; still[x] = 1; }
        }
    }
    draw_still(m, dst, stride);
    /* what is only remembered has its colours of then: in a fade it goes dark with the rest */
    int light = 1;
    for (int i = 0; i < 32; i++) { uint32_t c = g->palc_rgb[g->s.cpu_page][0][i]; light += (int)((c >> 16 & 255) + (c >> 8 & 255) + (c & 255)); }
    if (light * 10 > m->light * 9) m->light = light;
    else {
        uint32_t k = (uint32_t)(light * 256 / m->light);
        for (int y = 0; y < MER_TABLE_H; y++)
            for (int x = 0; x < MER_W; x++) {
                uint32_t *c = &dst[(size_t)y * stride + x];
                if (m->still[y][x] == 1) *c = (((*c & 0xFF00FF) * k >> 8) & 0xFF00FF) | (((*c & 0xFF00) * k >> 8) & 0xFF00);
            }
    }
    int x0 = (MER_W - 160) / 2;                          /* the status bar, under the table */
    for (int y = 0; y < MER_HUD_H; y++) {
        uint32_t *o = &dst[(size_t)(MER_TABLE_H + y) * stride];
        for (int x = 0; x < MER_W; x++) o[x] = 0;
        memcpy(o + x0, g->fb[MER_VIEW_H + y], 160 * sizeof(uint32_t));
    }
    *w = MER_W;
    *h = MER_H;
}

/* The part of the table the console itself shows */
bool mer_live_rect(const Mermaid *m, int *x0, int *y0, int *x1, int *y1)
{
    if (!m->table) return false;
    *x0 = m->g->s.io[0x43] - MER_X0;
    *x1 = *x0 + 160;
    *y0 = m->g->s.io[0x42];
    *y1 = *y0 + MER_VIEW_H;
    return true;
}

/* The row the view follows: the middle of what the console itself shows */
int mer_focus_y(const Mermaid *m)
{
    if (!m->table) return -1;
    int y = m->g->s.io[0x42] + MER_VIEW_H / 2;
    return y < MER_TABLE_H ? y : MER_TABLE_H - 1;
}
