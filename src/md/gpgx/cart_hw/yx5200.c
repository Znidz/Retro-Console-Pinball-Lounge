/****************************************************************************
 *  Retro Console Pinball Lounge: the YX5200 MP3 module of some homebrew
 *  cartridges is not emulated here (it needs an MP3 decoder and no pinball
 *  game uses it). These stand in for Genesis Plus GX's yx5200.c.
 ****************************************************************************/
#include "shared.h"

void yx5200_init(int samplerate) { (void)samplerate; }
void yx5200_reset(void) {}
void yx5200_write(unsigned int rx_data) { (void)rx_data; }
void yx5200_update(unsigned int samples) { (void)samples; }
int yx5200_context_save(uint8 *state) { (void)state; return 0; }
int yx5200_context_load(uint8 *state) { (void)state; return 0; }
