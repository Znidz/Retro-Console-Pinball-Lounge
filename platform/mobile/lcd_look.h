/*
 * lcd_look.h - the screens of the two Game Boys (4.0, the user's wish), made as crt_look.h: one pass, few fetches (one for the colour screen, two
 * for the green one), in the console's own pixels, whatever the size.
 *
 *   GBC   the colour one, no light of its own: colours that run into each other and are paler than those the game asks for, blacks that are not
 *         black, red, green and blue side by side in each cell, a dark line between the rows. The colours are those of "gbc-color" (hunterk,
 *         changed by Pokefan531), the cells those of "lcd3x" (Gigaherz): both public domain, from RetroArch's shaders. Changed: light as squares, the numbers of the
 *         cells fitted to small whole sizes, a little less of each colour in the others (red was pink), and a deeper black: there is a light here.
 *   DMG   the first one, pea green: ink on a lit ground. The cells do not touch: the ground is seen between them, and each throws a shadow on it,
 *         down and to the right, as the ink is above the mirror. Made for this. The slow fading of the real one is left out: the ball would smear.
 */
#ifndef LCD_LOOK_H
#define LCD_LOOK_H

#include <math.h>
#include "ui.h"

typedef struct {
    float cell[4];                  /* half the gap between two cells, across and down (cells); how much the three colours are apart; 1: DMG */
    float shift[2];                 /* added to the place: one pixel of the screen in each gap, not two halves */
} LcdLook;

/* The numbers of a Game Boy's screen for a size of the game's pixels */
static inline LcdLook lcd_look(int filter, float sx, float sy)
{
    LcdLook l;
    int nx = (int)lroundf(sx), ny = (int)lroundf(sy);
    bool wx = fabsf(sx - (float)nx) < 0.01f, wy = fabsf(sy - (float)ny) < 0.01f;
    l.cell[0] = sx < 1.9f ? 0.0001f : 0.9f / sx;
    l.cell[1] = sy < 1.9f ? 0.0001f : 0.9f / sy;
    l.cell[2] = sx < 2.9f ? 0 : 0.2f;
    l.cell[3] = filter == UI_FILTER_DMG;
    l.shift[0] = wx && nx > 1 ? 0.5f / (float)nx : 0;
    l.shift[1] = wy && ny > 1 ? 0.5f / (float)ny : 0;
    return l;
}

#define LCD_LOOK_GLSL \
    "#ifdef GL_ES\n#ifdef GL_FRAGMENT_PRECISION_HIGH\n#define HP highp\n#else\n#define HP mediump\n#endif\nprecision mediump float;\n#else\n#define HP\n#endif\n" \
    "varying HP vec2 v_uv;\n" \
    "uniform sampler2D u_tex;\n" \
    "uniform HP vec2 u_texsize;\n" \
    "uniform HP vec4 u_frect;\n" \
    "uniform vec4 u_cell;\n" \
    "uniform float u_keyed;\n" \
    "const vec3 Y = vec3(0.299, 0.587, 0.114);\n" \
    /* 4.8, for a handheld's small graphics chip. DMG: true or false, the kind of screen, known before it is compiled; WHOLE: the picture is all of its
     * texture, and u_texsize is 1 / its size */ \
    "#ifndef DMG\n#define DMG (u_cell.w > 0.5)\n#endif\n" \
    "#ifdef WHOLE\n" \
    "vec4 cell(HP vec2 p) { return texture2D(u_tex, (floor(p) + 0.5) * u_texsize).bgra; }\n" \
    "void main() {\n" \
    "#else\n" \
    "vec4 cell(HP vec2 p) { return texture2D(u_tex, (clamp(floor(p), u_frect.xy, u_frect.zw - 1.0) + 0.5) / u_texsize).bgra; }\n" \
    "void main() {\n" \
    "  HP vec2 o = step(u_frect.xy, v_uv) * step(v_uv, u_frect.zw + 0.56 * u_cell.xy);\n" \
    "  if (o.x * o.y < 0.5) { gl_FragColor = vec4(texture2D(u_tex, (floor(v_uv) + 0.5) / u_texsize).bgr, 1.0); return; }\n"      /* a frame around it */ \
    "#endif\n" \
    "  vec2 f = fract(v_uv), g = smoothstep(vec2(0.0), u_cell.xy, min(f, 1.0 - f));\n" \
    "  vec4 t = cell(v_uv);\n" \
    "  vec3 c = t.rgb;\n" \
    "  if (DMG) {\n" \
    "    float d = 1.0 - dot(c, Y), s = 1.0 - dot(cell(v_uv - vec2(0.34, 0.34)).rgb, Y);\n" \
    "    c = mix(vec3(0.635, 0.690, 0.235) * (1.0 - 0.17 * s * (1.0 - d)), vec3(0.105, 0.205, 0.125), (0.04 + 0.92 * d) * mix(0.55, 1.0, g.x * g.y));\n" \
    "  } else {\n" \
    "    c = mix(c, c * c, 0.75);\n" \
    "    c = vec3(dot(c, vec3(0.86, 0.20, -0.06)), dot(c, vec3(0.085, 0.725, 0.19)), dot(c, vec3(0.055, 0.105, 0.84)));\n" \
    "    c *= 1.0 + u_cell.z * sin(6.2831853 * f.x + vec3(1.5707963, -0.5235988, -2.6179939));\n" \
    "    c *= mix(0.62, 1.0, g.y) * mix(0.9, 1.0, g.x);\n" \
    "    c = sqrt(clamp(c * 1.10 + vec3(0.014, 0.015, 0.013), 0.0, 1.0));\n" \
    "  }\n" \
    "  gl_FragColor = vec4(c, mix(1.0, t.a, u_keyed));\n" \
    "}\n"

/* the same in C. cell: the game's pixel at x, y, r g b, inside its part */
typedef void LcdCell(const void *of, float x, float y, float c[3]);

/* How much of the light is left near the edge of a cell */
static inline float lcd_gap(float half, float f)
{
    float e = (f < 1 - f ? f : 1 - f) / half;
    return e >= 1 ? 1 : e * e * (3 - 2 * e);
}

/* One pixel of the screen: the same steps as the shader above, for the tools and the desktops */
static inline void lcd_pixel(const LcdLook *L, LcdCell *cell, const void *of, float u, float v, float col[3])
{
    static const float Y[3] = { 0.299f, 0.587f, 0.114f }, M[3][3] = { { 0.86f, 0.20f, -0.06f }, { 0.085f, 0.725f, 0.19f }, { 0.055f, 0.105f, 0.84f } };
    static const float GROUND[3] = { 0.635f, 0.690f, 0.235f }, INK[3] = { 0.105f, 0.205f, 0.125f }, AT[3] = { 1.5707963f, -0.5235988f, -2.6179939f };
    static const float HAZE[3] = { 0.014f, 0.015f, 0.013f };
    float fx = u - floorf(u), fy = v - floorf(v), gx = lcd_gap(L->cell[0], fx), gy = lcd_gap(L->cell[1], fy), c[3];
    cell(of, floorf(u), floorf(v), c);
    if (L->cell[3] > 0.5f) {
        float s[3], d = 1, h = 1;
        cell(of, floorf(u - 0.34f), floorf(v - 0.34f), s);
        for (int k = 0; k < 3; k++) { d -= c[k] * Y[k]; h -= s[k] * Y[k]; }
        float on = (0.04f + 0.92f * d) * (0.55f + 0.45f * gx * gy);
        for (int k = 0; k < 3; k++) { float g = GROUND[k] * (1 - 0.17f * h * (1 - d)); col[k] = g + (INK[k] - g) * on; }
        return;
    }
    for (int k = 0; k < 3; k++) c[k] += (c[k] * c[k] - c[k]) * 0.75f;
    for (int k = 0; k < 3; k++) {
        float q = (c[0] * M[k][0] + c[1] * M[k][1] + c[2] * M[k][2]) * (1 + L->cell[2] * sinf(6.2831853f * fx + AT[k])) * (0.62f + 0.38f * gy) * (0.9f + 0.1f * gx);
        q = q * 1.10f + HAZE[k];
        col[k] = sqrtf(q < 0 ? 0 : q > 1 ? 1 : q);
    }
}

#endif
