/*
 * mdtall.c - a Mega Drive pinball table on one tall picture. See mdtall.h.
 *
 * The video chip's picture, as it makes it (shadow/highlight and the interlaced modes aside, none used on a
 * table): plane B, plane A and the sprites, each pixel taken from the first layer that has one in the order
 * sprites (high priority), A (high), B (high), sprites (low), A (low), B (low), else the backdrop colour.
 * Drawn here layer by layer, the lowest first.
 */
#include "mdtall.h"
#include "../core/crew.h"
#include "md.h"
#include <stdlib.h>
#include <string.h>
#ifdef __aarch64__
#include <arm_neon.h>
#endif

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
    /* 3.4: a table wider than the screen, which the camera also scrolls sideways: its columns of the plane (else 0, 0: the
     * screen's). The picture has them all, always: it never moves sideways */
    int wx0, wx1;
    /* a game that writes its scroll in 8 bits: the word of RAM with the camera's whole line, and what is added to it for the
     * line of the plane */
    uint32_t cam_ram;
    int cam_plane;
    int scr_bot;                    /* the screen's line under the table's last (0: 224), and the fixed rows from there on, */
    int hud_bot;                    /* put under the table */
    /* the parts never seen, fetched by the ball (0: none): its line of the table and its speed up and down, each a word and
     * its 65536ths, and the line it is taken up to (mdt_frame, ball_ride) */
    uint32_t ball_y, ball_vy;
    int ball_top;
};

#define MAPW 448                    /* the maps' columns */
static int map_cols(const MdtProfile *p) { return p->wx1 ? p->wx1 - p->wx0 : 320; }
static int scr_end(const MdtProfile *p) { return p->scr_bot ? p->scr_bot : 224; }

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
      0, { { 0, 0, 0 } }, 0, { 0xFFE608, 0xFFE5C8 },
      /* 3.4: it also scrolls sideways, by -8 to -112: up to 3.3 each line was recorded where it stood, torn from the next */
      8, 432, 0, 0, 0, 0 },
    /* Crue Ball: planes A and B, 64 x 32 cells, streamed; the window's lines 200-223 its dot-matrix display. The camera's
     * line is $FF859C, 0 to 586 (its scroll: 8 bits of it), sideways 0 on the table and 50 at the plunger. Its rows are drawn as the
     * ball takes the camera along: a camera written to memory shows old ones. */
    { MDT_CRUE, "CRUE BALL", { 2, 4, 16, 17, 18 }, { 0x30, 0x07, 0x01, 0x94, 0x99 }, 5, 0, 0, 24,
      true, true, 0, true, 0, 0, 0, false, 0, 320, 0, 786,
      0, { { 0, 0, 0 } }, 0, { 0, 0 }, 0, 370, 0xFF859C, 0, 200, 24, 0xFF9334, 0xFF9340, 6 },
};

/* What is known of this game, by the name in its header; NULL: not one of ours */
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

/* The video chip's registers in words: where the planes, the sprites and the scrolling are in its memory, and the colours
 * now */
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

/* where the patterns from MDT_BANK_TILE to $5FF are read (NULL: the video memory): a part of Devil Crash's table (bank_of) */
static const uint8_t *pat_bank;

/* 3.10: eight pixels at once. A line of a pattern is 4 bytes, two pixels each, the left one in the high half: spread into 8
 * bytes, the first pixel in the lowest (hf: turned over). (The machines this runs on are all little endian, as the core.) */
static inline uint64_t eight(uint32_t four, bool hf)
{
    uint64_t y = four;
    y = (y | y << 16) & 0x0000FFFF0000FFFFull;
    y = (y | y << 8) & 0x00FF00FF00FF00FFull;
    y = (y >> 4 & 0x000F000F000F000Full) | (y & 0x000F000F000F000Full) << 8;
    return hf ? __builtin_bswap64(y) : y;
}

/* the 4 bytes at a line of a pattern (the video memory is kept as words of the host) */
static inline uint32_t vram_row(const uint8_t *vram, uint32_t a)
{
    uint32_t w;
    memcpy(&w, vram + (a & 0xFFFC), 4);
    return (w >> 8 & 0x00FF00FFu) | (w << 8 & 0xFF00FF00u);
}

/* one line (0-7) of a pattern: 8 pixels, colour indexes 0-15 */
static inline void pattern_row(uint32_t tile, int row, bool hf, uint8_t out[8])
{
    uint32_t a = (tile & 0x7FF) * 32 + (uint32_t)row * 4;
    uint32_t w;
    if (pat_bank && a >= MDT_BANK_TILE * 32 && a < 0x600 * 32) memcpy(&w, pat_bank + a - MDT_BANK_TILE * 32, 4);
    else w = vram_row(md_vram(), a);
    uint64_t px = eight(w, hf);
    memcpy(out, &px, 8);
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
    for (int s = table_top(t->p); s < scr_end(t->p); s++) {
        int l = cam + s - t->wy0;
        if (l < 0 || l >= n || !t->fresh[l]) continue;
        memcpy(t->map_a + (size_t)l * MAPW, t->bak_a + (size_t)l * MAPW, MAPW);
        memcpy(t->map_b + (size_t)l * MAPW, t->bak_b + (size_t)l * MAPW, MAPW);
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

/* Devil Crash: the patterns of its four parts, as they are: "MDTB", which are known, 4 x MDT_BANK_SIZE bytes */
static uint8_t *banks_save(MdTall *t, size_t *size, bool always)
{
    if (!always && !t->memo_changed) return NULL;
    uint8_t *o = (uint8_t *)malloc(4 + MDT_BANKS * (1 + (size_t)MDT_BANK_SIZE));
    if (!o) return NULL;
    memcpy(o, "MDTB", 4);
    for (int i = 0; i < MDT_BANKS; i++) {
        o[4 + i] = t->bank_known[i];
        memcpy(o + 4 + MDT_BANKS + (size_t)i * MDT_BANK_SIZE, t->bank[i], MDT_BANK_SIZE);
    }
    t->memo_changed = false;
    *size = 4 + MDT_BANKS * (1 + (size_t)MDT_BANK_SIZE);
    return o;
}

/* Devil Crash: the patterns of each part of the table, as saved with the game */
static void banks_load(MdTall *t, const uint8_t *d, size_t size)
{
    if (size != 4 + MDT_BANKS * (1 + (size_t)MDT_BANK_SIZE) || memcmp(d, "MDTB", 4) != 0) return;
    for (int i = 0; i < MDT_BANKS; i++)
        if (d[4 + i] && !t->bank_known[i]) {
            memcpy(t->bank[i], d + 4 + MDT_BANKS + (size_t)i * MDT_BANK_SIZE, MDT_BANK_SIZE);
            t->bank_known[i] = true;
        }
}

/* The table's record, packed line by line, to be saved with the game: a table once seen is whole at once the next time.
 * NULL: nothing new */
uint8_t *mdt_memo_save(MdTall *t, size_t *size, bool always)
{
    if (t->p && t->bank[0]) return banks_save(t, size, always);
    if (!t->p || !t->slot_a[0] || (!always && !t->memo_changed)) return NULL;
    int lines = max_lines(t->p);
    size_t cap = 8, cols = (size_t)map_cols(t->p);
    for (int i = 0; i < MDT_SLOTS; i++) {
        cap += (size_t)lines;
        for (int l = 0; l < lines; l++)
            if (t->slot_known[i][l]) cap += rle(t->slot_a[i] + (size_t)l * MAPW, cols, NULL) + rle(t->slot_b[i] + (size_t)l * MAPW, cols, NULL);
    }
    uint8_t *o = (uint8_t *)malloc(cap);
    if (!o) return NULL;
    memcpy(o, "MDTM", 4);
    o[4] = (uint8_t)(lines >> 8); o[5] = (uint8_t)lines; o[6] = MDT_SLOTS; o[7] = cols == 320 ? 1 : 2;       /* 2: the table's columns, not the screen's (3.4) */
    size_t k = 8;
    for (int i = 0; i < MDT_SLOTS; i++) {
        memcpy(o + k, t->slot_known[i], (size_t)lines);
        k += (size_t)lines;
        for (int l = 0; l < lines; l++)
            if (t->slot_known[i][l]) {
                k += rle(t->slot_a[i] + (size_t)l * MAPW, cols, o + k);
                k += rle(t->slot_b[i] + (size_t)l * MAPW, cols, o + k);
            }
    }
    t->memo_changed = false;
    *size = k;
    return o;
}

/* A line unpacked: pairs of a count and a value. false: the file is damaged */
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

/* A record saved before; one of another game or another version is left out */
void mdt_memo_load(MdTall *t, const uint8_t *d, size_t size)
{
    if (t->p && t->bank[0]) { banks_load(t, d, size); return; }
    if (!t->p || !t->slot_a[0] || size < 8 || memcmp(d, "MDTM", 4) != 0) return;
    int lines = max_lines(t->p);
    size_t cols = (size_t)map_cols(t->p);
    if (((d[4] << 8) | d[5]) != lines || d[6] != MDT_SLOTS || d[7] != (cols == 320 ? 1 : 2)) return;
    size_t k = 8;
    uint8_t row_a[MAPW], row_b[MAPW];
    for (int i = 0; i < MDT_SLOTS; i++) {
        if (k + (size_t)lines > size) return;
        const uint8_t *kn = d + k;
        k += (size_t)lines;
        for (int l = 0; l < lines; l++) {
            if (!kn[l]) continue;
            if (!unrle(d, size, &k, row_a, cols) || !unrle(d, size, &k, row_b, cols)) return;
            if (t->slot_known[i][l]) continue;              /* seen in this game already: as it is now */
            memcpy(t->slot_a[i] + (size_t)l * MAPW, row_a, cols);
            memcpy(t->slot_b[i] + (size_t)l * MAPW, row_b, cols);
            t->slot_known[i][l] = 1;
        }
    }
}

/* Room for the picture and, for a streamed table, for its record. -1: not enough memory */
int mdt_init(MdTall *t, const MdtProfile *p)
{
    memset(t, 0, sizeof *t);
    t->p = p;
    t->pic = (uint32_t *)calloc((size_t)MDT_W_MAX * MDT_H_MAX, sizeof(uint32_t));
    if (!t->pic) return -1;
    if (p) { t->wy0 = p->wy0; t->wy1 = p->wy1; }
    if (p && p->streamed) {
        size_t n = (size_t)max_lines(p) * MAPW;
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
    if (p && p->id == MDT_DEVIL)
        for (int i = 0; i < MDT_BANKS; i++) if (!(t->bank[i] = (uint8_t *)calloc(MDT_BANK_SIZE, 1))) return -1;
    if (p) {
        int lines = max_lines(p);
        t->spr_live = (uint8_t *)calloc((size_t)224 * MAPW, 1);
        t->spr_map = (uint8_t *)calloc((size_t)lines * MAPW, 1);
        t->spr_known = (uint8_t *)calloc((size_t)lines, 1);
        t->alive = (uint8_t *)calloc((size_t)lines, 1);
        if (!t->alive || !t->spr_live || !t->spr_map || !t->spr_known) return -1;
    }
    t->w = 320;
    t->h = 224;
    return 0;
}

static Crew hands;
/* All of it freed */
void mdt_free(MdTall *t)
{
    crew_close(&hands);
    free(t->pic);
    free(t->bak_a); free(t->bak_b); free(t->bak_known); free(t->fresh);
    t->bak_a = t->bak_b = t->bak_known = t->fresh = NULL;
    for (int i = 0; i < MDT_SLOTS; i++) { free(t->slot_a[i]); free(t->slot_b[i]); free(t->slot_known[i]); t->slot_a[i] = t->slot_b[i] = t->slot_known[i] = NULL; }
    for (int i = 0; i < MDT_BANKS; i++) { free(t->bank[i]); t->bank[i] = NULL; }
    free(t->spr_live); free(t->spr_map); free(t->spr_known); free(t->alive);
    t->alive = NULL;
    t->pic = NULL; t->map_a = t->map_b = NULL; t->known = NULL;
    t->spr_live = t->spr_map = t->spr_known = NULL;
}

/* A saved game loaded: the table is recognised again; what was recorded of it still holds */
void mdt_reset(MdTall *t)
{
    t->table = t->have_obj = t->stage = false;
    t->settle = 0;
    if (t->spr_known && t->p) memset(t->spr_known, 0, (size_t)max_lines(t->p));
}

static void objects_read(MdtObj *o);

/* Devil Crash's bonus stages have the table's layout too, for one screen at the bottom of the planes. Over it is what was there
 * before, or nothing (3.6: told by that; 3.16: pipes of its loading were taken for the table: the fight stood at the bottom of
 * a tall picture of them). The table is told by its floor, plane B: the same few stones ($101 to $105) from the top to the bottom */
static bool devil_stones(void)
{
    uint32_t base = (uint32_t)(md_vdp_reg(4) & 0x07) << 13;
    int n = 0;
    for (uint32_t k = 32 * 5; k < 32 * 60 && n < 100; k += 3) { int c = md_vram16(base + k * 2) & 0x7FF; n += c >= 0x101 && c <= 0x105; }
    return n >= 100;
}

/* one of its bonus stages, played: the window and the camera as on the table */
static bool stage_now(const MdTall *t)
{
    const MdtProfile *p = t->p;
    if (p->id != MDT_DEVIL || !(md_vdp_reg(1) & 0x40)) return false;
    for (int i = 0; i < p->nsig; i++) if (md_vdp_reg(p->sig_reg[i]) != p->sig_val[i]) return false;
    return (md_vsram16(1) & 1023) == 480;
}

/* The console shows a table: its video chip is set as only the tables set it */
static bool on_table(const MdtProfile *p)
{
    for (int i = 0; i < p->nsig; i++) {
        uint8_t v = md_vdp_reg(p->sig_reg[i]);
        /* Devil Crash counts the bonus of a lost ball in more lines of its window, over the table (3.4: it was taken for
         * another screen, the table gone for four seconds) */
        if (p->id == MDT_DEVIL && p->sig_reg[i] == 18 && v > p->sig_val[i] && v < 28) continue;
        if (v != p->sig_val[i]) return false;
    }
    if (p->ram_addr && md_ram8(p->ram_addr) != p->ram_val) return false;
    if (p->id == MDT_DEVIL && !devil_stones()) return false;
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

/* a plane's n pixels from the screen's (x, line): bit 7 the priority, bits 0-5 the colour (0: clear) */
/* bank: patterns kept for a part of Devil Crash's table (NULL: the video memory's); its pattern 0 is nothing */
static inline void plane_row_of(const Vdp *v, uint32_t base, int hs, int vs, int x, int n, int line, uint8_t *out, const uint8_t *bank, bool devil)
{
    const uint8_t *vram = md_vram();
    int pl = (line + vs) & (v->ph * 8 - 1), px = (x - hs) & (v->pw * 8 - 1), r = pl & 7, off = px & 7;
    uint32_t names = base + (uint32_t)((pl >> 3) * v->pw) * 2;
    uint8_t row[MAPW + 16];
    for (int k = 0, c = px >> 3; k < n + off; k += 8, c = (c + 1) & (v->pw - 1)) {
        uint16_t name;
        memcpy(&name, vram + ((names + (uint32_t)c * 2) & 0xFFFE), 2);
        uint32_t at = (uint32_t)(name & 0x7FF) * 32 + (uint32_t)(name & 0x1000 ? 7 - r : r) * 4, four;
        if (bank && at >= MDT_BANK_TILE * 32 && at < 0x600 * 32) memcpy(&four, bank + at - MDT_BANK_TILE * 32, 4);
        else four = vram_row(vram, at);
        if (devil && at < 32) four = 0;
        uint64_t p = eight(four, (name & 0x0800) != 0);
        uint64_t set = (p + 0x0F0F0F0F0F0F0F0Full) >> 4 & 0x0101010101010101ull;      /* 1 in each byte that is not clear */
        p |= set * (uint64_t)((name >> 8 & 0x80) | (name >> 13 & 3) << 4);
        memcpy(row + k, &p, 8);
    }
    memcpy(out, row + off, (size_t)n);
}
static void plane_row(const Vdp *v, uint32_t base, int hs, int vs, int x, int n, int line, uint8_t *out) { plane_row_of(v, base, hs, vs, x, n, line, out, NULL, false); }

/* the fixed rows above the table: the game's own, and (3.2) under them Devil Crash's panel as one row, its table alone */
#define PANEL_ROW 12
static bool panel_below(const MdTall *t) { return t->wide && t->p->tx1 < 320; }
static int hud_rows(const MdTall *t) { return t->p->hud_h + (panel_below(t) ? PANEL_ROW : 0); }

/* the screen's line of the table in both planes (a table wider than the screen: the whole row, in the camera's sight or not:
 * the plane has it) */
static void table_row(const MdtProfile *p, const Vdp *v, int line, uint8_t *a, uint8_t *b)
{
    int at = p->wx1 ? 0 : p->tx0, n = p->wx1 ? map_cols(p) : p->tx1 - p->tx0, x = p->wx1 ? p->wx0 : p->tx0;
    if (p->plane_a) plane_row(v, v->base_a, p->wx1 ? 0 : v->hs_a, v->vs_a, x, n, line, a + at); else memset(a + at, 0, (size_t)n);
    if (p->plane_b) plane_row(v, v->base_b, p->wx1 ? 0 : v->hs_b, v->vs_b, x, n, line, b + at); else memset(b + at, 0, (size_t)n);
}

/* streamed tables: the lines the screen shows now, recorded at their lines of the table */
static void record_lines(MdTall *t, const Vdp *v, int from, int to)
{
    const MdtProfile *p = t->p;
    int cam = t->cam;
    for (int s = from; s < to; s++) {
        int wl = cam + s - t->wy0;
        if (wl < 0 || wl >= cache_lines(t)) continue;
        uint8_t *a = t->map_a + (size_t)wl * MAPW, *b = t->map_b + (size_t)wl * MAPW;
        if (!t->fresh[wl]) {                               /* first since the last jump: as it was, in case of another */
            memcpy(t->bak_a + (size_t)wl * MAPW, a, MAPW);
            memcpy(t->bak_b + (size_t)wl * MAPW, b, MAPW);
            t->bak_known[wl] = t->known[wl];
            t->fresh[wl] = 1;
        }
        table_row(p, v, s, a, b);
        t->known[wl] = 1;
    }
}
static void record(MdTall *t, const Vdp *v);

/* 3.9: Devil Crash's table is whole in its planes, but not its patterns: those from $2F0 change as the ball goes from a part of the
 * table to another (four of them), and move there (the skeletons walk by their patterns, every 8 frames). Drawn with the
 * patterns of the moment, the parts where the ball was not were wrong: the claws at the bottom, the statues at the top, the
 * skeletons. So each part has its own, kept: from the video memory when the camera rests there, else from the echo that is
 * there. The console's screen is always drawn from the video memory */
static const int16_t BANK_CAM[MDT_BANKS] = { 0, 130, 300, 472 }, BANK_END[MDT_BANKS] = { 189, 339, 510, 32767 };
/* Devil Crash: the patterns of the part of the table a sprite is on, when that is not the part loaded now */
static const uint8_t *bank_of(const MdTall *t, int line, int lines)
{
    if (t->p->id != MDT_DEVIL || (line >= t->cam + table_top(t->p) && line + lines <= t->cam + scr_end(t->p))) return NULL;
    int i = 0;
    while (line + lines / 2 >= BANK_END[i]) i++;
    return t->bank_known[i] ? t->bank[i] : NULL;
}

/* What moves by its patterns: the skeletons and the like, each its first and the one after its last */
static const uint16_t BANK_MOVES[3][2] = { { 0x2F0, 0x2FA }, { 0x38A, 0x3D5 }, { 0x560, 0x600 } };

/* Devil Crash: how many patterns two sets have apart, what moves left out: up to 90 for a part as it was and as it is (the gate wears
 * away), 130 and more for two parts (the two at the top: from none) */
static int banks_apart(const uint8_t *a, const uint8_t *b)
{
    int n = 0;
    for (int m = 0; m < 2; m++)
        for (int k = BANK_MOVES[m][1] - MDT_BANK_TILE; k < BANK_MOVES[m + 1][0] - MDT_BANK_TILE; k++) {
            uint64_t x[4], y[4];                            /* (memcmp goes a byte at a time in the handheld's program) */
            memcpy(x, a + k * 32, 32);
            memcpy(y, b + k * 32, 32);
            n += ((x[0] ^ y[0]) | (x[1] ^ y[1]) | (x[2] ^ y[2]) | (x[3] ^ y[3])) != 0;
        }
    return n;
}

/* Devil Crash: the part whose patterns these are, of those kept: the last one's while next to nothing changes, else the nearest. -1: none.
 * (They are loaded some 68 a frame, so the first frame of that is none's) */
static int bank_like(const MdTall *t, const uint8_t *now)
{
    int best = -1, least = 66;
    if (t->bank_at >= 0 && t->bank_known[t->bank_at]) {
        int n = banks_apart(now, t->bank[t->bank_at]);
        if (n <= 16) return t->bank_at;
        if (t->bank_for > 12) return -1;
    }
    for (int i = 0; i < MDT_BANKS; i++) {
        int n = t->bank_known[i] ? banks_apart(now, t->bank[i]) : least;
        if (n < least) { least = n; best = i; }
    }
    return best;
}

/* Devil Crash: the patterns of the part being played, recorded while they are in the video memory */
static void banks_keep(MdTall *t)
{
    /* the part whose patterns are loaded, by where the camera has been: they change at about 190 going up and 230 going down,
     * 365 and 405, 25 and 55 */
    static const int16_t FROM[MDT_BANKS] = { -100, 62, 235, 430 }, TO[MDT_BANKS] = { 18, 160, 338, 1000 };
    int at = -1;
    for (int i = 0; i < MDT_BANKS; i++) if (t->cam >= FROM[i] && t->cam <= TO[i]) at = i;
    /* 5.5: between two parts it depends on the way there, and on how fast: taken for the last one, a part got its neighbour's (the
     * plunger's steam was rubbish for half a second after each shot) */
    if (at < 0) {
        uint8_t now[MDT_BANK_SIZE];
        md_vram_copy(now, MDT_BANK_TILE * 32, MDT_BANK_SIZE);
        at = bank_like(t, now);
    }
    if (t->settle <= 1) { at = -1; t->clock = 0; memset(t->bank_seen, 0, sizeof t->bank_seen); }
    t->clock++;
    t->bank_for = at == t->bank_at ? t->bank_for + 1 : 0;
    t->bank_at = at;
    if (at >= 0 && t->bank_for > 12) {
        md_vram_copy(t->bank[at], MDT_BANK_TILE * 32, MDT_BANK_SIZE);
        if (!t->bank_known[at]) t->bank_known[at] = t->memo_changed = true;
        t->bank_seen[at] = t->clock;
    }
    for (int e = 0; e < t->nechoes; e++)
        for (int i = 0; i < MDT_BANKS; i++) {
            const MdtLines *l = t->echo[e];
            if (abs(l->cam - BANK_CAM[i]) > 36 || !l->pat || l->there < 24 || t->bank_seen[i] == t->clock) continue;
            /* 5.5: one copied from the game as it loaded another part's stays with half of each: not those, where the game has shown better */
            if (t->bank_seen[i] && banks_apart(l->pat, t->bank[i]) > 110) continue;
            if (l->born > t->bank_seen[i] || !t->bank_known[i]) memcpy(t->bank[i], l->pat, MDT_BANK_SIZE);
            else {      /* older than what the game showed there (the gate at the left wears away as the ball hits it): what walks */
                for (int m = 0; m < 3; m++) {
                    size_t o = (size_t)(BANK_MOVES[m][0] - MDT_BANK_TILE) * 32;
                    memcpy(t->bank[i] + o, l->pat + o, (size_t)(BANK_MOVES[m][1] - BANK_MOVES[m][0]) * 32);
                }
            }
            if (!t->bank_known[i]) t->bank_known[i] = t->memo_changed = true;
        }
}

/* a line of the table, of one whose planes hold all of it (4.3: a row of each plane, then all mixed at once as those recorded; it was cell by
 * cell, in four passes, and the sprites in two) */
static void whole_line(const MdTall *t, const Vdp *v, int wl, uint8_t *a, uint8_t *b)
{
    const MdtProfile *p = t->p;
    int l = wl + t->wy0, n = p->tx1 - p->tx0;
    const uint8_t *bank = bank_of(t, l & ~7, 8);
    if (p->plane_a) plane_row_of(v, v->base_a, v->hs_a, 0, p->tx0, n, l, a + p->tx0, bank, true); else memset(a + p->tx0, 0, (size_t)n);
    if (p->plane_b) plane_row_of(v, v->base_b, v->hs_b, 0, p->tx0, n, l, b + p->tx0, bank, true); else memset(b + p->tx0, 0, (size_t)n);
}

/* a sprite into lines of MAPW pixels, those from top to bot */
static void put_sprite(uint8_t *lines, int sx, int sy, int size, uint16_t attr, int top, int bot, int width)
{
    int wc = ((size >> 2) & 3) + 1, hc = (size & 3) + 1;
    bool hf = (attr & 0x0800) != 0, vf = (attr & 0x1000) != 0;
    uint8_t hi = attr & 0x8000 ? 0x80 : 0, pal = (uint8_t)(((attr >> 13) & 3) << 4);
    for (int cx = 0; cx < wc; cx++)
        for (int cy = 0; cy < hc; cy++) {
            int tx = hf ? wc - 1 - cx : cx, ty = vf ? hc - 1 - cy : cy;
            uint32_t tile = (uint32_t)((attr + tx * hc + ty) & 0x7FF);
            uint8_t px[8];
            for (int r = 0; r < 8; r++) {
                int y = sy + cy * 8 + r;
                if (y < top || y >= bot) continue;
                pattern_row(tile, vf ? 7 - r : r, hf, px);
                uint8_t *o = lines + (size_t)y * MAPW;
                int at = sx + cx * 8;
                if (at >= 0 && at + 8 <= width) {           /* 8 at once (4.3) */
                    uint64_t q, was;
                    memcpy(&q, px, 8);
                    uint64_t set = (q + 0x0F0F0F0F0F0F0F0Full) >> 4 & 0x0101010101010101ull;
                    if (!set) continue;
                    memcpy(&was, o + at, 8);
                    was = (was & ~(set * 255)) | q | set * (uint64_t)(hi | pal);
                    memcpy(o + at, &was, 8);
                    continue;
                }
                for (int c = 0; c < 8; c++) {
                    int x = sx + cx * 8 + c;
                    if (px[c] && x >= 0 && x < width) o[x] = (uint8_t)(hi | pal | px[c]);
                }
            }
        }
}

/* the sprites the screen shows now, as one layer of pixels (spr_live, by screen line), then recorded on the lines of the table
 * the camera shows (spr_map): the lines out of its sight keep the sprites last seen there */
static const uint16_t *skip_tile;   /* mdt_lines: tiles left out, and its own first line of table (0: the screen's) */
static int skip_n, lines_top;
/* The console's sprites drawn alone, as colour numbers, to go on the table's picture at their place */
static void sprite_layer(MdTall *t, const Vdp *v, bool rec)
{
    const MdtProfile *p = t->p;
    int cam = t->cam, cols = map_cols(p), dx = p->wx1 ? t->camx - p->wx0 : 0, bot = scr_end(p);
    int top = lines_top ? lines_top : table_top(p), sw = v->h40 ? 320 : 256;
    memset(t->spr_live, 0, (size_t)224 * MAPW);
    memset(t->by_ball, 0, sizeof t->by_ball);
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
        if (sy + hc * 8 <= top || sy >= bot || sx + wc * 8 <= 0 || sx >= sw) continue;
        bool skip = false;
        for (int i = 0; i < skip_n; i++) skip = skip || (attr & 0x7FF) == skip_tile[i];
        if (skip) continue;
        for (int i = 0; i < t->nball; i++)
            if ((attr & 0x7FF) == t->ball[i]) for (int y = sy - 24; y < sy + 40; y++) if (y >= 0 && y < 224) t->by_ball[y] = true;
        put_sprite(t->spr_live, sx + dx, sy, size, attr, top, bot, p->wx1 ? cols : sw);
    }
    for (int y = top; rec && y < bot; y++) {               /* the lines in the camera's sight, recorded */
        int wl = cam + y - t->wy0;
        if (wl < 0 || wl >= t->wy1 - t->wy0) continue;
        int x0 = dx < 0 ? 0 : dx, x1 = dx + 320 > cols ? cols : dx + 320;    /* and its columns: beside them, as last seen */
        memcpy(t->spr_map + (size_t)wl * MAPW + x0, t->spr_live + (size_t)y * MAPW + x0, (size_t)(x1 - x0));
        t->spr_known[wl] = 1;
    }
}

/* cells of a pattern into the lines kept of the sprites, at a place of the table */
static void keep_cells(MdTall *t, int tile, int wc, int hc, bool hf, int pal, int x, int y)
{
    int cols = map_cols(t->p), lines = t->wy1 - t->wy0;
    for (int c = 0; c < wc; c++)
        for (int r = 0; r < hc * 8; r++) {
            int wl = y + r - t->wy0;
            if (wl < 0 || wl >= lines) continue;
            uint8_t px[8];
            pattern_row((uint32_t)(tile + (hf ? wc - 1 - c : c) * hc + (r >> 3)), r & 7, hf, px);
            uint8_t *o = t->spr_map + (size_t)wl * MAPW;
            for (int b = 0; b < 8; b++) {
                int q = x + c * 8 + b - t->p->wx0;
                if (px[b] && q >= 0 && q < cols) o[q] = (uint8_t)(pal << 4 | px[b]);
            }
        }
}

/* 3.4: flippers made of a few sprites whose tiles are always loaded (Crue Ball, Dragon's Revenge): drawn into the lines kept,
 * as Devil Crash's, in step with those in sight or with the keys. A look: its sprites, tiles, cells wide and tall, and their
 * place in the left flipper's box; the right one's is the same turned over in a box as wide */
typedef struct { int16_t tile; uint8_t wc, hc; int8_t x, y; } FlipPart;
typedef struct { int id, pal, wide, up, down, looks; FlipPart part[3][4]; struct { int8_t side; int16_t x, y; } at[8]; } FlipSet;
static const FlipSet FLIP_SETS[] = {
    { MDT_CRUE, 3, 48, 20, 24, 3,
      { { { 0x446, 4, 3, 0, 0 }, { 0x45C, 2, 2, 32, 8 } }, { { 0x43A, 4, 3, 0, -4 }, { 0x458, 2, 2, 32, -6 } },
        { { 0x42A, 4, 4, 0, -12 }, { 0x452, 2, 3, 32, -20 } } },
      { { 0, 94, 277 }, { 1, 176, 277 }, { 0, 101, 476 }, { 1, 171, 476 }, { 0, 104, 721 }, { 1, 168, 721 }, { -1, 0, 0 } } },
    { MDT_DRAGON, 2, 40, 12, 24, 2,
      { { { 0x2DD, 3, 3, 0, 0 }, { 0x2E6, 2, 2, 24, 8 } },
        { { 0x2EA, 3, 2, 16, -12 }, { 0x2F0, 2, 3, 0, -4 }, { 0x2F6, 2, 1, 16, 4 }, { 0x2F8, 1, 1, 16, 12 } } },
      { { 0, 214, 240 }, { 1, 278, 240 }, { 1, 309, 398 }, { 0, 165, 436 }, { 1, 235, 436 }, { 0, 177, 652 }, { 1, 237, 652 }, { -1, 0, 0 } } },
};
/* How a game's flippers are made of sprites, if that is known */
static const FlipSet *flip_set(const MdtProfile *p)
{
    for (size_t i = 0; i < sizeof FLIP_SETS / sizeof FLIP_SETS[0]; i++) if (FLIP_SETS[i].id == p->id) return &FLIP_SETS[i];
    return NULL;
}

/* The flippers out of view drawn from their patterns, moving with their keys at the game's speed */
static void draw_flip_set(MdTall *t, const Vdp *v, const FlipSet *f)
{
    int seen[2] = { -1, -1 };
    for (int k = 0, n = 0, max = v->h40 ? 80 : 64; k < max; k++) {
        uint16_t attr = md_vram16(v->sat + (uint32_t)n * 8 + 4);
        for (int i = 0; i < f->looks; i++) if ((attr & 0x7FF) == f->part[i][0].tile) seen[attr & 0x800 ? 1 : 0] = i;
        n = md_vram8(v->sat + (uint32_t)n * 8 + 3) & 0x7F;
        if (!n || n >= max) break;
    }
    int lines = t->wy1 - t->wy0;
    for (int s = 0; s < 2; s++) {
        if (seen[s] >= 0) t->flip[s] = seen[s];
        else if (t->key[s]) { if (t->flip[s] < f->looks - 1) t->flip[s]++; }
        else if (t->flip[s] > 0) t->flip[s]--;
    }
    for (int i = 0; f->at[i].side >= 0; i++) {
        int s = f->at[i].side, x = f->at[i].x, y = f->at[i].y;
        if (!t->known[y - t->wy0]) continue;                /* no table there yet */
        if (t->alive[y - t->wy0]) continue;                 /* an echo has them */
        for (int l = y - f->up - t->wy0; l < y + f->down - t->wy0; l++) {
            if (l < 0 || l >= lines) continue;
            uint8_t *o = t->spr_map + (size_t)l * MAPW;
            if (!t->spr_known[l]) { memset(o, 0, MAPW); t->spr_known[l] = 1; }
            memset(o + x - t->p->wx0, 0, (size_t)f->wide);
        }
        for (int k = 3; k >= 0; k--) {
            const FlipPart *q = &f->part[t->flip[s]][k];
            if (q->wc) keep_cells(t, q->tile, q->wc, q->hc, s, f->pal, s ? x + f->wide - q->x - q->wc * 8 : x + q->x, y + q->y);
        }
    }
}

/* a table's lines, from the record or (whole_line) the planes: at each pixel the first that has one of sprites, A, B (high priority), sprites, A, B
 * (low), else the backdrop. 3.10: in one pass, 16 pixels at once (it was a pass for each of the six, over the whole table: most
 * of the frame's time) */
typedef uint8_t U8x16 __attribute__((vector_size(16)));
/* Rows of the table's record turned into colours, with the sprites over them (the slowest loop: 16 pixels at once on ARM) */
static void draw_record(MdTall *t, const Vdp *v, bool sprites, int y0, int y1)
{
    static const uint8_t NONE[MAPW + 16];
    const MdtProfile *p = t->p;
    int dx = p->wx1 ? t->camx - p->wx0 : 0, top = table_top(p), x0 = p->wx1 ? 0 : p->tx0, x1 = p->wx1 ? map_cols(p) : p->tx1;
    int in0 = dx < x0 ? x0 : dx, in1 = dx + 320 > x1 ? x1 : dx + 320;       /* the columns in the camera's sight */
    uint32_t pal[64];
    memcpy(pal, v->pal, sizeof pal);
    pal[0] = v->backdrop;                                   /* (a pixel that is there is never colour 0 of its palette) */
#ifdef __aarch64__
    uint8x16x4_t tb, tg, tr;
    for (int k = 0; k < 4; k++) {
        uint8x16x4_t q = vld4q_u8((const uint8_t *)(pal + 16 * k));
        tb.val[k] = q.val[0];
        tg.val[k] = q.val[1];
        tr.val[k] = q.val[2];
    }
#endif
    for (int wl = y0 - hud_rows(t); wl < y1 - hud_rows(t); wl++) {
        size_t at = (size_t)wl * MAPW;
        const uint8_t *a = NONE, *b = NONE;
        uint8_t own_a[MAPW], own_b[MAPW];
        if (!p->streamed) { whole_line(t, v, wl, own_a, own_b); a = own_a; b = own_b; }
        else if (t->known[wl]) { a = t->map_a + at; b = t->map_b + at; }
        const uint8_t *s = sprites && t->spr_known[wl] ? t->spr_map + at : NONE;
        int line = wl + t->wy0 - t->cam;
        uint8_t mix[MAPW];
        if (sprites && line >= top && line < scr_end(p) && !t->alive[wl]) {     /* the screen's; beside it, those last seen, */
            const uint8_t *live = t->spr_live + (size_t)line * MAPW;            /* under one that goes on past its edge */
            for (int x = x0; x < x1; x++) mix[x] = live[x] ? live[x] : s[x];
            if (in1 > in0) memcpy(mix + in0, live + in0, (size_t)(in1 - in0));
            s = mix;
        }
        uint32_t *o = t->pic + (size_t)(hud_rows(t) + wl) * t->w;
        for (int x = x0; x < x1; x += 16) {
            U8x16 A = { 0 }, B = { 0 }, S = { 0 };
            size_t n = x1 - x < 16 ? (size_t)(x1 - x) : 16;
            if (n == 16) { memcpy(&A, a + x, 16); memcpy(&B, b + x, 16); memcpy(&S, s + x, 16); }
            else { memcpy(&A, a + x, n); memcpy(&B, b + x, n); memcpy(&S, s + x, n); }
            U8x16 ha = (U8x16)(A >= 0x80), hb = (U8x16)(B >= 0x80), hs = (U8x16)(S >= 0x80);
            U8x16 as = (U8x16)(A != 0), ss = (U8x16)(S != 0);
            U8x16 low = (S & ss) | (~ss & ((A & as) | (~as & B)));
            U8x16 r = (S & hs) | (~hs & ((A & ha) | (~ha & ((B & hb) | (~hb & low)))));
            uint8_t c[16];
            r &= 0x3F;
#ifdef __aarch64__
            if (n == 16) {                                  /* 4.1: 16 colours looked up at once, each of their bytes in a table of 64 */
                uint8x16x4_t out = { { vqtbl4q_u8(tb, (uint8x16_t)r), vqtbl4q_u8(tg, (uint8x16_t)r), vqtbl4q_u8(tr, (uint8x16_t)r), vdupq_n_u8(0) } };
                vst4q_u8((uint8_t *)(o + x), out);
                continue;
            }
#endif
            memcpy(c, &r, 16);
            for (size_t k = 0; k < n; k++) o[x + (int)k] = pal[c[k]];
        }
    }
}

/* A piece of the console's own picture copied into ours */
static void copy_screen(MdTall *t, int sx0, int sy0, int w, int h, int dx, int dy)
{
    int sw, sh, stride;
    const uint32_t *s = md_screen(&sw, &sh, &stride);
    if (!s) return;
    int x0 = 0, x1 = w;                                     /* 5.4: what is on both, then row by row */
    if (sx0 + x0 < 0) x0 = -sx0;
    if (dx + x0 < 0) x0 = -dx;
    if (sx0 + x1 > sw) x1 = sw - sx0;
    if (dx + x1 > t->w) x1 = t->w - dx;
    for (int y = 0; y < h; y++) {
        if (sy0 + y < 0 || sy0 + y >= sh || dy + y < 0 || dy + y >= t->h) continue;
        const uint32_t *from = s + (size_t)(sy0 + y) * stride + sx0;
        uint32_t *o = t->pic + (size_t)(dy + y) * t->w + dx;
        for (int x = x0; x < x1; x++) o[x] = from[x] & 0xFFFFFFu;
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

/* 3.16: Devil Crash's bonus stages in FULL WIDTH, as its table: alone, 256 wide, their name in the middle of the bar above (it is
 * from column 52 to 268 of 320), the panel that says which of them are done left out (the table's row has it) */
static void stage_picture(MdTall *t)
{
    const MdtProfile *p = t->p;
    int sw, sh, stride;
    const uint32_t *s = md_screen(&sw, &sh, &stride);
    if (!s || sw < 320 || sh < 224) { screen_picture(t); return; }
    t->w = p->tx1;
    t->h = 224;
    copy_screen(t, 32, 0, t->w, p->hud_h, 0, 0);
    copy_screen(t, 0, p->hud_h, t->w, t->h - p->hud_h, 0, p->hud_h);
}

/* the rows above the table: plane A's top lines, as the screen shows them, on black (and the sprites there) */
static void hud_plane_a(MdTall *t, const Vdp *v)
{
    const MdtProfile *p = t->p;
    for (int y = 0; y < p->hud_h; y++) {
        uint32_t *o = t->pic + (size_t)y * t->w;
        memset(o, 0, (size_t)t->w * sizeof(uint32_t));
        o += (t->w - 320) / 2;
        uint8_t a[320];
        plane_row(v, v->base_a, v->hs_a, v->vs_a, 0, 320, y, a);
        for (int x = 0; x < 320; x++) o[x] = a[x] ? v->pal[a[x] & 0x3F] : 0;
    }
}

/* the fixed rows under the table (3.4), 320 wide: in the middle, their edges repeated beside them */
static void hud_under(MdTall *t)
{
    const MdtProfile *p = t->p;
    int y0 = t->h - p->hud_bot, x0 = (t->w - 320) / 2;
    copy_screen(t, 0, scr_end(p), 320, p->hud_bot, x0, y0);
    for (int y = y0; y < t->h; y++) {
        uint32_t *o = t->pic + (size_t)y * t->w;
        for (int x = 0; x < x0; x++) o[x] = o[x0 + ((x - x0) % 8 + 8) % 8];
        for (int x = x0 + 320; x < t->w; x++) o[x] = o[x0 + 312 + (x - x0 - 320) % 8];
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

/* Devil Crash's panel in one row under the score bar (3.2; it stood beside the table, then slid over it as it changed): B.P,
 * B.T, B.M with their numbers, then STAGE and the numbers of the six bonus stages, lit once entered. Its own cells of the
 * window's map (the panel is its columns 32-39), without the sprites that pass over it */
static void panel_row(MdTall *t, const Vdp *v)
{
    int y0 = t->p->hud_h, y = y0 + 2;
    uint32_t *o = t->pic + (size_t)y0 * t->w;
    for (int i = 0; i < PANEL_ROW * t->w; i++) o[i] = 0;
    uint32_t base = (uint32_t)(md_vdp_reg(3) & 0x3C) << 10;
#define CELL(cx, cy) md_vram16(base + (uint32_t)((cy) * 64 + 32 + (cx)) * 2)
    static const struct { uint8_t row; int16_t name, end; } VAL[3] = { { 4, 5, 63 }, { 7, 73, 122 }, { 10, 132, 170 } };
    for (int k = 0; k < 3; k++) {
        for (int c = 0; c < 3; c++) draw_cell(t, v, CELL(1 + c, VAL[k].row), VAL[k].name + c * 8, y, 0, t->w, y, y + 8);
        for (int c = 0; c < 5; c++)                         /* its number, set right: the clear cells before it show nothing */
            draw_cell(t, v, CELL(1 + c, VAL[k].row + 1), VAL[k].end - 40 + c * 8, y, VAL[k].name + 24, VAL[k].end, y, y + 8);
    }
    for (int c = 0; c < 4; c++) draw_cell(t, v, CELL(2 + c, 15), 176 + c * 8, y, 0, 208, y, y + 8);      /* STAGE */
    for (int n = 0; n < 6; n++) draw_cell(t, v, CELL(5, 16 + 2 * n), 208 + n * 7, y, 208, t->w, y, y + 8);
#undef CELL
    o += (size_t)(PANEL_ROW - 1) * t->w;                    /* the bar's own line under it */
    uint32_t line = v->pal[0];
    int sw, sh, stride;
    const uint32_t *s = md_screen(&sw, &sh, &stride);
    if (s && sh > y0) line = s[(size_t)(y0 - 2) * stride + 60] & 0xFFFFFFu;
    for (int x = 0; x < t->w; x++) o[x] = line;
}

/* 5.5: Devil Crash's panel beside the table, from its own cells of the window (up to 5.4 copied from the screen, with what passed over
 * it: the right half of the plunger's steam stood up there, the ball's lane 470 lines below), its frame going on down to the table's
 * last line where the screen had no more of it, on the dark bricks of the table's wall. Then what the table has there: the steam */
static void panel_column(MdTall *t, const Vdp *v)
{
    enum { FIRST = 3, LAST = 27, W = 64 };                  /* the panel's rows of the window */
    int x0 = t->p->tx1, y0 = hud_rows(t), rows = (t->h - y0) / 8;
    uint32_t base = (uint32_t)(md_vdp_reg(3) & 0x3C) << 10;
#define CELL(cx, cy) md_vram16(base + (uint32_t)((cy) * 64 + 32 + (cx)) * 2)
    for (int y = y0; y < t->h; y++) for (int x = 0; x < W; x++) t->pic[(size_t)y * t->w + x0 + x] = v->backdrop;
    /* the bricks: two patterns in turn, as the wall right of the table has them, at half their light */
    uint32_t *wall = t->pic + (size_t)(y0 + (LAST + 1 - FIRST) * 8) * t->w;
    int walled = t->h - y0 - (LAST + 1 - FIRST) * 8;
    for (int r = 0; r < 2 && walled >= 16; r++)
        for (int c = 0; c < 8; c++) draw_cell(t, v, (r + c) & 1 ? 0xC13D : 0xC14D, x0 + c * 8, (int)((wall - t->pic) / t->w) + r * 8, 0, t->w, 0, t->h);
    for (int y = 0; y < 16 && y < walled; y++)
        for (int x = x0; x < x0 + W; x++) wall[(size_t)y * t->w + x] = wall[(size_t)y * t->w + x] >> 1 & 0x7F7F7F;
    for (int y = 16; y < walled; y++) memcpy(wall + (size_t)y * t->w + x0, wall + (size_t)(y - 16) * t->w + x0, W * sizeof(uint32_t));
    for (int r = 0; r < rows; r++) {
        int row = FIRST + r, y = y0 + r * 8;
        bool below = row > LAST, floor = below && r == rows - 1;
        /* its sides repeat from row 12, a corner, to 26; the last row closes it */
        if (below) row = floor ? LAST : 12 + (row - LAST) % 15;
        for (int c = 0; c < 8; c++) {
            if (below && !floor && c > 0 && c < 7) continue;
            if (below) for (int k = 0; k < 8; k++) for (int x = 0; x < 8; x++) t->pic[(size_t)(y + k) * t->w + x0 + c * 8 + x] = v->backdrop;
            draw_cell(t, v, CELL(c, row), x0 + c * 8, y, 0, t->w, 0, t->h);
        }
    }
#undef CELL
    for (int wl = 0; wl < t->wy1 - t->wy0; wl++) {
        const uint8_t *s = t->spr_map + (size_t)wl * MAPW + x0;
        uint32_t *o = t->pic + (size_t)(y0 + wl) * t->w + x0;
        for (int x = 0; x < W; x++) if (s[x]) o[x] = v->pal[s[x] & 0x3F];
    }
}

void mdt_set_wide(MdTall *t, bool on) { t->wide = on; }

/* the camera: the table's line at the top of the screen */
static int camera(const MdtProfile *p, const Vdp *v)
{
    int vs = p->vs_plane ? v->vs_b : v->vs_a;
    if (!p->cam_ram) return vs;
    int c = (int16_t)md_ram16(p->cam_ram);
    return c + (int8_t)(vs - p->cam_plane - c);             /* the word may be a frame ahead of the scroll */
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
    const int was = t->cam;
    int lo = t->wy0 - table_top(p), hi = t->wy1 - scr_end(p), cam = t->cam, dir = -1, hold = 0;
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
        t->cam = camera(p, &v);
        if (k >= 2 && on_table(p)) record(t, &v);
    }
    md_state_load(st);
    free(st);
    t->cam = was;
    memset(t->fresh, 0, (size_t)max_lines(p));             /* no picture before a game: the game's own */
}

/* 3.4: the same for a game that draws its rows as the ball takes the camera along (Crue Ball): the ball taken up to the top and
 * down again, a few lines a frame, on the machine as it waits; then the machine put back */
static void ball_ride(MdTall *t)
{
    const MdtProfile *p = t->p;
    size_t n = md_state_size();
    uint8_t *st = (uint8_t *)malloc(n);
    if (!st) return;
    md_state_save(st);
    int16_t snd[2048];
    const int was = t->cam, start = (int16_t)md_ram16(p->ball_y);
    int y = start, dir = -4;
    for (int k = 0; k < 900; k++) {
        y += dir;
        if (y <= p->ball_top) { y = p->ball_top; if ((int)t->cam <= t->wy0) dir = 4; }
        if (dir > 0 && y >= start) break;
        md_ram_write16(p->ball_y, (uint16_t)(int16_t)y);
        md_ram_write16(p->ball_vy, 0);
        md_ram_write16(p->ball_vy + 2, 0);
        md_set_pad(0);
        md_run_frame();
        while (md_audio_read(snd, 1024) > 0) {}
        if (!on_table(p)) break;
        Vdp v;
        vdp_read(&v);
        t->cam = camera(p, &v);
        record(t, &v);
    }
    md_state_load(st);
    free(st);
    t->cam = was;
    memset(t->fresh, 0, (size_t)max_lines(p));
}

/* Whether parts of the table are still unknown, and the ball at rest, so that a sweep can be made unseen */
static bool sweep_due(MdTall *t)
{
    const MdtProfile *p = t->p;
    if ((!p->sweep_ram[0] && !p->ball_y) || t->swept) return false;
    if (p->ball_y ? t->settle < p->settle + 8 || t->steady < 8 || md_ram16(p->ball_y) < 720 : t->settle < p->settle + 400 || t->steady < 60) return false;    /* (3.6: the echoes have shown it all by then, but on a slow phone) */
    t->swept = true;                                        /* once a table */
    for (int l = 0; l < cache_lines(t); l++)
        if (!t->known[l]) return true;
    return false;
}

/* What an echo's machine shows, as colour numbers with their place on the table */
bool mdt_lines(const MdtProfile *p, const uint16_t *skip, int nskip, MdtLines *o)
{
    int there = o->table ? o->there + 1 : 0, was = o->cam;
    o->table = false;
    if (!on_table(p)) return false;
    MdTall t = { 0 };                                       /* what sprite_layer reads */
    Vdp v;
    vdp_read(&v);
    t.p = p;
    t.spr_live = o->s;
    o->slot = p->var_addr ? md_ram8(p->var_addr) % MDT_SLOTS : 0;
    o->cam = t.cam = camera(p, &v);
    o->there = abs(o->cam - was) > 36 ? 0 : there;
    t.camx = (-(p->vs_plane ? v.hs_b : v.hs_a) % (v.pw * 8) + v.pw * 8) % (v.pw * 8);
    if (p->wx1 && t.camx > v.pw * 8 - 32) t.camx -= v.pw * 8;
    o->camx = t.camx;
    /* the table goes on under Psycho Pinball's display: from the screen's line 16 its rows are always there */
    o->top = p->top_rows_reg && table_top(p) > 16 ? 16 : table_top(p);
    o->bot = scr_end(p);
    lines_top = o->top;
    for (int s = o->top; p->streamed && s < o->bot; s++) {
        uint8_t *a = o->a + (size_t)s * MAPW, *b = o->b + (size_t)s * MAPW;
        table_row(p, &v, s, a, b);
    }
    skip_tile = skip;
    skip_n = nskip;
    sprite_layer(&t, &v, false);
    skip_n = lines_top = 0;
    if (p->id == MDT_DEVIL) {
        objects_read(o->obj);
        if (o->pat) md_vram_copy(o->pat, MDT_BANK_TILE * 32, MDT_BANK_SIZE);
    }
    o->table = o->fresh = true;
    return true;
}

/* Whether all these rows are moving now (seen by the game or by an echo), not kept from before */
bool mdt_alive(const MdTall *t, int y0, int y1)
{
    if (!t->table || !t->alive) return false;
    y0 -= hud_rows(t);
    y1 -= hud_rows(t);
    if (y0 < 0 || y1 > t->wy1 - t->wy0) return false;
    for (int l = y0; l < y1; l++) if (!t->alive[l]) return false;
    return true;
}

/* 3.6: what the echoes show now, in the record: each line from the one that has it furthest from the edges of its screen, but
 * the lines in the camera's sight. Those near its edges too, away from the ball: the games leave out what is half off their
 * screen (Dragon's Revenge: the head in the middle of the table, cut in two) */
#define EDGE 48
/* The lines the echoes saw go in the table's record, each from the echo that has it the furthest from its edges */
static void merge_echoes(MdTall *t)
{
    const MdtProfile *p = t->p;
    int cols = map_cols(p), top = table_top(p), bot = scr_end(p);
    memset(t->alive, 0, (size_t)max_lines(p));
    if (!t->nechoes) return;
    for (int wl = 0; wl < t->wy1 - t->wy0; wl++) {
        int s = wl + t->wy0 - t->cam;
        if (s >= top && s < bot && ((s >= top + EDGE && s < bot - EDGE) || t->by_ball[s])) continue;
        const MdtLines *e = NULL;
        int far = -1;
        for (int i = 0; i < t->nechoes; i++) {
            const MdtLines *q = t->echo[i];
            int l = wl + t->wy0 - q->cam, d = l - q->top < q->bot - 1 - l ? l - q->top : q->bot - 1 - l;
            if (q->slot == t->slot && d > far) { far = d; e = q; }
        }
        if (!e) continue;
        if (!e->fresh && t->known[wl] && t->spr_known[wl]) { t->alive[wl] = 1; continue; }     /* as it was put there */
        size_t o = (size_t)wl * MAPW, q = (size_t)(wl + t->wy0 - e->cam) * MAPW;
        if (p->streamed) {
            memcpy(t->map_a + o, e->a + q, (size_t)cols);
            memcpy(t->map_b + o, e->b + q, (size_t)cols);
            if (!t->known[wl]) { t->known[wl] = 1; t->memo_changed = true; }
        }
        int dx = p->wx1 ? e->camx - p->wx0 : 0, x0 = dx < 0 ? 0 : dx, x1 = dx + 320 > cols ? cols : dx + 320;
        if (!t->spr_known[wl]) memset(t->spr_map + o, 0, MAPW);
        memcpy(t->spr_map + o + x0, e->s + q + x0, (size_t)(x1 - x0));
        t->spr_known[wl] = 1;
        t->alive[wl] = 1;
    }
}

/* 3.9: Devil Crash keeps all its objects in a table of its memory, $60 bytes each from $FFB9A0 (the first, the ball), and works
 * out for each, seen or not, the sprite it is: +$20 y and +$26 x on the screen (as in the sprite list), +$22 its size, +$24 its
 * tile and colours. So the creatures out of the camera's sight are drawn from there: the same ones, where they are. (An echo's
 * went their own way, and jumped each time the camera came to them or left them: the user's video.)
 * +$02: the parts of the table where it keeps moving, one bit each; $F everywhere (the skeletons, the flippers). Elsewhere it
 * waits as it is; one of a part where the ball has not been yet has no look */
static void objects_read(MdtObj *o)
{
    for (int i = 0; i < MDT_OBJS; i++, o++) {
        uint32_t a = 0xFFB9A0 + (uint32_t)i * 0x60;
        uint8_t kind = md_ram8(a + 3);
        o->kind = md_ram16(a) ? kind : 0xFF;
        o->parts = md_ram8(a + 2) & 15;
        o->y = (int16_t)(md_ram16(a + 0x20) - 128);
        o->size = md_ram8(a + 0x22) & 15;
        o->attr = md_ram16(a + 0x24);
        o->x = (int16_t)((md_ram16(a + 0x26) & 0x1FF) - 128);
    }
}

/* how many of the screen's sprites these objects are */
static int objects_fit(const Vdp *v, const MdtObj *o)
{
    int n = 0;
    for (int k = 0, link = 0; k < 80; k++) {
        uint32_t a = v->sat + (uint32_t)link * 8;
        int y = (md_vram16(a) & 0x3FF) - 128, x = (md_vram16(a + 6) & 0x1FF) - 128, attr = md_vram16(a + 4);
        for (int i = 0; attr && i < MDT_OBJS; i++) if (o[i].attr == attr && o[i].x == x && o[i].y == y && o[i].kind != 0xFF) { n++; break; }
        link = md_vram8(a + 3) & 0x7F;
        if (!link) break;
    }
    return n;
}

/* the objects of the whole table; those in the camera's sight as the sprite list has them */
static void draw_objects(MdTall *t, const Vdp *v)
{
    const MdtProfile *p = t->p;
    int lines = t->wy1 - t->wy0, top = table_top(p), bot = scr_end(p);
    memset(t->spr_map, 0, (size_t)lines * MAPW);
    memset(t->spr_known, 1, (size_t)lines);
    /* a frame the game was too slow for: its sprites are still those of the objects two frames before */
    const MdtObj *obj = objects_fit(v, t->obj_old) > objects_fit(v, t->obj) ? t->obj_old : t->obj;
    for (int i = MDT_OBJS - 1; i >= 0; i--) {
        const MdtObj *o = &obj[i];
        if (o->kind == 0xFF) continue;
        int cam = t->cam, h = ((o->size & 3) + 1) * 8;
        bool seen = o->y + h > top && o->y < bot;
        /* the lamps (their colours go round) and what turns at the top wait where the ball is not, and what the ball has never been
         * near has no look: an echo's are awake there. They do not go from place to place, so nothing jumps */
        if (!seen && o->parts != 15 && (!o->attr || o->kind == 0x2F || o->kind == 0x24))
            for (int e = 0; e < t->nechoes; e++) {
                const MdtLines *l = t->echo[e];
                const MdtObj *q = &l->obj[i];
                if (q->kind != o->kind || q->y + h <= l->top || q->y >= l->bot) continue;
                o = q;
                cam = l->cam;
                break;
            }
        if (!o->attr) continue;
        if (!seen && o->kind == 0x35 && o->size == 15) continue;    /* the plunger's side door, not made yet: never on the screen so */
        pat_bank = seen ? NULL : bank_of(t, o->y + cam, h);
        if (!seen && !pat_bank && (o->attr & 0x7FF) >= MDT_BANK_TILE) continue;     /* its patterns not known yet: not wrong ones */
        put_sprite(t->spr_map, o->x, o->y + cam - t->wy0, o->size, o->attr, 0, lines, 320);
    }
    pat_bank = NULL;
    for (int y = top; y < bot; y++) {
        int wl = t->cam + y - t->wy0;
        if (wl >= 0 && wl < lines) memcpy(t->spr_map + (size_t)wl * MAPW, t->spr_live + (size_t)y * MAPW, 320);
    }
}

/* 4.1: what this frame's table is drawn from, for more of its rows once it is made (mdt_rows) */
static struct { Vdp v; bool bare; } now;

/* 4.1: where a part of the table is shown (a handheld: four slow processors), the rows of a job are shared by three threads: the screen's
 * lines recorded, the picture's rows drawn. Each has its own rows, and only reads the rest */
#define HANDS 3
typedef struct { MdTall *t; const Vdp *v; bool rec; int y0, y1; } Rows;
/* Some rows recorded or drawn, on one of the threads */
static void rows_job(void *job)
{
    const Rows *k = (const Rows *)job;
    if (k->rec) record_lines(k->t, k->v, k->y0, k->y1); else draw_record(k->t, k->v, !now.bare, k->y0, k->y1);
}

/* Rows recorded or drawn by several threads at once; few of them: by this one alone */
static void share(MdTall *t, const Vdp *v, bool rec, int y0, int y1)
{
    Rows k[HANDS];
    int n = t->row1 == 0 || y1 - y0 < 48 ? 1 : HANDS;
    for (int i = 0; i < n; i++) k[i] = (Rows){ t, v, rec, y0 + (y1 - y0) * i / n, y0 + (y1 - y0) * (i + 1) / n };
    if (n > 1 && !hands.open) crew_open(&hands, rows_job);
    for (int i = 1; i < n; i++) crew_job(&hands, &k[i]);
    crew_start(&hands);
    rows_job(&k[0]);
    crew_finish(&hands);
}

/* the lines the screen shows now, recorded (record) */
static void record(MdTall *t, const Vdp *v)
{
    share(t, v, true, table_top(t->p), scr_end(t->p));
    t->memo_changed = true;
}

/* Rows of the picture */
static void draw_rows(MdTall *t, int y0, int y1)
{
    const MdtProfile *p = t->p;
    const Vdp *v = &now.v;
    if (y1 <= y0) return;
    if (!p->wx1 && (p->tx0 > 0 || p->tx1 < t->w))           /* it does not fill its rows */
        for (size_t i = (size_t)y0 * t->w, n = (size_t)y1 * t->w; i < n; i++) t->pic[i] = v->backdrop;
    share(t, v, false, y0, y1);
}

/* 4.1: more rows of this frame's picture, when the view shown moves past those drawn */
void mdt_rows(MdTall *t, int y0, int y1)
{
    if (!t->p || !t->table) return;
    int top = hud_rows(t), end = top + t->wy1 - t->wy0;
    if (y0 < top) y0 = top;
    if (y1 > end) y1 = end;
    if (y1 <= y0) return;
    if (t->drawn1 <= t->drawn0) t->drawn0 = t->drawn1 = y0;
    if (y0 < t->drawn0) { draw_rows(t, y0, t->drawn0); t->drawn0 = y0; }
    if (y1 > t->drawn1) { draw_rows(t, t->drawn1, y1); t->drawn1 = y1; }
}

/* (Psycho Pinball: its score, at the top. Devil Crash without its panel beside the table, 4.3: its score, and the window under it that has its
 * bonus count now and then; with it, all of the console's lines) */
int mdt_unseen(const MdTall *t)
{
    const MdtProfile *p = t->p;
    if (p && p->id == MDT_DEVIL && t->table && !t->left && t->wide) {
        int window = md_vdp_reg(18) & 0x80 ? 0 : (md_vdp_reg(18) & 0x1F) * 8;
        return window > p->hud_h ? window : p->hud_h;
    }
    if (!p || !t->table || t->left || !p->streamed || p->hud_bot || p->tx0 > 0 || p->tx1 < 320) return -1;
    return p->hud_from_a ? 0 : p->hud_h;
}

/* After each frame of the console: is this a table? where is the camera? Then the whole table's picture */
void mdt_frame(MdTall *t)
{
    const MdtProfile *p = t->p;
    if (!t->pic) return;
    if (mdt_unseen(t) >= 0 && !on_table(p)) { t->left = true; return; }     /* 4.1: no picture of the console for this one */
    t->left = false;
    if (!p || !on_table(p)) {
        t->table = t->have_obj = false;
        t->settle = 0;
        t->stage = p && stage_now(t);
        if (t->wide && t->stage) stage_picture(t);
        else screen_picture(t);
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
    t->stage = false;
    t->settle++;
    int cam = camera(p, &v);
    t->camx = (-(p->vs_plane ? v.hs_b : v.hs_a) % (v.pw * 8) + v.pw * 8) % (v.pw * 8);
    if (p->wx1 && t->camx > v.pw * 8 - 32) t->camx -= v.pw * 8;   /* a little left of the plane's first column */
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
    t->w = alone ? p->tx1 : map_cols(p);
    t->h = hud_rows(t) + t->wy1 - t->wy0 + p->hud_bot;
    uint32_t *o = t->pic;
    int top_row = hud_rows(t), end_row = top_row + t->wy1 - t->wy0;
    for (size_t i = 0, n = (size_t)t->w * top_row; i < n; i++) o[i] = v.backdrop;
    for (size_t i = (size_t)t->w * end_row, n = (size_t)t->w * t->h; i < n; i++) o[i] = v.backdrop;
    sprite_layer(t, &v, rec);
    if (p->id != MDT_DEVIL) merge_echoes(t);
    else {
        if (!t->have_obj) { objects_read(t->obj); memcpy(t->obj_old, t->obj, sizeof t->obj); }
        banks_keep(t);
        draw_objects(t, &v);
        memcpy(t->obj_old, t->obj, sizeof t->obj);
        objects_read(t->obj);                               /* (of the next frame: the list is sent as the screen ends) */
        t->have_obj = true;
    }
    if (flip_set(p)) draw_flip_set(t, &v, flip_set(p));
    int mid = cam + (table_top(p) + scr_end(p)) / 2 - t->wy0;
    bool bare = p->streamed && mid >= 0 && mid < cache_lines(t) && !t->known[mid];   /* 3.4: no sprites over no table */
    now.v = v;
    now.bare = bare;
    t->drawn0 = t->drawn1 = 0;
    if (t->row1 == 0) mdt_rows(t, 0, t->h);
    else if (t->row1 > 0) {                                 /* 4.1: those shown, and the camera's (flip_keep looks at them) */
        int c0 = top_row + cam + table_top(p) - t->wy0, c1 = top_row + cam + scr_end(p) - t->wy0;
        mdt_rows(t, t->row0 < c0 ? t->row0 : c0, t->row1 > c1 ? t->row1 : c1);
    }
    /* the fixed displays, as the screen shows them: the rows above the table, the panel beside it */
    if (p->hud_from_a) hud_plane_a(t, &v);
    else if (alone) { hud_narrow(t); panel_row(t, &v); }
    else {                                                 /* the window's lines; under a smaller one: black */
        int top = table_top(p) < hud_rows(t) ? table_top(p) : hud_rows(t);
        copy_screen(t, 0, 0, 320, top, 0, 0);
        for (int y = top; y < hud_rows(t); y++) memset(o + (size_t)y * t->w, 0, (size_t)t->w * sizeof(uint32_t));
    }
    if (p->id == MDT_DEVIL && md_vdp_reg(18) * 8 > p->rec_top && (!t->made || md_vdp_reg(18) * 8 < t->made))     /* its bonus count, where the screen has it */
        copy_screen(t, 0, p->rec_top, p->tx1, md_vdp_reg(18) * 8 - p->rec_top, 0, hud_rows(t) + cam + p->rec_top - t->wy0);
    if (p->tx1 < 320 && !alone) panel_column(t, &v);
    if (p->tx0 > 0) {
        int top = table_top(p);
        copy_screen(t, 0, top, p->tx0, 224 - top, 0, hud_rows(t));
    }
    if (p->hud_bot) hud_under(t);
    if (p->streamed && rec && sweep_due(t)) { if (p->ball_y) ball_ride(t); else sweep(t); }
}

/* The size the screen is laid out for: the table's, on every screen of the game, so that nothing jumps */
void mdt_layout_size(const MdTall *t, int *w, int *h)
{
    *w = *h = 0;
    if (!t->p) return;
    *w = t->wide && t->p->tx1 < 320 ? t->p->tx1 : map_cols(t->p);
    *h = hud_rows(t) + t->wy1 - t->wy0 + t->p->hud_bot;
}

/* The rows that scroll with the ball, and whether the table's art goes to each edge of the picture */
bool mdt_edges(const MdTall *t, int *y0, int *y1, bool *left, bool *right)
{
    if (!t->p || !t->table) return false;
    *y0 = hud_rows(t);
    *y1 = t->h - t->p->hud_bot;
    *left = t->p->tx0 == 0;
    *right = t->p->tx1 == 320;                         /* Devil Crash: its panel on the right */
    return true;
}

/* The part of the picture the console itself shows */
bool mdt_live_rect(const MdTall *t, int *x0, int *y0, int *x1, int *y1, int *table)
{
    if (!t->p || !t->table) return false;
    const MdtProfile *p = t->p;
    *x0 = p->wx1 ? t->camx - p->wx0 : 0;
    *x1 = p->wx1 ? *x0 + 320 : t->w;
    *y0 = hud_rows(t) + t->cam + table_top(p) - t->wy0;
    *y1 = hud_rows(t) + t->cam + scr_end(p) - t->wy0;
    *table = t->slot;
    return true;
}

/* The row the view follows: the middle of what the console itself shows */
int mdt_focus_y(const MdTall *t)
{
    if (!t->p || !t->table) return -1;
    int top = table_top(t->p);
    int y = hud_rows(t) + t->cam + (top + scr_end(t->p)) / 2 - t->wy0;
    int h = hud_rows(t) + t->wy1 - t->wy0;
    return y < 0 ? 0 : y >= h ? h - 1 : y;
}

/* Not used: the buttons are translated in pinball.c (md_buttons) */
uint16_t mdt_map_buttons(const MdTall *t, uint8_t gb_buttons)
{
    (void)t;
    (void)gb_buttons;
    return 0;
}
