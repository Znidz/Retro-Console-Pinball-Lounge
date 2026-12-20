/*
 * mdtall.c - a Mega Drive pinball table on one tall picture. See mdtall.h.
 *
 * The video chip's picture, as it makes it (shadow/highlight and the interlaced modes aside, none used on a
 * table): plane B, plane A and the sprites, each pixel taken from the first layer that has one in the order
 * sprites (high priority), A (high), B (high), sprites (low), A (low), B (low), else the backdrop colour.
 * Drawn here layer by layer, the lowest first.
 */
#include "mdtall.h"
#include "md.h"
#include <stdlib.h>
#include <string.h>

/* a game: where its table is on the screen and in the planes */
struct MdtProfile {
    int id;
    const char *name;               /* the ROM header's name */
    /* the table's layout, as the game sets the video chip: these registers have these values */
    uint8_t sig_reg[6], sig_val[6];
    int nsig;
    uint32_t ram_addr;              /* and this byte of RAM has this value (0: no such test) */
    uint8_t ram_val;
    int settle;                     /* frames on the table before its lines and sprites are recorded (its first frames
                                       can still show the screen before) */
    bool plane_a, plane_b;          /* the planes the table is drawn in (the others: fixed displays) */
    int vs_plane;                   /* the plane whose vertical scroll is the camera: 0 A, 1 B */
    bool streamed;                  /* drawn into a 256-line plane as the camera moves (a map is kept) */
    int top_rows_reg;               /* the window's register 18 gives the fixed rows at the top: 1, else 0 */
    int rec_top;                    /* else the screen's first line of table */
    int hud_h;                      /* fixed rows at the top of the screen, put above the table */
    bool hud_from_a;                /* those rows: plane A alone (its display over the table), else the screen's */
    int tx0, tx1;                   /* the table's columns on the screen; the others: a fixed panel */
    int wy0, wy1;                   /* the table's lines, in the plane's unwrapped lines (camera + screen line) */
    /* games with tables of other sizes: this byte of RAM names the table, these are its lines (else wy0, wy1) */
    uint32_t var_addr;
    struct { uint8_t val; int wy0, wy1; } var[3];
    int nvar;
    /* 3.0: a streamed table whose camera these words of RAM set (0: none): the parts never seen are fetched at once (mdt_frame:
     * the camera moved over the whole table and the machine put back as it was), as the ball waits (the camera still) */
    uint32_t sweep_ram[2];
};

static const MdtProfile PROFILES[] = {
    /* Psycho Pinball: planes A and B both scrolled, 64 x 32 cells; the dot-matrix score is the window, the
     * top 48 lines in a game, 24 in the demo (it slides in as the table starts: register 18 says how many).
     * Camera -24 to 560 (the top 24 lines: when the ball goes up there; Wild West and Trick or Treat -24 to 544). Its menus have the window and the sprites elsewhere (registers 3 and 5). */
    { MDT_PSYCHO, "PSYCHO PINBALL", { 2, 3, 4, 5, 12, 16 }, { 0x30, 0x34, 0x07, 0x6E, 0x81, 0x01 }, 6, 0, 0, 0,
      true, true, 0, true, 1, 48, 48, false, 0, 320, 24, 784,
      /* $FF0509 the table: 0 Wild West, 1 The Abyss, 2 Psycho, 3 Trick or Treat. The Abyss is taller: camera 96-896 */
      0xFF0509, { { 1, 144, 1120 } }, 1,
      /* no sweep: each game opens by scrolling over its whole table (all four), and its camera word ($FFE180) moves the
       * scroll alone, the rows not drawn */
      { 0, 0 } },
    /* Devil Crash MD: the table is plane B and A, 32 x 128 cells (1024 lines: the whole table is always there),
     * the score bar the window's top 24 lines, the panel the window's columns 256-319. */
    { MDT_DEVIL, "DEVIL CRASH MD", { 16, 17, 18 }, { 0x30, 0x90, 0x03 }, 3, 0, 0, 0,
      true, true, 0, false, 0, 24, 24, false, 0, 256, 24, 696 },
    /* Dragon's Revenge: the table is plane B, 64 x 32 cells, streamed; plane A (not scrolled) holds the
     * balls and score over the top of the table (shown above it here). Camera 0-464. The game keeps the same layout on its title and high scores: $FF1A79 is $55 on the
     * table (a game or the demo). */
    { MDT_DRAGON, "DRAGON'S REVENGE", { 2, 4, 16 }, { 0x30, 0x07, 0x01 }, 3, 0xFF1A79, 0x55, 30,
      false, true, 1, true, 0, 0, 24, true, 0, 320, 0, 688,
      /* $FFE608 and $FFE5C8: the camera (put in the scroll at the next frame); the game draws the rows it comes to */
      0, { { 0, 0, 0 } }, 0, { 0xFFE608, 0xFFE5C8 } },
};

const MdtProfile *mdt_profile(const uint8_t *rom, size_t size)
{
    char name[64];
    md_rom_name(rom, size, name, sizeof name);
    for (size_t i = 0; i < sizeof PROFILES / sizeof PROFILES[0]; i++)
        if (strcmp(name, PROFILES[i].name) == 0 && PROFILES[i].wy1 > PROFILES[i].wy0) return &PROFILES[i];
    return NULL;
}

int mdt_id(const MdtProfile *p) { return p ? p->id : MDT_NONE; }

/* ---- the video chip ---------------------------------------------------------------------------------- */

static int plane_cells(int code) { return code == 0 ? 32 : code == 1 ? 64 : code == 3 ? 128 : 32; }

typedef struct {
    int pw, ph;                     /* plane size, cells */
    uint32_t base_a, base_b, sat, hscroll;
    uint32_t pal[64];
    uint32_t backdrop;
    int hs_a, hs_b;                 /* horizontal scroll of the first line */
    int vs_a, vs_b;
    bool h40;
} Vdp;

static void vdp_read(Vdp *v)
{
    uint8_t r16 = md_vdp_reg(16);
    v->pw = plane_cells(r16 & 3);
    v->ph = plane_cells((r16 >> 4) & 3);
    if (v->pw * v->ph > 4096) v->ph = 4096 / v->pw;   /* the chip's limit: 8 KB of names */
    v->h40 = (md_vdp_reg(12) & 0x81) != 0;
    v->base_a = (uint32_t)(md_vdp_reg(2) & 0x38) << 10;
    v->base_b = (uint32_t)(md_vdp_reg(4) & 0x07) << 13;
    v->sat = (uint32_t)(md_vdp_reg(5) & (v->h40 ? 0x7E : 0x7F)) << 9;
    v->hscroll = (uint32_t)(md_vdp_reg(13) & 0x3F) << 10;
    for (int i = 0; i < 64; i++) v->pal[i] = md_cram_rgb(i);
    v->backdrop = v->pal[md_vdp_reg(7) & 0x3F];
    v->hs_a = (int16_t)(md_vram16(v->hscroll) << 6) >> 6;
    v->hs_b = (int16_t)(md_vram16(v->hscroll + 2) << 6) >> 6;
    v->vs_a = (int16_t)(md_vsram16(0) << 5) >> 5;          /* 11 bits, signed: a camera a little above the top */
    v->vs_b = (int16_t)(md_vsram16(1) << 5) >> 5;
}

/* one line (0-7) of a pattern: 8 pixels, colour indexes 0-15 */
static inline void pattern_row(uint32_t tile, int row, bool hf, uint8_t out[8])
{
    uint32_t a = (tile & 0x7FF) * 32 + (uint32_t)row * 4;
    for (int k = 0; k < 4; k++) {
        uint8_t b = md_vram8(a + (uint32_t)k);
        if (hf) { out[7 - 2 * k] = b >> 4; out[6 - 2 * k] = b & 15; }
        else    { out[2 * k] = b >> 4; out[2 * k + 1] = b & 15; }
    }
}

/* a cell's 8 x 8 pixels at (x, y) of the picture, clipped to [y0, y1) and [x0, x1); colour 0 is clear */
static void draw_cell(MdTall *t, const Vdp *v, uint16_t name, int x, int y, int x0, int x1, int y0, int y1)
{
    if (x + 8 <= x0 || x >= x1 || y + 8 <= y0 || y >= y1) return;
    bool vf = (name & 0x1000) != 0, hf = (name & 0x0800) != 0;
    const uint32_t *pal = v->pal + ((name >> 13) & 3) * 16;
    uint8_t px[8];
    for (int r = 0; r < 8; r++) {
        int py = y + r;
        if (py < y0 || py >= y1) continue;
        pattern_row(name, vf ? 7 - r : r, hf, px);
        uint32_t *o = t->pic + (size_t)py * t->w;
        for (int c = 0; c < 8; c++) {
            int qx = x + c;
            if (px[c] && qx >= x0 && qx < x1) o[qx] = pal[px[c]];
        }
    }
}

/* ---- the table ---------------------------------------------------------------------------------------- */

/* streamed tables: per line of the table, per column of the screen, each plane's pixel as the screen last
 * showed it (bit 7: high priority, bits 0-5: colour; colour 0 of its palette: clear) */
static int cache_lines(const MdTall *t) { return t->wy1 - t->wy0; }

/* the most lines any of the game's tables has: the size of the maps */
static int max_lines(const MdtProfile *p)
{
    int n = p->wy1 - p->wy0;
    for (int i = 0; i < p->nvar; i++) if (p->var[i].wy1 - p->var[i].wy0 > n) n = p->var[i].wy1 - p->var[i].wy0;
    return n;
}

/* a table starts: its lines */
static void pick_lines(MdTall *t)
{
    const MdtProfile *p = t->p;
    t->wy0 = p->wy0;
    t->wy1 = p->wy1;
    if (!p->var_addr) return;
    uint8_t b = md_ram8(p->var_addr);
    for (int i = 0; i < p->nvar; i++)
        if (p->var[i].val == b) { t->wy0 = p->var[i].wy0; t->wy1 = p->var[i].wy1; }
}

static int table_top(const MdtProfile *p);

/* a table starts: its map (the table named by the game's byte, if it has one) */
static void pick_map(MdTall *t)
{
    if (!t->slot_a[0]) return;
    int k = t->p->var_addr ? md_ram8(t->p->var_addr) % MDT_SLOTS : 0;
    t->slot = k;
    t->map_a = t->slot_a[k];
    t->map_b = t->slot_b[k];
    t->known = t->slot_known[k];
    memset(t->fresh, 0, (size_t)max_lines(t->p));
}

/* the camera jumped from `cam`: what it showed there was another picture (Dragon's Revenge: before a game, the bottom of
 * the table at the top); those lines as they were before the camera came (bak_*, kept as a line is first recorded after
 * a jump) */
static void undo_fresh(MdTall *t, int cam)
{
    if (!t->fresh) return;
    int n = max_lines(t->p);
    for (int s = table_top(t->p); s < 224; s++) {
        int l = cam + s - t->wy0;
        if (l < 0 || l >= n || !t->fresh[l]) continue;
        memcpy(t->map_a + (size_t)l * 320, t->bak_a + (size_t)l * 320, 320);
        memcpy(t->map_b + (size_t)l * 320, t->bak_b + (size_t)l * 320, 320);
        t->known[l] = t->bak_known[l];
    }
    memset(t->fresh, 0, (size_t)n);
}

/* the maps: "MDTM", the lines of a map, then each map: its lines known, then its pixels (A then B) over the lines known, in
 * runs (a count 1-255, a byte) */
static size_t rle(const uint8_t *s, size_t n, uint8_t *o)
{
    size_t k = 0;
    for (size_t i = 0; i < n;) {
        size_t j = i + 1;
        while (j < n && j - i < 255 && s[j] == s[i]) j++;
        if (o) { o[k] = (uint8_t)(j - i); o[k + 1] = s[i]; }
        k += 2;
        i = j;
    }
    return k;
}

uint8_t *mdt_memo_save(MdTall *t, size_t *size, bool always)
{
    if (!t->p || !t->slot_a[0] || (!always && !t->memo_changed)) return NULL;
    int lines = max_lines(t->p);
    size_t cap = 8;
    for (int i = 0; i < MDT_SLOTS; i++) {
        cap += (size_t)lines;
        for (int l = 0; l < lines; l++)
            if (t->slot_known[i][l]) cap += rle(t->slot_a[i] + (size_t)l * 320, 320, NULL) + rle(t->slot_b[i] + (size_t)l * 320, 320, NULL);
    }
    uint8_t *o = (uint8_t *)malloc(cap);
    if (!o) return NULL;
    memcpy(o, "MDTM", 4);
    o[4] = (uint8_t)(lines >> 8); o[5] = (uint8_t)lines; o[6] = MDT_SLOTS; o[7] = 1;
    size_t k = 8;
    for (int i = 0; i < MDT_SLOTS; i++) {
        memcpy(o + k, t->slot_known[i], (size_t)lines);
        k += (size_t)lines;
        for (int l = 0; l < lines; l++)
            if (t->slot_known[i][l]) {
                k += rle(t->slot_a[i] + (size_t)l * 320, 320, o + k);
                k += rle(t->slot_b[i] + (size_t)l * 320, 320, o + k);
            }
    }
    t->memo_changed = false;
    *size = k;
    return o;
}

static bool unrle(const uint8_t *d, size_t size, size_t *k, uint8_t *o, size_t n)
{
    size_t j = 0;
    while (j < n) {
        if (*k + 2 > size) return false;
        size_t c = d[*k];
        if (!c || j + c > n) return false;
        memset(o + j, d[*k + 1], c);
        j += c;
        *k += 2;
    }
    return true;
}

void mdt_memo_load(MdTall *t, const uint8_t *d, size_t size)
{
    if (!t->p || !t->slot_a[0] || size < 8 || memcmp(d, "MDTM", 4) != 0) return;
    int lines = max_lines(t->p);
    if (((d[4] << 8) | d[5]) != lines || d[6] != MDT_SLOTS || d[7] != 1) return;
    size_t k = 8;
    uint8_t row_a[320], row_b[320];
    for (int i = 0; i < MDT_SLOTS; i++) {
        if (k + (size_t)lines > size) return;
        const uint8_t *kn = d + k;
        k += (size_t)lines;
        for (int l = 0; l < lines; l++) {
            if (!kn[l]) continue;
            if (!unrle(d, size, &k, row_a, 320) || !unrle(d, size, &k, row_b, 320)) return;
            if (t->slot_known[i][l]) continue;              /* seen in this game already: as it is now */
            memcpy(t->slot_a[i] + (size_t)l * 320, row_a, 320);
            memcpy(t->slot_b[i] + (size_t)l * 320, row_b, 320);
            t->slot_known[i][l] = 1;
        }
    }
}

int mdt_init(MdTall *t, const MdtProfile *p)
{
    memset(t, 0, sizeof *t);
    t->p = p;
    t->pic = (uint32_t *)calloc((size_t)MDT_W_MAX * MDT_H_MAX, sizeof(uint32_t));
    if (!t->pic) return -1;
    if (p) { t->wy0 = p->wy0; t->wy1 = p->wy1; }
    if (p && p->streamed) {
        size_t n = (size_t)max_lines(p) * 320;
        for (int i = 0; i < MDT_SLOTS; i++) {
            t->slot_a[i] = (uint8_t *)calloc(n, 1);
            t->slot_b[i] = (uint8_t *)calloc(n, 1);
            t->slot_known[i] = (uint8_t *)calloc((size_t)max_lines(p), 1);
            if (!t->slot_a[i] || !t->slot_b[i] || !t->slot_known[i]) return -1;
        }
        t->bak_a = (uint8_t *)calloc(n, 1);
        t->bak_b = (uint8_t *)calloc(n, 1);
        t->bak_known = (uint8_t *)calloc((size_t)max_lines(p), 1);
        t->fresh = (uint8_t *)calloc((size_t)max_lines(p), 1);
        if (!t->bak_a || !t->bak_b || !t->bak_known || !t->fresh) return -1;
        t->map_a = t->slot_a[0];
        t->map_b = t->slot_b[0];
        t->known = t->slot_known[0];
    }
    if (p) {
        int lines = max_lines(p);
        t->spr_live = (uint8_t *)calloc((size_t)224 * 320, 1);
        t->spr_map = (uint8_t *)calloc((size_t)lines * 320, 1);
        t->spr_known = (uint8_t *)calloc((size_t)lines, 1);
        if (!t->spr_live || !t->spr_map || !t->spr_known) return -1;
    }
    t->w = 320;
    t->h = 224;
    return 0;
}

void mdt_free(MdTall *t)
{
    free(t->pic);
    free(t->bak_a); free(t->bak_b); free(t->bak_known); free(t->fresh);
    t->bak_a = t->bak_b = t->bak_known = t->fresh = NULL;
    for (int i = 0; i < MDT_SLOTS; i++) { free(t->slot_a[i]); free(t->slot_b[i]); free(t->slot_known[i]); t->slot_a[i] = t->slot_b[i] = t->slot_known[i] = NULL; }
    free(t->spr_live); free(t->spr_map); free(t->spr_known);
    t->pic = NULL; t->map_a = t->map_b = NULL; t->known = NULL;
    t->spr_live = t->spr_map = t->spr_known = NULL;
}

void mdt_reset(MdTall *t)
{
    t->table = false;
    t->settle = 0;
    if (t->spr_known && t->p) memset(t->spr_known, 0, (size_t)max_lines(t->p));
}

static bool on_table(const MdtProfile *p)
{
    for (int i = 0; i < p->nsig; i++) if (md_vdp_reg(p->sig_reg[i]) != p->sig_val[i]) return false;
    if (p->ram_addr && md_ram8(p->ram_addr) != p->ram_val) return false;
    return md_vdp_reg(1) & 0x40;                           /* the display on */
}

/* the screen's first line of table (under the fixed rows) */
static int table_top(const MdtProfile *p)
{
    if (p->top_rows_reg) {
        uint8_t r18 = md_vdp_reg(18);
        return (r18 & 0x80) ? 0 : (r18 & 0x1F) * 8;          /* the window at the top: its lines */
    }
    return p->rec_top;
}

/* a plane's pixel at the screen's (x, line): bit 7 its priority, bits 0-5 its colour (0: clear) */
static inline uint8_t plane_px(const Vdp *v, uint32_t base, int hs, int vs, int x, int line)
{
    int pl = (line + vs) & (v->ph * 8 - 1), px = (x - hs) & (v->pw * 8 - 1);
    uint16_t name = md_vram16(base + (uint32_t)((pl >> 3) * v->pw + (px >> 3)) * 2);
    int r = pl & 7, c = px & 7;
    if (name & 0x1000) r = 7 - r;
    if (name & 0x0800) c = 7 - c;
    uint8_t b = md_vram8((uint32_t)(name & 0x7FF) * 32 + (uint32_t)r * 4 + (uint32_t)(c >> 1));
    int ci = (c & 1) ? (b & 15) : (b >> 4);
    if (!ci) return 0;
    return (uint8_t)((name & 0x8000 ? 0x80 : 0) | ((name >> 13) & 3) << 4 | ci);
}

/* streamed tables: the lines the screen shows now, recorded at their lines of the table */
static void record(MdTall *t, const Vdp *v)
{
    const MdtProfile *p = t->p;
    int cam = p->vs_plane ? v->vs_b : v->vs_a;
    for (int s = table_top(p); s < 224; s++) {
        int wl = cam + s - t->wy0;
        if (wl < 0 || wl >= cache_lines(t)) continue;
        uint8_t *a = t->map_a + (size_t)wl * 320, *b = t->map_b + (size_t)wl * 320;
        if (!t->fresh[wl]) {                               /* first since the last jump: as it was, in case of another */
            memcpy(t->bak_a + (size_t)wl * 320, a, 320);
            memcpy(t->bak_b + (size_t)wl * 320, b, 320);
            t->bak_known[wl] = t->known[wl];
            t->fresh[wl] = 1;
        }
        for (int x = p->tx0; x < p->tx1; x++) {
            a[x] = p->plane_a ? plane_px(v, v->base_a, v->hs_a, v->vs_a, x, s) : 0;
            b[x] = p->plane_b ? plane_px(v, v->base_b, v->hs_b, v->vs_b, x, s) : 0;
        }
        t->known[wl] = 1;
    }
    t->memo_changed = true;
}

/* a streamed plane's pixels of one priority, from the record */
static void draw_cached(MdTall *t, const Vdp *v, int plane, bool high)
{
    const MdtProfile *p = t->p;
    const uint8_t *m = plane ? t->map_b : t->map_a;
    uint8_t want = high ? 0x80 : 0;
    for (int wl = 0; wl < cache_lines(t); wl++) {
        if (!t->known[wl]) continue;
        const uint8_t *s = m + (size_t)wl * 320;
        uint32_t *o = t->pic + (size_t)(p->hud_h + wl) * t->w;
        for (int x = p->tx0; x < p->tx1; x++)
            if (s[x] && (s[x] & 0x80) == want) o[x] = v->pal[s[x] & 0x3F];
    }
}

/* a plane's cells of one priority on the table: picture line y is the table's line y - hud + wy0 */
static void draw_plane(MdTall *t, const Vdp *v, int plane, bool high)
{
    const MdtProfile *p = t->p;
    int hs = plane ? v->hs_b : v->hs_a;
    uint32_t base = plane ? v->base_b : v->base_a;
    int pwpx = v->pw * 8;
    int y0 = p->hud_h, y1 = t->h;
    for (int r = t->wy0 / 8; r * 8 < t->wy1; r++) {
        int y = p->hud_h + r * 8 - t->wy0;
        if (y + 8 <= y0 || y >= y1) continue;
        int pr = r % v->ph;
        /* screen x shows the plane's pixel (x - hs) */
        int first = ((p->tx0 - hs) % pwpx + pwpx) % pwpx;
        int xc = first / 8, xo = first % 8;
        for (int x = p->tx0 - xo, c = xc; x < p->tx1; x += 8, c = (c + 1) % v->pw) {
            uint16_t name = md_vram16(base + (uint32_t)(pr * v->pw + c) * 2);
            if (((name & 0x8000) != 0) != high || !(name & 0x7FF)) continue;
            draw_cell(t, v, name, x, y, p->tx0, p->tx1, y0, y1);
        }
    }
}

/* the sprites the screen shows now, as one layer of pixels (spr_live, by screen line), then recorded on the lines of the table
 * the camera shows (spr_map): the lines out of its sight keep the sprites last seen there */
static void sprite_layer(MdTall *t, const Vdp *v, bool rec)
{
    const MdtProfile *p = t->p;
    int cam = p->vs_plane ? v->vs_b : v->vs_a;
    int top = table_top(p), sw = v->h40 ? 320 : 256;
    memset(t->spr_live, 0, (size_t)224 * 320);
    int order[80], n = 0, link = 0;
    int max = v->h40 ? 80 : 64;
    do {
        order[n++] = link;
        link = md_vram8(v->sat + (uint32_t)link * 8 + 3) & 0x7F;
    } while (link && link < max && n < max);
    for (int k = n - 1; k >= 0; k--) {                     /* the first of the list on top: drawn last */
        uint32_t a = v->sat + (uint32_t)order[k] * 8;
        int sy = (md_vram16(a) & 0x1FF) - 128;               /* 9 bits (the 10th: the interlaced mode's) */
        int size = md_vram8(a + 2);
        uint16_t attr = md_vram16(a + 4);
        int sx = (md_vram16(a + 6) & 0x1FF) - 128;
        int wc = ((size >> 2) & 3) + 1, hc = (size & 3) + 1;
        if (sy + hc * 8 <= top || sy >= 224 || sx + wc * 8 <= 0 || sx >= sw) continue;
        bool hf = (attr & 0x0800) != 0, vf = (attr & 0x1000) != 0;
        uint8_t hi = attr & 0x8000 ? 0x80 : 0, pal = (uint8_t)(((attr >> 13) & 3) << 4);
        for (int cx = 0; cx < wc; cx++)
            for (int cy = 0; cy < hc; cy++) {
                int tx = hf ? wc - 1 - cx : cx, ty = vf ? hc - 1 - cy : cy;
                uint32_t tile = (uint32_t)((attr + tx * hc + ty) & 0x7FF);
                uint8_t px[8];
                for (int r = 0; r < 8; r++) {
                    int y = sy + cy * 8 + r;
                    if (y < top || y >= 224) continue;
                    pattern_row(tile, vf ? 7 - r : r, hf, px);
                    uint8_t *o = t->spr_live + (size_t)y * 320;
                    for (int c = 0; c < 8; c++) {
                        int x = sx + cx * 8 + c;
                        if (px[c] && x >= 0 && x < sw) o[x] = (uint8_t)(hi | pal | px[c]);
                    }
                }
            }
    }
    for (int y = top; rec && y < 224; y++) {               /* the lines in the camera's sight, recorded */
        int wl = cam + y - t->wy0;
        if (wl < 0 || wl >= t->wy1 - t->wy0) continue;
        memcpy(t->spr_map + (size_t)wl * 320, t->spr_live + (size_t)y * 320, 320);
        t->spr_known[wl] = 1;
    }
}

/* the sprites of one priority on the table: in the camera's sight those of the screen, elsewhere those last seen */
static void draw_sprites(MdTall *t, const Vdp *v, bool high)
{
    const MdtProfile *p = t->p;
    int cam = p->vs_plane ? v->vs_b : v->vs_a;
    int top = table_top(p);
    uint8_t want = high ? 0x80 : 0;
    for (int wl = 0; wl < t->wy1 - t->wy0; wl++) {
        int y = p->hud_h + wl;
        if (y >= t->h) break;
        int s = wl + t->wy0 - cam;
        const uint8_t *src;
        if (s >= top && s < 224) src = t->spr_live + (size_t)s * 320;
        else if (t->spr_known[wl]) src = t->spr_map + (size_t)wl * 320;
        else continue;
        uint32_t *o = t->pic + (size_t)y * t->w;
        for (int x = p->tx0; x < p->tx1 && x < t->w; x++)
            if (src[x] && (src[x] & 0x80) == want) o[x] = v->pal[src[x] & 0x3F];
    }
}

static void copy_screen(MdTall *t, int sx0, int sy0, int w, int h, int dx, int dy)
{
    int sw, sh, stride;
    const uint32_t *s = md_screen(&sw, &sh, &stride);
    if (!s) return;
    for (int y = 0; y < h; y++) {
        if (sy0 + y < 0 || sy0 + y >= sh || dy + y < 0 || dy + y >= t->h) continue;
        for (int x = 0; x < w; x++) {
            if (sx0 + x < 0 || sx0 + x >= sw || dx + x < 0 || dx + x >= t->w) continue;
            t->pic[(size_t)(dy + y) * t->w + dx + x] = s[(size_t)(sy0 + y) * stride + sx0 + x] & 0xFFFFFFu;
        }
    }
}

/* the console's screen as it is, 320 wide (a screen of 256: in the middle, on black) */
static void screen_picture(MdTall *t)
{
    int sw, sh, stride;
    md_screen(&sw, &sh, &stride);
    t->w = 320;
    t->h = sh > MDT_H_MAX ? MDT_H_MAX : sh;
    int dx = sw < 320 ? (320 - sw) / 2 : 0;
    if (dx) memset(t->pic, 0, (size_t)t->w * t->h * sizeof(uint32_t));
    copy_screen(t, 0, 0, sw < 320 ? sw : 320, t->h, dx, 0);
}

/* the rows above the table: plane A's top lines, as the screen shows them, on black (and the sprites there) */
static void hud_plane_a(MdTall *t, const Vdp *v)
{
    const MdtProfile *p = t->p;
    for (int y = 0; y < p->hud_h; y++) {
        uint32_t *o = t->pic + (size_t)y * t->w;
        for (int x = 0; x < 320; x++) {
            uint8_t a = plane_px(v, v->base_a, v->hs_a, v->vs_a, x, y);
            o[x] = a ? v->pal[a & 0x3F] : 0;
        }
    }
}

/* Devil Crash's score bar, 320 wide, in the table's 256: SCORE (the word) left out, the score and BALL with its number
 * side by side, on the bar's own background (its column 60, between the word and the score) */
static void hud_narrow(MdTall *t)
{
    const MdtProfile *p = t->p;
    int sw, sh, stride;
    const uint32_t *s = md_screen(&sw, &sh, &stride);
    if (!s || sw < 320) { copy_screen(t, 0, 0, t->w, p->hud_h, 0, 0); return; }
    for (int y = 0; y < p->hud_h && y < sh; y++) {
        uint32_t bgc = s[(size_t)y * stride + 60] & 0xFFFFFFu;
        uint32_t *o = t->pic + (size_t)y * t->w;
        for (int x = 0; x < t->w; x++) o[x] = bgc;
    }
    copy_screen(t, 70, 0, 148, p->hud_h, 6, 0);              /* the score */
    copy_screen(t, 228, 0, 80, p->hud_h, 166, 0);            /* BALL and its number */
}

void mdt_set_wide(MdTall *t, bool on) { t->wide = on; }

#define PANEL_SHOW 150                                     /* frames: 2.5 seconds */
#define PANEL_SLIDE 10

/* the panel's tiles in the window's map (H40: 64 cells a row): its numbers and lamps, not the sprites over it */
static uint32_t panel_sum(const MdtProfile *p)
{
    uint8_t r3 = md_vdp_reg(3);
    uint32_t base = (uint32_t)(r3 & 0x3C) << 10;
    int top = table_top(p) / 8;
    uint32_t h = 2166136261u;
    for (int cy = top; cy < 28; cy++)
        for (int cx = p->tx1 / 8; cx < 40; cx++) {
            h ^= md_vram16(base + (uint32_t)(cy * 64 + cx) * 2);
            h *= 16777619u;
        }
    return h;
}

bool mdt_panel(const MdTall *t, const uint32_t **screen, int *stride, int *x, int *y, int *w, int *h, float *in)
{
    if (!t->p || !t->table || !t->wide || t->p->tx1 >= 320 || t->panel_frames <= 0) return false;
    int sw, sh;
    *screen = md_screen(&sw, &sh, stride);
    if (!*screen || sw < 320) return false;
    *x = t->p->tx1;
    *y = table_top(t->p);
    *w = 320 - t->p->tx1;
    *h = 224 - *y;
    int f = t->panel_frames;
    *in = f > PANEL_SHOW - PANEL_SLIDE ? (float)(PANEL_SHOW - f) / PANEL_SLIDE : f < PANEL_SLIDE ? (float)f / PANEL_SLIDE : 1.0f;
    return true;
}

/* 3.0: the table's lines never seen yet, fetched: the machine saved, the camera moved up the whole table a few lines a frame
 * (the game draws the rows it comes to, each line recorded last at the screen's trailing edge, long drawn by then), the machine put
 * back. Once a table, as the ball waits (the camera still a second): the next frame is the game's again. A table seen
 * once is kept (mdt_memo_save): never again */
static void sweep(MdTall *t)
{
    const MdtProfile *p = t->p;
    size_t n = md_state_size();
    uint8_t *st = (uint8_t *)malloc(n);
    if (!st) return;
    md_state_save(st);
    int16_t snd[2048];
    int lo = t->wy0 - table_top(p), hi = t->wy1 - 224, cam = t->cam, dir = -1, hold = 0;
    for (int k = 0; k < 2000 && hold < 20; k++) {           /* up to the top, then down to the bottom */
        if (dir < 0) { cam -= 4; if (cam <= lo) { cam = lo; if (++hold >= 20) { dir = 1; hold = 0; } } }
        else { cam += 4; if (cam >= hi) { cam = hi; hold++; } }
        for (int i = 0; i < 2; i++)
            if (p->sweep_ram[i]) md_ram_write16(p->sweep_ram[i], (uint16_t)(int16_t)cam);
        md_set_pad(0);
        md_run_frame();
        while (md_audio_read(snd, 1024) > 0) {}
        Vdp v;
        vdp_read(&v);
        if (k >= 2 && on_table(p)) record(t, &v);
    }
    md_state_load(st);
    free(st);
    memset(t->fresh, 0, (size_t)max_lines(p));             /* no picture before a game: the game's own */
}

static bool sweep_due(MdTall *t)
{
    const MdtProfile *p = t->p;
    if (!p->sweep_ram[0] || t->swept || t->settle < p->settle + 60 || t->steady < 60) return false;
    t->swept = true;                                        /* once a table */
    for (int l = 0; l < cache_lines(t); l++)
        if (!t->known[l]) return true;
    return false;
}

void mdt_frame(MdTall *t)
{
    const MdtProfile *p = t->p;
    if (!t->pic) return;
    if (!p || !on_table(p)) {
        t->panel_seen = false;
        t->panel_frames = 0;
        t->table = false;
        t->settle = 0;
        screen_picture(t);
        return;
    }
    Vdp v;
    vdp_read(&v);
    if (!t->table) {                                        /* a new table: its lines, a new map */
        pick_lines(t);
        pick_map(t);
        t->swept = false;
        if (t->spr_known) memset(t->spr_known, 0, (size_t)max_lines(p));
    }
    t->table = true;
    t->settle++;
    int cam = p->vs_plane ? v.vs_b : v.vs_a;
    int jump = cam - t->cam;
    if (t->settle == 1 || jump > 16 || jump < -16) t->steady = 0; else t->steady++;
    if (t->settle > 1 && (jump > 96 || jump < -96)) {      /* no camera of a table jumps so far: a new picture (Dragon's
                                                               Revenge: its picture before a game, at the camera's 0) */
        undo_fresh(t, t->cam);
        if (t->spr_known) memset(t->spr_known, 0, (size_t)max_lines(p));
    }
    t->cam = cam;
    bool rec = t->settle > p->settle && t->steady >= 4;
    if (p->streamed && rec) record(t, &v);
    bool alone = t->wide && p->tx1 < 320;                   /* the table without its panel */
    if (alone) {                                            /* its numbers changed: shown a moment (mdt_panel) */
        uint32_t s = panel_sum(p);
        if (!t->panel_seen) { t->panel_seen = true; t->panel_sum = s; }
        else if (s != t->panel_sum) {
            t->panel_sum = s;
            t->panel_frames = t->panel_frames > PANEL_SHOW - PANEL_SLIDE ? t->panel_frames : t->panel_frames > PANEL_SLIDE ? PANEL_SHOW - PANEL_SLIDE : PANEL_SHOW;
        } else if (t->panel_frames > 0) t->panel_frames--;
    } else { t->panel_seen = false; t->panel_frames = 0; }
    t->w = alone ? p->tx1 : 320;
    t->h = p->hud_h + t->wy1 - t->wy0;
    uint32_t *o = t->pic;
    for (size_t i = 0, n = (size_t)t->w * t->h; i < n; i++) o[i] = v.backdrop;
    void (*plane)(MdTall *, const Vdp *, int, bool) = p->streamed ? draw_cached : draw_plane;
    if (p->plane_b) plane(t, &v, 1, false);
    if (p->plane_a) plane(t, &v, 0, false);
    sprite_layer(t, &v, rec);
    draw_sprites(t, &v, false);
    if (p->plane_b) plane(t, &v, 1, true);
    if (p->plane_a) plane(t, &v, 0, true);
    draw_sprites(t, &v, true);
    /* the fixed displays, as the screen shows them: the rows above the table, the panel beside it */
    if (p->hud_from_a) hud_plane_a(t, &v);
    else if (alone) hud_narrow(t);
    else {                                                 /* the window's lines; under a smaller one: black */
        int top = table_top(p) < p->hud_h ? table_top(p) : p->hud_h;
        copy_screen(t, 0, 0, 320, top, 0, 0);
        for (int y = top; y < p->hud_h; y++) memset(o + (size_t)y * t->w, 0, (size_t)t->w * sizeof(uint32_t));
    }
    if (p->tx1 < 320 && !alone) {
        int top = table_top(p);
        copy_screen(t, p->tx1, top, 320 - p->tx1, 224 - top, p->tx1, p->hud_h);
        for (int y = p->hud_h + 224 - top; y < t->h; y++)
            for (int x = p->tx1; x < 320; x++) o[(size_t)y * t->w + x] = 0;
    }
    if (p->tx0 > 0) {
        int top = table_top(p);
        copy_screen(t, 0, top, p->tx0, 224 - top, 0, p->hud_h);
    }
    if (p->streamed && rec && sweep_due(t)) sweep(t);
}

void mdt_layout_size(const MdTall *t, int *w, int *h)
{
    *w = *h = 0;
    if (!t->p) return;
    *w = t->wide && t->p->tx1 < 320 ? t->p->tx1 : 320;
    *h = t->p->hud_h + t->wy1 - t->wy0;
}

bool mdt_edges(const MdTall *t, int *y0, int *y1, bool *left, bool *right)
{
    if (!t->p || !t->table) return false;
    *y0 = t->p->hud_h;
    *y1 = t->h;
    *left = t->p->tx0 == 0;
    *right = t->p->tx1 == 320;                         /* Devil Crash: its panel on the right */
    return true;
}

bool mdt_live_rect(const MdTall *t, int *x0, int *y0, int *x1, int *y1, int *table)
{
    if (!t->p || !t->table) return false;
    const MdtProfile *p = t->p;
    *x0 = 0;
    *x1 = t->w;
    *y0 = p->hud_h + t->cam + table_top(p) - t->wy0;
    *y1 = p->hud_h + t->cam + 224 - t->wy0;
    *table = t->slot;
    return true;
}

int mdt_focus_y(const MdTall *t)
{
    if (!t->p || !t->table) return -1;
    int top = table_top(t->p);
    int y = t->p->hud_h + t->cam + (top + 224) / 2 - t->wy0;
    int h = t->p->hud_h + t->wy1 - t->wy0;
    return y < 0 ? 0 : y >= h ? h - 1 : y;
}

uint16_t mdt_map_buttons(const MdTall *t, uint8_t gb_buttons)
{
    (void)t;
    (void)gb_buttons;
    return 0;
}
