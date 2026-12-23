/*
 * mdecho.h - the parts of a Mega Drive table out of the console's view, alive (docs/ARCHITECTURE.md, Echoes; sntall.c has the
 * same for the Super Nintendo): copies of the machine beside the game, silent, their ball held still where the game's camera
 * shows the part wanted, the flippers' keys the player's.
 *
 * Genesis Plus GX keeps its machine in global variables. So it is in the program several times: the same object files, their
 * names changed (mc1_, mc2_...) as the library is built (copies.sh). Each copy is reached by its table of calls.
 */
#ifndef MDECHO_H
#define MDECHO_H
#include "md.h"
#include "mdtall.h"

#define MDE_COPIES 5                /* the parts of a table (4 at most), and one on its way */

/* what a copy offers (mdcopy.c) */
typedef struct {
    int  (*open)(const uint8_t *rom, size_t size, uint32_t rate);
    void (*close)(void);
    void (*set_pad)(uint16_t b);
    void (*run_silent)(void);       /* a frame without picture nor sound */
    int  (*state_load)(const uint8_t *src);
    uint16_t (*ram16)(uint32_t a);
    void (*ram_write16)(uint32_t a, uint16_t v);
    bool (*lines)(const MdtProfile *p, const uint16_t *skip_tiles, int nskip, MdtLines *o);
} MdCopy;

/* the game starts (the ROM is copied), ends */
void mde_open(const uint8_t *rom, size_t size, MdTall *t);
void mde_close(void);
void mde_reset(void);               /* another state was loaded */
/* before md_run_frame, with the pad of the frame; after it */
void mde_start(MdTall *t, uint16_t pad);
void mde_end(MdTall *t);
int  mde_info(char *out, size_t n); /* tools: the state of each, and how many live */

#endif
