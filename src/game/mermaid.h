/*
 * The Little Mermaid II: Pinball Frenzy, its whole table (3.0).
 *
 * The game shows its table through its own 160 x 136 window, scrolled both ways (SCX 8..23, SCY 0..176) over a map it
 * streams in as it scrolls (the rows and columns coming into view written by DMA), with its status bar in the window
 * under it (WY 136). The table is never all in video memory, so it is recorded as it is seen: each frame, the lines of
 * the background drawn again without the sprites (the core's line renderer) go to a picture of the table at their
 * place on it (world x = SCX + x, world y = SCY + line); the sprites (what the screen shows over that background)
 * to a layer of their own, kept where they were last seen (the flippers, the objects out of view). The picture shown:
 * the table, the screen itself where it is, the status bar under it.
 */
#ifndef MERMAID_H
#define MERMAID_H

#include "../core/crew.h"
#include <stdbool.h>
#include <stdint.h>
#include "../core/gbc.h"

#define MER_X0       8          /* the table's first column: on it the game never scrolls further left than SCX 8 */
#define MER_W        176        /* the table: world columns 8..183 (SCX 8 to 23, the screen 160 wide) */
#define MER_TABLE_H  312        /* world rows 0..311 (SCY up to 176, 136 lines of table on the screen) */
#define MER_VIEW_H   136        /* the table's lines on the screen (WY) */
#define MER_HUD_H    8          /* the status bar: the window, the screen's last 8 lines */
#define MER_H        (MER_TABLE_H + MER_HUD_H)

/* 3.16: a sprite of the table (8 x 16), its corner in the table's columns and rows, its pixels (MER_NONE: clear) */
#define MER_MAX_OBJ 64
typedef struct { int16_t x, y; uint32_t px[16][8]; } MerObj;

typedef struct {
    GBC *g;
    bool table;                 /* the screen shows the table (its window, its scroll) */
    int miss;                   /* frames in a row that did not */
    int settle;                 /* frames on the table since it came */
    int last_x, last_y;         /* the scroll of the frame before */
    int steady;                 /* frames in a row with a small move of the scroll */
    int up, down;               /* frames left without the rows at the top, the bottom of the view (it moved that way) */
    int nobj;                         /* 3.16: the moving things but the balls, as last seen (keep_objects) */
    bool ball_seen;                   /* the look of a ball is known */
    int light;                        /* the sum of the background's colours, but in a fade (mer_compose) */
    uint32_t bg[MER_TABLE_H][MER_W];   /* the table's background as last seen */
    uint32_t spr[MER_TABLE_H][MER_W];  /* the sprites as last seen (MER_NONE: none) */
    uint8_t known[MER_TABLE_H][MER_W]; /* seen at least once */
    /* 3.1: the parts not seen yet fetched at once (sweep): the camera asked for, in place of the game's */
    bool swept, forced, no_spr, hold;
    int force_x, force_y;
    struct MerEcho *echo[4];    /* 3.6: the parts out of the view, alive (mermaid.c), and one on its way; NULL: not yet */
    int echo_wait;
    Crew crew;                  /* 4.3: they run while the game does, on the other processors */
    MerObj obj[MER_MAX_OBJ];
    uint32_t ball[16][16];      /* a ball, as last seen */
    uint8_t at[2][6], was[2][6], rest[2];  /* the two balls of the game's memory now and the frame before; frames at rest */
    uint8_t still[MER_TABLE_H][MER_W];  /* this pixel of the picture is not the screen's: 1 nobody's, 2 an echo's (mer_compose) */
} Mermaid;

#define MER_NONE 0x01000000u    /* no sprite there (a colour the screen never has: its top byte) */

bool mer_is_rom(const uint8_t *rom, size_t size);
void mer_init(Mermaid *m, GBC *g);
void mer_free(Mermaid *m);
void mer_reset(Mermaid *m);                 /* a snapshot loaded: all to be seen again */
void mer_start(Mermaid *m);                 /* 4.3: before the game's frame, its buttons set: the echoes' */
void mer_frame(Mermaid *m);                 /* after the game's frame: what it showed of the table */
void mer_compose(Mermaid *m, uint32_t *dst, int stride, int *w, int *h);
int  mer_focus_y(const Mermaid *m);         /* the middle of the game's view on the picture (its camera follows the ball) */
/* 3.0: on the table, the part of the picture the Game Boy's screen shows now (x0 <= x < x1, y0 <= y < y1) */
bool mer_live_rect(const Mermaid *m, int *x0, int *y0, int *x1, int *y1);

/* 3.6: these rows of the table are shown by an echo */
bool mer_alive(const Mermaid *m, int y0, int y1);

#endif
