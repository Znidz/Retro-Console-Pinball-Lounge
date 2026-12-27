/*
 * agmix.c - the sound mixer of the Game Boy Advance's games, its inner loops run natively (5.3).
 *
 * Most of these games have the same mixer (Nintendo's own library), put in the fast work RAM as they start: for each voice, each sample is read from
 * the cartridge, made louder or softer and added to the sound of the frame, 224 samples at a time. In Pokemon Ruby & Sapphire that is half of all the
 * instructions of a frame, in the game and in each of its twins. The three loops where nearly all of it goes are done here as the processor does them:
 * the same registers, memory, flags and cycles after each turn. A turn that would pass the machine's next event (a timer, the end of a line), or that is
 * the last one, is left to the emulator: so nothing can tell the difference, and saved games are the same.
 */
#include "agmix.h"
#include <mgba/internal/arm/arm.h>
#include <mgba/internal/arm/macros.h>
#include <mgba/internal/gba/gba.h>
#include <string.h>

/* where the three loops are from the first one, and the sum of what is there: with anything else the emulator does all of it */
#define OTHER     0x630             /* the left side of the sound is this much after the right one */

/* the memory the sound is made in, the large one (as here) or the fast one, and the cycles that a byte or a word there takes more */
typedef struct { uint8_t *at; uint32_t mask; int bank, byte, word; } Ram;

static Ram ram_of(const struct GBAMemory *m, uint32_t address)
{
    if ((address & 0x3FFFFFFF) >> 24 == 2) return (Ram){ (uint8_t *)m->wram, 0x3FFFF, 2, m->waitstatesNonseq16[2], m->waitstatesNonseq32[2] };
    return (Ram){ (uint8_t *)m->iwram, 0x7FFF, 3, 0, 0 };
}
enum { REVERB = 0, FIXED = 0x1EC, SLIDING = 0x2F8 };
static const struct { uint16_t at, words; uint32_t sum; } LOOP[3] = { { REVERB, 15, 0xcf368801u }, { FIXED - 8, 15, 0xdcc99d9u }, { SLIDING - 8, 28, 0xe3b6fc50u } };

/* Is the loop what it is known to be? The game could have put something else there */
static bool known(const uint32_t *code, int words, uint32_t sum)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < words; i++) h = (h ^ code[i]) * 16777619u;
    return h == sum;
}

/* the cycles that a multiplication by v takes more */
static inline int slow(int32_t v)
{
    uint32_t u = (uint32_t)(v ^ (v >> 31));
    return u < 0x100 ? 1 : u < 0x10000 ? 2 : u < 0x1000000 ? 3 : 4;
}

static inline uint32_t ror8(uint32_t v) { return v >> 8 | v << 24; }

/* the flags after a = b + c, and after a = b - c */
static void flags_add(struct ARMCore *cpu, uint32_t b, uint32_t c)
{
    uint32_t a = b + c;
    cpu->cpsr.n = a >> 31;
    cpu->cpsr.z = !a;
    cpu->cpsr.c = a < b;
    cpu->cpsr.v = (~(b ^ c) & (b ^ a)) >> 31;
}
static void flags_sub(struct ARMCore *cpu, uint32_t b, uint32_t c)
{
    uint32_t a = b - c;
    cpu->cpsr.n = a >> 31;
    cpu->cpsr.z = !a;
    cpu->cpsr.c = b >= c;
    cpu->cpsr.v = ((b ^ c) & (b ^ a)) >> 31;
}

/* the echo of the sound before, over the whole of it: each new sample from four old ones */
static bool reverb(struct ARMCore *cpu, const struct GBAMemory *m)
{
    uint32_t r5 = (uint32_t)cpu->gprs[5], r6 = (uint32_t)cpu->gprs[6], r7 = (uint32_t)cpu->gprs[7];
    int32_t r3 = cpu->gprs[3], r4 = cpu->gprs[4], r0 = 0, r1 = 0, cycles = cpu->cycles;
    const Ram o = ram_of(m, r5);
    const uint32_t bank = (uint32_t)o.bank, k = o.mask;
    uint8_t *ram = o.at;
    if (r4 < 2 || r4 > 0x1000 || r6 > 0x1000 || r5 >> 24 != bank || r7 >> 24 != bank || (r5 & k) + r6 + (uint32_t)r4 > k || (r7 & k) + r6 + (uint32_t)r4 > k) return false;
    int cost = 4 * (3 + o.byte) + 3 + 1 + slow(r3) + 3 + 2 * (2 + o.byte) + 1 + 3, n = 0;
    for (; r4 > 1 && cycles + cost < cpu->nextEvent; n++, cycles += cost, r4--) {
        int8_t *a = (int8_t *)ram + ((r5 & k) + r6), *b = (int8_t *)ram + (r5 & k);
        r1 = (int8_t)ram[r7 & k];
        r0 = *a + *b + (int8_t)ram[(r7 & k) + r6] + r1;
        r1 = (int32_t)((uint32_t)r0 * (uint32_t)r3);
        r0 = r1 >> 9;
        if (r0 & 0x80) r0++;
        *a = (int8_t)r0;
        *b = (int8_t)r0;
        r5++;
        r7++;
    }
    if (!n) return false;
    cpu->gprs[0] = r0;
    cpu->gprs[1] = r1;
    cpu->gprs[4] = r4;
    cpu->gprs[5] = (int32_t)r5;
    cpu->gprs[7] = (int32_t)r7;
    cpu->cycles = cycles;
    flags_sub(cpu, (uint32_t)r4 + 1, 1);
    return true;
}

/* A voice added to the sound: a sample at a time (sliding: between two samples, at a speed of its own), four to a word; the top two bits of r5 count them */
static inline bool voice(struct ARMCore *cpu, const struct GBAMemory *m, bool sliding)
{
    uint32_t r3 = (uint32_t)cpu->gprs[3], r5 = (uint32_t)cpu->gprs[5], r6 = (uint32_t)cpu->gprs[6], r7 = (uint32_t)cpu->gprs[7];
    uint32_t r9 = (uint32_t)cpu->gprs[9], r4 = (uint32_t)cpu->gprs[4], lr = 0, ip = 0;
    uint32_t left = (uint32_t)cpu->gprs[10], right = (uint32_t)cpu->gprs[11];
    int32_t r0 = cpu->gprs[0], r1 = cpu->gprs[1], r2 = cpu->gprs[2], r8 = cpu->gprs[8], cycles = cpu->cycles;
    const int8_t *rom = (const int8_t *)m->rom;
    unsigned bank = r3 >> 24;
    const Ram ram = ram_of(m, r5);
    if (bank < 8 || bank > 13 || (r5 & 0x3FFFFFFF) >> 24 != (uint32_t)ram.bank || r8 < 0 || r8 > 0x1000 || (r5 & ram.mask) + (uint32_t)r8 + OTHER + 8 > ram.mask || r5 & 3)
        return false;
    int read = 3 + m->waitstatesNonseq16[bank], n = 0;
    uint32_t top = (uint32_t)m->romSize, word = 0;
    bool wrapped = false;
    for (;; n++) {
        bool last = r5 >> 30 == 3;                          /* the fourth of a word */
        if (last && r8 <= 4) break;                         /* the end of the sound */
        int cost = last ? 1 + 1 + 2 + 2 + 1 + 3 + 3 + 3 + 4 * ram.word : 1 + 3;
        uint32_t at = r3 & 0x1FFFFFF, next = 0;
        int32_t s;
        if (sliding) {
            lr = (uint32_t)r0 + (uint32_t)((int32_t)(r9 * (uint32_t)r1) >> 23);
            s = (int32_t)lr;
            cost += 1 + slow(r1) + 1 + 2 * (1 + slow(s) + 2) + 2;
            next = (r9 + r4) >> 23;
            if (next) {
                if (at + next + 2 >= top || next > 0x10000 || (int32_t)((uint32_t)r2 - next) <= 0) break;       /* the end of the voice, or a loop in it */
                cost += 1 + 3 + 2 + (next > 1 ? read : 1) + read + 1;
            } else cost += 3;
        } else {
            if (at + 1 >= top) break;
            s = rom[at];
            cost += read + 2 * (1 + slow(s) + 2);
        }
        if (cycles + cost >= cpu->nextEvent) break;
        cycles += cost;
        r6 = ((left * (uint32_t)s) & ~0xFF0000u) + ror8(r6);
        ip = (right * (uint32_t)s) & ~0xFF0000u;
        r7 = ip + ror8(r7);
        if (sliding) {
            r9 += r4;
            lr = next;
            if (next) {
                r9 &= ~0x3F800000u;
                r2 -= (int32_t)next;
                if (--lr) { r3 += lr; r0 = rom[at + lr]; } else r0 += r1;
                r3++;
                r1 = rom[r3 & 0x1FFFFFF] - r0;
            }
        } else { r3++; r0 = s; r1 = (int32_t)ip; }
        word = r5;
        r5 += 0x40000000;
        wrapped = last;
        if (last) {
            uint8_t *o = ram.at + (r5 & ram.mask);
            memcpy(o + OTHER, &r7, 4);
            memcpy(o, &r6, 4);
            r5 += 4;
            r8 -= 4;
            memcpy(&r6, o + 4, 4);
            memcpy(&r7, o + 4 + OTHER, 4);
        }
    }
    if (!n) return false;
    if (wrapped) flags_sub(cpu, (uint32_t)r8 + 4, 4); else flags_add(cpu, word, 0x40000000);
    cpu->gprs[0] = r0;
    cpu->gprs[1] = r1;
    cpu->gprs[3] = (int32_t)r3;
    cpu->gprs[5] = (int32_t)r5;
    cpu->gprs[6] = (int32_t)r6;
    cpu->gprs[7] = (int32_t)r7;
    cpu->gprs[8] = r8;
    if (sliding) {
        cpu->gprs[2] = r2;
        cpu->gprs[9] = (int32_t)r9;
        cpu->gprs[12] = (int32_t)ip;
        cpu->gprs[14] = (int32_t)lr;
    }
    cpu->cycles = cycles;
    return true;
}

/* The processor is at `at` from the mixer's first loop: as many turns as can be done of the loop there. false: none, the emulator goes on */
static bool mix(struct ARMCore *cpu, uint32_t at)
{
    int k = at == REVERB ? 0 : at == FIXED ? 1 : 2;
    const struct GBAMemory *m = &((struct GBA *)cpu->master)->memory;
    if (cpu->memory.activeSeqCycles32 || cpu->memory.activeNonseqCycles32) return false;
    if (!(cpu->mixKnown >> k & 1)) {                        /* looked at once a frame */
        cpu->mixKnown |= 1 << k;
        if (known(m->iwram + ((cpu->mixer + LOOP[k].at) & 0x7FFF) / 4, LOOP[k].words, LOOP[k].sum)) cpu->mixKnown |= 8 << k;
    }
    if (!(cpu->mixKnown >> k & 8)) return false;
    return k == 0 ? reverb(cpu, m) : k == 1 ? voice(cpu, m, false) : voice(cpu, m, true);
}

/* This machine's mixer is at this address of the fast work RAM (its first loop), once the game has put it there. 0: it has none that is known */
void agmix_open(struct ARMCore *cpu, uint32_t address)
{
    cpu->mixer = address;
    cpu->mix = mix;
    cpu->mixAt[0] = address + REVERB + 4;                   /* (as the program counter is before an instruction here) */
    cpu->mixAt[1] = address + FIXED + 4;
    cpu->mixAt[2] = address + SLIDING + 4;
}
