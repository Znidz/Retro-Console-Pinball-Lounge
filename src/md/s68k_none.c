/*
 * s68k_none.c - no Mega CD: its second processor (src/md/gpgx/m68k/s68kcpu.c), which no cartridge uses, left out of the builds.
 * Its table of instructions took as much room as the first one's, in the program and in each copy of it (mdecho.h).
 */
#include "shared.h"

m68ki_cpu_core s68k;
void s68k_init(void) {}
void s68k_pulse_reset(void) {}
void s68k_run(unsigned int cycles) { s68k.cycles = cycles; }
int s68k_cycles(void) { return 0; }
void s68k_update_irq(unsigned int mask) { (void)mask; }
void s68k_pulse_halt(void) {}
void s68k_clear_halt(void) {}
void s68k_pulse_wait(unsigned int address, unsigned int write_access) { (void)address; (void)write_access; }
void s68k_clear_wait(void) {}
unsigned int s68k_get_reg(m68k_register_t reg) { (void)reg; return 0; }
void s68k_set_reg(m68k_register_t reg, unsigned int value) { (void)reg; (void)value; }
