/*
 * fast.h (4.3) - the ways taken most, short. The machine's state after them is the same as by the long ones, to the cycle.
 *
 * snes->fast: while hPos stays under it, time can pass with nothing else to do: no event of the line, no DRAM refresh, no timer, no
 * interrupt, no (H)DMA asked for. 0: not known, snes_runCycles does it and works it out again. Whatever could ask for one of those
 * puts it at 0.
 *
 * snes->page: where each 8 KB of the address space is, NULL where a read is more than a read.
 */
#ifndef LS_FAST_H
#define LS_FAST_H

#include "snes.h"

static inline void fast_time(Snes* snes, int cycles) {
  unsigned p = snes->hPos + (unsigned) cycles;
  if(p < snes->fast) {
    snes->hPos = p;
    snes->cycles += cycles;
  } else snes_runCycles(snes, cycles);
}

static inline uint8_t fast_read(Snes* snes, uint32_t adr) {
  const uint8_t* page = snes->page[adr >> 13 & 0x7ff];
  int cycles = snes->access[adr >> 8 & 0xffff];
  unsigned p = snes->hPos + (unsigned) cycles;
  if(page != NULL && p < snes->fast) {
    snes->hPos = p;
    snes->cycles += cycles;
    return snes->openBus = page[adr & 0x1fff];
  }
  return snes_cpuRead(snes, adr);
}

static inline void fast_write(Snes* snes, uint32_t adr, uint8_t val) {
  int cycles = snes->access[adr >> 8 & 0xffff];
  unsigned p = snes->hPos + (unsigned) cycles;
  adr &= 0xffffff;
  if(p < snes->fast && ((adr & 0xfe0000) == 0x7e0000 || (adr & 0x40e000) == 0)) {
    snes->hPos = p;
    snes->cycles += cycles;
    snes->openBus = val;
    snes->loopBroken = true;
    snes->ram[(adr & 0x40e000) == 0 ? adr & 0x1fff : adr & 0x1ffff] = val;
    return;
  }
  snes_cpuWrite(snes, adr, val);
}

static inline void fast_idle(Snes* snes) {
  unsigned p = snes->hPos + 6u;
  if(p < snes->fast) {
    snes->hPos = p;
    snes->cycles += 6;
  } else snes_cpuIdle(snes, false);
}

#endif
