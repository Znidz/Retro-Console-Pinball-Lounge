/* ag_none.c - the Game Boy Advance left out (the versions for iPhone and computers): no ROM of it is known */
#include "agtall.h"
#include <string.h>

bool ag_is_rom(const uint8_t *rom, size_t size, char code[5]) { (void)rom; (void)size; (void)code; return false; }
int  ag_audio_read(Ag *a, int16_t *out, int max_frames) { (void)a; (void)out; (void)max_frames; return 0; }
void ag_set_audio_rate(Ag *a, double sample_rate) { (void)a; (void)sample_rate; }
uint8_t *ag_sram(Ag *a, size_t *size) { (void)a; *size = 0; return NULL; }
void ag_load_sram(Ag *a, const uint8_t *data, size_t size) { (void)a; (void)data; (void)size; }
size_t ag_state_size(const Ag *a) { (void)a; return 0; }
void ag_state_save(Ag *a, uint8_t *dst) { (void)a; (void)dst; }
bool ag_state_load(Ag *a, const uint8_t *src) { (void)a; (void)src; return false; }
int  agt_id(const uint8_t *rom, size_t size) { (void)rom; (void)size; return AGT_NONE; }
int  agt_init(AgTall *t, const uint8_t *rom, size_t size, uint32_t sample_rate) { memset(t, 0, sizeof *t); (void)rom; (void)size; (void)sample_rate; return -1; }
void agt_free(AgTall *t) { (void)t; }
void agt_reset(AgTall *t) { (void)t; }
void agt_run_frame(AgTall *t, uint16_t pad) { (void)t; (void)pad; }
void agt_rows(AgTall *t, int y0, int y1) { (void)t; (void)y0; (void)y1; }
void agt_layout_size(const AgTall *t, int *w, int *h) { (void)t; *w = *h = 0; }
bool agt_edges(const AgTall *t, int *y0, int *y1, bool *left, bool *right) { (void)t; *y0 = *y1 = 0; *left = *right = false; return false; }
int  agt_focus_y(const AgTall *t) { (void)t; return -1; }
int  agt_rumble(AgTall *t) { (void)t; return 0; }
bool agt_ball(const AgTall *t, float *x, float *y, float *vx, float *vy) { (void)t; *x = *y = *vx = *vy = 0; return false; }
