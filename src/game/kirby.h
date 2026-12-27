/*
 * kirby.h - Kirby's Pinball Land (original or the Kirby's Pinball Land DX colour patch): the whole table on one tall
 * screen.
 *
 * What the game does (found by watching it):
 *   - A table is three floors of 144 rows, world rows 144..575. The game shows 144 rows at a time; its camera stops
 *     every 72 rows (half a floor): $FFCD is the stop (2: the top floor, 6: the bottom one), the view's top is
 *     72 x stop, and the map is a ring of 256 rows (SCY = 72 x stop mod 256). The screen is off while it moves.
 *   - The bottom 8 rows of the view are the score bar, written into the map, at the stops of whole floors only (the even
 *     ones): halfway between two floors the view is 144 rows of table, the score not shown.
 *   - The ball is the object at $C47A (x: $C47B, y: $C47D relative to the view's top, its vertical speed $C480/$C481,
 *     8.8 pixels a frame); $FF8A.. is the copy the game works on.
 *   - $C2ED is the screen: 0, 1 and 12 the three tables, 5 the hub, 2 and 9 bosses, 6 the ranking, 255 the title and
 *     the score. It says so when the screen comes on; on the score screen it then changes (0 among others), so it is read
 *     once each time the screen comes on (3.3). $DE11 looked like it (up to 3.2) but is the music asked for last: after a
 *     lost ball or a bonus a table still had the number of the screen before, and was not seen as one.
 *
 * The parts of the table out of the view are kept as the game last drew them (only the background). When a table
 * starts, the game is run on a copy of its state with the ball pushed up through every stop, to see them all, then
 * put back as it was (nothing of that is seen or heard). The flippers move on every floor (all floors' flippers are
 * the same buttons): those out of the view are drawn from their tiles, as the pair in the view is (draw_flippers). The
 * other objects out of the view stay as last seen there, each whole (3.3), but the ball and what shows for a moment (the
 * points won); that is now for a floor not visited yet:
 *
 * 3.4: the floors out of the view go on. The game only moves the enemies and the lights of the view, so each other floor has
 * a machine of its own ("echo"): the game's state as the ball was last there, run a frame for each of the game's with the same
 * flipper buttons, its ball put back where it was each time. Only its background and its sprites are used:
 * nothing it does (points, sounds) reaches the game played. An echo that leaves its floor stops; the floor is still then.
 */
#ifndef KIRBY_H
#define KIRBY_H

#include "../core/crew.h"
#include "../core/gbc.h"
#include <stdbool.h>
#include <stdint.h>

#define KB_W      160
#define KB_BAR    8
#define KB_PLAY_MAX 568
#define KB_H_MAX  (KB_PLAY_MAX + KB_BAR)  /* the tallest picture: Revenge of the 'Gator, 160 x 576 */

/* Revenge of the 'Gator (HAL Laboratory, 1989) is the same engine, older: four floors (stops 0..6, world rows 0..575), the
 * stop at $FFCE, the ball only in $FF8A.. (no copy in work RAM), $FFD7 0 on the table. A stop over 6 is another screen
 * ($FFD7 can be 0 there too): 16 the gator that eats the lost ball, 18 the title, 20 the score. */
enum { KB_KIRBY = 0, KB_GATOR = 1 };
typedef struct {
    int id;
    uint8_t stop_h;                   /* the stop: $FF00 + this */
    int stop_lo, stop_hi;             /* the stops of a table: its top floor .. its bottom floor */
    int top, play;                    /* the world rows shown: top .. top + play (the score bar under them) */
    bool wram_ball;                   /* the ball also kept in work RAM (Kirby: $C47A) */
    uint8_t flip_x[4];                /* the left flipper's column on each floor (world rows 0, 144, 288, 432; 0: no such floor) */
} KbProfile;

/* an object out of the view, as last seen: a sprite, its pixels (KB_NONE: clear) */
#define KB_NONE 0x01000000u
#define KB_MAX_OBJ 96
typedef struct { int16_t x, wy; uint8_t h; uint32_t px[16][8]; } KbObj;

/* 3.16: a star of the trail Kirby leaves in his flight, falling on after the game has dropped it: place and speed in 1/256 pixel */
#define KB_TRAIL 8
typedef struct { int32_t x, y, vx, vy; int left, h; uint32_t px[16][8]; } KbStar;

/* 3.4: a floor out of the view, going on by itself */
struct Kirby;
typedef struct { struct Kirby *k; GBC *g; bool live; int off, behind, seek, still, wait; uint32_t frames; uint8_t ball[16], ball_w[16], place[16], place_w[16]; bool has_place; } KbEcho;

typedef struct Kirby {
    GBC *g;
    const KbProfile *p;
    int h;                            /* the picture's height: p->play + KB_BAR */
    uint32_t canvas[KB_PLAY_MAX][KB_W];   /* the table's background, as last drawn */
    bool have[8];                     /* the stops seen (2..6) */
    int canvas_scr;                   /* the table (id) the floors kept are of, -1: none */
    int id;                           /* the screen's number, read as it came on (Kirby: $C2ED), -1: not yet */
    int on;                           /* frames since the screen came on */
    uint32_t bar[KB_BAR][KB_W];       /* the score bar as last shown */
    uint32_t gap[KB_BAR][KB_W];       /* 3.15: the bottom floor's last rows, seen in the gap of the bar (KB_GAP..) */
    bool gap_ok;
    KbObj obj[KB_MAX_OBJ];            /* the objects of the floors out of the view */
    int nobj;
    uint8_t oam[0xA0];                /* the sprites of the frame before, and for how many frames each has been there */
    uint8_t age[40];
    uint8_t look[2], look_attr[2];    /* the flippers, left and right: 0 at rest, 1, 2 up; their palette */
    GBCState *kept;                   /* the game a moment ago, at a whole floor's stop (echoes_run) */
    int kept_age, kept_floor;
    int stop_was;                     /* the stop the frame before (echoes_run) */
    KbEcho echo[4];                   /* by floor (world rows 144 x floor) */
    uint32_t corner[8][24];           /* the balls left, as the view's corner has them (Kirby) */
    bool corner_ok;
    int oam_vt;                       /* the view's top then */
    bool clean[KB_PLAY_MAX];          /* the row was drawn under the top of the view (not under the ball count) */
    bool table;                       /* the whole table is shown */
    bool field;                       /* a screen with flippers (table, hub, bosses): the pinball controls */
    int vt;                           /* the world row of the view's top (table) */
    int settle;                       /* frames the table has been seen in a row */
    int retry;                        /* frames before the stops are looked at again (a ride that missed some) */
    int rides;                        /* rides tried on this table (3 at most: a screen that is not one) */
    bool lcd_was_off;
    int ball_was;                     /* the ball's row the frame before, as the game has it */
    int stale, stale_vt;              /* 3.13: frames whose sprites are still placed for the view before (at stale_vt) */
    KbObj last[40];                   /* the sprites of the last picture: their tiles are gone once the view has moved */
    uint8_t last_id[40][2];           /* their tile and attributes */
    int nlast;
    KbStar trail[KB_TRAIL];
    uint8_t trail_there, trail_attr;  /* the game's own stars the frame before; their palette */
    uint32_t trail_n;
    int waited;                       /* pictures of a table just come without its sprites, not shown */
    GBCState *tmp;                    /* the saved state during a ride */
    uint32_t *tmp_fb;                 /* and the screen's picture (it is not in the state) */
    Crew crew;                        /* 4.3: the floors out of the view, on the other processors */
    int entering;                    /* frames on a table not gathered yet */
    bool loaded;                    /* 4.3: a snapshot was loaded: its game is shown at once, not blank until the floors are seen */
} Kirby;

void kirby_free(Kirby *k);
void kirby_init(Kirby *k, GBC *g);
void kirby_reset(Kirby *k);                    /* the state changed (a snapshot loaded): the table is looked at again */
void kirby_run_frame(Kirby *k);                /* gbc_run_frame and what the frame showed */
/* the picture: the whole table (KB_W x Kirby.h) or the game's own screen; dst keeps the last picture while the screen is off */
void kirby_compose(Kirby *k, uint32_t *dst, int stride, int *w, int *h);
bool kirby_rom_ok(const uint8_t *rom, size_t size);          /* Kirby's Pinball Land */
const KbProfile *kb_profile(const uint8_t *rom, size_t size);  /* Kirby or Revenge of the 'Gator, else NULL */

#endif
