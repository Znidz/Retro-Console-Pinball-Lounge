/*
 * backdrop.h - 3.9: the pictures behind the titles of the Game Boy games, beyond the console's screen (the Mega Drive's:
 * ../md/mdwall.h). Made at each frame from the game's own tiles and palettes.
 */
#ifndef BACKDROP_H
#define BACKDROP_H
#include "../core/gbc.h"

#define BD_W 160
#define BD_H 1024                   /* lines before it repeats: more than any phone shows, so it never does */

typedef struct Backdrop Backdrop;

/* after each frame off a table; its first line is the console's first, the lines above it are the last ones */
bool bd_kirby(Backdrop **b, const GBC *g);
bool bd_gator(Backdrop **b, const GBC *g);
bool bd_srp(Backdrop **b, const GBC *g);
bool bd_mermaid(Backdrop **b, const GBC *g);
void bd_none(Backdrop *b);          /* this screen has none */
const uint32_t *bd_picture(const Backdrop *b, int *w, int *h);
void bd_free(Backdrop **b);

#endif
