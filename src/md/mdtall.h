/*
 * mdtall.h - a Mega Drive pinball table on one tall picture.
 *
 * The console shows 224 lines of a table two to four screens tall, scrolled to follow the ball. Here the
 * whole table is drawn at once, from the video chip's memory, at every frame:
 *
 *  - a table kept whole in the background plane (Devil Crash MD: its plane is 1024 lines tall) is drawn
 *    straight from it;
 *  - a table streamed into a plane of 256 lines as the camera moves (Psycho Pinball, Dragon's Revenge) is
 *    kept as a map of its cells: every line the camera shows is recorded at its place on the table, and the
 *    map is drawn with the patterns and colours of the moment (a light changed out of the camera's sight
 *    shows its change when the camera comes back to it);
 *  - a table streamed into a plane of 256 lines as the camera moves (Psycho Pinball, Dragon's Revenge: its
 *    patterns are streamed too, the video memory cannot hold them all) is kept as a picture of its planes'
 *    pixels: every line the camera shows is recorded at its place on the table (each pixel's colour number
 *    and priority), and drawn with the colours of the moment. A light changed out of the camera's sight
 *    shows its change when the camera comes back to it;
 *  - the sprites are placed on the table where the game put them on the screen; out of the camera's sight (where the
 *    game draws none) they stay as last seen there: the flippers stay at the bottom while the ball is high up;
 *  - the game's fixed displays (score, balls, panels) are copied from the screen around the table.
 *
 * Outside a table (menus, bonus screens the game shows whole) the picture is the console's screen.
 */
#ifndef MDTALL_H
#define MDTALL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MDT_W_MAX 336
#define MDT_H_MAX 1100

enum { MDT_NONE = 0, MDT_PSYCHO, MDT_DEVIL, MDT_DRAGON };
#define MDT_SLOTS 4                 /* tables of a game (Psycho Pinball: 4) */

typedef struct MdtProfile MdtProfile;

typedef struct {
    const MdtProfile *p;
    bool table;                     /* on the table: the tall picture */
    int settle;                     /* frames the table's layout has been seen (it must hold before use) */
    /* streamed tables: each pixel of the table as last shown (plane A, plane B), and whether its line was */
    uint8_t *map_a, *map_b;
    uint8_t *known;                 /* per line */
    /* 3.0: the map of each of the game's tables (map_a, map_b, known: the one played), kept from game to game and saved
     * with the app (mdt_memo_save): a table starts as it was last seen, not black where the camera has not been yet */
    uint8_t *slot_a[MDT_SLOTS], *slot_b[MDT_SLOTS], *slot_known[MDT_SLOTS];
    bool memo_changed;              /* lines recorded since the last mdt_memo_save */
    uint8_t *bak_a, *bak_b, *bak_known, *fresh;     /* the map as the table started, the lines recorded since (a camera
                                                       that jumps: they were a picture before the game, put back) */
    /* the sprites: those of the screen now (per screen line, per column: bit 7 high priority, bits 0-5 colour), and those
     * last seen on each line of the table out of the camera's sight (the game draws none there: its flippers, for one) */
    uint8_t *spr_live, *spr_map, *spr_known;
    int wy0, wy1;                   /* the table's lines now (Psycho Pinball: The Abyss is taller) */
    int cam;                        /* the camera: the table's line at the top of the screen's table rows */
    int steady;                     /* frames the camera has moved smoothly (after a jump, the game draws the new lines
                                       over a few frames: nothing is recorded meanwhile) */
    int w, h;                       /* the picture */
    bool wide;                      /* FULL WIDTH (mdt_set_wide): the table alone, its panel left out */
    uint32_t panel_sum;             /* FULL WIDTH: the panel's tiles (the window's map), to see it change (3.0) */
    int panel_frames;               /* frames it is still shown over the table's edge (it changed) */
    bool panel_seen;
    bool swept;                     /* this table's unseen lines were fetched (or none were missing) */
    int slot;                       /* the table played (its map: slot_*; Psycho Pinball: $FF0509) */
    uint32_t *pic;
} MdTall;

/* the game's profile by its ROM (NULL: an ordinary Mega Drive game, its screen as it is) */
const MdtProfile *mdt_profile(const uint8_t *rom, size_t size);
int  mdt_id(const MdtProfile *p);
int  mdt_init(MdTall *t, const MdtProfile *p);
void mdt_free(MdTall *t);
void mdt_reset(MdTall *t);          /* after a snapshot is loaded */
/* after each frame: the picture of the frame (t->pic, t->w x t->h) */
void mdt_frame(MdTall *t);
/* FULL WIDTH: a table with a panel beside it (Devil Crash) is drawn alone, the panel left out and its score bar made to fit
 * the table's width; the others are as they are */
/* FULL WIDTH: Devil Crash's panel while it is shown (its numbers changed): the console's screen and the panel's part
 * of it (x, y, w, h), how far it is in (0..1); false: not shown */
bool mdt_panel(const MdTall *t, const uint32_t **screen, int *stride, int *x, int *y, int *w, int *h, float *in);
void mdt_set_wide(MdTall *t, bool on);
/* the size the phone's layout is made for (the tall picture's) */
void mdt_layout_size(const MdTall *t, int *w, int *h);
/* the table's rows of the picture (the fixed displays above left out), and whether its edges are the table's walls */
bool mdt_edges(const MdTall *t, int *y0, int *y1, bool *left, bool *right);
/* the row of the picture the camera's middle is at (the ball is near it), -1 off the table */
int  mdt_focus_y(const MdTall *t);
/* 3.0: on the table, the part of the picture the console's screen shows now (x0 <= x < x1, y0 <= y < y1), and which table
 * (0-3): false elsewhere */
bool mdt_live_rect(const MdTall *t, int *x0, int *y0, int *x1, int *y1, int *table);
/* 3.0: the tables' maps as bytes (malloc'd, NULL: none, or nothing new since the last call unless `always`), and back */
uint8_t *mdt_memo_save(MdTall *t, size_t *size, bool always);
void mdt_memo_load(MdTall *t, const uint8_t *d, size_t size);
/* a flipper button (the pad's buttons that work the flippers in this game, MD_*) */
uint16_t mdt_map_buttons(const MdTall *t, uint8_t gb_buttons);

#endif
