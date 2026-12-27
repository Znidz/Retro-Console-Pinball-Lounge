/*
 * snline.h - a line of the Super Nintendo's picture, made at once (LakeSnes makes it pixel by pixel, layer by layer: four
 * fifths of its time). Also a line wider than the screen: a pinball table with all of its columns (sntall.c).
 *
 * The usual background modes (0 to 4, without the columns' own scroll of modes 2 and 4), sprites, windows, colour math and
 * brightness. Not here: mode 7, the high resolution modes, the mosaic (snl_can says so: LakeSnes draws them).
 */
#ifndef SNLINE_H
#define SNLINE_H
#include <stdbool.h>
#include <stdint.h>

struct Ppu;
#define SNL_W 512

/* a line in layers: for each background its colour (its place in the 256; 0 clear) and priority, the same for the sprites */
typedef struct {
    uint8_t px[4][SNL_W], pr[4][SNL_W];
    uint8_t ob[SNL_W], op[SNL_W];
} SnlRow;

bool snl_can(const struct Ppu *ppu);
/* background `bg`, w pixels from column x0 of its plane, at row y of its plane */
void snl_bg(const struct Ppu *ppu, int bg, int x0, int y, int w, uint8_t *px, uint8_t *pr);
/* the sprites on the screen's line y (0 the first), the screen's column 0 put at dx, w pixels. `limits`: 32 of them a line
 * and 34 tiles, as the console; false: all */
int  snl_obj(struct Ppu *ppu, int y, int dx, int w, uint8_t *ob, uint8_t *op, bool limits);       /* how many are on the line */
/* the layers put together, 0x00RRGGBB; sx: the screen's column of the first pixel (for the windows). skip: a bit for each
 * background left out (a fixed display over the table) */
void snl_mix(struct Ppu *ppu, const SnlRow *r, int sx, int w, unsigned skip, uint32_t *out);
/* a line of the screen (1 the first), 256 pixels. false: not a mode made here */
bool snl_screen_line(struct Ppu *ppu, int line, uint32_t *out);

#endif
