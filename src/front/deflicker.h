/*
 * deflicker.h - the game's 30 Hz flicker, shown as the Game Boy Color showed it.
 *
 * Some effects of the game change a pixel between two colours at every frame (the striped arc
 * of the Red table, the strip under its billboard, dithered areas...). The GBC's LCD was slow:
 * such a pixel was seen as the mix of both colours. A modern screen shows it sharp, 30 times a
 * second: a flicker. A pixel that has, in the last six frames, the colours A, B, A, B, A, B (it
 * keeps alternating) is shown as the mix of A and B; any other pixel is shown as it is. What
 * moves stays sharp, and so does a ball that trembles for a moment on a flipper (two positions
 * in turn for a few frames: with four frames only, it was shown as a ghost). The emulation
 * itself (its pictures, the tests' fingerprints) is not changed: this filters what is put on the
 * screen.
 */
#ifndef PB_DEFLICKER_H
#define PB_DEFLICKER_H

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef uint32_t DeflickerV __attribute__((vector_size(16)));

#define DEFLICKER_ROWS 2048
#define DEFLICKER_PREV 5                 /* previous frames compared with the new one */

typedef struct {
    uint32_t *prev[DEFLICKER_PREV], *out; /* the previous frames (newest first), the filtered one */
    int w, h, frames;                    /* size, frames kept at that size */
    size_t cap;
    uint8_t still[DEFLICKER_ROWS];       /* 4.3: for how many frames each row has been the same: from DEFLICKER_PREV + 1 on, all that is kept of it is */
} Deflicker;

/* n pixels alike (not memcmp: some compilers put a slow one of their own in the program, a byte at a time) */
static inline bool deflicker_same(const uint32_t *a, const uint32_t *b, int n)
{
    int x = 0;
    for (; x + 16 <= n; x += 16) {
        DeflickerV p[4], q[4];
        uint64_t d[2];
        memcpy(p, a + x, 64);
        memcpy(q, b + x, 64);
        DeflickerV v = (p[0] ^ q[0]) | (p[1] ^ q[1]) | (p[2] ^ q[2]) | (p[3] ^ q[3]);
        memcpy(d, &v, 16);
        if (d[0] | d[1]) return false;
    }
    for (; x < n; x++) if (a[x] != b[x]) return false;
    return true;
}

/* The pictures kept freed */
static inline void deflicker_free(Deflicker *d)
{
    for (int i = 0; i < DEFLICKER_PREV; i++) free(d->prev[i]);
    free(d->out);
    memset(d, 0, sizeof *d);
}

/* A new frame of the game (w x h, `stride` pixels a row): returns the picture to show (w x h,
 * stride w), valid until the next call; NULL if out of memory (show px then). */
static inline const uint32_t *deflicker_rows(Deflicker *d, const uint32_t *px, int w, int h, int stride, int y0, int y1, int top, int end);
/* A whole picture at once */
static inline const uint32_t *deflicker_frame(Deflicker *d, const uint32_t *px, int w, int h, int stride)
{
    return deflicker_rows(d, px, w, h, stride, 0, h, 0, h);
}

/* 4.3: in three steps, for a front-end that shares the rows between processors: ready; any part of the rows (from a to b), on any thread; done */
static inline bool deflicker_ready(Deflicker *d, int w, int h)
{
    size_t n = (size_t)w * (size_t)h;
    if (n > d->cap) {
        deflicker_free(d);
        bool ok = true;
        for (int i = 0; i < DEFLICKER_PREV; i++) ok = (d->prev[i] = (uint32_t *)malloc(n * 4)) != NULL && ok;
        d->out = (uint32_t *)malloc(n * 4);
        if (!ok || !d->out) { deflicker_free(d); return false; }
        d->cap = n;
    }
    if (w != d->w || h != d->h) { d->w = w; d->h = h; d->frames = 0; }
    if (!d->frames) memset(d->still, 0, sizeof d->still);
    return true;
}

/* Some of the rows: several threads can each take theirs */
static inline void deflicker_part(Deflicker *d, const uint32_t *px, int stride, int y0, int y1, int top, int end, int a, int b)
{
    const int w = d->w;
    uint32_t *oldest = d->prev[DEFLICKER_PREV - 1];             /* becomes the newest */
    for (int y = a; y < b; y++) {
        if (y >= top && y < end && (y < y0 || y >= y1)) { if (y < DEFLICKER_ROWS) d->still[y] = 0; continue; }
        const uint32_t *c = px + (size_t)y * stride;
        size_t r = (size_t)y * w;
        const uint32_t *p1 = d->prev[0] + r, *p2 = d->prev[1] + r, *p3 = d->prev[2] + r, *p4 = d->prev[3] + r, *p5 = d->prev[4] + r;
        uint32_t *o = d->out + r, *keep = oldest + r;              /* keep: p5, read before it is written */
        if (y < DEFLICKER_ROWS && d->frames) {                      /* most rows do not change: nothing to write (4.3) */
            if (!deflicker_same(c, p1, w)) d->still[y] = 0;
            else if (d->still[y] > DEFLICKER_PREV) continue;
            else d->still[y]++;
        }
        if (d->frames < DEFLICKER_PREV) {
            memcpy(o, c, (size_t)w * 4);
            memcpy(keep, c, (size_t)w * 4);
        } else {
            int x = 0;
            /* 3.10: eight pixels at once; most are those of the frame before (a whole table is 260,000 of them, six frames
             * of it are a lot to read) */
            for (; x + 8 <= w; x += 8) {
                DeflickerV a[2], b[2], q[2];
                memcpy(a, c + x, 32);
                memcpy(b, p1 + x, 32);
                DeflickerV dv = (a[0] ^ b[0]) | (a[1] ^ b[1]);
                uint64_t dd[2];
                memcpy(dd, &dv, 16);
                if (dd[0] | dd[1]) {
                    DeflickerV r[2], t[2], u[2];
                    memcpy(q, p2 + x, 32);
                    memcpy(r, p3 + x, 32);
                    memcpy(t, p4 + x, 32);
                    memcpy(u, p5 + x, 32);
                    memcpy(keep + x, a, 32);
                    for (int i = 0; i < 2; i++) {
                        DeflickerV m = (DeflickerV)(a[i] == q[i]) & (DeflickerV)(b[i] == r[i]) & (DeflickerV)(a[i] == t[i]) & (DeflickerV)(b[i] == u[i]);
                        a[i] = (m & ((a[i] & b[i]) + (((a[i] ^ b[i]) >> 1) & 0x7F7F7F))) | (~m & a[i]);
                    }
                } else memcpy(keep + x, a, 32);
                memcpy(o + x, a, 32);
            }
            for (; x < w; x++) {
                uint32_t a = c[x], b = p1[x], v = a;
                /* A B A B A B: the mix (each channel (a + b) / 2, rounded down) */
                if (a != b && a == p2[x] && b == p3[x] && a == p4[x] && b == p5[x]) v = (a & b) + (((a ^ b) >> 1) & 0x7F7F7F);
                o[x] = v;
                keep[x] = a;                                        /* the frame kept (one pass) */
            }
        }
    }
}

/* All the rows are done: this picture becomes the last one */
static inline const uint32_t *deflicker_done(Deflicker *d)
{
    uint32_t *oldest = d->prev[DEFLICKER_PREV - 1];
    memmove(&d->prev[1], &d->prev[0], sizeof d->prev[0] * (DEFLICKER_PREV - 1));
    d->prev[0] = oldest;
    if (d->frames < DEFLICKER_PREV) d->frames++;
    return d->out;
}

/* 4.1: the rows from y0 to y1 alone, and those above `top` and from `end` on; the others are not looked at */
static inline const uint32_t *deflicker_rows(Deflicker *d, const uint32_t *px, int w, int h, int stride, int y0, int y1, int top, int end)
{
    if (!deflicker_ready(d, w, h)) return NULL;
    deflicker_part(d, px, stride, y0, y1, top, end, 0, h);
    return deflicker_done(d);
}

#endif
