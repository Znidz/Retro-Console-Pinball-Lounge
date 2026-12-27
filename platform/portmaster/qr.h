/*
 * qr.h - an address as a QR code (5.0), for the leaderboard on a handheld that has no network: a phone's camera opens it. One size only, "version 5,
 * level L": 37 x 37 squares, 106 letters at most, the longest address of board.h with room to spare. Written from the standard's description (ISO/IEC 18004).
 */
#ifndef QR_H
#define QR_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define QR_SIZE  37
#define QR_MOST  106
#define QR_DATA  108                /* bytes of data, */
#define QR_CHECK 26                 /* and of checks */

typedef struct { uint8_t dark[QR_SIZE][QR_SIZE], fixed[QR_SIZE][QR_SIZE]; } Qr;

/* a product in the field of 256 the checks are made in */
static uint8_t qr_mul(uint8_t a, uint8_t b)
{
    int r = 0;
    for (int i = 7; i >= 0; i--) {
        r = r << 1 ^ (r >> 7) * 0x11D;
        r ^= (b >> i & 1) * a;
    }
    return (uint8_t)r;
}

/* a square of the parts that are the same in every code */
static void qr_put(Qr *q, int x, int y, bool dark)
{
    if (x < 0 || y < 0 || x >= QR_SIZE || y >= QR_SIZE) return;
    q->dark[y][x] = dark;
    q->fixed[y][x] = 1;
}

/* the 15 bits that say the level and the mask, twice */
static void qr_format(Qr *q, int mask)
{
    int v = 1 << 3 | mask, r = v;                       /* 01: level L */
    for (int i = 0; i < 10; i++) r = r << 1 ^ (r >> 9) * 0x537;
    v = (v << 10 | r) ^ 0x5412;
    for (int i = 0; i < 15; i++) {
        bool b = v >> i & 1;
        if (i < 6) qr_put(q, 8, i, b); else if (i < 8) qr_put(q, 8, i + 1, b); else if (i == 8) qr_put(q, 7, 8, b); else qr_put(q, 14 - i, 8, b);
        if (i < 8) qr_put(q, QR_SIZE - 1 - i, 8, b); else qr_put(q, 8, QR_SIZE - 15 + i, b);
    }
    qr_put(q, 8, QR_SIZE - 8, true);
}

static bool qr_mask(int m, int x, int y)
{
    switch (m) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

/* how hard to read: long runs of one colour, squares of 2 x 2, too much of one */
static int qr_badness(const Qr *q)
{
    int bad = 0, dark = 0;
    for (int t = 0; t < 2; t++)
        for (int a = 0; a < QR_SIZE; a++)
            for (int b = 0, run = 0, was = -1; b < QR_SIZE; b++) {
                int v = t ? q->dark[b][a] : q->dark[a][b];
                run = v == was ? run + 1 : 1;
                was = v;
                if (run == 5) bad += 3; else if (run > 5) bad++;
            }
    for (int y = 0; y < QR_SIZE; y++)
        for (int x = 0; x < QR_SIZE; x++) {
            dark += q->dark[y][x];
            if (x && y && q->dark[y][x] == q->dark[y][x - 1] && q->dark[y][x] == q->dark[y - 1][x] && q->dark[y][x] == q->dark[y - 1][x - 1]) bad += 3;
        }
    int off = dark * 200 / (QR_SIZE * QR_SIZE) - 100;
    return bad + (off < 0 ? -off : off);
}

/* The code of a text. false: too long */
static bool qr_make(Qr *best, const char *s)
{
    size_t n = strlen(s);
    if (n > QR_MOST) return false;
    /* the bytes: 4 bits that say "bytes", 8 of how many, the text, filled up; then the checks */
    uint8_t d[QR_DATA + QR_CHECK] = { 0 }, gen[QR_CHECK] = { 0 };
    d[0] = (uint8_t)(4 << 4 | n >> 4);
    d[1] = (uint8_t)(n << 4);
    for (size_t i = 0; i < n; i++) { d[i + 1] |= (uint8_t)((uint8_t)s[i] >> 4); d[i + 2] = (uint8_t)(s[i] << 4); }
    for (size_t i = n + 2, k = 0; i < QR_DATA; i++, k++) d[i] = k & 1 ? 0x11 : 0xEC;
    gen[QR_CHECK - 1] = 1;
    for (int i = 0, root = 1; i < QR_CHECK; i++, root = qr_mul((uint8_t)root, 2))
        for (int j = 0; j < QR_CHECK; j++) gen[j] = (uint8_t)(qr_mul(gen[j], (uint8_t)root) ^ (j + 1 < QR_CHECK ? gen[j + 1] : 0));
    uint8_t *c = d + QR_DATA;
    for (int i = 0; i < QR_DATA; i++) {
        uint8_t f = d[i] ^ c[0];
        memmove(c, c + 1, QR_CHECK - 1);
        c[QR_CHECK - 1] = 0;
        for (int j = 0; j < QR_CHECK; j++) c[j] ^= qr_mul(gen[j], f);
    }
    Qr q;
    memset(&q, 0, sizeof q);
    for (int i = 0; i < QR_SIZE; i++) { qr_put(&q, 6, i, i % 2 == 0); qr_put(&q, i, 6, i % 2 == 0); }
    static const int EYE[3][2] = { { 3, 3 }, { QR_SIZE - 4, 3 }, { 3, QR_SIZE - 4 } };
    for (int e = 0; e < 3; e++)
        for (int y = -4; y <= 4; y++)
            for (int x = -4; x <= 4; x++) {
                int r = (x < 0 ? -x : x) > (y < 0 ? -y : y) ? (x < 0 ? -x : x) : (y < 0 ? -y : y);
                qr_put(&q, EYE[e][0] + x, EYE[e][1] + y, r != 2 && r != 4);
            }
    for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) qr_put(&q, 30 + x, 30 + y, x == -2 || x == 2 || y == -2 || y == 2 || (!x && !y));
    qr_format(&q, 0);
    /* the bits, two columns at a time, from the right, up and down */
    int bit = 0;
    for (int right = QR_SIZE - 1; right > 0; right -= 2) {
        if (right == 6) right = 5;
        for (int k = 0; k < QR_SIZE; k++)
            for (int j = 0; j < 2; j++) {
                int x = right - j, y = (right + 1) & 2 ? k : QR_SIZE - 1 - k;
                if (q.fixed[y][x]) continue;
                q.dark[y][x] = bit < (QR_DATA + QR_CHECK) * 8 && (d[bit >> 3] >> (7 - (bit & 7)) & 1);
                bit++;
            }
    }
    int least = -1;
    for (int m = 0; m < 8; m++) {
        Qr t = q;
        for (int y = 0; y < QR_SIZE; y++) for (int x = 0; x < QR_SIZE; x++) if (!t.fixed[y][x]) t.dark[y][x] ^= qr_mask(m, x, y);
        qr_format(&t, m);
        int bad = qr_badness(&t);
        if (least < 0 || bad < least) { least = bad; *best = t; }
    }
    return true;
}

#endif
