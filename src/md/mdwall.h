/*
 * mdwall.h - 3.8: the background of a Mega Drive game's title and menus, beyond the console's screen.
 *
 * A title is 224 lines; the phone is three times as tall. The pattern behind it (Psycho Pinball's lightning, its opening's
 * blots, the smoke of its high scores) goes on above and below, moving and fading with the game's: it is read from the
 * planes at each frame, without what stands on it.
 */
#ifndef MDWALL_H
#define MDWALL_H
#include "mdtall.h"

typedef struct MdWall MdWall;

/* after each frame off a table: true when this screen has a background to go on with */
bool mdw_frame(MdWall **w, const MdTall *t);
/* that background: *w columns, repeated every *h lines, its first line the picture's first (NULL: none) */
const uint32_t *mdw_picture(const MdWall *w, int *pw, int *ph);
/* 5.4: a number that changes when that background does (0: there is none): what was made from it can be kept */
unsigned mdw_made(const MdWall *w);
/* 4.0: around the picture, 256 wide, of a bonus stage of Devil Crash: out, w x h, the stage at gx, gy (left as it is); false: the others have no sides */
bool mdw_beside(const MdWall *w, uint32_t *out, int ow, int oh, int gx, int gy);
void mdw_free(MdWall **w);

#endif
