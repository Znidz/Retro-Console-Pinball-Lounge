/* The Little Mermaid II: Pinball Frenzy, its whole table (mermaid.h). */
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "mermaid.h"

bool mer_is_rom(const uint8_t *rom, size_t size)
{
    return size >= 0x150 && !memcmp(rom + 0x134, "PNBALFRENZY", 11);
}

/* The game's camera (00:1A32: DE the x, HL the y it wants, in tiles and 256ths of one): it sets the scroll, a row of tiles
 * a frame at most, and draws the rows it comes to. During the sweep, where the sweep wants it. */
#define MER_CAMERA 0x1A32
static bool camera_hook(GBC *g, void *user)
{
    Mermaid *m = (Mermaid *)user;
    if (m->forced) {
        g->s.d = (uint8_t)(m->force_x >> 3); g->s.e = (uint8_t)((m->force_x & 7) << 5);
        g->s.h = (uint8_t)(m->force_y >> 3); g->s.l = (uint8_t)((m->force_y & 7) << 5);
    }
    return false;                                        /* the game's routine runs */
}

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
} MerEcho;
static const uint8_t PART_Y[MER_PARTS] = { 0, 88, 176 };

static void echoes_off(Mermaid *m)
{
    for (int i = 0; i <= MER_PARTS; i++) if (m->echo[i]) m->echo[i]->on = false;
}

void mer_free(Mermaid *m)
{
    for (int i = 0; i <= MER_PARTS; i++) {
        if (m->echo[i]) free(m->echo[i]->g);
        free(m->echo[i]);
        m->echo[i] = NULL;
    }
}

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

static void echoes_run(Mermaid *m)
{
    if (!m->table || m->forced) { if (!m->table) echoes_off(m); return; }
    if (memcmp(m->g->rom + MER_CAMERA, "\x7A\xFE\xE0", 3) != 0) return;             /* another version: its camera is not known */
    for (int i = 0; i <= MER_PARTS; i++) {
        if (!m->echo[i] && (m->settle < 30 || !(m->echo[i] = (MerEcho *)calloc(1, sizeof(MerEcho))))) return;
        MerEcho *e = m->echo[i];
        if (!e->on) continue;
        int tx = 16, ty = PART_Y[e->part];                  /* its camera goes to its place, 6 lines a frame at most */
        e->m.force_x += e->m.force_x < tx ? 1 : e->m.force_x > tx ? -1 : 0;
        e->m.force_y += ty - e->m.force_y > 6 ? 6 : ty - e->m.force_y < -6 ? -6 : ty - e->m.force_y;
        gbc_set_buttons(e->g, m->g->s.buttons);
        gbc_run_frame(e->g);
        e->g->s.apu.ring_r = e->g->s.apu.ring_w;            /* its sound: not heard */
        bool at = e->g->s.io[0x42] == ty;
        e->m.hold = !at;
        frame(&e->m);
        e->age++;
        if (!e->m.table || e->age > 4 * ECHO_LIFE) { e->on = false; continue; }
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

bool mer_alive(const Mermaid *m, int y0, int y1)
{
    if (!m->table || y0 < 0 || y1 > MER_TABLE_H) return false;
    for (int y = y0; y < y1; y++) if (!echo_of(m, y)) return false;
    return true;
}

static void forget(Mermaid *m)
{
    memset(m->known, 0, sizeof m->known);
    if (memcmp(m->g->rom + MER_CAMERA, "\x7A\xFE\xE0", 3) == 0) m->swept = false;
}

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

static void sweep(Mermaid *m);

void mer_frame(Mermaid *m)
{
    frame(m);
    echoes_run(m);
}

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
        for (int x = 0; x < 160; x++) {
            int wx = sx + x - MER_X0;
            if (wx < 0 || wx >= MER_W) continue;
            if (m->no_spr) { m->bg[wy][wx] = line[x]; m->spr[wy][wx] = MER_NONE; }
            else if (raster) { m->bg[wy][wx] = fb[x]; m->spr[wy][wx] = MER_NONE; }
            else {
                m->bg[wy][wx] = line[x];
                m->spr[wy][wx] = (fb[x] & 0xFFFFFF) != (line[x] & 0xFFFFFF) ? fb[x] : MER_NONE;
            }
            m->known[wy][wx] = 1;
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
        for (int x = 0; x < MER_W; x++) {
            int lx = x + MER_X0 - sx;
            if (live_row && lx >= 0 && lx < 160) o[x] = g->fb[ly][lx];        /* the screen, as it is */
            else if (e && e->m.known[y][x]) o[x] = e->m.spr[y][x] != MER_NONE ? e->m.spr[y][x] : e->m.bg[y][x];
            else if (!m->known[y][x]) o[x] = 0;
            else o[x] = m->spr[y][x] != MER_NONE ? m->spr[y][x] : m->bg[y][x];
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

bool mer_live_rect(const Mermaid *m, int *x0, int *y0, int *x1, int *y1)
{
    if (!m->table) return false;
    *x0 = m->g->s.io[0x43] - MER_X0;
    *x1 = *x0 + 160;
    *y0 = m->g->s.io[0x42];
    *y1 = *y0 + MER_VIEW_H;
    return true;
}

int mer_focus_y(const Mermaid *m)
{
    if (!m->table) return -1;
    int y = m->g->s.io[0x42] + MER_VIEW_H / 2;
    return y < MER_TABLE_H ? y : MER_TABLE_H - 1;
}
