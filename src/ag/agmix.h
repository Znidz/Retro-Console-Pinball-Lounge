/* agmix.h - see agmix.c */
#ifndef PB_AGMIX_H
#define PB_AGMIX_H
#include <stdint.h>

struct ARMCore;
void agmix_open(struct ARMCore *cpu, uint32_t address);

#endif
