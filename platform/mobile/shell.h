/*
 * shell.h - SIDES: CONSOLE (4.0, the user's wish): what is beside a Game Boy's picture is the case of a handheld console: a dark glass around the
 * screen with its lamp, the plastic around it, and where there is room a cross, two buttons, the slots of a speaker. A design of this app's own, with
 * no name or mark on it, not a copy of a console that exists. Cream plastic with the green screen (DMG), teal with any other.
 *
 * W x H pixels; the picture is gw x gh at gx, gy, and its place is not touched. unit: how many of these pixels a small detail is.
 */
#ifndef SHELL_H
#define SHELL_H

#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static inline float sh_box(float x, float y, float cx, float cy, float hw, float hh, float r)       /* how far outside a rounded box */
{
    float dx = fabsf(x - cx) - hw + r, dy = fabsf(y - cy) - hh + r, ox = dx > 0 ? dx : 0, oy = dy > 0 ? dy : 0;
    float in = dx > dy ? dx : dy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}

static inline void sh_mix(float c[3], uint32_t to, float d, float k)        /* `to` where d is under 0, its edge a pixel wide */
{
    float a = 0.5f - d;
    a = (a < 0 ? 0 : a > 1 ? 1 : a) * k;
    if (a <= 0) return;
    for (int i = 0; i < 3; i++) c[i] += ((float)(to >> (16 - 8 * i) & 255) - c[i]) * a;
}

/* A made-up handheld around the game: `unit` is the size of one of the game's pixels */
static inline void shell_draw(uint32_t *out, int W, int H, int gx, int gy, int gw, int gh, float unit, bool old)
{
    const uint32_t body = old ? 0xD6CDB2u : 0x2F8C88u, glass = old ? 0x3E4339u : 0x20262Au, dark = old ? 0x9C937Au : 0x1C605Eu, light = old ? 0xF2EBD6u : 0x5CB8B2u;
    const uint32_t cross = old ? 0x33372Fu : 0x263034u, button = old ? 0xC5652Cu : 0xE5B13Bu;
    float u = unit, cx = (float)gx + (float)gw / 2, cy = (float)gy + (float)gh / 2, room = (float)gx, up = (float)gy;
    float m = room * 0.42f > 16 * u ? 16 * u : room * 0.42f, mv = up * 0.6f > 14 * u ? 14 * u : up * 0.6f;      /* the glass, beside and above */
    float hw = (float)gw / 2 + m, hh = (float)gh / 2 + mv + (mv < 4 * u ? 14 * u : 0), rest = room - m;          /* (no room above: it goes past the edge) */
    float bx = rest / 2, by = (float)H * 0.62f, bs = rest * 0.30f > 15 * u ? 15 * u : rest * 0.30f;              /* the cross, the buttons */
    bool keys = rest > 26 * u;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            uint32_t *o = &out[(size_t)y * W + x];
            if (x >= gx && x < gx + gw && y >= gy && y < gy + gh) { *o = 0; continue; }
            float X = (float)x + 0.5f, Y = (float)y + 0.5f, c[3], shade = 1.05f - 0.13f * Y / (float)H;
            for (int i = 0; i < 3; i++) c[i] = (float)(body >> (16 - 8 * i) & 255) * shade;
            float d = sh_box(X, Y, cx, cy, hw, hh, 9 * u);
            if (d < 3 * u) {                                        /* the glass, a groove around it, a lip around the picture */
                sh_mix(c, dark, d - 1.2f * u, 0.8f);
                sh_mix(c, light, sh_box(X, Y, cx + 0.8f * u, cy + 0.8f * u, hw + 0.8f * u, hh + 0.8f * u, 9 * u), 0.7f);
                sh_mix(c, glass, d, 1);
                sh_mix(c, 0xFFFFFFu, fabsf(X - Y * 0.35f - cx - hw * 0.55f + (float)H * 0.17f) - 7 * u, d < -0.5f ? 0.035f : 0);     /* a reflection */
                sh_mix(c, 0x101014u, sh_box(X, Y, cx, cy, (float)gw / 2 + 1.6f * u, (float)gh / 2 + 1.6f * u, 2 * u), 0.85f);
                if (m > 6 * u) {                                    /* its lamp */
                    float lx = (float)gx - m / 2 - 0.8f * u, ly = cy - (float)gh * 0.22f, r = sqrtf((X - lx) * (X - lx) + (Y - ly) * (Y - ly));
                    if (r < 9 * u) sh_mix(c, 0xFF3020u, -1, 0.35f * (1 - r / (9 * u)) * (1 - r / (9 * u)));
                    sh_mix(c, 0xE8281Cu, r - 2.1f * u, 1);
                    sh_mix(c, 0xFFB0A0u, sqrtf((X - lx + 0.6f * u) * (X - lx + 0.6f * u) + (Y - ly + 0.6f * u) * (Y - ly + 0.6f * u)) - 0.7f * u, 0.8f);
                }
                if (mv > 7 * u && Y < (float)gy) {                  /* two thin lines over the picture */
                    float ly = (float)gy - mv / 2;
                    sh_mix(c, old ? 0xC98A2Eu : 0xE56B55u, sh_box(X, Y, cx, ly - 1.2f * u, (float)gw / 2 - 4 * u, 0.6f * u, 0), 0.9f);
                    sh_mix(c, old ? 0x7D8B4Eu : 0xE5B13Bu, sh_box(X, Y, cx, ly + 1.2f * u, (float)gw / 2 - 4 * u, 0.6f * u, 0), 0.9f);
                }
            } else {
                if (keys && X < rest) {
                    float w = bs * 0.33f, a = sh_box(X, Y, bx, by, bs, w, 1.5f * u), b = sh_box(X, Y, bx, by, w, bs, 1.5f * u), k = a < b ? a : b;
                    sh_mix(c, dark, sqrtf((X - bx) * (X - bx) + (Y - by) * (Y - by)) - bs * 1.28f, 0.35f);
                    sh_mix(c, cross, k, 1);
                    sh_mix(c, 0x50505Au, sqrtf((X - bx) * (X - bx) + (Y - by) * (Y - by)) - w * 0.7f, 0.6f);
                }
                if (keys && X > (float)(gx + gw) + m) {
                    float rx = (float)W - rest / 2, r = bs * 0.44f;
                    for (int i = 0; i < 2; i++) {
                        float qx = rx + (i ? 0.52f : -0.52f) * bs, qy = by + (i ? -0.36f : 0.36f) * bs;
                        sh_mix(c, dark, sqrtf((X - qx) * (X - qx) + (Y - qy - 0.6f * u) * (Y - qy - 0.6f * u)) - r - 1.2f * u, 0.7f);
                        sh_mix(c, button, sqrtf((X - qx) * (X - qx) + (Y - qy) * (Y - qy)) - r, 1);
                        sh_mix(c, 0xFFFFFFu, sqrtf((X - qx + r * 0.3f) * (X - qx + r * 0.3f) + (Y - qy + r * 0.35f) * (Y - qy + r * 0.35f)) - r * 0.35f, 0.18f);
                    }
                    for (int i = 0; i < 5; i++) {                   /* the speaker: slots that lean */
                        float sy = (float)H * 0.87f, sx = rx + ((float)i - 2) * bs * 0.36f + (sy - Y) * 0.5f;
                        sh_mix(c, dark, fabsf(Y - sy) < bs * 0.5f ? fabsf(X - sx) - 0.8f * u : 1, 0.9f);
                    }
                }
            }
            uint32_t p = 0;
            for (int i = 0; i < 3; i++) p = p << 8 | (uint32_t)(c[i] < 0 ? 0 : c[i] > 255 ? 255 : c[i]);
            *o = p;
        }
}

#endif
