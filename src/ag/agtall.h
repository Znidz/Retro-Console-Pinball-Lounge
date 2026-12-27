/*
 * agtall.h - Pokemon Pinball: Ruby & Sapphire (4.2): its two tables, 256 x 436, as one tall picture; its other screens as they are.
 *
 * The console shows 240 x 160 of a table. The game played has twins: other machines given the same buttons at each frame, which differ by one
 * thing, where their camera is held. The ball, the creatures, the lights are the same in all of them: each one's sprites are right for the part
 * it looks at. A twin that is no longer the same (looked at in each frame) becomes a copy of the game again.
 */
#ifndef PB_AGTALL_H
#define PB_AGTALL_H
#include "ag.h"
#include "../core/crew.h"

#define AGT_W     256
#define AGT_ROWS  436               /* the rows of a table */
#define AGT_BAR   16                /* under it: the score, the timer, the coins, the balls */
#define AGT_H     (AGT_ROWS + AGT_BAR)
#define AGT_TWINS 3
#define AGT_CELLS 56                /* its rows of cells */

enum { AGT_NONE, AGT_POKEMON };     /* agt_id */

typedef struct {
    Ag *ag;
    int cam, was;                   /* the camera's row now, and as its sprites were put in the list */
    int camx, wasx;
    int want;                       /* where it is to be held */
    bool on, fresh;                 /* a twin that runs; it was made a copy a moment ago: its sprites are still the game's */
    int age, seen[AGT_CELLS];       /* frames; for how many each row of cells has been in its video memory */
    /* its sprites that belong to the table, as the list had them, and the camera they were put there for: kept while a new copy still has the game's */
    int nobj, at, atx;
    uint16_t obj[128][4], turn[128][4];     /* (turn: how they are turned) */
    int16_t top[128], end[128];             /* their rows of the table */
} AgtView;

typedef struct AgTall {
    const uint8_t *rom;
    int id;
    uint16_t pad;
    uint32_t *pic;                  /* w x h */
    int w, h;
    bool table, stage;              /* on a table; on a bonus stage, played as one but shown as it is */
    int field;                      /* 0 Ruby, 1 Sapphire */
    bool drawn;                     /* the console's own picture was made in this frame */
    AgtView view[1 + AGT_TWINS];    /* the game, its twins */
    int twins;                      /* how many are wanted for the rows shown */
    int row0, row1, drawn0, drawn1; /* as in MdTall: the rows to show (0, 0: all; row1 < 0: none), those drawn */
    uint8_t *cells;                 /* the patterns of each row of cells, as last seen: the video memory has 22 of the 56 */
    uint8_t *state;
    uint8_t fixed[128];             /* the game's sprites that stay on the screen (banners, the pause) */
    int nfixed;
    int focus, tick, again;         /* the ball's row; frames; how many times a twin was made a copy again (tools) */
    Crew crew, hands;
} AgTall;

int  agt_id(const uint8_t *rom, size_t size);       /* AGT_*: the games known, by the ROM */
int  agt_init(AgTall *t, const uint8_t *rom, size_t size, uint32_t sample_rate);      /* 0: done. The ROM must stay */
void agt_free(AgTall *t);
void agt_reset(AgTall *t);                          /* another state was loaded into t->view[0].ag */
void agt_run_frame(AgTall *t, uint16_t pad);
void agt_rows(AgTall *t, int y0, int y1);           /* these rows too (row0, row1) */
void agt_layout_size(const AgTall *t, int *w, int *h);
bool agt_edges(const AgTall *t, int *y0, int *y1, bool *left, bool *right);
int  agt_focus_y(const AgTall *t);
int  agt_rumble(AgTall *t);                         /* 4.5: the pattern the game asked the Game Boy Player's motor for in this frame, 0: none */
bool agt_ball(const AgTall *t, float *x, float *y, float *vx, float *vy);      /* the ball in play: pixels, pixels a frame; false: none */

#endif
