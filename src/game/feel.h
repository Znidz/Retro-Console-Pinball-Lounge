/*
 * feel.h - what the player's hands should feel (4.5): the hit of the frame just run, its kind and its strength (PbFeel, pinball.h). Read only:
 * nothing of a game is written. Included by pinball.c alone.
 *
 * Two games say it themselves:
 *   - Pokemon Pinball (its cartridge had a motor): a pattern of 8 bits, turned by one a frame, and the frames left ($D803, $D804 in the US ROM). Which
 *     pattern, and how long, tells what was hit: see `cartridge`.
 *   - Ruby & Sapphire, for the Game Boy Player: its routine PlayRumble(pattern), seen as it reads the option that would allow it (agtall.c).
 * In all of them, and alone in the others: a sudden change of the ball's speed. What makes it go faster than it came is a bumper or a flipper,
 * what slows it down a wall. Checked against Pokemon's own motor over five minutes: 87% of its pulses are such a change.
 */
#ifndef PB_FEEL_H
#define PB_FEEL_H

#include <math.h>

typedef struct {
    float vx, vy, x, y;             /* the ball in the frame before, in pixels, and pixels a frame */
    int seen;                       /* frames it has been followed for */
    int still;                      /* frames at one place: Psycho Pinball misses a frame at times, which is no stop */
    int since, flip;                /* frames since the last hit, since a flipper's key went down */
    float last;                     /* how hard that hit was */
    uint8_t keys;
    bool looked;                    /* Pokemon: its two bytes, looked for in the ROM played (Generations has them elsewhere) */
    uint16_t pattern, off;
    uint8_t left;
} Feel;

static inline void feel_reset(Feel *f) { f->seen = 0; f->still = 0; f->since = f->flip = 99; f->last = 0; f->left = 0; }

/* the ball: x, y and its speed, pixels and pixels a frame. known: 1 the speed is the game's own, 0 it is to be worked out from the places.
 * false: no ball to follow */
static bool feel_ball(Pinball *pb, float *x, float *y, float *vx, float *vy, bool *known)
{
    *known = true;
    if (pb->md) {
        if (!pb->md->table) return false;
        switch (mdt_id(pb->md->p)) {
        case MDT_PSYCHO:                                        /* 24.8 */
            *x = (float)(int32_t)((uint32_t)md_ram16(0xFFEE52) << 16 | md_ram16(0xFFEE54)) / 256;
            *y = (float)(int32_t)((uint32_t)md_ram16(0xFFEE56) << 16 | md_ram16(0xFFEE58)) / 256;
            *known = false;
            return true;
        case MDT_DEVIL:                                         /* 1/32; its place is the screen's: of no use as the camera moves */
            *x = *y = 0;
            *vx = (float)(int16_t)md_ram16(0xFFB9CC) / 32;
            *vy = (float)(int16_t)md_ram16(0xFFB9CE) / 32;
            return true;
        default: return false;
        }
    }
    if (pb->sn) {
        if (snt_id(pb->sn->p) != SNT_BATTLE || !pb->sn->table) return false;
        const uint8_t *m = sn_ram(pb->sn->sn);
        #define S16(p) ((float)(int16_t)((p)[0] | (p)[1] << 8))
        *x = S16(m + 0x422) / 256; *y = 0;                      /* (y begins again on each board) */
        *vx = S16(m + 0x412) / 256; *vy = S16(m + 0x410) / 256;
        return true;
    }
    if (pb->ag) return agt_ball(pb->ag, x, y, vx, vy);
    const uint8_t *w = pb->g.s.wram, *h = pb->g.s.hram;
    if (pb->srp && pb->srp->kirby) {
        const Kirby *k = pb->srp->kirby;
        if (!k->table || (k->p->id == KB_KIRBY && w[0x032E])) return false;                /* (Kirby sent up through the floors is no ball) */
        *x = h[0x0B] + h[0x0A] / 256.0f;
        *y = h[0x0D] + h[0x0C] / 256.0f + 72.0f * h[k->p->stop_h];
        *vx = S16(h + 0x0E) / 256; *vy = S16(h + 0x10) / 256;
        return true;
    }
    if (pb->srp && pb->srp->mer) {
        const uint8_t *b = w + 0x1600;
        if (!pb->srp->mer->table || !(b[0] & 0x80)) return false;
        *x = (b[1] | b[2] << 8) / 32.0f; *y = (b[5] | b[6] << 8) / 32.0f;
        *vx = S16(b + 3) / 14; *vy = S16(b + 7) / 14;
        return true;
    }
    if (pb->srp) {
        if (pb->srp->plain || !pb->srp->table) return false;
        const uint8_t *b = w + 0x058D;
        *x = (b[0] | b[1] << 8 | b[2] << 16) / 256.0f; *y = (b[3] | b[4] << 8 | b[5] << 16) / 256.0f;
        *vx = S16(w + 0x05B2) / 256; *vy = S16(w + 0x05B4) / 256;
        return true;
    }
    if (!pb_playing(pb)) return false;
    *x = (float)(W(W_BallXPos + 1)) + W(W_BallXPos) / 256.0f;
    *y = 0;                                                     /* (counted in each half of the table) */
    *vx = (float)(int16_t)(W(W_BallXVelocity) | W(W_BallXVelocity + 1) << 8) / 256; *vy = (float)(int16_t)(W(W_BallXVelocity + 2) | W(W_BallXVelocity + 3) << 8) / 256;
    return true;
}

static uint8_t feel_level(float a, float from, float to, int lo, int hi)        /* a from..to: lo..hi */
{
    float k = (a - from) / (to - from);
    k = k < 0 ? 0 : k > 1 ? 1 : k;
    return (uint8_t)(lo + (hi - lo) * k);
}

#define FEEL_LEAST 1.5f             /* a change of speed that is felt, pixels a frame: less is a ball that rolls */

/* A hit read from the ball: a sudden change of its speed from a frame to the next. `how`: how much, in pixels a frame */
static PbFeel feel_hit(Pinball *pb, Feel *f, uint8_t buttons, float *how)
{
    const PbFeel none = { 0, 0, 0 };
    float x, y, vx, vy;
    bool known;
    *how = 0;
    if (f->since < 99) f->since++;
    if (f->flip < 99) f->flip++;
    if (buttons & ~f->keys & (GBC_LEFT | GBC_A)) f->flip = 0;
    f->keys = buttons;
    if (!feel_ball(pb, &x, &y, &vx, &vy, &known)) { f->seen = 0; return none; }
    if (!known) {
        vx = x - f->x;
        vy = y - f->y;
        float went = hypotf(f->vx, f->vy);
        if (f->seen > 2 && vx == 0 && vy == 0 && went > 1) {
            if (++f->still < 3) return none;                    /* (its speed of before is kept) */
        } else f->still = 0;
    }
    float jump = hypotf(x - f->x, y - f->y), was = hypotf(f->vx, f->vy), is = hypotf(vx, vy), d = hypotf(vx - f->vx, vy - f->vy);
    bool follow = f->seen > (known ? 0 : 2) && jump < 40 && is < 40;            /* not a new ball, nor one put elsewhere */
    f->seen = jump < 40 && is < 40 ? f->seen + 1 : 0;
    f->x = x; f->y = y; f->vx = vx; f->vy = vy;
    if (!follow || d < FEEL_LEAST) return none;
    *how = d;
    /* a hit may take two or three frames: felt once, unless what follows is clearly harder */
    if (f->since < 4 && d < f->last * 1.6f) return none;
    f->since = 0;
    f->last = d;
    if (is > was + 0.8f) {
        bool key = f->flip < 14 || (buttons & (GBC_LEFT | GBC_A) && f->flip < 40);
        if (key && vy < 0) return (PbFeel){ PB_FEEL_FLIP, feel_level(is, 2, 9, 90, 230), 1 };
        return (PbFeel){ PB_FEEL_BUMP, feel_level(d, FEEL_LEAST, 9, 120, 255), 1 };
    }
    if (is < 0.3f && was > 1) return (PbFeel){ PB_FEEL_HIT, feel_level(was, 1, 7, 80, 190), 1 };       /* it falls in a hole, or is caught */
    return (PbFeel){ PB_FEEL_TAP, feel_level(d, FEEL_LEAST, 10, 45, 220), 1 };
}

/* Pokemon Pinball's motor: where the ROM played keeps its pattern. "ld a,$FF; ld [pattern],a; ld a,3; ld [frames],a", as at each bumper; and the
 * switch of its options, tested before the pattern is used */
static void feel_look(Feel *f, const uint8_t *r, size_t n)
{
    f->looked = true;
    f->pattern = f->off = 0;
    for (size_t i = 0; i + 10 < n && !f->pattern; i++)
        if (r[i] == 0x3E && r[i + 1] == 0xFF && r[i + 2] == 0xEA && (r[i + 4] & 0xF0) == 0xD0 && r[i + 5] == 0x3E && r[i + 6] == 3 && r[i + 7] == 0xEA &&
            r[i + 8] == r[i + 3] + 1 && r[i + 9] == r[i + 4]) f->pattern = (uint16_t)(r[i + 3] | r[i + 4] << 8);
    for (size_t i = 0; i + 10 < n && f->pattern && !f->off; i++)
        if (r[i] == 0xFA && r[i + 3] == 0xA7 && r[i + 4] == 0x20 && r[i + 6] == 0xFA && (r[i + 7] | r[i + 8] << 8) == f->pattern && r[i + 9] == 0x0F &&
            (r[i + 2] & 0xF0) == 0xD0) f->off = (uint16_t)(r[i + 1] | r[i + 2] << 8);
}

/* Pokemon Pinball: what its own motor is asked for, its patterns told apart (on the cartridge they all feel alike) */
static PbFeel feel_cartridge(Pinball *pb, Feel *f, float how)
{
    const PbFeel none = { 0, 0, 0 };
    if (!f->looked) feel_look(f, pb->g.rom, pb->g.rom_size);
    if (!f->pattern || (f->off && W(f->off))) return none;
    uint8_t p = W(f->pattern), n = W(f->pattern + 1), was = f->left;
    f->left = n;
    if (n <= was || !p) return none;                            /* (counted down since) */
    int bits = 0;
    for (int i = 0; i < 8; i++) bits += p >> i & 1;
    if (n >= 32) return (PbFeel){ bits == 8 ? PB_FEEL_LONG : PB_FEEL_RATTLE, 200, n };                   /* the saver; the options' sample */
    if (bits == 8 && n <= 2) return (PbFeel){ PB_FEEL_TAP, feel_level(how, 3, 11, 110, 230), 1 };       /* a hard wall */
    if (bits == 8) return (PbFeel){ PB_FEEL_BUMP, feel_level(how, 1, 9, 190, 255), 1 };                 /* bumpers, Voltorb, Shellder, Meowth's */
    if (n <= 5) return (PbFeel){ PB_FEEL_HIT, 190, 1 };                                                 /* Diglett, Psyduck, Poliwag */
    return (PbFeel){ PB_FEEL_RATTLE, (uint8_t)(bits == 4 ? 210 : bits == 2 ? 150 : 110), n };          /* the ghosts, Seel; the slot, a force */
}

/* Ruby & Sapphire's patterns for the Game Boy Player, two frames for each number of them: how long the motor turned */
static PbFeel feel_player(int pattern)
{
    switch (pattern) {
    case 0: return (PbFeel){ 0, 0, 0 };
    case 6: return (PbFeel){ PB_FEEL_HIT, 130, 1 };             /* the ball that shakes as it catches one */
    case 7: return (PbFeel){ PB_FEEL_BUMP, 215, 1 };            /* most of them: bumpers, what the ball strikes */
    case 8: return (PbFeel){ PB_FEEL_THUD, 200, 1 };            /* a tilt, a boss's step */
    case 9: return (PbFeel){ PB_FEEL_THUD, 235, 1 };
    case 11: return (PbFeel){ PB_FEEL_LONG, 200, 40 };          /* the saver */
    case 12: return (PbFeel){ PB_FEEL_LONG, 220, 20 };
    case 13: return (PbFeel){ PB_FEEL_LONG, 255, 20 };          /* a boss that lands */
    default: return (PbFeel){ PB_FEEL_HIT, 120, 1 };
    }
}

/* the Little Mermaid's cartridge has a motor too (4.5: seen in its header, and used all along): on for half a second, or three times in short. Its
 * start is a knock; what goes on after five frames, the motor going on */
static PbFeel feel_motor(Pinball *pb, Feel *f)
{
    bool on = pb->g.s.rumble;
    f->left = on ? (uint8_t)(f->left < 99 ? f->left + 1 : 99) : 0;
    if (f->left == 1) return (PbFeel){ PB_FEEL_BUMP, 200, 1 };
    if (f->left >= 6 && (f->left - 6) % 6 == 0) return (PbFeel){ PB_FEEL_LONG, 150, 6 };
    return (PbFeel){ 0, 0, 0 };
}

/* After each frame: what the game says is hit goes first, the ball's own hits fill in */
static void feel_run(Pinball *pb, Feel *f, uint8_t buttons)
{
    float how;
    PbFeel hit = feel_hit(pb, f, buttons, &how), own = { 0, 0, 0 };
    bool says = false;                                          /* the game says what is hit: the ball alone tells only of walls and flippers */
    if (pb->ag) { own = feel_player(agt_rumble(pb->ag)); says = true; }
    else if (!pb->md && !pb->sn && !pb->srp) { own = feel_cartridge(pb, f, how); says = f->pattern != 0; }
    else if (pb->srp && pb->srp->mer) own = feel_motor(pb, f);
    if (says && hit.kind == PB_FEEL_BUMP) hit = (PbFeel){ PB_FEEL_TAP, (uint8_t)(hit.strength * 3 / 4), 1 };
    pb->feel = own.kind == PB_FEEL_TAP && hit.kind == PB_FEEL_FLIP ? hit : own.kind ? own : hit;
}

#endif
