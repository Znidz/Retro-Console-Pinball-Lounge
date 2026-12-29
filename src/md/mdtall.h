/*
 * mdtall.h - a Mega Drive pinball table on one tall picture.
 *
 * The console shows 224 lines of a table two to four screens tall, scrolled to follow the ball. Here the
 * whole table is drawn at once, from the video chip's memory, at every frame:
 *
 *  - a table kept whole in the background plane (Devil Crash MD: its plane is 1024 lines tall) is drawn
 *    straight from it;
 *  - a table streamed into a plane of 256 lines as the camera moves (Psycho Pinball, Dragon's Revenge) is
 *    kept as a picture of its planes' pixels (its patterns are streamed too, the video memory cannot hold them all):
 *    every line the camera shows is recorded at its place on the table (each pixel's colour number
 *    and priority), and drawn with the colours of the moment. A light changed out of the camera's sight
 *    shows its change when the camera comes back to it;
 *  - the sprites are placed on the table where the game put them on the screen; out of the camera's sight (where the
 *    game draws none) they stay as last seen there, but the flippers, which must move with their
 *    keys everywhere: Devil Crash's drawn with all its objects (draw_objects), the others' from looks recorded (pinball.c, flip_keep);
 *  - the game's fixed displays (score, balls, panels) are copied from the screen around the table.
 *
 * Outside a table (menus, bonus screens the game shows whole) the picture is the console's screen.
 */
#ifndef MDTALL_H
#define MDTALL_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MDT_W_MAX 448
#define MDT_H_MAX 1100

enum { MDT_NONE = 0, MDT_PSYCHO, MDT_DEVIL, MDT_DRAGON, MDT_CRUE };
#define MDT_SLOTS 4                 /* tables of a game (Psycho Pinball: 4) */

typedef struct MdtProfile MdtProfile;

/* 3.9: Devil Crash's patterns that change with the part of the table where the ball is (mdtall.c, bank_of) */
#define MDT_BANKS 4
#define MDT_BANK_TILE 0x2F0
#define MDT_BANK_SIZE ((0x600 - MDT_BANK_TILE) * 32)

/* 3.9: Devil Crash's objects (its creatures, flippers, lamps), all of them wherever the camera is: mdtall.c, objects_read */
#define MDT_OBJS 150
typedef struct {
    uint8_t kind, parts;            /* 0: no object; the parts of the table (bits) where the game keeps it moving */
    int16_t x, y;                   /* on the screen */
    uint8_t size;
    uint16_t attr;                  /* as in the sprite list; 0: not shown */
} MdtObj;

/* 3.6: the lines of a table as another machine's screen shows them (mdecho.h): a screen's lines, MDT_W_MAX columns of the table's
 * record each; planes A and B, the sprites (without the ball) */
typedef struct {
    bool table;
    bool fresh;                     /* 4.1: made in this frame (an echo out of the player's sight does not run at each: mdecho.c) */
    int there;                      /* 5.5: frames since its camera last jumped: its patterns come after it, over a few frames */
    int born;                       /* when it was copied from the game (MdTall.clock) */
    int slot, cam, camx, top, bot;  /* which table; its camera; the screen's lines that are table */
    uint8_t *a, *b, *s;
    MdtObj obj[MDT_OBJS];           /* Devil Crash */
    uint8_t *pat;                   /* Devil Crash (NULL: not wanted): MDT_BANK_SIZE bytes, its patterns there */
} MdtLines;

typedef struct {
    const MdtProfile *p;
    bool table;                     /* on the table: the tall picture */
    bool stage;                     /* 3.16: on one of Devil Crash's bonus stages: a screen of its own, played as the table */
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
    int camx;                       /* 3.4: the table's column at the left of the screen (tables wider than it) */
    int steady;                     /* frames the camera has moved smoothly (after a jump, the game draws the new lines
                                       over a few frames: nothing is recorded meanwhile) */
    int w, h;                       /* the picture */
    /* 4.1: the rows of the picture that will be shown (row0 = row1 = 0: all; row1 < 0: none, this picture is not shown), for a front-end
     * that shows a part of a table; and those of the table drawn in this one. The fixed displays always are */
    int row0, row1, drawn0, drawn1;
    int made;                       /* 4.3: the lines of the console's own picture made in this frame (mdt_unseen), and 1; 0: all of them */
    bool left;                      /* the console's picture was not made, and the table is gone: the last picture once more */
    bool key[2];                    /* the flippers' keys now, left and right (pb_run_frame) */
    int flip[2];                    /* how far the flippers are up (draw_flip_set) */
    bool wide;                      /* FULL WIDTH (mdt_set_wide): the table alone, its panel in a row under the score */
    bool swept;                     /* this table's unseen lines were fetched (or none were missing) */
    int slot;                       /* the table played (its map: slot_*; Psycho Pinball: $FF0509) */
    uint32_t *pic;
    /* 3.6: the echoes of this frame (mde_end), and the lines of the table that they show now */
    const MdtLines *echo[4];
    int nechoes;
    uint8_t *alive;
    const uint16_t *ball;           /* the ball's tiles (mde_open), and the screen's lines near it now */
    int nball;
    bool by_ball[224];
    MdtObj obj[MDT_OBJS], obj_old[MDT_OBJS];    /* 3.9: Devil Crash's objects at the end of the frame before (the sprites of
                                                 * this one), and of the one before it */
    bool have_obj;
    uint8_t *bank[MDT_BANKS];       /* and the patterns of each part of its table, as last seen */
    bool bank_known[MDT_BANKS];
    int bank_at, bank_for;          /* the part whose patterns the video memory has, and for how many frames */
    int clock, bank_seen[MDT_BANKS];    /* frames on the table; when each part's were last the game's own */
} MdTall;

/* the game's profile by its ROM (NULL: an ordinary Mega Drive game, its screen as it is) */
const MdtProfile *mdt_profile(const uint8_t *rom, size_t size);
int  mdt_id(const MdtProfile *p);
int  mdt_init(MdTall *t, const MdtProfile *p);
void mdt_free(MdTall *t);
void mdt_reset(MdTall *t);          /* after a snapshot is loaded */
/* after each frame: the picture of the frame (t->pic, t->w x t->h) */
void mdt_frame(MdTall *t);
/* 4.1: the table is drawn from the video memory: how many lines of the console's own picture are needed (md_run_unseen), -1: all */
int  mdt_unseen(const MdTall *t);
/* 4.1: these rows of this frame's table too, if they were not drawn (row0, row1) */
void mdt_rows(MdTall *t, int y0, int y1);
/* FULL WIDTH: a table with a panel beside it (Devil Crash) is drawn alone, the panel left out and its score bar made to fit
 * the table's width; the others are as they are */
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
/* 3.6: these rows of the picture are shown by an echo */
bool mdt_alive(const MdTall *t, int y0, int y1);
/* the lines of the machine now; the sprites of these tiles left out. false: not on a table */
bool mdt_lines(const MdtProfile *p, const uint16_t *skip, int nskip, MdtLines *o);
/* 3.0: the tables' maps as bytes (malloc'd, NULL: none, or nothing new since the last call unless `always`), and back */
uint8_t *mdt_memo_save(MdTall *t, size_t *size, bool always);
void mdt_memo_load(MdTall *t, const uint8_t *d, size_t size);
/* a flipper button (the pad's buttons that work the flippers in this game, MD_*) */
uint16_t mdt_map_buttons(const MdTall *t, uint8_t gb_buttons);

#endif
