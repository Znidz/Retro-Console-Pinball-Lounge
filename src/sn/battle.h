/*
 * battle.h - Battle Pinball's stages, their boards one above the other (3.10).
 *
 * A stage is a tower: three boards of one screen (Gundam's first has two), and the ball that leaves one by the top comes into
 * the next by the bottom, and falls back by the same way. The console loads the board where the ball is, and it alone. Here
 * they are one table. The others are alive: other machines, their ball held still on them (as the echoes of sntall.c). The one
 * the ball has just left goes on from what it was.
 *
 * The fourth board, the enemy's, and the bonus boards are shown alone, as the console shows them.
 */
#ifndef BATTLE_H
#define BATTLE_H
#include "sntall.h"

Bat *bat_init(SnTall *t);           /* NULL: no memory */
void bat_free(Bat *b);
void bat_reset(Bat *b);             /* after a snapshot is loaded */
void bat_run_frame(Bat *b);         /* a frame of the machine and its picture (t->pic, t->w, t->h, t->table) */
void bat_more_rows(Bat *b, int y0, int y1);     /* these rows of the picture too (SnTall: row0, row1) */
int  bat_rows(const Bat *b);        /* the rows of the table in the picture, the display under it left out */
int  bat_height(const Bat *b);      /* the picture's, of the stage played last */
int  bat_focus_y(const Bat *b);
int  bat_info(const Bat *b, char *out, size_t n);       /* tools: the echoes; how many live */

#endif
