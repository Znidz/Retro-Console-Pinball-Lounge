/*
 * crt_look.h - the look of a television, for the consoles that were made for one (4.0, the user's wish): the shader in GLSL (the phone and the
 * handhelds), its numbers, and the same in C for the software renderer. (metal_render.c has a plainer one.)
 *
 * It is CRTS, "[CRTS] PUBLIC DOMAIN CRT-STYLED SCALAR" by Timothy Lottes (Unlicense), as adapted for RetroArch by hunterk (crt-lottes-fast.glsl),
 * cut down and added to:
 *   kept     its 2 fetches a pixel (CRTS_2_TAP), the lines as a cosine, the aperture grille of the bright kind, the exposure that gives back
 *            what the lines and the grille take
 *   out      the curve of the glass: the table goes to the edges of the screen, and a line that is not level needs a finer screen
 *   changed  light as squares and a square root instead of powers; what depends on nothing in the picture is worked out once, in C
 *   added    the cable (S-VIDEO, RF): colour wider than brightness, noise, RF's faint waves; the light around what is bright. The four fetches
 *            to the sides serve both
 * Six fetches a pixel, one pass, nothing read back. Everything is in the console's own pixels: a line of the tube is a line of the console, a
 * grain of noise one of its dots. The grille alone is in the screen's.
 */
#ifndef CRT_LOOK_H
#define CRT_LOOK_H

#include <math.h>
#include "ui.h"

typedef struct {
    float sig[4];                   /* how far colour spreads (dots), how much, the noise, the light around */
    float crt[4];                   /* the thinness of the lines, how much there are lines, the exposure (2) */
    float mask[4];                  /* what a stripe keeps of the other colours; triads a pixel; RF's waves, for the noise; softer across */
    float shift;                    /* added to y: with an even number of pixels a line, one of them is in its middle */
} CrtLook;

/* The numbers of a television for a size of the game's pixels: lines too thin to be seen even are left out */
static inline CrtLook crt_look(int filter, float scale_x, float scale_y)
{
    static const float SIG[3][4] = { { 1, 0, 0, 0.06f }, { 1.3f, 0.6f, 0.035f, 0.11f }, { 2.0f, 0.85f, 0.10f, 0.13f } };     /* SCAN, SVIDEO, RF */
    static const float SOFT[3] = { 0, 0.25f, 1 };
    CrtLook l;
    int k = filter == UI_FILTER_RF ? 2 : filter == UI_FILTER_SVIDEO ? 1 : 0, n = (int)lroundf(scale_y);
    bool whole = fabsf(scale_y - (float)n) < 0.01f;
    for (int i = 0; i < 4; i++) l.sig[i] = SIG[k][i];
    float thin = 0.72f, dark = k && scale_x >= 1.5f ? 0.6f : 1, lines = whole ? (float)(n >= 2) : (scale_y - 1.5f) / 1.5f;      /* between two sizes they beat: fainter */
    lines = lines < 0 ? 0 : lines > 1 ? 1 : lines;
    int stripe = (int)(scale_x / 4);
    if (stripe < 1) stripe = 1;
    /* CrtsTone, contrast 1: the middle grey comes out as it went in */
    float mid = 0.18f / ((1 - lines + (1.5f - thin) * lines) * (2 + dark) / 3);
    l.crt[0] = thin;
    l.crt[1] = lines;
    l.crt[2] = (mid - 0.18f) / (0.82f * mid);
    l.crt[3] = 0.18f * (1 - mid) / (0.82f * mid);
    l.mask[0] = sqrtf(dark);
    l.mask[1] = 1.0f / (float)(3 * stripe);
    l.mask[2] = k == 2 ? 0.14f : 0;
    l.mask[3] = SOFT[k];
    l.shift = whole && n % 2 == 0 ? 0.5f / (float)n : 0;
    return l;
}

/* v_uv: the place in the picture, in its pixels, B G R in memory. u_frect: the part of the texture it is; u_time: two numbers that change with each
 * frame; u_keyed: seen through where its fourth byte is 0 */
#define CRT_LOOK_GLSL \
    "#ifdef GL_ES\n#ifdef GL_FRAGMENT_PRECISION_HIGH\n#define HP highp\n#else\n#define HP mediump\n#endif\nprecision mediump float;\n#else\n#define HP\n#endif\n" \
    "varying HP vec2 v_uv;\n" \
    "uniform sampler2D u_tex;\n" \
    "uniform HP vec2 u_texsize;\n" \
    "uniform HP vec4 u_frect;\n" \
    "uniform vec4 u_sig, u_crt, u_mask;\n" \
    "uniform HP vec2 u_time;\n" \
    "uniform float u_colors, u_keyed;\n" \
    "const vec3 Y = vec3(0.299, 0.587, 0.114);\n" \
    "vec4 fetch(HP vec2 p) { return texture2D(u_tex, clamp(p, u_frect.xy + 0.5, u_frect.zw - 0.5) / u_texsize).bgra; }\n" \
    "float grain(HP vec2 p) {\n" \
    "  HP vec3 q = fract(p.xyx * 0.1031);\n" \
    "  q += dot(q, q.yzx + 33.33);\n" \
    "  return fract((q.x + q.y) * q.z) - 0.5;\n" \
    "}\n" \
    "void main() {\n" \
    "  HP float y0 = floor(v_uv.y - 0.5) + 0.5, xi = floor(v_uv.x + 0.5);\n" \
    "  float off = v_uv.y - y0, xf = v_uv.x + 0.5 - xi;\n" \
    "  xf = mix(xf * xf * xf * (xf * (xf * 6.0 - 15.0) + 10.0), xf, u_mask.w);\n" \
    "  HP vec2 p = vec2(xi + xf - 0.5, y0);\n" \
    "  vec4 t = fetch(p);\n" \
    "  vec3 a = t.rgb, b = fetch(p + vec2(0.0, 1.0)).rgb;\n" \
    "  vec3 l = fetch(v_uv - vec2(u_sig.x, 0.0)).rgb, r = fetch(v_uv + vec2(u_sig.x, 0.0)).rgb;\n" \
    "  vec3 u = fetch(v_uv - vec2(0.0, 2.0)).rgb, d = fetch(v_uv + vec2(0.0, 2.0)).rgb;\n" \
    /* the cable: the brightness of the dot, the colour of those around it */ \
    "  vec3 c = (l + r) * 0.3 + mix(a, b, off) * 0.4;\n" \
    "  c -= dot(c, Y);\n" \
    "  if (u_sig.z > 0.0) {\n" \
    "    HP vec2 n = vec2(xi, y0) + u_time;\n" \
    "    float z = u_sig.z * min(dot(l + r + u + d, Y) * 5.0, 1.0);\n" /* none where all is black: the edges of the phone's screen stay dark */ \
    "    float na = grain(n) * z, nb = grain(n + vec2(0.0, 1.0)) * z;\n" \
    "    if (u_mask.z > 0.0) {\n" \
    "      float k = grain(vec2(floor(v_uv.x * 0.2), y0) + u_time.yx) * z;\n" \
    "      c += vec3(k, -0.4 * k, 0.6 * k);\n" \
    "      float s = z * u_mask.z * sin(v_uv.x * 2.3 + y0 * 1.7 + u_time.x);\n" \
    "      na += s; nb += s;\n" \
    "    }\n" \
    "    float ya = dot(a, Y), yb = dot(b, Y);\n" \
    "    a = max(ya + na + mix(a - ya, c, u_sig.y), 0.0);\n" \
    "    b = max(yb + nb + mix(b - yb, c, u_sig.y), 0.0);\n" \
    "  }\n" \
    /* the tube */ \
    "  vec2 w = vec2(off, 1.0 - off);\n" \
    "  float f = smoothstep(0.3, 0.7, off);\n" \
    "  w = mix(vec2(1.0 - f, f), cos(min(vec2(0.5), w * u_crt.x) * 6.2831853) * 0.5 + 0.5, u_crt.y);\n" \
    "  vec3 col = a * a * w.x + b * b * w.y + (l * l + r * r + u * u + d * d) * (0.25 * u_sig.w);\n" \
    "  col = sqrt(min(col / (max(col.r, max(col.g, col.b)) * u_crt.z + u_crt.w), 1.0));\n" \
    "  if (u_colors > 0.5) {\n" \
    "    float g = dot(col, Y), q = g * 3.0;\n" \
    "    col = u_colors < 1.5 ? vec3(g) : q < 1.0 ? mix(vec3(0.0588, 0.2196, 0.0588), vec3(0.1882, 0.3843, 0.1882), q)\n" \
    "        : q < 2.0 ? mix(vec3(0.1882, 0.3843, 0.1882), vec3(0.5451, 0.6745, 0.0588), q - 1.0)\n" \
    "        : mix(vec3(0.5451, 0.6745, 0.0588), vec3(0.6078, 0.7373, 0.0588), q - 2.0);\n" \
    "  }\n" \
    "  HP float m = fract(gl_FragCoord.x * u_mask.y);\n" \
    "  if (m < 0.3333) col.r *= u_mask.x; else if (m < 0.6666) col.g *= u_mask.x; else col.b *= u_mask.x;\n" \
    "  gl_FragColor = vec4(col, mix(1.0, t.a, u_keyed));\n" \
    "}\n"

/* u_time: whole numbers, so that a grain is a dot; under 1024, for a precision of 16 bits */
static inline void crt_time(unsigned frame, float t[2])
{
    unsigned h = frame * 2654435761u;
    t[0] = (float)(h >> 22);
    t[1] = (float)(h >> 12 & 1023);
}

/* ---- the same in C (softui.h). fetch: the picture between its pixels, r g b, inside its part */
typedef void CrtFetch(const void *of, float x, float y, float c[3]);

/* A little noise, -0.5 to 0.5, the same for the same point */
static inline float crt_grain(float x, float y)
{
    float q[3] = { x * 0.1031f, y * 0.1031f, x * 0.1031f };
    for (int i = 0; i < 3; i++) q[i] -= floorf(q[i]);
    float d = q[0] * (q[1] + 33.33f) + q[1] * (q[2] + 33.33f) + q[2] * (q[0] + 33.33f);
    for (int i = 0; i < 3; i++) q[i] += d;
    float g = (q[0] + q[1]) * q[2];
    return g - floorf(g) - 0.5f;
}

/* One pixel of the screen: the same steps as the shader above, for the tools and the desktops */
static inline void crt_pixel(const CrtLook *L, CrtFetch *fetch, const void *of, float u, float v, int X, const float time[2], float col[3])
{
    static const float Y[3] = { 0.299f, 0.587f, 0.114f };
    float y0 = floorf(v - 0.5f) + 0.5f, xi = floorf(u + 0.5f), off = v - y0, xf = u + 0.5f - xi, s = xf * xf * xf * (xf * (xf * 6 - 15) + 10);
    xf = s + (xf - s) * L->mask[3];
    float a[3], b[3], l[3], r[3], t[3], d[3], c[3], na = 0, nb = 0, lum = 0, ya = 0, yb = 0, top = 0;
    fetch(of, xi + xf - 0.5f, y0, a);
    fetch(of, xi + xf - 0.5f, y0 + 1, b);
    fetch(of, u - L->sig[0], v, l);
    fetch(of, u + L->sig[0], v, r);
    fetch(of, u, v - 2, t);
    fetch(of, u, v + 2, d);
    for (int k = 0; k < 3; k++) { c[k] = (l[k] + r[k]) * 0.3f + (a[k] + (b[k] - a[k]) * off) * 0.4f; lum += c[k] * Y[k]; ya += a[k] * Y[k]; yb += b[k] * Y[k]; }
    for (int k = 0; k < 3; k++) c[k] -= lum;
    if (L->sig[2] > 0) {
        float z = 0;
        for (int k = 0; k < 3; k++) z += (l[k] + r[k] + t[k] + d[k]) * Y[k] * 5;
        z = L->sig[2] * fminf(z, 1);
        na = crt_grain(xi + time[0], y0 + time[1]) * z;
        nb = crt_grain(xi + time[0], y0 + 1 + time[1]) * z;
        if (L->mask[2] > 0) {
            float k = crt_grain(floorf(u * 0.2f) + time[1], y0 + time[0]) * z, w = z * L->mask[2] * sinf(u * 2.3f + y0 * 1.7f + time[0]);
            c[0] += k; c[1] -= 0.4f * k; c[2] += 0.6f * k;
            na += w; nb += w;
        }
        for (int k = 0; k < 3; k++) {
            a[k] = fmaxf(ya + na + (a[k] - ya) + (c[k] - (a[k] - ya)) * L->sig[1], 0);
            b[k] = fmaxf(yb + nb + (b[k] - yb) + (c[k] - (b[k] - yb)) * L->sig[1], 0);
        }
    }
    float f = (off - 0.3f) / 0.4f;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    f = f * f * (3 - 2 * f);
    float wa = cosf(fminf(0.5f, off * L->crt[0]) * 6.2831853f) * 0.5f + 0.5f, wb = cosf(fminf(0.5f, (1 - off) * L->crt[0]) * 6.2831853f) * 0.5f + 0.5f;
    wa = 1 - f + (wa - (1 - f)) * L->crt[1];
    wb = f + (wb - f) * L->crt[1];
    for (int k = 0; k < 3; k++) {
        col[k] = a[k] * a[k] * wa + b[k] * b[k] * wb + (l[k] * l[k] + r[k] * r[k] + t[k] * t[k] + d[k] * d[k]) * 0.25f * L->sig[3];
        if (col[k] > top) top = col[k];
    }
    float m = ((float)X + 0.5f) * L->mask[1];
    m -= floorf(m);
    for (int k = 0; k < 3; k++) {
        col[k] = sqrtf(fminf(col[k] / (top * L->crt[2] + L->crt[3]), 1));
        if ((m < 0.3333f ? 0 : m < 0.6666f ? 1 : 2) == k) col[k] *= L->mask[0];
    }
}

/* The same look for a graphics chip as small as a handheld's (4.8): a third to a half of the work for each pixel (the Mali-G31's compiler: 249 steps
 * before; see NOTES.md of platform/portmaster), at most a few levels of 255 beside the one above. For a whole zoom of 2 or more, and a texture that is
 * all picture. What is around the dot is fetched at places worked out at the corners (CRT_LEAN_VS), the noise is a texture of random numbers moved
 * about (u_grain: L for the line, A for the one below), the line's roundness is a cubic, not a cosine. NOISE: S-VIDEO and RF; WAVES: RF; KEYED: seen
 * through where the fourth byte is 0. u_texsize: 1 / the picture's size; u_time: a place in the noise, 0 to 1, and u_wave: the wave's, 0 to 1 */
#define CRT_GRAIN 128               /* the noise is this wide and high */
#define CRT_LEAN_HEAD \
    "#ifdef GL_ES\n#ifdef GL_FRAGMENT_PRECISION_HIGH\n#define HP highp\n#else\n#define HP mediump\n#endif\nprecision mediump float;\n#else\n#define HP\n#endif\n" \
    "varying HP vec2 v_uv, v_l, v_r, v_u, v_d;\n" \
    "#ifdef NOISE\nvarying HP vec2 v_n;\n#endif\n" \
    "#ifdef WAVES\nvarying HP vec2 v_k;\nvarying HP float v_w;\n#endif\n"
#define CRT_LEAN_VS \
    "#ifdef GL_ES\nprecision highp float;\n#define HP highp\n#else\n#define HP\n#endif\n" \
    "attribute vec2 a_pos, a_uv;\n" \
    "uniform HP vec2 u_texsize, u_time;\n" \
    "uniform HP float u_wide, u_wave;\n" \
    "varying HP vec2 v_uv, v_l, v_r, v_u, v_d;\n" \
    "#ifdef NOISE\nvarying HP vec2 v_n;\n#endif\n" \
    "#ifdef WAVES\nvarying HP vec2 v_k;\nvarying HP float v_w;\n#endif\n" \
    "void main() {\n" \
    "  v_uv = a_uv + vec2(0.5, -0.5);\n" \
    "  v_l = (a_uv - vec2(u_wide, 0.0)) * u_texsize; v_r = (a_uv + vec2(u_wide, 0.0)) * u_texsize;\n" \
    "  v_u = (a_uv - vec2(0.0, 2.0)) * u_texsize; v_d = (a_uv + vec2(0.0, 2.0)) * u_texsize;\n" \
    "#ifdef NOISE\n  v_n = v_uv * 0.0078125 + u_time;\n#endif\n" \
    "#ifdef WAVES\n  v_k = vec2(a_uv.x * 0.2, v_uv.y) * 0.0078125 + u_time.yx; v_w = a_uv.x * 0.36606 + u_wave;\n#endif\n" \
    "  gl_Position = vec4(a_pos, 0.0, 1.0);\n" \
    "}\n"
#define CRT_LEAN_GLSL CRT_LEAN_HEAD \
    "uniform sampler2D u_tex, u_grain;\n" \
    "uniform HP vec2 u_texsize;\n" \
    "uniform vec4 u_sig, u_crt, u_mask;\n" \
    "const vec3 Y = vec3(0.299, 0.587, 0.114);\n" \
    "void main() {\n" \
    "  HP vec2 i = floor(v_uv);\n" \
    "  vec2 o = v_uv - i;\n" \
    "  float xf = o.x;\n" \
    "#ifndef WAVES\n" \
    "  xf = xf * xf * xf * (xf * (xf * 6.0 - 15.0) + 10.0);\n" \
    "#ifdef NOISE\n  xf = mix(xf, o.x, u_mask.w);\n#endif\n" \
    "#endif\n" \
    "  HP vec2 p = (i + vec2(xf - 0.5, 0.5)) * u_texsize;\n" \
    "#ifdef KEYED\n" \
    "  vec4 t = texture2D(u_tex, p);\n  vec3 a = t.bgr;\n" \
    "#else\n" \
    "  vec3 a = texture2D(u_tex, p).bgr;\n" \
    "#endif\n" \
    "  vec3 b = texture2D(u_tex, vec2(p.x, p.y + u_texsize.y)).bgr;\n" \
    "  vec3 l = texture2D(u_tex, v_l).bgr, r = texture2D(u_tex, v_r).bgr;\n" \
    "  vec3 u = texture2D(u_tex, v_u).bgr, d = texture2D(u_tex, v_d).bgr;\n" \
    "#ifdef NOISE\n" \
    "  vec3 c = (l + r) * 0.3 + mix(a, b, o.y) * 0.4;\n" \
    "  vec3 e = l + r + u + d;\n" \
    "  float z = min(dot(e, Y) * 5.0, 1.0) * u_sig.z;\n" \
    "  vec2 g = (texture2D(u_grain, v_n).ra - 0.5) * z;\n" \
    "#ifdef WAVES\n" \
    "  float k = (texture2D(u_grain, v_k).r - 0.5) * z;\n" \
    "  float s = abs(fract(v_w + i.y * 0.27056) * 2.0 - 1.0);\n" \
    "  g += (s * s * (6.0 - 4.0 * s) - 1.0) * z * u_mask.z;\n" \
    "#endif\n" \
    /* brightness of the dot + (its own colour, and that of those around) = the mix's brightness is as it was, its colour between the two */ \
    "  vec3 ca = mix(a, c, u_sig.y), cb = mix(b, c, u_sig.y);\n" \
    "#ifdef WAVES\n" \
    "  vec3 q = vec3(k, -0.4 * k, 0.6 * k) * u_sig.y;\n" \
    "  ca += q; cb += q;\n" \
    "#endif\n" \
    "  float yc = dot(c, Y);\n" \
    "  a = max(ca + ((dot(a, Y) - yc) * u_sig.y + g.x), 0.0);\n" \
    "  b = max(cb + ((dot(b, Y) - yc) * u_sig.y + g.y), 0.0);\n" \
    "#endif\n" \
    "  vec2 w = max(1.0 - 2.0 * u_crt.x * vec2(o.y, 1.0 - o.y), 0.0);\n" \
    "  w *= w * (3.0 - 2.0 * w);\n" \
    "  vec3 col = a * a * w.x + b * b * w.y + (l * l + r * r + u * u + d * d) * (0.25 * u_sig.w);\n" \
    "  col = sqrt(min(col / (max(col.r, max(col.g, col.b)) * u_crt.z + u_crt.w), 1.0));\n" \
    "  HP float m = fract(gl_FragCoord.x * u_mask.y);\n" \
    "  if (m < 0.3333) col.r *= u_mask.x; else if (m < 0.6666) col.g *= u_mask.x; else col.b *= u_mask.x;\n" \
    "#ifdef KEYED\n" \
    "  gl_FragColor = vec4(col, t.a);\n" \
    "#else\n" \
    "  gl_FragColor = vec4(col, 1.0);\n" \
    "#endif\n" \
    "}\n"

#endif
