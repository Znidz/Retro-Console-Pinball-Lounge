/*
 * sntall.h - a Super Nintendo pinball table on one tall picture.
 *
 * As mdtall.h for the Mega Drive, but each line of the table in the console's view is drawn as the console draws it (a call
 * at each line: Ppu.lineFn), with the registers and the colours of that moment, and as wide as the table: Pinball Dreams and
 * Fantasies keep each row of their 320 columns loaded and show 256 of them, scrolling sideways. The picture has them all.
 *
 *  - the lines of the view are recorded (each background's colour numbers and priorities) at their place of the table;
 *  - the others are drawn from the record, with the colours of now;
 *  - the sprites out of the view stay as last seen there, but the flippers, drawn from their tiles in step with the keys;
 *  - the fixed displays are put above or under the table.
 *
 * Battle Pinball's boards, one above the other, are made in battle.c.
 */
#ifndef SNTALL_H
#define SNTALL_H
#include "sn.h"

#define SNT_W_MAX 320
#define SNT_H_MAX 960
#define SNT_SLOTS 4                 /* the tables of a game that are recorded */

enum { SNT_NONE = 0, SNT_BATTLE, SNT_JAKI, SNT_DREAMS, SNT_FANTASIES };

typedef struct SntProfile SntProfile;
typedef struct SntWork SntWork;     /* the lines, the records (sntall.c) */
typedef struct Bat Bat;             /* Battle Pinball (battle.c) */

typedef struct {
    const SntProfile *p;
    Sn *sn;
    bool table;                     /* a table: the tall picture */
    int slot;                       /* which */
    int wy0, wy1;                   /* its lines */
    int cam, camx;                  /* the table's line and column at the screen's corner */
    int settle, steady;             /* frames on the table; frames since the camera jumped */
    bool key[2];                    /* the flippers' keys now, left and right */
    int flip[2];
    int w, h;                       /* the picture */
    uint32_t *pic;
    int row0, row1, drawn0, drawn1; /* 4.3, Battle Pinball: the rows of the picture to show (0, 0: all; row1 < 0: none), those drawn */
    SntWork *k;
    Bat *bat;                       /* Battle Pinball: all of it but the picture is there */
} SnTall;

const SntProfile *snt_profile(const uint8_t *rom, size_t size);     /* NULL: not one of the games */
int  snt_id(const SntProfile *p);
int  snt_init(SnTall *t, const SntProfile *p, Sn *sn);
void snt_free(SnTall *t);
void snt_reset(SnTall *t);          /* after a snapshot is loaded */
void snt_run_frame(SnTall *t);      /* a frame of the machine and its picture */
void snt_layout_size(const SnTall *t, int *w, int *h);
bool snt_edges(const SnTall *t, int *y0, int *y1, bool *left, bool *right);
int  snt_focus_y(const SnTall *t);
/* the records as bytes (malloc'd; NULL: nothing new since the last call unless `always`), and back */
uint8_t *snt_memo_save(SnTall *t, size_t *size, bool always);
void snt_memo_load(SnTall *t, const uint8_t *d, size_t size);

#endif
