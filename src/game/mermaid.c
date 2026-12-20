/* The Little Mermaid II: Pinball Frenzy, its whole table (mermaid.h). */
#include <string.h>
#include "mermaid.h"

bool mer_is_rom(const uint8_t *rom, size_t size)
{
    return size >= 0x150 && !memcmp(rom + 0x134, "PNBALFRENZY", 11);
}

void mer_init(Mermaid *m, GBC *g)
{
    memset(m, 0, sizeof *m);
    m->g = g;
    m->last_x = m->last_y = -1000;
}

void mer_reset(Mermaid *m)
{
    m->table = false;
    m->miss = 0;
    m->settle = 0;
    m->steady = 0;
    m->last_x = m->last_y = -1000;
    memset(m->known, 0, sizeof m->known);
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

void mer_frame(Mermaid *m)
{
    GBC *g = m->g;
    if (!(g->s.io[0x40] & 0x80)) return;                 /* the screen off: nothing shown */
    bool t = on_table(g);
    if (!t) {
        if (++m->miss >= 3) { m->table = false; m->settle = 0; }
        return;
    }
    if (!m->table && m->miss >= 30) memset(m->known, 0, sizeof m->known);   /* back after another screen: maybe the other table */
    m->miss = 0;
    m->table = true;
    m->settle++;
    int sx = g->s.io[0x43], sy = g->s.io[0x42];
    int dx = sx - m->last_x, dy = sy - m->last_y;
    if (m->last_y > -1000 && (dy > 64 || dy < -64 || dx > 32 || dx < -32)) {   /* a jump: another place, another table */
        memset(m->known, 0, sizeof m->known);
        m->settle = 1;
    }
    m->steady = (dx <= 16 && dx >= -16 && dy <= 16 && dy >= -16) ? m->steady + 1 : 0;
    m->last_x = sx;
    m->last_y = sy;
    if (m->settle < 8 || m->steady < 2) return;          /* the screen just came, or flies past: not taken */
    uint32_t line[160];
    for (int ly = 0; ly < MER_VIEW_H; ly++) {
        int wy = sy + ly;
        if (wy < 0 || wy >= MER_TABLE_H) continue;
        bg_line(g, ly, line);
        const uint32_t *fb = g->fb[ly];
        int diff = 0;
        for (int x = 0; x < 160; x++) diff += (fb[x] & 0xFFFFFF) != (line[x] & 0xFFFFFF);
        bool raster = diff > 96;                         /* not the background redrawn: an effect of the scroll in the line */
        for (int x = 0; x < 160; x++) {
            int wx = sx + x - MER_X0;
            if (wx < 0 || wx >= MER_W) continue;
            if (raster) { m->bg[wy][wx] = fb[x]; m->spr[wy][wx] = MER_NONE; }
            else {
                m->bg[wy][wx] = line[x];
                m->spr[wy][wx] = (fb[x] & 0xFFFFFF) != (line[x] & 0xFFFFFF) ? fb[x] : MER_NONE;
            }
            m->known[wy][wx] = 1;
        }
    }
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
        for (int x = 0; x < MER_W; x++) {
            int lx = x + MER_X0 - sx;
            if (live_row && lx >= 0 && lx < 160) o[x] = g->fb[ly][lx];        /* the screen, as it is */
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
