/*
 * kirby.h - Kirby's Pinball Land (original or the Kirby's Pinball Land DX colour patch): the whole table on one tall
 * screen.
 *
 * What the game does (found by watching it):
 *   - A table is three floors of 144 rows, world rows 144..575. The game shows 144 rows at a time; its camera stops
 *     every 72 rows (half a floor): $FFCD is the stop (2: the top floor, 6: the bottom one), the view's top is
 *     72 x stop, and the map is a ring of 256 rows (SCY = 72 x stop mod 256). The screen is off while it moves.
 *   - The bottom 8 rows of the view are the score bar, written into the map.
 *   - The ball is the object at $C47A (x: $C47B, y: $C47D relative to the view's top, its vertical speed $C480/$C481,
 *     8.8 pixels a frame); $FF8A.. is the copy the game works on.
 *   - $DE11 says the screen and the state: 96 the title, 99 the ranking, 108 the hub, 101 the warp star bonus, 102..127 the tables
 *     (it changes with the floor and the bonus multiplier).
 *
 * The parts of the table out of the view are kept as the game last drew them (only the background). When a table
 * starts, the game is run on a copy of its state with the ball pushed up through every stop, to see them all, then
 * put back as it was (nothing of that is seen or heard). The flippers move on every floor (all floors' flippers are
 * the same buttons): the game's own flipper sprites are copied to the other floors.
 */
#ifndef KIRBY_H
#define KIRBY_H

#include "../core/gbc.h"
#include <stdbool.h>
#include <stdint.h>

#define KB_W      160
#define KB_BAR    8
#define KB_PLAY_MAX 568
#define KB_H_MAX  (KB_PLAY_MAX + KB_BAR)  /* the tallest picture: Revenge of the 'Gator, 160 x 576 */

/* Revenge of the 'Gator (HAL Laboratory, 1989) is the same engine, older: four floors (stops 0..6, world rows 0..575), the
 * stop at $FFCE, the ball only in $FF8A.. (no copy in work RAM), $FFD7 0 on the table. */
enum { KB_KIRBY = 0, KB_GATOR = 1 };
typedef struct {
    int id;
    uint8_t stop_h;                   /* the stop: $FF00 + this */
    int stop_lo, stop_hi;             /* the stops of a table: its top floor .. its bottom floor */
    int top, play;                    /* the world rows shown: top .. top + play (the score bar under them) */
    bool wram_ball;                   /* the ball also kept in work RAM (Kirby: $C47A) */
    uint8_t flip_x[6];                /* the columns of the flippers' sprites, their tiles 04..flip_tile_hi */
    uint8_t flip_tile_hi;
} KbProfile;

typedef struct Kirby {
    GBC *g;
    const KbProfile *p;
    int h;                            /* the picture's height: p->play + KB_BAR */
    uint32_t canvas[KB_PLAY_MAX][KB_W];   /* the table's background, as last drawn */
    bool have[8];                     /* the stops seen (2..6) */
    int canvas_scr;                   /* the screen (W_SCREEN) the floors kept are of, -1: none */
    bool refresh;                     /* the floors kept are shown: taken again once the table is played */
    bool clean[KB_PLAY_MAX];          /* the row was drawn under the top of the view (not under the ball count) */
    bool table;                       /* the whole table is shown */
    bool field;                       /* a screen with flippers (table, hub, bosses): the pinball controls */
    int vt;                           /* the world row of the view's top (table) */
    int settle;                       /* frames the table has been seen in a row */
    int retry;                        /* frames before the stops are looked at again (a ride that missed some) */
    int rides;                        /* rides tried on this table (3 at most: a screen that is not one) */
    bool lcd_was_off;
    GBCState *tmp;                    /* the saved state during a ride */
} Kirby;

void kirby_init(Kirby *k, GBC *g);
void kirby_reset(Kirby *k);                    /* the state changed (a snapshot loaded): the table is looked at again */
void kirby_run_frame(Kirby *k);                /* gbc_run_frame and what the frame showed */
/* the picture: the whole table (KB_W x Kirby.h) or the game's own screen; dst keeps the last picture while the screen is off */
void kirby_compose(Kirby *k, uint32_t *dst, int stride, int *w, int *h);
bool kirby_rom_ok(const uint8_t *rom, size_t size);          /* Kirby's Pinball Land */
const KbProfile *kb_profile(const uint8_t *rom, size_t size);  /* Kirby or Revenge of the 'Gator, else NULL */

#endif
