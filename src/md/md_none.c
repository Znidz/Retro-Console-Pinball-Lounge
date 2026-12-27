/*
 * md_none.c - no Mega Drive: md.h and mdtall.h for the builds made without Genesis Plus GX (the desktop
 * versions, for now). A Mega Drive ROM is then not recognised. The Android app, the tools and the tests are
 * built with the real ones (src/md/md.c, src/md/mdtall.c and src/md/gpgx).
 */
#include "md.h"
#include "mdtall.h"
#include "mdecho.h"
#include "mdwall.h"
#include <string.h>

bool md_is_rom(const uint8_t *rom, size_t size) { (void)rom; (void)size; return false; }
void md_rom_name(const uint8_t *rom, size_t size, char *out, size_t n) { (void)rom; (void)size; if (n) out[0] = 0; }
int  md_open(const uint8_t *rom, size_t size, uint32_t sample_rate) { (void)rom; (void)size; (void)sample_rate; return -1; }
void md_close(void) {}
bool md_is_open(void) { return false; }
bool md_pal(void) { return false; }
float md_pixel_aspect(void) { return 1; }
void md_set_pad(uint16_t buttons) { (void)buttons; }
void md_run_frame(void) {}
void md_run_unseen(int lines) { (void)lines; }
void mde_open(const uint8_t *rom, size_t size, MdTall *t) { (void)rom; (void)size; (void)t; }
void mde_close(void) {}
void mde_reset(void) {}
void mde_start(MdTall *t, uint16_t pad) { (void)t; (void)pad; }
void mde_end(MdTall *t) { (void)t; }
bool mdt_alive(const MdTall *t, int y0, int y1) { (void)t; (void)y0; (void)y1; return false; }
const uint32_t *md_screen(int *w, int *h, int *stride) { *w = *h = *stride = 0; return NULL; }
int  md_audio_read(int16_t *out, int max_frames) { (void)out; (void)max_frames; return 0; }
void md_set_audio_rate(double sample_rate) { (void)sample_rate; }
uint8_t  md_ram8(uint32_t addr) { (void)addr; return 0; }
uint16_t md_ram16(uint32_t addr) { (void)addr; return 0; }
void     md_ram_write8(uint32_t addr, uint8_t v) { (void)addr; (void)v; }
void     md_ram_write16(uint32_t addr, uint16_t v) { (void)addr; (void)v; }
uint8_t  md_vdp_reg(int r) { (void)r; return 0; }
uint8_t  md_vram8(uint32_t addr) { (void)addr; return 0; }
uint16_t md_vram16(uint32_t addr) { (void)addr; return 0; }
uint32_t md_cram_rgb(int index) { (void)index; return 0; }
uint16_t md_vsram16(int index) { (void)index; return 0; }
uint8_t *md_sram(size_t *size) { *size = 0; return NULL; }
void md_load_sram(const uint8_t *data, size_t size) { (void)data; (void)size; }
size_t md_state_size(void) { return 0; }
void md_state_save(uint8_t *dst) { (void)dst; }
int  md_state_load(const uint8_t *src) { (void)src; return -1; }

bool mdw_frame(MdWall **w, const MdTall *t) { (void)w; (void)t; return false; }
const uint32_t *mdw_picture(const MdWall *w, int *pw, int *ph) { (void)w; (void)pw; (void)ph; return NULL; }
void mdw_free(MdWall **w) { (void)w; }
bool mdw_beside(const MdWall *w, uint32_t *out, int ow, int oh, int gx, int gy) { (void)w; (void)out; (void)ow; (void)oh; (void)gx; (void)gy; return false; }

const MdtProfile *mdt_profile(const uint8_t *rom, size_t size) { (void)rom; (void)size; return NULL; }
int  mdt_id(const MdtProfile *p) { (void)p; return MDT_NONE; }
int  mdt_init(MdTall *t, const MdtProfile *p) { memset(t, 0, sizeof *t); (void)p; return -1; }
void mdt_free(MdTall *t) { (void)t; }
void mdt_reset(MdTall *t) { (void)t; }
uint8_t *mdt_memo_save(MdTall *t, size_t *size, bool always) { (void)t; (void)size; (void)always; return NULL; }
void mdt_memo_load(MdTall *t, const uint8_t *d, size_t size) { (void)t; (void)d; (void)size; }
void mdt_frame(MdTall *t) { (void)t; }
int  mdt_unseen(const MdTall *t) { (void)t; return -1; }
void mdt_rows(MdTall *t, int y0, int y1) { (void)t; (void)y0; (void)y1; }
void mdt_set_wide(MdTall *t, bool on) { (void)t; (void)on; }
void mdt_layout_size(const MdTall *t, int *w, int *h) { (void)t; *w = *h = 0; }
bool mdt_edges(const MdTall *t, int *y0, int *y1, bool *left, bool *right) { (void)t; *y0 = *y1 = 0; *left = *right = false; return false; }
int  mdt_focus_y(const MdTall *t) { (void)t; return -1; }
bool mdt_live_rect(const MdTall *t, int *x0, int *y0, int *x1, int *y1, int *table) { (void)t; (void)x0; (void)y0; (void)x1; (void)y1; (void)table; return false; }
uint16_t mdt_map_buttons(const MdTall *t, uint8_t gb_buttons) { (void)t; (void)gb_buttons; return 0; }
