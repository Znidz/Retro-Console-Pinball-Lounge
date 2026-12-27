/*
 * sn_none.c - no Super Nintendo: sn.h and sntall.h for the builds made without LakeSnes (the desktop versions, for now), as
 * md_none.c does for the Mega Drive. A Super Nintendo ROM is then not recognised.
 */
#include "sn.h"
#include "sntall.h"
#include "battle.h"
#include <string.h>

bool sn_is_rom(const uint8_t *rom, size_t size, char *title) { (void)rom; (void)size; (void)title; return false; }
Sn  *sn_open(const uint8_t *rom, size_t size, uint32_t sample_rate) { (void)rom; (void)size; (void)sample_rate; return NULL; }
void sn_close(Sn *s) { (void)s; }
uint8_t *sn_ram(Sn *s) { (void)s; return NULL; }
void sn_set_pad(Sn *s, uint16_t buttons) { (void)s; (void)buttons; }
int  sn_audio_read(Sn *s, int16_t *out, int max_frames) { (void)s; (void)out; (void)max_frames; return 0; }
void sn_set_audio_rate(Sn *s, double rate) { (void)s; (void)rate; }
size_t sn_state_size(Sn *s) { (void)s; return 0; }
void sn_state_save(Sn *s, uint8_t *dst) { (void)s; (void)dst; }
bool sn_state_load(Sn *s, const uint8_t *src, size_t size) { (void)s; (void)src; (void)size; return false; }

const SntProfile *snt_profile(const uint8_t *rom, size_t size) { (void)rom; (void)size; return NULL; }
int  snt_id(const SntProfile *p) { (void)p; return SNT_NONE; }
int  snt_init(SnTall *t, const SntProfile *p, Sn *sn) { memset(t, 0, sizeof *t); (void)p; (void)sn; return -1; }
void snt_free(SnTall *t) { (void)t; }
void snt_reset(SnTall *t) { (void)t; }
void snt_run_frame(SnTall *t) { (void)t; }
void snt_layout_size(const SnTall *t, int *w, int *h) { (void)t; *w = *h = 0; }
bool snt_edges(const SnTall *t, int *y0, int *y1, bool *left, bool *right) { (void)t; *y0 = *y1 = 0; *left = *right = false; return false; }
int  snt_focus_y(const SnTall *t) { (void)t; return -1; }
uint8_t *snt_memo_save(SnTall *t, size_t *size, bool always) { (void)t; (void)size; (void)always; return NULL; }
void snt_memo_load(SnTall *t, const uint8_t *d, size_t size) { (void)t; (void)d; (void)size; }

void bat_more_rows(Bat *b, int y0, int y1) { (void)b; (void)y0; (void)y1; }
int  bat_rows(const Bat *b) { (void)b; return 0; }
