/*
 * softui.h - the display list (ui.h) drawn by the processor, as the OpenGL ES and Metal renderers draw it: for the tools
 * (tools/uisim.c) and the handheld mode of the desktop versions (platform/desktop/desk.c). To include in one .c file.
 */
#ifndef PB_SOFTUI_H
#define PB_SOFTUI_H

#include "crt_look.h"
#include "lcd_look.h"
#include "ui.h"
#include "../../src/front/font5x7.h"
#include <math.h>

/* A colour over another, `a` of it */
static void su_blend(uint32_t *d, uint32_t c, float a)
{
    if (a <= 0) return;
    if (a > 1) a = 1;
    float r = (float)((c >> 16) & 255), g = (float)((c >> 8) & 255), b = (float)(c & 255);
    float dr = (float)((*d >> 16) & 255), dg = (float)((*d >> 8) & 255), db = (float)(*d & 255);
    uint32_t R = (uint32_t)(dr + (r - dr) * a + 0.5f), G = (uint32_t)(dg + (g - dg) * a + 0.5f), B = (uint32_t)(db + (b - db) * a + 0.5f);
    *d = (R << 16) | (G << 8) | B;
}

/* A box with round corners, or a disc, its edge smooth */
static void su_shape(uint32_t *fb, int W, int H, const UiItem *it)
{
    float cx = it->x + it->w / 2, cy = it->y + it->h / 2, hw = it->w / 2, hh = it->h / 2;
    float r = fminf(it->radius, fminf(hw, hh));
    int x0 = (int)floorf(it->x - 1), x1 = (int)ceilf(it->x + it->w + 1);
    int y0 = (int)floorf(it->y - 1), y1 = (int)ceilf(it->y + it->h + 1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W) x1 = W;
    if (y1 > H) y1 = H;
    float fa = (float)(it->color >> 24) / 255.f, ba = (float)(it->border >> 24) / 255.f;
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            float qx = fabsf(x + 0.5f - cx) - (hw - r), qy = fabsf(y + 0.5f - cy) - (hh - r);
            float ox = fmaxf(qx, 0), oy = fmaxf(qy, 0);
            float d = sqrtf(ox * ox + oy * oy) + fminf(fmaxf(qx, qy), 0) - r;
            float cov = 0.5f - d;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            uint32_t *p = &fb[(size_t)y * W + x];
            if (it->border_w > 0 && ba > 0) {
                float inb = 0.5f + (d + it->border_w);          /* 1 inside the border band */
                if (inb > 1) inb = 1;
                if (inb < 0) inb = 0;
                su_blend(p, it->color, fa * cov * (1 - inb));   /* fill first, then the border on top */
                su_blend(p, it->border, ba * cov * inb);
            } else su_blend(p, it->color, fa * cov);
        }
}

/* A text */
static void su_text(uint32_t *fb, int W, int H, const UiList *l, const UiItem *it)
{
    const char *s = l->text + it->text;
    float x = it->x, a = (float)(it->color >> 24) / 255.f, px = it->px;
    while (*s) {
        const FontGlyph *g = font_glyph(utf8_next(&s));
        for (int r = 0; r < FONT_ROWS; r++)
            for (int c = 0; c < FONT_W; c++) {
                if (!(g->rows[r] & (0x10 >> c))) continue;
                /* the pixels whose centre is in it, as the graphics chips fill it */
                int X0 = (int)ceilf(x + c * px - 0.5f), X1 = (int)ceilf(x + (c + 1) * px - 0.5f);
                int Y0 = (int)ceilf(it->y + r * px - 0.5f), Y1 = (int)ceilf(it->y + (r + 1) * px - 0.5f);
                for (int Y = Y0 < 0 ? 0 : Y0; Y < Y1 && Y < H; Y++)
                    for (int X = X0 < 0 ? 0 : X0; X < X1 && X < W; X++) su_blend(&fb[(size_t)Y * W + X], it->color, a);
            }
        x += FONT_CELL_W * px;
    }
}

/* the screen filters and colours of the Android renderer (platform/android/gles_render.c: FS_GAME),
 * the same arithmetic in floats: a pixel of the screen at u, v (in pixels of the game) */
static void su_tone(int colors, float c[3])
{
    if (colors == UI_COLORS_ORIGINAL) return;
    float l = c[0] * 0.299f + c[1] * 0.587f + c[2] * 0.114f;
    if (colors == UI_COLORS_BW) { c[0] = c[1] = c[2] = l; return; }
    static const float g[4][3] = { { 0.0588f, 0.2196f, 0.0588f }, { 0.1882f, 0.3843f, 0.1882f },
                                   { 0.5451f, 0.6745f, 0.0588f }, { 0.6078f, 0.7373f, 0.0588f } };
    float t = l * 3;
    int i = t < 1 ? 0 : t < 2 ? 1 : 2;
    float f = t - i;
    for (int k = 0; k < 3; k++) c[k] = g[i][k] + (g[i + 1][k] - g[i][k]) * f;
}

/* A pixel of the picture, never outside its piece */
static void su_texel(const UiItem *it, const uint32_t *px, int stride, float x, float y, float c[3])
{
    if (x < it->fx0) x = it->fx0;
    if (x > it->fx1 - 1) x = it->fx1 - 1;
    if (y < it->fy0) y = it->fy0;
    if (y > it->fy1 - 1) y = it->fy1 - 1;
    uint32_t p = px[(int)y * stride + (int)x];
    c[0] = ((p >> 16) & 255) / 255.f;
    c[1] = ((p >> 8) & 255) / 255.f;
    c[2] = (p & 255) / 255.f;
    su_tone(it->colors, c);
}

typedef struct { const UiItem *it; const uint32_t *px; int stride; } SuPic;

/* The same, for the Game Boys' looks */
static void su_cell(const void *of, float x, float y, float c[3])
{
    const SuPic *p = (const SuPic *)of;
    su_texel(p->it, p->px, p->stride, x, y, c);
}

/* A point between four pixels, for the television's looks */
static void su_fetch(const void *of, float x, float y, float c[3])
{
    const SuPic *p = (const SuPic *)of;
    float x0 = floorf(x - 0.5f), y0 = floorf(y - 0.5f), fx = x - 0.5f - x0, fy = y - 0.5f - y0, q[4][3];
    for (int i = 0; i < 4; i++) su_texel(p->it, p->px, p->stride, x0 + (i & 1), y0 + (i >> 1), q[i]);
    for (int k = 0; k < 3; k++) c[k] = (q[0][k] * (1 - fx) + q[1][k] * fx) * (1 - fy) + (q[2][k] * (1 - fx) + q[3][k] * fx) * fy;
}

/* A pixel of the game through the screen filter chosen */
static uint32_t su_filtered(const UiItem *it, const uint32_t *px, int stride, float u, float v, float scale)
{
    float pxx = floorf(u), pyy = floorf(v), col[3];
    if (it->filter == UI_FILTER_DOT) {
        float fx = u - pxx - 0.5f, fy = v - pyy - 0.5f, s[3] = { 0, 0, 0 }, mid[3] = { 0, 0, 0 };
        for (int oy = -1; oy <= 1; oy++)
            for (int ox = -1; ox <= 1; ox++) {
                float c[3];
                su_texel(it, px, stride, pxx + ox, pyy + oy, c);
                float lum = c[0] * 0.30f + c[1] * 0.59f + c[2] * 0.11f, spread = 1.05f + (0.95f - 1.05f) * lum;
                float w = expf(-2.4f * sqrtf((fx - ox) * (fx - ox) + (fy - oy) * (fy - oy)) * spread);
                for (int k = 0; k < 3; k++) {
                    s[k] += c[k] * w;
                    if (!ox && !oy) mid[k] = c[k] * w;
                }
            }
        for (int k = 0; k < 3; k++) col[k] = 1.2f * mid[k] + (s[k] - 1.2f * mid[k]) * 0.65f;
    } else {
        float gx = u - pxx, gy = v - pyy, ex = fminf(gx, 1 - gx), ey = fminf(gy, 1 - gy);
        float lw = fmaxf(1.5f / scale, 0.1f), c[3];
        float sx = ex / lw, sy = ey / lw;
        sx = sx > 1 ? 1 : sx; sy = sy > 1 ? 1 : sy;
        sx = sx * sx * (3 - 2 * sx); sy = sy * sy * (3 - 2 * sy);         /* smoothstep */
        float grid = 0.5f + 0.5f * sx * sy;
        su_texel(it, px, stride, pxx, pyy, c);
        static const float centre[3] = { 1 / 6.f, 0.5f, 5 / 6.f };
        for (int k = 0; k < 3; k++)
            col[k] = c[k] * (it->colors == UI_COLORS_ORIGINAL ? 0.75f + 0.25f * cosf(6.2831853f * (gx - centre[k])) : 0.75f) * grid * 1.4f;
    }
    uint32_t out = 0;
    for (int k = 0; k < 3; k++) {
        float q = col[k] < 0 ? 0 : col[k] > 1 ? 1 : col[k];
        out = (out << 8) | (uint32_t)(q * 255.f + 0.5f);
    }
    return out;
}

/* px: the image of the app (app_frame), fw x fh */
static void su_game(uint32_t *fb, int W, int H, const UiItem *it, const uint32_t *px, int fw, int fh, int stride)
{
    if (!px) return;
    float u0 = 0, v0 = 0, u1 = (float)fw, v1 = (float)fh;
    if (it->sx1 > it->sx0) { u0 = it->sx0; v0 = it->sy0; u1 = it->sx1; v1 = it->sy1; }
    float scale = it->w / (u1 - u0), time[2];
    static unsigned frame;
    bool crt = ui_filter_crt(it->filter) && !it->keyed, lcd = ui_filter_lcd(it->filter) && !it->keyed;
    LcdLook cells = lcd_look(it->filter, scale, it->h / (v1 - v0));
    CrtLook look = crt_look(it->filter, scale, it->h / (v1 - v0));
    SuPic pic = { it, px, stride };
    if (crt) frame++;
    crt_time(frame, time);
    int X0 = (int)ceilf(it->x - 0.5f), X1 = (int)ceilf(it->x + it->w - 0.5f), Y0 = (int)ceilf(it->y - 0.5f), Y1 = (int)ceilf(it->y + it->h - 0.5f);
    for (int y = Y0 < 0 ? 0 : Y0; y < Y1 && y < H; y++) {
        float v = v0 + (y + 0.5f - it->y) * (v1 - v0) / it->h;
        int sy = (int)v;
        if (sy < 0 || sy >= fh) continue;
        for (int x = X0 < 0 ? 0 : X0; x < X1 && x < W; x++) {
            float u = u0 + (x + 0.5f - it->x) * (u1 - u0) / it->w;
            int sx = (int)u;
            if (sx < 0 || sx >= fw) continue;
            uint32_t *o = &fb[(size_t)y * W + x], p = px[(size_t)sy * stride + sx];
            if (it->keyed && !(p >> 24)) continue;
            if (crt && u >= it->fx0 && u < it->fx1 && v >= it->fy0 && v < it->fy1) {
                float c[3];
                crt_pixel(&look, su_fetch, &pic, u, v + look.shift, x, time, c);
                *o = ((uint32_t)(c[0] * 255.f + 0.5f) << 16) | ((uint32_t)(c[1] * 255.f + 0.5f) << 8) | (uint32_t)(c[2] * 255.f + 0.5f);
            } else if (lcd && u >= it->fx0 && u < it->fx1 && v >= it->fy0 && v < it->fy1) {
                float c[3];
                lcd_pixel(&cells, su_cell, &pic, u + cells.shift[0], v + cells.shift[1], c);
                *o = ((uint32_t)(c[0] * 255.f + 0.5f) << 16) | ((uint32_t)(c[1] * 255.f + 0.5f) << 8) | (uint32_t)(c[2] * 255.f + 0.5f);
            } else if (it->filter && !lcd && u >= it->fx0 && u < it->fx1 && v >= it->fy0 && v < it->fy1)
                *o = su_filtered(it, px, stride, u, v, scale);
            else if (it->colors && !lcd) {
                float c[3];
                su_texel(it, px, stride, (float)sx, (float)sy, c);
                *o = ((uint32_t)(c[0] * 255.f + 0.5f) << 16) | ((uint32_t)(c[1] * 255.f + 0.5f) << 8) | (uint32_t)(c[2] * 255.f + 0.5f);
            } else *o = p & 0xFFFFFF;
        }
    }
}

/* The whole list drawn, as the phone's graphics chip would: what the tools take pictures of */
static void softui_render(uint32_t *fb, int W, int H, const UiList *l, const uint32_t *px, int fw, int fh, int stride)
{
    for (int i = 0; i < l->n; i++) {
        const UiItem *it = &l->item[i];
        if (it->kind == UI_SHAPE) su_shape(fb, W, H, it);
        else if (it->kind == UI_TEXT) su_text(fb, W, H, l, it);
        else su_game(fb, W, H, it, px, fw, fh, stride);
    }
}

#endif
