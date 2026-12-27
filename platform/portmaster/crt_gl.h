/*
 * crt_gl.h - the shaders of a television and of the Game Boys' screens (../mobile/crt_look.h, lcd_look.h) on a handheld. SDL draws everything else; its own drawing has no shaders, but on these
 * devices it is made of OpenGL ES 2, and the same context can be used between two of its pictures: what it had sent is flushed, and all that is
 * changed here is put back (SDL remembers what it set, and would not set it again). Where there is none (a PC's software drawing), or if anything
 * at all fails, false: the caller has its masks.
 */
#ifndef CRT_GL_H
#define CRT_GL_H

#include "../mobile/crt_look.h"
#include "../mobile/lcd_look.h"

#ifdef _WIN32
#define GLAPI_ __stdcall
#else
#define GLAPI_
#endif
#define GL_FNS(X) \
    X(void, ActiveTexture, (unsigned)) X(void, AttachShader, (unsigned, unsigned)) X(void, BindAttribLocation, (unsigned, unsigned, const char *)) \
    X(void, BindBuffer, (unsigned, unsigned)) X(void, BindTexture, (unsigned, unsigned)) \
    X(void, BlendFuncSeparate, (unsigned, unsigned, unsigned, unsigned)) X(void, CompileShader, (unsigned)) X(unsigned, CreateProgram, (void)) \
    X(unsigned, CreateShader, (unsigned)) X(void, DeleteTextures, (int, const unsigned *)) X(void, Disable, (unsigned)) \
    X(void, DisableVertexAttribArray, (unsigned)) X(void, DrawArrays, (unsigned, int, int)) X(void, Enable, (unsigned)) \
    X(void, EnableVertexAttribArray, (unsigned)) X(void, GenTextures, (int, unsigned *)) X(unsigned, GetError, (void)) \
    X(void, GetIntegerv, (unsigned, int *)) X(void, GetProgramiv, (unsigned, unsigned, int *)) X(void, GetShaderInfoLog, (unsigned, int, int *, char *)) \
    X(void, GetShaderiv, (unsigned, unsigned, int *)) X(int, GetUniformLocation, (unsigned, const char *)) \
    X(void, GetVertexAttribPointerv, (unsigned, unsigned, void **)) X(void, GetVertexAttribiv, (unsigned, unsigned, int *)) \
    X(unsigned char, IsEnabled, (unsigned)) X(void, LinkProgram, (unsigned)) X(void, PixelStorei, (unsigned, int)) X(void, Scissor, (int, int, int, int)) \
    X(void, ShaderSource, (unsigned, int, const char *const *, const int *)) \
    X(void, TexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) X(void, TexParameteri, (unsigned, unsigned, int)) \
    X(void, TexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) X(void, Uniform1f, (int, float)) \
    X(void, Uniform1i, (int, int)) X(void, Uniform2f, (int, float, float)) X(void, Uniform4f, (int, float, float, float, float)) \
    X(void, Uniform4fv, (int, int, const float *)) X(void, UseProgram, (unsigned)) \
    X(void, VertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *)) X(void, Viewport, (int, int, int, int))
#define GL_PTR(r, n, a) static r (GLAPI_ *g_##n) a;
GL_FNS(GL_PTR)
#undef GL_PTR

enum { G_TRIANGLE_STRIP = 5, G_SRC_ALPHA = 0x302, G_ONE_MINUS_SRC_ALPHA = 0x303, G_BLEND = 0xBE2, G_VIEWPORT = 0xBA2, G_SCISSOR = 0xC11, G_SCISSOR_BOX = 0xC10, G_UNPACK = 0xCF5, G_UNPACK_ROW = 0xCF2,
       G_TEX2D = 0xDE1, G_UBYTE = 0x1401, G_FLOAT = 0x1406, G_RGBA = 0x1908, G_LINEAR = 0x2601, G_MAG = 0x2800, G_MIN = 0x2801, G_WRAP_S = 0x2802, G_WRAP_T = 0x2803,
       G_CLAMP = 0x812F, G_REPEAT = 0x2901, G_NEAREST = 0x2600, G_LUM_ALPHA = 0x190A, G_TEX_BOUND = 0x8069, G_BL_DST_RGB = 0x80C8, G_BL_SRC_RGB = 0x80C9, G_BL_DST_A = 0x80CA, G_BL_SRC_A = 0x80CB, G_TEX0 = 0x84C0, G_ACTIVE = 0x84E0,
       G_AT_ON = 0x8622, G_AT_SIZE = 0x8623, G_AT_STRIDE = 0x8624, G_AT_TYPE = 0x8625, G_AT_PTR = 0x8645, G_AT_NORM = 0x886A, G_AT_BUF = 0x889F, G_ARRAY = 0x8892,
       G_ARRAY_BOUND = 0x8894, G_FRAG = 0x8B30, G_VERT = 0x8B31, G_COMPILED = 0x8B81, G_LINKED = 0x8B82, G_PROGRAM = 0x8B8D };

/* 4.8: a program for each use, made of only what it needs (CRT_LEAN_GLSL): the bits below */
enum { CG_LCD = 1, CG_KEYED = 2, CG_NOISE = 4, CG_WAVES = 8, CG_DMG = 8, CG_KINDS = 16 };
enum { U_TEX, U_SIZE, U_SIG, U_CRT, U_MASK, U_TIME, U_WIDE, U_WAVE, U_GRAIN, U_CELL, U_KEYED, CG_UNIFORMS };
#define CG_RING 3                   /* a picture is not written over while the graphics chip may still read it: it would wait, or copy it first */
static struct {
    int state;                      /* 0 not tried, 1 ready, -1 none */
    bool desktop;
    struct { unsigned id; int u[CG_UNIFORMS]; } prog[CG_KINDS];
    struct { unsigned id[CG_RING], seen; int w, h, at; } tex[3];     /* one for each kind of part; seen: the frame it was last drawn in */
    unsigned grain;                 /* the noise */
    uint32_t *row;
    size_t cap;
} cg;

/* the graphics context was made again: what was in it is gone */
static void crt_gl_lost(void)
{
    cg.state = 0;
    memset(cg.prog, 0, sizeof cg.prog);
    memset(cg.tex, 0, sizeof cg.tex);
    cg.grain = 0;
}

/* A shader compiled; 0: it does not, and the masks are used instead */
static unsigned crt_gl_shader(unsigned type, const char *src)
{
    unsigned s = g_CreateShader(type);
    int ok = 0;
    g_ShaderSource(s, 1, &src, NULL);
    g_CompileShader(s);
    g_GetShaderiv(s, G_COMPILED, &ok);
    if (ok) return s;
    char log[600] = "";
    g_GetShaderInfoLog(s, sizeof log, NULL, log);
    printf("the shaders: %s\n", log);
    return 0;
}

/* The program of a use, made the first time it is needed. false: it cannot be */
static bool crt_gl_program(int kind)
{
    static const char *const LCD_VS =
        "attribute vec2 a_pos;\nattribute vec2 a_uv;\n"
        "#ifdef GL_ES\nvarying highp vec2 v_uv;\n#else\nvarying vec2 v_uv;\n#endif\n"
        "void main() { v_uv = a_uv; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";
    static const char *const NAME[CG_UNIFORMS] = { "u_tex", "u_texsize", "u_sig", "u_crt", "u_mask", "u_time", "u_wide", "u_wave", "u_grain", "u_cell", "u_keyed" };
    if (cg.prog[kind].id) return true;
    static char src[2][sizeof CRT_LEAN_GLSL + sizeof LCD_LOOK_GLSL + 100];
    const bool lcd = kind & CG_LCD;
    for (int i = 0; i < 2; i++)
        snprintf(src[i], sizeof src[i], "%s%s%s%s%s", !lcd ? "" : kind & CG_DMG ? "#define WHOLE\n#define DMG true\n" : "#define WHOLE\n#define DMG false\n", kind & CG_KEYED ? "#define KEYED\n" : "", kind & CG_NOISE ? "#define NOISE\n" : "",
                 kind & CG_WAVES ? "#define WAVES\n" : "", i ? lcd ? LCD_LOOK_GLSL : CRT_LEAN_GLSL : lcd ? LCD_VS : CRT_LEAN_VS);
    unsigned v = crt_gl_shader(G_VERT, src[0]), f = crt_gl_shader(G_FRAG, src[1]), id;
    if (!v || !f) return false;
    int ok = 0;
    id = g_CreateProgram();
    g_AttachShader(id, v);
    g_AttachShader(id, f);
    g_BindAttribLocation(id, 0, "a_pos");
    g_BindAttribLocation(id, 1, "a_uv");
    g_LinkProgram(id);
    g_GetProgramiv(id, G_LINKED, &ok);
    if (!ok) { printf("a shader does not link\n"); return false; }
    for (int i = 0; i < CG_UNIFORMS; i++) cg.prog[kind].u[i] = g_GetUniformLocation(id, NAME[i]);
    cg.prog[kind].id = id;
    return true;
}

/* The noise of S-VIDEO and RF: random numbers, a line's and those of the line below it */
static void crt_gl_grain(void)
{
    static unsigned char g[CRT_GRAIN][CRT_GRAIN][2];
    uint32_t r = 0x2545F491;
    for (int i = 0; i < CRT_GRAIN * CRT_GRAIN; i++) {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        g[i / CRT_GRAIN][i % CRT_GRAIN][0] = (unsigned char)(r >> 16);
    }
    for (int y = 0; y < CRT_GRAIN; y++) for (int x = 0; x < CRT_GRAIN; x++) g[y][x][1] = g[(y + 1) % CRT_GRAIN][x][0];
    g_GenTextures(1, &cg.grain);
    g_BindTexture(G_TEX2D, cg.grain);
    g_TexParameteri(G_TEX2D, G_MIN, G_NEAREST);
    g_TexParameteri(G_TEX2D, G_MAG, G_NEAREST);
    g_TexParameteri(G_TEX2D, G_WRAP_S, G_REPEAT);
    g_TexParameteri(G_TEX2D, G_WRAP_T, G_REPEAT);
    if (cg.desktop) g_PixelStorei(G_UNPACK_ROW, 0);
    g_TexImage2D(G_TEX2D, 0, G_LUM_ALPHA, CRT_GRAIN, CRT_GRAIN, 0, G_LUM_ALPHA, G_UBYTE, g);
}

/* Whether SDL draws with an OpenGL that can have the shaders of the looks. false: none here, once and for all */
static bool crt_gl_init(SDL_Renderer *ren)
{
    if (cg.state) return cg.state > 0;
    cg.state = -1;
    SDL_RendererInfo info;
    if (!dyn_flush || !dyn_glproc || SDL_GetRendererInfo(ren, &info) != 0 || strncmp(info.name, "opengl", 6)) return false;
    cg.desktop = !strcmp(info.name, "opengl");
#define GL_FIND(r, n, a) if (!(g_##n = (r (GLAPI_ *) a)dyn_glproc("gl" #n))) { printf("no gl" #n "\n"); return false; }
    GL_FNS(GL_FIND)
#undef GL_FIND
    printf("the shaders: ready (%s)\n", info.name);
    cg.state = 1;
    return true;
}

enum { CG_LIGHT, CG_WALL, CG_GAME };
typedef struct { int slot; const uint32_t *px; int w, h, stride; bool same, keyed; float x, y, zx, zy; } CrtPart;      /* a picture (CG_*), its place on the screen; same: as in the frame before */

/* The screen without what the last picture hides, in at most 4 pieces (x, y, w, h): each pixel through the shader is time a small graphics chip has
 * little of, and up to 4.7 all that is under the picture was drawn too (Devil Crash: three quarters more). Its edges can be between two pixels: one
 * more all around */
static int crt_gl_around(const CrtPart *over, int W, int H, int box[4][4])
{
    int x0 = (int)ceilf(over->x) + 1, y0 = (int)ceilf(over->y) + 1, n = 0;
    int x1 = (int)floorf(over->x + (float)over->w * over->zx) - 1, y1 = (int)floorf(over->y + (float)over->h * over->zy) - 1;
    if (over->x <= 0) x0 = 0;
    if (over->y <= 0) y0 = 0;
    if (x1 >= W - 1) x1 = W;
    if (y1 >= H - 1) y1 = H;
    if (x1 <= x0 || y1 <= y0) { x0 = x1 = W; y0 = 0; y1 = H; }
    const int all[4][4] = { { 0, 0, W, y0 }, { 0, y1, W, H - y1 }, { 0, y0, x0, y1 - y0 }, { x1, y0, W - x1, y1 - y0 } };
    for (int i = 0; i < 4; i++) if (all[i][2] > 0 && all[i][3] > 0) memcpy(box[n++], all[i], sizeof all[i]);
    return n;
}

/* the parts, at most 3, one over the other, on what SDL draws to now, W x H: a picture of its own (turned) or the screen. The last is the game's:
 * nothing is seen through it */
static bool crt_gl_draw(SDL_Renderer *ren, const CrtPart *part, int n, int W, int H, bool to_picture, int filter, unsigned frame)
{
    if (!crt_gl_init(ren) || dyn_flush(ren) != 0) return false;
    int was_prog, was_tex, was_tex1 = 0, was_active, was_buf, was_view[4], was_box[4], was_unpack, bl[4], at[2][6];
    void *ptr[2];
    bool was_blend = g_IsEnabled(G_BLEND), was_scissor = g_IsEnabled(G_SCISSOR);
    g_GetIntegerv(G_PROGRAM, &was_prog);
    g_GetIntegerv(G_ACTIVE, &was_active);
    g_ActiveTexture(G_TEX0);
    g_GetIntegerv(G_TEX_BOUND, &was_tex);
    g_GetIntegerv(G_ARRAY_BOUND, &was_buf);
    g_GetIntegerv(G_VIEWPORT, was_view);
    g_GetIntegerv(G_SCISSOR_BOX, was_box);
    g_GetIntegerv(G_UNPACK, &was_unpack);
    g_GetIntegerv(G_BL_SRC_RGB, &bl[0]); g_GetIntegerv(G_BL_DST_RGB, &bl[1]); g_GetIntegerv(G_BL_SRC_A, &bl[2]); g_GetIntegerv(G_BL_DST_A, &bl[3]);
    for (unsigned i = 0; i < 2; i++) {
        static const unsigned ASK[6] = { G_AT_ON, G_AT_SIZE, G_AT_TYPE, G_AT_NORM, G_AT_STRIDE, G_AT_BUF };
        for (int k = 0; k < 6; k++) g_GetVertexAttribiv(i, ASK[k], &at[i][k]);
        g_GetVertexAttribPointerv(i, G_AT_PTR, &ptr[i]);
    }

    const int lcd = ui_filter_lcd(filter);
    const uint32_t r = frame * 0x9E3779B1u;                         /* the noise jumps about, by whole pixels */
    const float t[2] = { (float)(r >> 9 & (CRT_GRAIN - 1)) / CRT_GRAIN, (float)(r >> 22 & (CRT_GRAIN - 1)) / CRT_GRAIN };
    g_BindBuffer(G_ARRAY, 0);
    g_EnableVertexAttribArray(0);
    g_EnableVertexAttribArray(1);
    g_Viewport(0, 0, W, H);
    g_Disable(G_SCISSOR);
    g_PixelStorei(G_UNPACK, 4);
    g_BlendFuncSeparate(G_SRC_ALPHA, G_ONE_MINUS_SRC_ALPHA, G_SRC_ALPHA, G_ONE_MINUS_SRC_ALPHA);
    bool ok = true, noisy = false;
    for (int i = 0; i < n && ok; i++) {
        const CrtPart *p = &part[i];
        CrtLook tv = crt_look(filter, p->zx, p->zy);
        int kind = (p->keyed ? CG_KEYED : 0) | (lcd ? CG_LCD | (filter == UI_FILTER_DMG ? CG_DMG : 0) : (tv.sig[2] > 0 ? CG_NOISE : 0) | (tv.mask[2] > 0 ? CG_WAVES : 0));
        if (!crt_gl_program(kind)) { ok = false; break; }
        const int *u = cg.prog[kind].u;
        g_UseProgram(cg.prog[kind].id);
        g_Uniform1i(u[U_TEX], 0);
        const int s = p->slot;
        bool made = cg.tex[s].seen != frame - 1;                    /* (not drawn in the frame before: what it has is older) */
        cg.tex[s].seen = frame;
        if (cg.tex[s].w != p->w || cg.tex[s].h != p->h) {
            if (!cg.tex[s].id[0]) g_GenTextures(CG_RING, cg.tex[s].id);
            for (int k = 0; k < CG_RING; k++) {
                g_BindTexture(G_TEX2D, cg.tex[s].id[k]);
                g_TexParameteri(G_TEX2D, G_MIN, G_LINEAR);
                g_TexParameteri(G_TEX2D, G_MAG, G_LINEAR);
                g_TexParameteri(G_TEX2D, G_WRAP_S, G_CLAMP);
                g_TexParameteri(G_TEX2D, G_WRAP_T, G_CLAMP);
                g_TexImage2D(G_TEX2D, 0, G_RGBA, p->w, p->h, 0, G_RGBA, G_UBYTE, NULL);
            }
            cg.tex[s].w = p->w;
            cg.tex[s].h = p->h;
            made = true;
        }
        if (made || !p->same) cg.tex[s].at = (cg.tex[s].at + 1) % CG_RING;
        g_BindTexture(G_TEX2D, cg.tex[s].id[cg.tex[s].at]);
        if (made || !p->same) {
            const uint32_t *px = p->px;
            if (p->stride != p->w) {        /* ES 2 takes rows one after the other only */
                size_t need = (size_t)p->w * p->h;
                if (need > cg.cap) { free(cg.row); cg.row = malloc(need * 4); cg.cap = cg.row ? need : 0; }
                if (!cg.row) { ok = false; break; }
                for (int y = 0; y < p->h; y++) memcpy(cg.row + (size_t)y * p->w, px + (size_t)y * p->stride, (size_t)p->w * 4);
                px = cg.row;
            }
            if (cg.desktop) g_PixelStorei(G_UNPACK_ROW, 0);         /* (SDL leaves there the row of the last picture it sent: scrambled rows) */
            g_TexSubImage2D(G_TEX2D, 0, 0, 0, p->w, p->h, G_RGBA, G_UBYTE, px);
        }
        float across = 0, down;
        g_Uniform2f(u[U_SIZE], 1.0f / (float)p->w, 1.0f / (float)p->h);
        if (lcd) {
            LcdLook k = lcd_look(filter, p->zx, p->zy);
            g_Uniform4fv(u[U_CELL], 1, k.cell);
            g_Uniform1f(u[U_KEYED], p->keyed ? 1.0f : 0.0f);
            across = k.shift[0];
            down = k.shift[1];
        } else {
            if (kind & CG_NOISE) {
                g_ActiveTexture(G_TEX0 + 1);
                if (!noisy) g_GetIntegerv(G_TEX_BOUND, &was_tex1);
                noisy = true;
                if (!cg.grain) crt_gl_grain(); else g_BindTexture(G_TEX2D, cg.grain);
                g_ActiveTexture(G_TEX0);
                g_Uniform1i(u[U_GRAIN], 1);
                g_Uniform2f(u[U_TIME], t[0], t[1]);
                g_Uniform1f(u[U_WAVE], (float)(r >> 8 & 255) / 256.0f);
            }
            g_Uniform1f(u[U_WIDE], tv.sig[0]);
            g_Uniform4fv(u[U_SIG], 1, tv.sig);
            g_Uniform4fv(u[U_CRT], 1, tv.crt);
            g_Uniform4fv(u[U_MASK], 1, tv.mask);
            down = tv.shift;
        }
        if (p->keyed) g_Enable(G_BLEND); else g_Disable(G_BLEND);
        float x0 = p->x / (float)W * 2 - 1, x1 = (p->x + (float)p->w * p->zx) / (float)W * 2 - 1;
        float y0 = p->y / (float)H * 2 - 1, y1 = (p->y + (float)p->h * p->zy) / (float)H * 2 - 1;
        if (!to_picture) { y0 = -y0; y1 = -y1; }                    /* (a picture's first line is at the bottom, for GL) */
        float q[16] = { x0, y0, across, down,  x1, y0, (float)p->w + across, down,
                        x0, y1, across, (float)p->h + down,  x1, y1, (float)p->w + across, (float)p->h + down };
        g_VertexAttribPointer(0, 2, G_FLOAT, 0, 16, q);
        g_VertexAttribPointer(1, 2, G_FLOAT, 0, 16, q + 2);
        if (i == n - 1) { g_Disable(G_SCISSOR); g_DrawArrays(G_TRIANGLE_STRIP, 0, 4); break; }
        int box[4][4], boxes = crt_gl_around(&part[n - 1], W, H, box);
        g_Enable(G_SCISSOR);
        for (int k = 0; k < boxes; k++) {
            g_Scissor(box[k][0], to_picture ? box[k][1] : H - box[k][1] - box[k][3], box[k][2], box[k][3]);
            g_DrawArrays(G_TRIANGLE_STRIP, 0, 4);
        }
    }

    for (unsigned i = 0; i < 2; i++) {
        g_BindBuffer(G_ARRAY, (unsigned)at[i][5]);
        if (at[i][5] || ptr[i]) g_VertexAttribPointer(i, at[i][1], (unsigned)at[i][2], (unsigned char)at[i][3], at[i][4], ptr[i]);
        if (!at[i][0]) g_DisableVertexAttribArray(i);
    }
    g_BindBuffer(G_ARRAY, (unsigned)was_buf);
    g_BlendFuncSeparate((unsigned)bl[0], (unsigned)bl[1], (unsigned)bl[2], (unsigned)bl[3]);
    if (was_blend) g_Enable(G_BLEND); else g_Disable(G_BLEND);
    if (was_scissor) g_Enable(G_SCISSOR); else g_Disable(G_SCISSOR);
    g_Scissor(was_box[0], was_box[1], was_box[2], was_box[3]);
    g_PixelStorei(G_UNPACK, was_unpack);
    g_Viewport(was_view[0], was_view[1], was_view[2], was_view[3]);
    if (noisy) { g_ActiveTexture(G_TEX0 + 1); g_BindTexture(G_TEX2D, (unsigned)was_tex1); g_ActiveTexture(G_TEX0); }
    g_BindTexture(G_TEX2D, (unsigned)was_tex);
    g_ActiveTexture((unsigned)was_active);
    g_UseProgram((unsigned)was_prog);
    unsigned err = g_GetError();
    if (err) printf("the shaders: error %X, left out\n", err);
    if (err || !ok) { cg.state = -1; ok = false; }
    return ok;
}

#endif
