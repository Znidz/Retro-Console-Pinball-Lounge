/* mdecho.c - see mdecho.h */
#include "mdecho.h"
#include "../core/crew.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

extern const MdCopy mc1_md_copy, mc2_md_copy, mc3_md_copy, mc4_md_copy, mc5_md_copy;
static const MdCopy *const COPY[MDE_COPIES] = { &mc1_md_copy, &mc2_md_copy, &mc3_md_copy, &mc4_md_copy, &mc5_md_copy };

#define PARTS (MDE_COPIES - 1)
#define SLOW 13000                  /* microseconds a frame: a phone too slow for the echoes */

/* a game: its flippers' keys, its plunger's, its ball's tiles (left out of the echoes), the column the ball is held at, and for
 * each part of its table the camera's line (so that no flipper is where two parts
 * meet, half way of what both show) */
typedef struct {
    int id;
    uint16_t flippers, plunger;
    int nball;
    uint16_t ball[8];
    int x, up, down, rest, near;    /* where it is held (hold); how near the part's line is near enough */
    int parts;
    int16_t cam[PARTS];
} EchoDef;

static const EchoDef DEFS[] = {
    { MDT_PSYCHO, MD_LEFT | MD_C, MD_DOWN, 1, { 0x5B1 }, 200, 0, 0, 97, 20, 4, { -24, 170, 360, 560 } },
    { MDT_DEVIL, MD_LEFT | MD_B, MD_B, 4, { 0x0BC, 0x0C0, 0x0C4, 0x0C8 }, 120, 30, 215, 110, 20, 4, { 0, 130, 300, 472 } },
    { MDT_DRAGON, MD_LEFT | MD_B, MD_B, 4, { 0x2C0, 0x2C4, 0x2C8, 0x2CC }, 200, 100, 100, 100, 1, 4, { 0, 150, 320, 464 } },
    { MDT_CRUE, MD_LEFT | MD_C, MD_A, 1, { 0x3F0 }, 120, -10, 200, 100, 8, 4, { 0, 195, 390, 586 } },
};

typedef struct {
    const MdCopy *m;
    bool open;
    int state, part, age, still, lost, push;
    int cam_was, y;                 /* the ball's line once near */
    bool near;
    uint16_t pad;
    const uint8_t *load;            /* a state to start from */
    MdtLines l;
} Echo;
enum { E_OFF, E_TRAVELS, E_LIVES };

static struct {
    const MdtProfile *p;
    const EchoDef *d;
    uint8_t *rom, *state;
    size_t rom_size;
    Echo e[MDE_COPIES];             /* the parts', then the one on its way */
    Crew crew;
    int wait, slot, took;
    int tick, tires;
    bool ease, near[PARTS];         /* 4.1: a part of the table is shown (MdTall.row0): the parts of it in it */
    bool tired;
    int64_t from;
} E;

/* A clock, to see whether the echoes make the phone late */
static int64_t now_us(void)
{
    struct timespec s;
    clock_gettime(CLOCK_MONOTONIC, &s);
    return (int64_t)s.tv_sec * 1000000 + s.tv_nsec / 1000;
}

static void put32(const MdCopy *m, uint32_t a, int32_t v) { m->ram_write16(a, (uint16_t)((uint32_t)v >> 16)); m->ram_write16(a + 2, (uint16_t)v); }

/* The ball at its column, still. The games' cameras go after it when it nears the top or the bottom of the screen: so while the
 * part is not there yet it is held near one of them, line `up` or `down` of the screen, then where the camera rests. */
static void hold(Echo *e)
{
    const MdCopy *m = e->m;
    const EchoDef *g = E.d;
    int d = g->cam[e->part] - e->l.cam;
    if (abs(d) <= g->near) e->near = true;
    int x = g->x, on = e->near ? g->rest : d < 0 ? g->up : g->down, y = e->l.cam + on;
    if (e->near && g->id != MDT_PSYCHO) { if (!e->y) e->y = y; y = e->y; }          /* there: at one line of the table */
    switch (g->id) {
    case MDT_PSYCHO:                                        /* the camera comes to it wherever it is, slowly; 24.8, three times: now
                                                             * and the two frames before (its speed) */
        y = g->cam[e->part] + g->rest;
        e->y += y - e->y > 7 ? 7 : y - e->y < -7 ? -7 : y - e->y;
        y = e->y;
        for (uint32_t i = 0; i < 3; i++) { put32(m, 0xFFEE4A + 8 * i, (x + 25) * 256); put32(m, 0xFFEE4E + 8 * i, (y + 8) * 256); }
        break;
    case MDT_DEVIL:                                         /* on the screen, 1/32 of a pixel */
        m->ram_write16(0xFFB9B4, (uint16_t)((x + 128) * 32));
        m->ram_write16(0xFFB9B6, (uint16_t)((on + 128) * 32));
        break;
    case MDT_DRAGON: {                                      /* 1/64 of a pixel, and the speeds; its camera can be written */
        int c = e->near ? g->cam[e->part] : e->l.cam + (d < -4 ? -4 : d > 4 ? 4 : d);
        m->ram_write16(0xFFE70C, (uint16_t)((x + 357) * 64));
        m->ram_write16(0xFFE70E, (uint16_t)((y + 265) * 64));
        m->ram_write16(0xFFE712, 0);
        m->ram_write16(0xFFE714, 0);
        m->ram_write16(0xFFE608, (uint16_t)c);
        m->ram_write16(0xFFE5C8, (uint16_t)c);
        break; }
    case MDT_CRUE:                                          /* 16.16, and the speeds */
        put32(m, 0xFF9330, (x + 8) * 65536);
        put32(m, 0xFF9334, (y + 8) * 65536);
        put32(m, 0xFF933C, 0);
        put32(m, 0xFF9340, 0);
        break;
    }
}

/* a frame of an echo (on any thread) */
static void echo_run(void *job)
{
    Echo *e = (Echo *)job;
    if (!e->open) {
        if (e->m->open(E.rom, E.rom_size, 22050) != 0) { e->state = E_OFF; return; }
        e->open = true;
    }
    if (e->state == E_OFF) return;
    if (e->load) {
        int bad = e->m->state_load(e->load);
        e->load = NULL;
        if (bad) { e->state = E_OFF; return; }
    }
    e->cam_was = e->l.cam;
    e->age++;
    hold(e);
    if (e->state == E_TRAVELS && e->still > 8 && !e->near && !e->push) e->push = 90;    /* it waits on the plunger: launched */
    if (e->push > 0) { e->push--; e->pad = e->push > 10 ? E.d->plunger : 0; }
    e->m->set_pad(e->pad);
    e->m->run_silent();
    if (!e->m->lines(E.p, E.d->ball, E.d->nball, &e->l) || e->l.slot != E.slot) { if (++e->lost > 8) e->state = E_OFF; e->l.table = false; return; }
    e->lost = 0;
    if (e->state == E_LIVES && abs(e->l.cam - E.d->cam[e->part]) > 48) e->state = E_OFF;       /* something took its ball */
    if (e->state != E_TRAVELS) return;
    e->still = abs(e->l.cam - e->cam_was) <= 1 ? e->still + 1 : 0;
    if (e->near && e->still >= 8 && !e->push) e->state = E_LIVES;                          /* (3.8: the plunger let go: its keys are the player's) */
    else if (e->age > 400) e->state = E_OFF;
}

/* The copies of the machine for this game, if it is one whose ball and camera are known (DEFS) */
void mde_open(const uint8_t *rom, size_t size, MdTall *t)
{
    const MdtProfile *p = t->p;
    mde_close();
    for (size_t i = 0; i < sizeof DEFS / sizeof DEFS[0]; i++) if (DEFS[i].id == mdt_id(p)) E.d = &DEFS[i];
    if (!E.d) return;
    t->ball = E.d->ball;
    t->nball = E.d->nball;
    E.p = p;
    E.rom = (uint8_t *)malloc(size);
    E.state = (uint8_t *)malloc(md_state_size());
    if (!E.rom || !E.state) { mde_close(); return; }
    memcpy(E.rom, rom, size);
    E.rom_size = size;
    for (int i = 0; i < MDE_COPIES; i++) {
        Echo *e = &E.e[i];
        e->m = COPY[i];
        e->l.a = (uint8_t *)malloc((size_t)3 * 224 * MDT_W_MAX + MDT_BANK_SIZE);
        if (!e->l.a) { mde_close(); return; }
        e->l.b = e->l.a + (size_t)224 * MDT_W_MAX;
        e->l.s = e->l.b + (size_t)224 * MDT_W_MAX;
        e->l.pat = E.d->id == MDT_DEVIL ? e->l.s + (size_t)224 * MDT_W_MAX : NULL;
    }
    crew_open(&E.crew, echo_run);
    /* 3.10: the copies are made ready now, as the game is loaded: each takes a frame's time, and it was seen as each first came */
    for (int i = 0; i < MDE_COPIES; i++) crew_job(&E.crew, &E.e[i]);
    crew_start(&E.crew);
    crew_finish(&E.crew);
}

/* The copies stopped and freed */
void mde_close(void)
{
    crew_close(&E.crew);
    for (int i = 0; i < MDE_COPIES; i++) {
        if (E.e[i].open) E.e[i].m->close();
        free(E.e[i].l.a);
    }
    free(E.rom);
    free(E.state);
    memset(&E, 0, sizeof E);
}

/* Another table, or a saved game loaded: the echoes start again in a moment */
void mde_reset(void)
{
    for (int i = 0; i < MDE_COPIES; i++) E.e[i].state = E_OFF;
    E.wait = 10;
}

/* 4.1: with a part of the table shown (a handheld's CLOSE-UP), what the player sees of the echoes is a strip above the camera's screen and one
 * under it. The parts there run as ever; the others once in four frames, and are not brought up to date: they are alive as the ball comes,
 * for a quarter of the work */
static void in_view(const MdTall *t)
{
    int y0, y1;
    bool l, r;
    E.ease = t->row1 != 0 && mdt_edges(t, &y0, &y1, &l, &r);
    if (!E.ease || t->row1 < 0) return;                     /* (not shown at all: a frame between others, as in the last one) */
    int v0 = t->row0 - y0 + t->wy0 - 16, v1 = t->row1 - y0 + t->wy0 + 16;      /* the lines of the table shown */
    int in0 = t->cam + 48 + 48, in1 = t->cam + 224 - 48;    /* those that are always the game's own (merge_echoes) */
    if (in0 > v1) in0 = v1;
    if (in1 < v0) in1 = v0;
    for (int i = 0; i < E.d->parts; i++) {
        int c0 = E.d->cam[i] + 16, c1 = E.d->cam[i] + 224;
        int above = in0 < c1 ? in0 : c1, under = v1 < c1 ? v1 : c1;
        E.near[i] = above > (v0 > c0 ? v0 : c0) || under > (in1 > c0 ? in1 : c0);
    }
}

/* The echoes' frame, on other threads, while the game runs its own. The one on its way takes the place of an old one when it
 * has arrived */
void mde_start(MdTall *t, uint16_t pad)
{
    if (!E.d) return;
    E.from = now_us();
    if (t->table && t->settle == 1) { E.tired = E.tires > 2; E.took = 0; }     /* (4.1: a machine too slow three times stays so) */
    if (!t->table || E.tired) { mde_reset(); return; }
    E.slot = t->slot;
    E.tick++;
    in_view(t);
    Echo *way = &E.e[PARTS];
    if (way->state == E_LIVES) {                            /* arrived: it takes the place of the old one */
        Echo old = E.e[way->part];
        E.e[way->part] = *way;
        *way = old;
        way->state = E_OFF;
        E.wait = 10;
    }
    if (E.wait > 0) E.wait--;
    if (way->state == E_OFF && !E.wait && t->settle > 40 && t->steady > 10) {
        int best = -1;
        for (int i = 0; i < E.d->parts; i++) {
            if (abs(t->cam - E.d->cam[i]) < 24) continue;   /* in view */
            bool stale = E.d->id == MDT_DEVIL && E.e[i].state == E_LIVES && E.e[i].l.born < t->bank_seen[i];     /* the ball was there since */
            if (E.ease && E.e[i].state == E_LIVES && (!E.near[i] || E.e[i].age < 400)) continue;
            if (E.e[i].state == E_LIVES && E.e[i].age < 150 && !stale) continue;
            if (stale) { best = i; break; }
            if (best < 0 || (E.e[best].state == E_LIVES && (E.e[i].state != E_LIVES || E.e[i].age > E.e[best].age))) best = i;
        }
        if (best >= 0) {
            md_state_save(E.state);
            way->load = E.state;
            way->state = E_TRAVELS;
            way->part = best;
            way->age = way->still = way->lost = way->push = 0;
            way->l.cam = t->cam;
            way->y = E.d->id == MDT_PSYCHO ? (int)((uint32_t)md_ram16(0xFFEE56) << 16 | md_ram16(0xFFEE58)) / 256 - 8 : 0;
            way->near = false;
            way->l.born = t->clock;
            E.wait = 30;
        }
    }
    for (int i = 0; i < MDE_COPIES; i++) {
        E.e[i].l.fresh = false;
        if (E.e[i].state == E_OFF) continue;
        if (E.ease && i < PARTS && E.e[i].state == E_LIVES && !E.near[i] && (E.tick + i) % 4) continue;
        E.e[i].pad = pad & E.d->flippers;
        crew_job(&E.crew, &E.e[i]);
    }
    crew_start(&E.crew);
}

/* The echoes' frame is over: their lines go to the table. Too slow on average: they stop, the game's speed first */
void mde_end(MdTall *t)
{
    t->nechoes = 0;
    bool ran = crew_finish(&E.crew);
    for (int i = 0; i < PARTS; i++) if (E.e[i].state == E_LIVES && E.e[i].l.table) t->echo[t->nechoes++] = &E.e[i].l;
    if (!ran) return;
    int us = (int)(now_us() - E.from);
    E.took += ((us < 40000 ? us : 40000) - E.took) / 64;
    if (E.took > SLOW && !E.tired) { E.tired = true; E.tires++; }      /* the game's speed first */
}

/* The state of the echoes in words, for the tools. Returns how many are alive */
int mde_info(char *out, size_t n)
{
    int alive = 0;
    size_t k = 0;
    if (n) out[0] = 0;
    for (int i = 0; i < MDE_COPIES; i++) {
        const Echo *e = &E.e[i];
        alive += i < PARTS && e->state == E_LIVES;
        if (k < n) k += (size_t)snprintf(out + k, n - k, " %d:%d/%d cam %d near %d age %d still %d push %d", i, e->state, e->part, e->l.cam, e->near, e->age, e->still, e->push);
    }
    return alive;
}
