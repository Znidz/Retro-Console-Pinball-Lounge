/*
 * srp.h - Super Robot Pinball (Game Boy Color, Banpresto / Jupiter 1999): the whole table on one screen.
 *
 * The game keeps its table as one tile map in work RAM: bank 2 holds the tile numbers and bank 3
 * the attributes, 32 tiles per row, and the table is its first 50 rows (26 tiles wide, 208 x 400
 * pixels). The screen is a 160 x 144 window onto it: the game copies the rows that come in view into
 * the video memory as the camera moves (HDMA), and draws the objects (the ball, the flippers, ...)
 * as sprites only when the visibility test at $2332 says they are in the window. The camera is
 * (wCamX, wCamY) = ($C50F, $C511), 16 bits each, in table pixels: the scroll registers are
 * SCX = camX, SCY = (camY - 160) mod 256 (as measured against the real screen: tools/srpmatch).
 *
 * This module draws the whole table from that map, with a list of sprites in table coordinates.
 */
#ifndef SRP_H
#define SRP_H

#include "../core/gbc.h"
#include "kirby.h"
#include "mermaid.h"

#define SRP_TABLE_W   208
#define SRP_TABLE_H   400
#define SRP_MAP_ROWS  128       /* rows of the map in work RAM (the table is the first 50) */
#define SRP_MAP_TILES 0x2000    /* bank 2 (tile numbers) at wram[2 << 12], bank 3 (attributes) at wram[3 << 12] */

#define SRP_W_CAMX    0xC50F    /* 16 bits */
#define SRP_W_CAMY    0xC511    /* 16 bits */
#define SRP_W_BONUS   0xCBAD    /* 0 on the table, $FF on the corridor bonus stage, which has its own map in the same buffer */
#define SRP_W_LIMX    0xC51F    /* the camera's furthest x and y for the board (16 bits each) */
#define SRP_W_LIMY    0xC521
#define SRP_OAM_BUF   0xC100    /* the game's sprite list ($A0 bytes), copied to the OAM at each VBlank */

typedef struct {
    int16_t x, y;               /* top-left of the sprite in table pixels */
    uint8_t tile, attr;         /* OAM bytes 2 and 3 */
} SrpSprite;

/* ----- the runtime: the game's own drawing of objects, seen through the whole table -----
 *
 * The game builds its sprite list with two routines in bank 0: the visibility test `$2332` (BC, DE:
 * world x, y; H, L: margins; carry set: outside the 160 x 144 window; else B, C: the screen position)
 * and the writer `$2226` (BC: the screen position; HL, D, A: the picture; it appends sprites to the
 * list at $C100, the index at $CB71). Objects outside the window are not drawn at all (the flippers
 * while the ball is at the top). With the runtime on a table, the test takes the whole table for its
 * window (the position it returns is the world position's low bytes) and the writer's output is taken
 * out of the list and kept in table coordinates, the game's own list left as it was.
 *
 * 3.12: the animated objects ($1F5F: the robots of a battle, their shots, the explosions) do not go through $2226: the
 * routine makes the test, if the object is on the table and not on the screen (bit 5 of its first byte), and writes the
 * sprites itself. Left in the game's list they were taken for the screen's: as far down the table as the camera was.
 *
 * A write belongs to the last test only if the same routine makes both (checked over a million frames: then its place is
 * the one the test returned, to the pixel). The one exception is the opening of a battle (WARNING, the two halves of the
 * capsule, the sparks): it asks whether the middle is in view, and works out B itself, a place on the screen. */
#define SRP_MAX_SPR 96

typedef struct {
    GBC *g;
    int miss;                    /* frames in a row that did not look like the table (srp_run_frame) */
    bool table;                  /* the screen shows the table (decided at the end of each frame) */
    bool observe;                /* tools: the game's own visibility test and sprite list stay in charge; the
                                  * runtime only notes the world positions (the game plays exactly as without it) */
    int calls;                   /* visibility tests in the frame being run */
    bool wvalid;                 /* the last test passed and its sprites are not written yet */
    int wx, wy;                  /* its world position */
    uint8_t sx, sy;              /* what it returned: B, C */
    uint16_t tsp, tret;          /* who asked: the stack and the place in the ROM */
    bool played;                 /* the test was for an animated object ($1F5F), which writes its sprites itself */
    int from;                    /* ... the first of them in the game's list, -1: not yet */
    SrpSprite spr[SRP_MAX_SPR];  /* the list being written: the game may take two frames over one (3.12: half of the objects were missing) */
    int nspr, open;              /* ... for so many frames */
    bool closed;                 /* it was finished in this frame: the game's $07A7 */
    SrpSprite pend[SRP_MAX_SPR]; /* the last one finished */
    int npend;
    SrpSprite next[SRP_MAX_SPR]; /* finished in this frame */
    int nnext;
    SrpSprite last[SRP_MAX_SPR]; /* the frame before that one: what goes with the picture of the screen, which the game
                                  * shows with its list of objects one frame late (the OAM is copied at the VBlank) */
    int nlast;
    uint8_t map[2][50 * 32];     /* the table's map (tiles, attributes) as the frame began: the one the screen shows (3.12) */
    uint32_t *work;                   /* the picture being made */
    int held;                         /* frames the last picture has been kept for (srp_compose) */
    uint8_t bgpal_hist[2][64];   /* the background palettes at the end of this frame and the one before (a fade) */
    int hist_n;
    bool plain;                  /* not Super Robot Pinball: a game played on its own 160 x 144 screen (srp_init_plain) */
    bool field;                  /* plain: a screen with flippers (the pinball controls) */
    Kirby *kirby;                /* plain: Kirby's Pinball Land, its whole table (kirby.h) */
    Mermaid *mer;                /* plain: The Little Mermaid II, its whole table (mermaid.h, 3.0) */
} Srp;

void srp_init_plain(Srp *srp, GBC *g);         /* another game: its own screen, or Kirby's, Gator's, Mermaid's modules */
void srp_free(Srp *srp);
void srp_init(Srp *srp, GBC *g);               /* installs the hooks (once per machine) */
void srp_run_frame(Srp *srp);                  /* gbc_run_frame, then what the frame drew */
void srp_board_size(const GBC *g, int *w, int *h);   /* the part of the map the board uses (<= SRP_TABLE_W x SRP_TABLE_H) */
bool srp_on_table(const GBC *g);               /* the screen shows the table: its map, scroll and camera agree */

/* Draws the table (SRP_TABLE_W x SRP_TABLE_H, 0x00RRGGBB, row stride `stride` pixels) from the work RAM
 * map and the video memory of page 0 (tiles, palettes), with the sprites `spr` over it (OBJ-to-BG
 * priority as the game's attributes say). Uses video page 1 as scratch; the game's state is not
 * changed. */
void srp_render_table(GBC *g, uint32_t *out, int stride, const SrpSprite *spr, int nspr);

/* The sprites of the game's own list (the OAM of page 0 as the real screen shows them), as table
 * sprites: their screen position plus the scroll the screen had. Returns how many. */
int srp_visible_sprites(const GBC *g, SrpSprite *out, int max);

/* The part of the table the screen shows (tx, ty in table pixels) from the scroll registers. */
void srp_viewport(const GBC *g, int *tx, int *ty);

/* ----- the picture ----- */
#define SRP_PATCH_PIXELS 10                         /* a screen line with more pixels than this different from the table's is taken as it is */
#define SRP_HUD_H   10                              /* the game's own status bar: the top lines of its screen */
#define SRP_PIC_W   SRP_TABLE_W
#define SRP_PIC_H   (SRP_TABLE_H + SRP_HUD_H)       /* the largest picture of Super Robot Pinball */
#define SRP_PIC_ALLOC_H (SRP_PIC_H > KB_H_MAX ? SRP_PIC_H : KB_H_MAX)   /* the picture buffer: also Kirby's and Gator's whole tables */

/* Super Robot Pinball, English patch (title S.PINBALL, code BSUJ, MBC5, 2 MB), with the two routines
 * the runtime hooks where it expects them */
bool srp_rom_ok(const uint8_t *rom, size_t size);

/* The other pinball games, played on their own screen: the cartridge header says which (also for their colour
 * patches, which keep the title). 0: not one of them. */
enum { SRP_PLAIN_NONE = 0, SRP_PLAIN_MERMAID = 1, SRP_PLAIN_KIRBY = 2, SRP_PLAIN_GATOR = 3 };
int srp_plain_game(const uint8_t *rom, size_t size);

/* The picture of the last frame into dst (row stride `stride` pixels, at least SRP_PIC_W; SRP_PIC_H rows):
 * on the table, the whole table with the game's status bar (160 pixels, centred) under it, *w x *h =
 * 208 x 410; anywhere else (menus, bonus screens) the game's own 160 x 144 screen. */
void srp_compose(Srp *srp, uint32_t *dst, int stride, int *w, int *h);

#endif
