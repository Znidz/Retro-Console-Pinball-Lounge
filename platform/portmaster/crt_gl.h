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
    X(unsigned char, IsEnabled, (unsigned)) X(void, LinkProgram, (unsigned)) X(void, PixelStorei, (unsigned, int)) \
    X(void, ShaderSource, (unsigned, int, const char *const *, const int *)) \
    X(void, TexImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) X(void, TexParameteri, (unsigned, unsigned, int)) \
    X(void, TexSubImage2D, (unsigned, int, int, int, int, int, unsigned, unsigned, const void *)) X(void, Uniform1f, (int, float)) \
    X(void, Uniform1i, (int, int)) X(void, Uniform2f, (int, float, float)) X(void, Uniform4f, (int, float, float, float, float)) \
    X(void, Uniform4fv, (int, int, const float *)) X(void, UseProgram, (unsigned)) \
    X(void, VertexAttribPointer, (unsigned, int, unsigned, unsigned char, int, const void *)) X(void, Viewport, (int, int, int, int))
#define GL_PTR(r, n, a) static r (GLAPI_ *g_##n) a;
GL_FNS(GL_PTR)
#undef GL_PTR

enum { G_TRIANGLE_STRIP = 5, G_SRC_ALPHA = 0x302, G_ONE_MINUS_SRC_ALPHA = 0x303, G_BLEND = 0xBE2, G_VIEWPORT = 0xBA2, G_SCISSOR = 0xC11, G_UNPACK = 0xCF5, G_UNPACK_ROW = 0xCF2,
       G_TEX2D = 0xDE1, G_UBYTE = 0x1401, G_FLOAT = 0x1406, G_RGBA = 0x1908, G_LINEAR = 0x2601, G_MAG = 0x2800, G_MIN = 0x2801, G_WRAP_S = 0x2802, G_WRAP_T = 0x2803,
       G_CLAMP = 0x812F, G_TEX_BOUND = 0x8069, G_BL_DST_RGB = 0x80C8, G_BL_SRC_RGB = 0x80C9, G_BL_DST_A = 0x80CA, G_BL_SRC_A = 0x80CB, G_TEX0 = 0x84C0, G_ACTIVE = 0x84E0,
       G_AT_ON = 0x8622, G_AT_SIZE = 0x8623, G_AT_STRIDE = 0x8624, G_AT_TYPE = 0x8625, G_AT_PTR = 0x8645, G_AT_NORM = 0x886A, G_AT_BUF = 0x889F, G_ARRAY = 0x8892,
       G_ARRAY_BOUND = 0x8894, G_FRAG = 0x8B30, G_VERT = 0x8B31, G_COMPILED = 0x8B81, G_LINKED = 0x8B82, G_PROGRAM = 0x8B8D };

static struct { int state; bool desktop; unsigned prog[2]; int u[2][9]; struct { unsigned id; int w, h; } tex[3]; uint32_t *row; size_t cap; } cg;      /* state: 0 not tried, 1 ready, -1 none; [0] the television, [1] the Game Boys */

/* the graphics context was made again: what was in it is gone */
static void crt_gl_lost(void) { cg.state = 0; cg.tex[0].id = cg.tex[1].id = 0; cg.tex[0].w = cg.tex[1].w = 0; }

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

/* The shaders of the looks in SDL's own OpenGL. false: none here, once and for all */
static bool crt_gl_init(SDL_Renderer *ren)
{
    static const char *const VS =
        "attribute vec2 a_pos;\nattribute vec2 a_uv;\n"
        "#ifdef GL_ES\nvarying highp vec2 v_uv;\n#else\nvarying vec2 v_uv;\n#endif\n"
        "void main() { v_uv = a_uv; gl_Position = vec4(a_pos, 0.0, 1.0); }\n";
    static const char *const NAME[2][9] = { { "u_tex", "u_texsize", "u_frect", "u_sig", "u_crt", "u_mask", "u_time", "u_colors", "u_keyed" },
                                            { "u_tex", "u_texsize", "u_frect", "u_cell", "u_cell", "u_cell", "u_cell", "u_cell", "u_keyed" } };
    if (cg.state) return cg.state > 0;
    cg.state = -1;
    SDL_RendererInfo info;
    if (!dyn_flush || !dyn_glproc || SDL_GetRendererInfo(ren, &info) != 0 || strncmp(info.name, "opengl", 6)) return false;
    cg.desktop = !strcmp(info.name, "opengl");
#define GL_FIND(r, n, a) if (!(g_##n = (r (GLAPI_ *) a)dyn_glproc("gl" #n))) { printf("no gl" #n "\n"); return false; }
    GL_FNS(GL_FIND)
#undef GL_FIND
    for (int k = 0; k < 2; k++) {
        unsigned v = crt_gl_shader(G_VERT, VS), f = crt_gl_shader(G_FRAG, k ? LCD_LOOK_GLSL : CRT_LOOK_GLSL);
        if (!v || !f) return false;
        int ok = 0;
        cg.prog[k] = g_CreateProgram();
        g_AttachShader(cg.prog[k], v);
        g_AttachShader(cg.prog[k], f);
        g_BindAttribLocation(cg.prog[k], 0, "a_pos");
        g_BindAttribLocation(cg.prog[k], 1, "a_uv");
        g_LinkProgram(cg.prog[k]);
        g_GetProgramiv(cg.prog[k], G_LINKED, &ok);
        if (!ok) { printf("a shader does not link\n"); return false; }
        for (int i = 0; i < 9; i++) cg.u[k][i] = g_GetUniformLocation(cg.prog[k], NAME[k][i]);
    }
    printf("the shaders: ready (%s)\n", info.name);
    cg.state = 1;
    return true;
}

typedef struct { const uint32_t *px; int w, h, stride; bool same, keyed; float x, y, zx, zy; } CrtPart;      /* a picture, its place on the screen; same: as in the frame before */

/* the parts, at most 3, one over the other, on what SDL draws to now, W x H: a picture of its own (turned) or the screen */
static bool crt_gl_draw(SDL_Renderer *ren, const CrtPart *part, int n, int W, int H, bool to_picture, int filter, int colors, unsigned frame)
{
    if (!crt_gl_init(ren) || dyn_flush(ren) != 0) return false;
    int was_prog, was_tex, was_active, was_buf, was_view[4], was_unpack, bl[4], at[2][6];
    void *ptr[2];
    bool was_blend = g_IsEnabled(G_BLEND), was_scissor = g_IsEnabled(G_SCISSOR);
    g_GetIntegerv(G_PROGRAM, &was_prog);
    g_GetIntegerv(G_ACTIVE, &was_active);
    g_ActiveTexture(G_TEX0);
    g_GetIntegerv(G_TEX_BOUND, &was_tex);
    g_GetIntegerv(G_ARRAY_BOUND, &was_buf);
    g_GetIntegerv(G_VIEWPORT, was_view);
    g_GetIntegerv(G_UNPACK, &was_unpack);
    g_GetIntegerv(G_BL_SRC_RGB, &bl[0]); g_GetIntegerv(G_BL_DST_RGB, &bl[1]); g_GetIntegerv(G_BL_SRC_A, &bl[2]); g_GetIntegerv(G_BL_DST_A, &bl[3]);
    for (unsigned i = 0; i < 2; i++) {
        static const unsigned ASK[6] = { G_AT_ON, G_AT_SIZE, G_AT_TYPE, G_AT_NORM, G_AT_STRIDE, G_AT_BUF };
        for (int k = 0; k < 6; k++) g_GetVertexAttribiv(i, ASK[k], &at[i][k]);
        g_GetVertexAttribPointerv(i, G_AT_PTR, &ptr[i]);
    }

    float t[2];
    crt_time(frame, t);
    int lcd = ui_filter_lcd(filter);
    const int *u = cg.u[lcd];
    g_UseProgram(cg.prog[lcd]);
    g_BindBuffer(G_ARRAY, 0);
    g_EnableVertexAttribArray(0);
    g_EnableVertexAttribArray(1);
    g_Viewport(0, 0, W, H);
    g_Disable(G_SCISSOR);
    g_PixelStorei(G_UNPACK, 4);
    g_BlendFuncSeparate(G_SRC_ALPHA, G_ONE_MINUS_SRC_ALPHA, G_SRC_ALPHA, G_ONE_MINUS_SRC_ALPHA);
    g_Uniform1i(u[0], 0);
    if (!lcd) {
        g_Uniform2f(u[6], t[0], t[1]);
        g_Uniform1f(u[7], (float)colors);
    }
    bool ok = true;
    for (int i = 0; i < n && ok; i++) {
        const CrtPart *p = &part[i];
        bool made = false;
        if (!cg.tex[i].id) {
            g_GenTextures(1, &cg.tex[i].id);
            cg.tex[i].w = 0;
        }
        g_BindTexture(G_TEX2D, cg.tex[i].id);
        if (cg.tex[i].w != p->w || cg.tex[i].h != p->h) {
            g_TexParameteri(G_TEX2D, G_MIN, G_LINEAR);
            g_TexParameteri(G_TEX2D, G_MAG, G_LINEAR);
            g_TexParameteri(G_TEX2D, G_WRAP_S, G_CLAMP);
            g_TexParameteri(G_TEX2D, G_WRAP_T, G_CLAMP);
            g_TexImage2D(G_TEX2D, 0, G_RGBA, p->w, p->h, 0, G_RGBA, G_UBYTE, NULL);
            cg.tex[i].w = p->w;
            cg.tex[i].h = p->h;
            made = true;
        }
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
        g_Uniform2f(u[1], (float)p->w, (float)p->h);
        g_Uniform4f(u[2], 0, 0, (float)p->w, (float)p->h);
        if (lcd) {
            LcdLook k = lcd_look(filter, p->zx, p->zy);
            g_Uniform4fv(u[3], 1, k.cell);
            across = k.shift[0];
            down = k.shift[1];
        } else {
            CrtLook k = crt_look(filter, p->zx, p->zy);
            g_Uniform4fv(u[3], 1, k.sig);
            g_Uniform4fv(u[4], 1, k.crt);
            g_Uniform4fv(u[5], 1, k.mask);
            down = k.shift;
        }
        g_Uniform1f(u[8], p->keyed ? 1.0f : 0.0f);
        if (p->keyed) g_Enable(G_BLEND); else g_Disable(G_BLEND);
        float x0 = p->x / (float)W * 2 - 1, x1 = (p->x + (float)p->w * p->zx) / (float)W * 2 - 1;
        float y0 = p->y / (float)H * 2 - 1, y1 = (p->y + (float)p->h * p->zy) / (float)H * 2 - 1;
        if (!to_picture) { y0 = -y0; y1 = -y1; }                    /* (a picture's first line is at the bottom, for GL) */
        float q[16] = { x0, y0, across, down,  x1, y0, (float)p->w + across, down,
                        x0, y1, across, (float)p->h + down,  x1, y1, (float)p->w + across, (float)p->h + down };
        g_VertexAttribPointer(0, 2, G_FLOAT, 0, 16, q);
        g_VertexAttribPointer(1, 2, G_FLOAT, 0, 16, q + 2);
        g_DrawArrays(G_TRIANGLE_STRIP, 0, 4);
    }

    for (unsigned i = 0; i < 2; i++) {
        g_BindBuffer(G_ARRAY, (unsigned)at[i][5]);
        if (at[i][5] || ptr[i]) g_VertexAttribPointer(i, at[i][1], (unsigned)at[i][2], (unsigned char)at[i][3], at[i][4], ptr[i]);
        if (!at[i][0]) g_DisableVertexAttribArray(i);
    }
    g_BindBuffer(G_ARRAY, (unsigned)was_buf);
    g_BlendFuncSeparate((unsigned)bl[0], (unsigned)bl[1], (unsigned)bl[2], (unsigned)bl[3]);
    if (was_blend) g_Enable(G_BLEND); else g_Disable(G_BLEND);
    if (was_scissor) g_Enable(G_SCISSOR);
    g_PixelStorei(G_UNPACK, was_unpack);
    g_Viewport(was_view[0], was_view[1], was_view[2], was_view[3]);
    g_BindTexture(G_TEX2D, (unsigned)was_tex);
    g_ActiveTexture((unsigned)was_active);
    g_UseProgram((unsigned)was_prog);
    unsigned err = g_GetError();
    if (err) { printf("the shaders: error %X, left out\n", err); cg.state = -1; ok = false; }
    return ok;
}

#endif
