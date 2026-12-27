#define _POSIX_C_SOURCE 200809L   /* clock_gettime, dirent with -std=c11 */
/*
 * uisim.c - runs the mobile version (app.c + ui.c + the game) on Linux, with scripted
 * touches and a software renderer for the display list, to test the touch interface.
 *
 *   uisim [-size WxH] [-dir DIR] [-shot PREFIX] [-insets T,B,L,R,CORNER] cmd...
 *   cmds: w:N  d:ID:X:Y  m:ID:X:Y  u:ID:X:Y  tap:X:Y  hold:X:Y:N  back  p:BTN:N
 *         pbot:N:SEED (random flippers, by a gamepad)  import:PATH  suspend  restart  s:NAME  bot:N:SEED (random touches on the flippers)
 *         c:NAME (the picture sent to the screen, in pixels of the game)  info / cab (layout)
 *         bonus:STAGE (the slot sends the ball to a bonus stage, as pbdebug -bonus)
 *         table:T (the table chosen on the field select screen, as pbrun -table)
 *         cs:N:NAME (N frames in a row, each as c: does: NAME_000...)
 *         catch:top|bottom, evo:top|bottom (the mode starts when the ball is in that half, as
 *         pbdebug -force), hit:N (the catch mode Pokemon hit every N frames, ball in the bottom
 *         half), up:N (the ball thrown up into the top half N frames after the third hit), vlog
 *         (writes to video memory during special modes, by page), tr:N (the status
 *         bar's position and the ball's, N frames), rec:NAME[:special] / rec:off (every frame
 *         from now on, as c: does, NAME_FRAME.png; special: only during a special mode),
 *         glitch:N:SEED (as bot:, and every picture very different from both its neighbours
 *         while they look alike is reported: NAME_glitchK_f_a/b/c.png),
 *         vtrace:T0:T1:F0:F1 (writes to the tiles T0..T1 of the top page between frames F0 and
 *         F1, out of time included, with the writer), perf:N:SEED (as bot:, the time of each frame:
 *         app_run_frame, then app_build + app_frame), audio:FILE (the sound the app gives to the
 *         audio output from now on, raw 16-bit stereo, and the frame of each second on stdout),
 *         hitcheck:NAME (2.9: a finger presses a control exactly on its picture: every pixel of the
 *         canvas under the game, the control under its centre against the pixels the controls draw;
 *         the differences counted and shown in NAME.png, red: pressed off the picture, blue: a
 *         drawn pixel that presses nothing)
 */
#include "../platform/mobile/app.h"
#include "engine.h"
#include "../src/front/font5x7.h"
#include "../platform/mobile/softui.h"
#include "png_write.h"
#include <math.h>
#include <stdio.h>
#include <dirent.h>
#include <stdlib.h>
#include "botrand.h"
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#ifdef APP_PROF
extern double app_prof[3];
#endif

/* A clock in ms */
static double now_ms(void)
{
#ifdef _WIN32
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
#endif
}

static MobileApp app;
#define PBR (app.pb->rom)
#define PB_ (app.pb)
/* the stages of the ROM played (pinball_rom.h) */
#define IS_FIELD(s)   (pb_stage_table(PB_, (s)) >= 0)
#define IS_TOP(s)     (IS_FIELD(s) && !((s) & 1))
#define IS_BOTTOM(s)  (IS_FIELD(s) && ((s) & 1))
#define IS_RED_TOP(s) (IS_TOP(s) && PB_TABLE_RED_LIKE(pb_stage_table(PB_, (s))))
static int W = 1080, H = 2400;
static uint32_t *fb;
static double now;
static const char *prefix = "ui";
static int ins[5];                    /* -insets T,B,L,R,CORNER: camera cut-out, rounded corners */
static char dir[512] = "uisim_data";

/* ---------------- software renderer ---------------- */

static UiList list;

/* The phone's screen as it is now, in memory */
static void render(void)
{
    app_build(&app, &list);
    int fw = 0, fh = 0, stride = 0;
    const uint32_t *px = app_frame(&app, &fw, &fh, &stride);
    softui_render(fb, W, H, &list, px, fw, fh, stride);
}

#ifdef UISIM_GL
/* the same display list drawn by the OpenGL ES renderer of the Android version (Mesa) */
#include "../platform/android/gles_render.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
static GlRenderer gr;
static bool gl_ready;
/* A graphics chip without a window (uisim_gl) */
static void gl_init(void)
{
    EGLDisplay dpy = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, NULL, NULL)) { fprintf(stderr, "no EGL\n"); exit(1); }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ca[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
                          EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE };
    EGLConfig cfg; EGLint n = 0;
    if (!eglChooseConfig(dpy, ca, &cfg, 1, &n) || n < 1) { fprintf(stderr, "no EGL config\n"); exit(1); }
    const EGLint sa[] = { EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE };
    EGLSurface s = eglCreatePbufferSurface(dpy, cfg, sa);
    const EGLint xa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext c = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, xa);
    if (!eglMakeCurrent(dpy, s, s, c)) { fprintf(stderr, "eglMakeCurrent failed 0x%x\n", eglGetError()); exit(1); }
    printf("GL: %s / %s\n", (const char *)glGetString(GL_RENDERER), (const char *)glGetString(GL_VERSION));
    if (!gr_init(&gr)) { fprintf(stderr, "renderer init failed\n"); exit(1); }
    gl_ready = true;
}

/* s:NAME: the screen in a file, drawn by Android's own renderer */
static void shot(const char *name)
{
    if (!gl_ready) gl_init();
    app_build(&app, &list);
    int fw, fh, stride;
    const uint32_t *px = app_frame(&app, &fw, &fh, &stride);
    if (px) gr_upload(&gr, px, stride, fh);
    gr_draw(&gr, &list, W, H, px ? fw : 0, px ? fh : 0);
    glFinish();
    uint8_t *rgba = (uint8_t *)malloc((size_t)W * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const uint8_t *q = rgba + ((size_t)(H - 1 - y) * W + x) * 4;
            fb[y * W + x] = ((uint32_t)q[0] << 16) | ((uint32_t)q[1] << 8) | q[2];
        }
    free(rgba);
    char p[600];
    snprintf(p, sizeof p, "%s_%s.png", prefix, name);
    png_write_rgb(p, fb, W, H, W, 1);
}
#else
/* s:NAME: the screen in a file */
static void shot(const char *name)
{
    render();
    char p[600];
    snprintf(p, sizeof p, "%s_%s.png", prefix, name);
    png_write_rgb(p, fb, W, H, W, 1);
}
#endif

/* ---------------- driving ---------------- */

static uint8_t pad;
static long frames;

/* catch:HALF / evo:HALF: the next time the ball is in that half, the mode starts (the game's own
 * routine, as pbdebug -force); hit:N: the catch mode Pokemon is hit every N frames */
static int force_kind, force_half, hit_every;
static long up_after = -1, up_at = -1;   /* up:N: the ball thrown up N frames after the third hit */
static char rec_name[64];             /* rec:NAME: every frame as c: does (NAME_FRAME.png), rec:off */
static FILE *audio_out;               /* audio:FILE */
static int loudest;                   /* the sound given to the audio output: 0 is a silent game (Ruby & Sapphire was, up to 4.6) */
static bool rec_special;              /* rec:NAME:special: only while a special mode is on */
static void rec_frame(void);
static uint64_t cry_cycles;
static bool hk_cry_log(GBC *g, void *u)       /* cries: the game plays them with the interrupts off */
{
    if (u) {                                   /* its sample, written at the CPU's pace (R_CryPlayer) */
        if (u == (void *)1) { cry_cycles = g->s.cycles; return false; }
        printf("frame %ld: cry sample played in %.3f s (frozen %d, double speed %d)\n", frames,
               (double)(g->s.cycles - cry_cycles) / (GBC_CLOCK << g->s.ds), g->frozen, g->s.ds);
        return false;
    }
    printf("frame %ld: cry (14:4000)%s, double speed %d\n", frames, g->frozen ? " out of time" : "", g->s.ds);
    return false;
}

/* vlog: the CPU's writes to video memory during a special mode, by page (ranges of each frame) */
static bool vlog_on;
static long vlog_frame = -1;
static int vlog_lo[2][2], vlog_hi[2][2], vlog_n[2][2], vlog_q[2][2];
/* What was written in the video memory in a frame, on one line */
static void vlog_flush(void)
{
    for (int p = 0; p < 2; p++)
        for (int b = 0; b < 2; b++)
            if (vlog_n[p][b])
                printf("vram frame %ld stage %d page %s bank %d: %d writes %04X-%04X (%d in queue entries)\n", vlog_frame,
                       app.pb ? gbc_read(&app.pb->g, W_CurrentStage) : -1, p ? "top" : "main", b, vlog_n[p][b],
                       0x8000 + vlog_lo[p][b], 0x8000 + vlog_hi[p][b], vlog_q[p][b]);
    memset(vlog_n, 0, sizeof vlog_n);
    memset(vlog_q, 0, sizeof vlog_q);
}
/* A byte written there */
static void vlog_fn(GBC *g, int page, int bank, uint16_t off, uint8_t v, void *u)
{
    (void)v; (void)u;
    if (!gbc_read(g, W_InSpecialMode) || g->frozen || page > 1) return;
    if (frames != vlog_frame) { vlog_flush(); vlog_frame = frames; }
    if (!vlog_n[page][bank] || off < vlog_lo[page][bank]) vlog_lo[page][bank] = off;
    if (!vlog_n[page][bank] || off > vlog_hi[page][bank]) vlog_hi[page][bank] = off;
    vlog_n[page][bank]++;
    if (app.pb->st.nforced > 0) vlog_q[page][bank]++;
}
/* vtrace:T0:T1:F0:F1: every write to the tiles T0..T1 (bank 0) of the top page between frames
 * F0 and F1, out of time included, with the writer and its stack */
static int vt_t0 = -1, vt_t1, vt_f0, vt_f1;
/* Which of the game's routines writes a tile */
static void vtrace_fn(GBC *g, int page, int bank, uint16_t off, uint8_t v, void *u)
{
    (void)u;
    if (page != PB_PAGE_TOP || bank != 0 || off >= 0x1800 || frames < vt_f0 || frames > vt_f1) return;
    int t = off >> 4;
    if (t < vt_t0 || t > vt_t1) return;
    Pinball *pb = app.pb;
    printf("vt f%ld tile %d %04X=%02X frozen %d other_run %d stretch %d nforced %d stage %d pc %02X:%04X stack", frames, t,
           0x8000 + off, v, g->frozen, pb->other_run, g->stretch, pb->st.nforced, gbc_read(g, W_CurrentStage),
           (int)g->s.rom_bank, g->s.pc);
    for (int i = 0; i < 8; i++)
        printf(" %04X", gbc_read(g, (uint16_t)(g->s.sp + 2 * i)) | gbc_read(g, (uint16_t)(g->s.sp + 2 * i + 1)) << 8);
    printf("\n");
}
static bool force_hooked;
/* Starts a mode of Pokemon Pinball by its own routine */
static bool hk_force(GBC *g, void *u)
{
    (void)u;
    if (!force_kind || g->frozen) return false;
    uint8_t st = gbc_read(g, W_CurrentStage);
    if (gbc_read(g, W_CurrentScreen) != SCREEN_PINBALL_GAME || ((st & 1) != 0) != (force_half == 1)) return false;
    if (gbc_read(g, W_InSpecialMode) || !gbc_read(g, W_PinballIsVisible)) return false;
    if (force_kind == 2 && gbc_read(g, W_NumPartyMons) == 0) {
        gbc_write(g, W_PartyMons, 0x12);
        if (PBR->id == PB_ROM_GENERATIONS) gbc_write(g, (uint16_t)(W_PartyMons + 1), 0);   /* (two bytes a Pokemon) */
        gbc_write(g, W_NumPartyMons, 1);
    }
    GBCState *s = &g->s;
    gbc_push(g, s->pc);
    s->hram[0x8A - 0x80] = s->a;                          /* hFarCallTempA */
    s->a = 4;
    uint16_t addr = force_kind == 1 ? PBR->R_StartCatchEmMode : PBR->R_StartEvolutionMode;
    s->h = (uint8_t)(addr >> 8);
    s->l = (uint8_t)addr;
    s->pc = R_BankSwitch;
    printf("frame %ld: %s mode started (stage %d)\n", frames, force_kind == 1 ? "catch" : "evolution", st);
    force_kind = 0;
    return true;
}

/* a thumb on a flipper key (the bots; 2.8: the game itself tilts the table by default) */
static void flip_touch(int id, int key)
{
    const NdRect *r = &app.ui.nd.btn[key];
    float sc = app.ui.nd.cs;
    app_touch(&app, UI_DOWN, id, (r->x + r->w * 0.5f) * sc, (r->y + r->h * 0.5f) * sc);
}

static int table_wanted = -1;          /* table:T */

/* A frame, as the phone makes it */
static void frame(void)
{
    /* as the device: the interface is built at every frame (layout, key animations) */
    app_build(&app, &list);
    if (table_wanted >= 0 && app.pb && pb_screen(app.pb) == SCREEN_FIELD_SELECT) {
        /* the region (Generations: Kanto, Johto) and the table in it */
        if (W_FieldSelectRegion) gbc_write(&app.pb->g, W_FieldSelectRegion, (uint8_t)(table_wanted / 2));
        gbc_write(&app.pb->g, W_SelectedFieldIndex, (uint8_t)(table_wanted & 1));
    }
    now += 70224.0 / 4194304.0;
    app_update(&app, now);
    app_set_pad(&app, pad);
    if (hit_every > 0 && app.pb && frames % hit_every == 0) {
        GBC *g = &app.pb->g;
        /* only where the ball can hit it: on the billboard, in the bottom half */
        if (gbc_read(g, W_InSpecialMode) && gbc_read(g, W_SpecialMode) == 0 && gbc_read(g, W_WildMonIsHittable) &&
            (gbc_read(g, W_CurrentStage) & 1)) {
            gbc_write(g, W_BallHitWildMon, 1);                      /* wBallHitWildMon: the ball hit the Pokemon */
            printf("frame %ld: Pokemon hit (hits so far %d)\n", frames, gbc_read(g, W_NumMonHits));
            if (up_after >= 0 && gbc_read(g, W_NumMonHits) == 2) up_at = frames + up_after;   /* this one is the third */
        }
    }
    if (frames == up_at && app.pb) {
        /* the ball thrown up from the top of the bottom half: it goes on into the top half */
        GBC *g = &app.pb->g;
        gbc_write(g, W_BallYPos + 1, 0x30);               /* position, previous position */
        gbc_write(g, 0xD4BA, 0x31);
        gbc_write(g, 0xD4BD, 0x00);                       /* Y velocity -6 pixels a frame (1/256ths) */
        gbc_write(g, 0xD4BE, 0xFA);
        printf("frame %ld: ball thrown up (stage %d)\n", frames, gbc_read(g, W_CurrentStage));
    }
    app_run_frame(&app);
    if (rec_name[0]) rec_frame();
    int16_t tmp[4096];
    while (app_audio_queued(&app) > 2048) {
        int n = app_audio_pull(&app, tmp, 1024);
        for (int i = 0; i < n * 2; i++) if (abs(tmp[i]) > loudest) loudest = abs(tmp[i]);
        if (audio_out && n > 0) fwrite(tmp, 4, (size_t)n, audio_out);
    }
    app_take_haptic(&app);
    frames++;
}

/* rec:NAME: this frame in a file */
static void rec_frame(void)
{
    if (rec_special && (!app.pb || !gbc_read(&app.pb->g, W_InSpecialMode))) return;
    app_build(&app, &list);
    int fw, fh, stride;
    const uint32_t *px = app_frame(&app, &fw, &fh, &stride);
    char p[600];
    snprintf(p, sizeof p, "%s_%s_%06ld.png", prefix, rec_name, frames);
    if (px) png_write_rgb(p, px, fw, fh, stride, 1);
}

/* glitch:N:SEED: the bot plays N frames; a frame very different from both its neighbours while
 * they look alike (one odd picture) is reported, with the three pictures (NAME_glitchK_a/b/c) */
static uint32_t *gl_buf[3];
static int gl_w, gl_h;
static long gl_found;
/* Three pictures of a glitch: before, during, after */
static void png3(const char *tag, int k, uint32_t *const b[3])
{
    static const char *const sfx[3] = { "a", "b", "c" };
    for (int i = 0; i < 3; i++) {
        char p[600];
        snprintf(p, sizeof p, "%s_glitch%d_%s_%s.png", prefix, k, tag, sfx[i]);
        png_write_rgb(p, b[i], gl_w, gl_h, gl_w, 1);
    }
}
/* How many pixels are not the same */
static long gl_diff(const uint32_t *a, const uint32_t *b, int n)
{
    long d = 0;
    for (int i = 0; i < n; i++) d += (a[i] & 0xFFFFFF) != (b[i] & 0xFFFFFF);
    return d;
}
/* glitch: looks for a picture unlike the one before and the one after */
static void glitch_frame(long k)
{
    app_build(&app, &list);
    int fw, fh, stride;
    const uint32_t *px = app_frame(&app, &fw, &fh, &stride);
    if (!px) return;
    if (!gl_buf[0]) for (int i = 0; i < 3; i++) gl_buf[i] = (uint32_t *)calloc((size_t)ND_MAX_W * ND_MAX_H, 4);
    if (fw != gl_w || fh != gl_h) { gl_w = fw; gl_h = fh; k = 0; }
    uint32_t *t = gl_buf[0];                             /* oldest becomes the newest */
    gl_buf[0] = gl_buf[1]; gl_buf[1] = gl_buf[2]; gl_buf[2] = t;
    for (int y = 0; y < fh; y++) memcpy(gl_buf[2] + (size_t)y * fw, px + (size_t)y * stride, (size_t)fw * 4);
    if (k < 2) return;
    int n = fw * fh;
    long d01 = gl_diff(gl_buf[0], gl_buf[1], n), d12 = gl_diff(gl_buf[1], gl_buf[2], n), d02 = gl_diff(gl_buf[0], gl_buf[2], n);
    long lim = n / 20;                                   /* 5 % of the picture */
    if (d01 > lim && d12 > lim && d02 * 4 < d01 && d02 * 4 < d12) {
        gl_found++;
        printf("frame %ld: odd picture (%ld and %ld pixels from its neighbours, which differ by %ld) screen %d stage %d\n",
               frames - 1, d01, d12, d02, app.pb ? pb_screen(app.pb) : -1, app.pb ? pb_stage(app.pb) : -1);
        if (gl_found <= 12) png3("f", (int)gl_found, gl_buf);
    }
}

/* A button by its name */
static int btn(const char *n)
{
    if (!strcmp(n, "a")) return GBC_A;
    if (!strcmp(n, "b")) return GBC_B;
    if (!strcmp(n, "sel")) return GBC_SELECT;
    if (!strcmp(n, "start")) return GBC_START;
    if (!strcmp(n, "right")) return GBC_RIGHT;
    if (!strcmp(n, "left")) return GBC_LEFT;
    if (!strcmp(n, "up")) return GBC_UP;
    if (!strcmp(n, "down")) return GBC_DOWN;
    fprintf(stderr, "bad button %s\n", n);
    exit(2);
}

/* The commands, one after the other (the list is at the top) */
int main(int argc, char **argv)
{
    engine_from_env();
    for (int i = 1; i < argc; i++) {
        char *a = argv[i];
        if (!strcmp(a, "-size")) { sscanf(argv[++i], "%dx%d", &W, &H); continue; }
        if (!strcmp(a, "-dir")) { snprintf(dir, sizeof dir, "%s", argv[++i]); continue; }
        if (!strcmp(a, "-shot")) { prefix = argv[++i]; continue; }
        if (!strcmp(a, "-insets")) { sscanf(argv[++i], "%d,%d,%d,%d,%d", &ins[0], &ins[1], &ins[2], &ins[3], &ins[4]); continue; }
        if (i == 1 || argv[i - 1][0] != '-') break;
    }
    mkdir(dir, 0755);
    fb = (uint32_t *)calloc((size_t)W * H, 4);
    app_init(&app, dir, 48000);
    app.ui.can_board = true;
    app_layout(&app, W, H);
    app_set_insets(&app, ins[0], ins[1], ins[2], ins[3], ins[4]);
    for (int i = 1; i < argc; i++) {
        char *a = argv[i];
        if (!strcmp(a, "-size") || !strcmp(a, "-dir") || !strcmp(a, "-shot") || !strcmp(a, "-insets")) { i++; continue; }
        float x, y; int id, n, seed;
        if (!strncmp(a, "w:", 2)) { n = atoi(a + 2); for (int k = 0; k < n; k++) frame(); }
        else if (sscanf(a, "d:%d:%f:%f", &id, &x, &y) == 3) app_touch(&app, UI_DOWN, id, x, y);
        else if (sscanf(a, "m:%d:%f:%f", &id, &x, &y) == 3) app_touch(&app, UI_MOVE, id, x, y);
        else if (sscanf(a, "u:%d:%f:%f", &id, &x, &y) == 3) app_touch(&app, UI_UP, id, x, y);
        else if (sscanf(a, "tap:%f:%f", &x, &y) == 2) {
            app_touch(&app, UI_DOWN, 9, x, y); for (int k = 0; k < 4; k++) frame();
            app_touch(&app, UI_UP, 9, x, y); frame();
        } else if (sscanf(a, "hold:%f:%f:%d", &x, &y, &n) == 3) {
            app_touch(&app, UI_DOWN, 8, x, y); for (int k = 0; k < n; k++) frame();
            app_touch(&app, UI_UP, 8, x, y); frame();
        } else if (sscanf(a, "probe:%f:%f", &x, &y) == 2) {
            int key; uint8_t b = ui_hit_test(&app.ui, x, y, &key);
            printf("probe %.0f,%.0f: key %d buttons %02X\n", x, y, key, b);
        } else if (!strcmp(a, "back")) app_back(&app);
        else if (!strcmp(a, "info") || !strcmp(a, "cab")) {
            /* the layout: the canvas, the game, the keys and the menu entries, in screen pixels */
            Ui *u = &app.ui;
            static const char *names[ND_NBTN] = { "lflip", "rflip", "pad", "menu", "start" };
            printf("canvas %dx%d scale %.3f game %d,%d %dx%d\n", u->nd.cw, u->nd.ch, u->nd.scale, u->nd.gx, u->nd.gy,
                   u->nd.gw, u->nd.gh);
            for (int k = 0; k < ND_NBTN; k++) {
                NdRect r = u->nd.btn[k];
                printf("  %s at %.0f,%.0f (%.0fx%.0f)\n", names[k], (r.x + r.w / 2.0f) * u->nd.cs, (r.y + r.h / 2.0f) * u->nd.cs,
                       r.w * u->nd.cs, r.h * u->nd.cs);
            }
            if (!strcmp(a, "info"))
                for (int k = 0; k < UI_MENU_ITEMS; k++) { UiRect r = ui_menu_item(u, k); printf("  menu item %d at %.0f,%.0f\n", k, r.x + r.w / 2, r.y + r.h / 2); }
        }
        else if (!strcmp(a, "vram") && app.pb) {
            /* the main page: registers, BG palettes, BG and window maps (tile, attributes) */
            const GBCState *s = &app.pb->g.s;
            const GBCPage *pg = &s->page[PB_PAGE_MAIN];
            uint8_t lcdc = s->io[0x40];
            printf("LCDC %02X SCX %d SCY %d WX %d WY %d screen %d\n", lcdc, s->io[0x43], s->io[0x42], s->io[0x4B], s->io[0x4A], pb_screen(app.pb));
            for (int p = 0; p < 8; p++) {
                printf("  bgpal %d:", p);
                for (int c = 0; c < 4; c++) printf(" %04X", pg->bgpal[p * 8 + c * 2] | (pg->bgpal[p * 8 + c * 2 + 1] << 8));
                printf("\n");
            }
            for (int w = 0; w < 2; w++) {
                uint16_t map = (lcdc & (w ? 0x40 : 0x08)) ? 0x1C00 : 0x1800;
                printf("  %s map %04X\n", w ? "window" : "bg", 0x8000 + map);
                for (int r = 0; r < 32; r++) {
                    printf("  %2d:", r);
                    for (int c = 0; c < 20; c++) printf(" %02X/%02X", pg->vram[0][map + r * 32 + c], pg->vram[1][map + r * 32 + c]);
                    printf("\n");
                }
            }
        }
        else if (!strncmp(a, "pick:", 5)) {               /* pick:G (3.0): game G (APP_GAME_*) chosen on the picker */
            app.ui.pending_action = UI_ACT_PICK_GAME + atoi(a + 5);
            for (int k = 0; k < 4; k++) frame();
        }
        else if (!strncmp(a, "mi:", 3)) {
            /* mi:N (3.0): a tap on row N of the menu (0 RESUME...), the menu opened first if it is not */
            n = atoi(a + 3);
            if (!app.ui.menu_open) { app_back(&app); for (int k = 0; k < 4; k++) frame(); }
            UiRect r = ui_menu_item(&app.ui, n);
            app_touch(&app, UI_DOWN, 9, r.x + r.w / 2, r.y + r.h / 2); for (int k = 0; k < 4; k++) frame();
            app_touch(&app, UI_UP, 9, r.x + r.w / 2, r.y + r.h / 2); frame(); frame();
        }
        else if (!strcmp(a, "btn")) printf("buttons %02X field %d haptic %d\n", ui_buttons(&app.ui), app.ui.field, app.ui.haptic);
        else if (!strncmp(a, "hitcheck:", 9)) {
            Ui *u = &app.ui;
            int fw, fh, stride;
            app_build(&app, &list);
            const uint32_t *cv = app_frame(&app, &fw, &fh, &stride);
            const NdLayout *L = &u->nd;
            if (!cv || !app.scr.bg) { printf("hitcheck: no picture\n"); continue; }
            /* every pixel of each control's picture (3.1): the control under its centre is that one, the ones around it none
             * or another (the flippers' zones apart: nd_hit has none) */
            long off = 0, dead = 0, drawn = 0;
            for (int i = 0; i < ND_NBTN; i++) {
                NdRect sr;
                float sx, sy, sw, sh;
                if (!nd_sprite(L, i, &sr, &sx, &sy, &sw, &sh)) continue;
                for (int y = 0; y < sr.h; y++)
                    for (int x = 0; x < sr.w; x++) {
                        bool dr = (cv[(size_t)(sr.y + y) * stride + sr.x + x] >> 24) != 0;
                        uint8_t d;
                        int k = nd_hit(L, sx + (x + 0.5f) * L->cs, sy + (y + 0.5f) * L->cs, &d);
                        drawn += dr;
                        if (dr && k != i) dead++;
                        if (!dr && k == i && i != ND_MENU && i != ND_START) off++;
                    }
            }
            printf("hitcheck %s: controls %.2f screen px a pixel%s: %ld drawn; %ld pressed off the picture, %ld drawn pressing nothing\n",
                   a + 9, L->cs, L->hidden ? " (controls hidden)" : "", drawn, off, dead);
        }
        else if (!strcmp(a, "flipmap")) {
            /* what a tap does over the lower half of the screen, every 54 pixels: L / A the flippers, M MENU, S START,
             * p the pad, g the game (GAME TOUCH), . nothing */
            Ui *u = &app.ui;
            printf("flipmap: in_game %d field %d (L left flipper, A right flipper, p pad, M S, g game, . nothing)\n", u->in_game, u->field);
            for (int y = u->H / 2; y < u->H; y += 54) {
                char line[64];
                int k = 0;
                for (int x = 27; x < u->W && k < 60; x += 54) {
                    int key;
                    ui_hit_test(u, (float)x, (float)y, &key);
                    line[k++] = key == ND_LFLIP ? 'L' : key == ND_RFLIP ? 'A' : key == ND_PAD ? 'p' : key == ND_MENU ? 'M' : key == ND_START ? 'S' : key >= 0 ? 'g' : '.';
                }
                line[k] = 0;
                printf("%5d %s\n", y, line);
            }
        }
        else if (!strcmp(a, "hitmap")) {
            /* what a finger coming down presses, every 27 screen pixels over the bottom of the screen:
             * L/A flippers (LEFT/A), < > ^ the tilts or directions, M MENU, S START, . nothing */
            Ui *u = &app.ui;
            int y0 = (int)((u->nd.play_h - 12) * u->nd.scale);
            printf("hitmap from y %d (controls from %d), step 27\n", y0, (int)(u->nd.play_h * u->nd.scale));
            for (int y = y0; y < u->H; y += 27) {
                char line[128];
                int k = 0;
                for (int x = 13; x < u->W && k < 120; x += 27) {
                    int key;
                    uint8_t b = ui_hit_test(u, (float)x, (float)y, &key);
                    char ch = '.';
                    if (key == ND_MENU) ch = 'M';
                    else if (key == ND_START) ch = 'S';
                    else if (key == ND_LFLIP) ch = (b & GBC_LEFT) || (b & GBC_B) ? 'L' : 'l';
                    else if (key == ND_RFLIP) ch = 'A';
                    else if (key == ND_PAD) ch = (b & (GBC_DOWN | GBC_LEFT)) && !(b & GBC_SELECT) && u->field ? '<' : (b & GBC_B) && u->field ? '>' : (b & GBC_SELECT) ? '^' : 'p';
                    line[k++] = ch;
                }
                line[k] = 0;
                printf("%5d %s%s\n", y, line, y < u->nd.play_h * u->nd.scale ? "   (game)" : "");
            }
        }
        else if (!strncmp(a, "p:", 2)) {
            char nm[16]; n = 1;
            sscanf(a + 2, "%15[^:]:%d", nm, &n);
            pad |= (uint8_t)btn(nm);
            for (int k = 0; k < n; k++) frame();
            pad &= (uint8_t)~btn(nm);
            frame();
        } else if (sscanf(a, "pbot:%d:%d", &n, &seed) == 2) {
            /* pbot:N:SEED (3.3): as bot:, with a gamepad's flipper buttons (FLIPPAD has no touch keys), A held now and then for the plungers; START and A in turn
             * where there is no flipper to play */
            srand((unsigned)seed);
            for (int k = 0; k < n; k++) {
                if (k % 7 == 0) {
                    pad = 0;
                    if (rand() % 100 < 40) pad |= GBC_LEFT;
                    if (rand() % 100 < 40) pad |= GBC_A;
                    if (k % 420 >= 350) pad = GBC_A;           /* a plunger held, let go (3.5) */
                    if (!app.ui.field) pad = k % 70 == 0 ? k % 140 ? GBC_A : GBC_START : 0;
                }
                frame();
            }
            pad = 0;
            frame();
        } else if (!strncmp(a, "import:", 7)) {
            FILE *f = fopen(a + 7, "rb");
            static uint8_t buf[8 << 20];
            size_t r = f ? fread(buf, 1, sizeof buf, f) : 0;
            if (f) fclose(f);
            printf("import %s: %s\n", a + 7, app_import_rom_named(&app, buf, r, strrchr(a + 7, '/') ? strrchr(a + 7, '/') + 1 : a + 7) ? "ok" : "refused");
        } else if (!strncmp(a, "folder:", 7) || !strncmp(a, "autofolder:", 11)) {
            /* as ADD A FOLDER on Android (or its look at the folder as the app starts): every file of the folder, a batch */
            bool autos = a[0] == 'a';
            const char *d = a + (autos ? 11 : 7);
            app.ui.can_folder = true;
            app_batch_begin(&app, autos);
            DIR *dd = opendir(d);
            struct dirent *e;
            static uint8_t buf[16 << 20];
            int n = 0;
            while (dd && (e = readdir(dd)) != NULL) {
                if (e->d_name[0] == '.') continue;
                char path[1024];
                snprintf(path, sizeof path, "%s/%s", d, e->d_name);
                FILE *f = fopen(path, "rb");
                if (!f) continue;
                size_t r = fread(buf, 1, sizeof buf, f);
                fclose(f);
                if (r) { app_import_rom_named(&app, buf, r, e->d_name); n++; }
            }
            if (dd) closedir(dd);
            app_batch_end(&app);
            printf("folder %s: %d files, %d games added\n", d, n, app.batch_added);
        } else if (!strncmp(a, "name:", 5)) app_set_name(&app, a + 5);          /* 5.0: NAME, as typed */
        else if (!strcmp(a, "run")) printf("run: best %lld, now %lld, keys %d%s, unsent %lld\n", (long long)app.run.best, app.pb ? (long long)pb_score(app.pb) : -1, app.run.keys,
                                           app.run.spoiled ? ", from a quick save" : "", (long long)app.unsent[app.game]);
        else if (!strncmp(a, "net:", 4)) {
            /* net:COMMAND (5.0): what the app asks the leaderboard, until it asks no more: COMMAND URL BODY prints the status, a new line and the answer */
            char url[256], body[256], cmd[1200], ans[4096];
            for (int k = 0; k < 20; k++) {
                frame();
                if (!app_take_net(&app, url, sizeof url, body, sizeof body)) continue;
                printf("net %s %s\n", url, body);
                snprintf(cmd, sizeof cmd, "%s '%s' '%s'", a + 4, url, body);
                fflush(stdout);
                FILE *f = popen(cmd, "r");
                size_t r = f ? fread(ans, 1, sizeof ans - 1, f) : 0;
                if (f) pclose(f);
                ans[r] = 0;
                char *t = strchr(ans, '\n');
                app_net_done(&app, atoi(ans), t ? t + 1 : "");
            }
        } else if (!strcmp(a, "suspend")) app_suspend(&app);
        else if (!strcmp(a, "restart")) {
            app_free(&app);
            app_init(&app, dir, 48000);
            app.ui.can_board = true;
            app_layout(&app, W, H);
            app_set_insets(&app, ins[0], ins[1], ins[2], ins[3], ins[4]);
        } else if (!strncmp(a, "s:", 2)) shot(a + 2);
        else if (!strncmp(a, "flipheat:", 9)) {
            /* flipheat:N:SEED:NAME (3.0): the flippers pressed and let go one at a time at random for N frames; each pixel of the
             * table's picture: how much more often it changes in the 3 frames after a change of the left (right) flipper key
             * than after none. NAME_l.png NAME_r.png (white: the flippers), and the boxes of the clusters printed */
            char nm[64] = "heat";
            if (sscanf(a + 9, "%d:%d", &n, &seed) < 2) { fprintf(stderr, "flipheat:N:SEED:NAME\n"); continue; }
            const char *c3 = strchr(strchr(a + 9, ':') + 1, ':');
            if (c3) snprintf(nm, sizeof nm, "%s", c3 + 1);
            srand((unsigned)seed);
            enum { HW = 320, HH = 1200 };
            static uint32_t prev[HW * HH];
            static int ch[3][HW * HH], cnt[3];
            memset(ch, 0, sizeof ch); memset(cnt, 0, sizeof cnt);
            int fw = 0, fh = 0, st, pw = -1, ph = -1, kind = 0, age = 99;
            bool prev_ok = false;
            for (int k = 0; k < n; k++) {
                if (k % 10 == 0) {
                    int r = rand() % 3;                    /* 0 none, 1 left, 2 right: that key changes */
                    if (r == 1) pad ^= GBC_LEFT;
                    if (r == 2) pad ^= GBC_A;
                    if (rand() % 100 < 2) pad |= GBC_A;
                    kind = r; age = 0;
                }
                frame();
                if (!app.pb) continue;
                const uint32_t *px = pb_frame(app.pb, &fw, &fh, &st);
                if (fw > HW || fh > HH) continue;
                if (fh < 300) { age = 99; continue; }             /* not the table */
                if (pw < 0) { pw = fw; ph = fh; }
                if (fw != pw || fh != ph) { age = 99; continue; }
                if (age < 3 && prev_ok) {
                    cnt[kind]++;
                    for (int y = 0; y < fh; y++)
                        for (int x = 0; x < fw; x++)
                            if ((px[(size_t)y * st + x] & 0xFFFFFF) != (prev[y * HW + x] & 0xFFFFFF)) ch[kind][y * HW + x]++;
                }
                age++;
                for (int y = 0; y < fh; y++) memcpy(prev + y * HW, px + (size_t)y * st, fw * 4);
                prev_ok = true;
            }
            pad &= (uint8_t)~(GBC_LEFT | GBC_A);
            printf("flipheat: %dx%d, frames after none %d, left %d, right %d\n", pw, ph, cnt[0], cnt[1], cnt[2]);
            static uint32_t img[HW * HH];
            for (int side = 1; side <= 2; side++) {
                for (int i = 0; i < pw * ph; i++) {
                    int x = i % pw, y = i / pw;
                    float f = cnt[side] ? (float)ch[side][y * HW + x] / cnt[side] : 0, b = cnt[0] ? (float)ch[0][y * HW + x] / cnt[0] : 0;
                    float d = f - b;
                    int v = d <= 0 ? 0 : d >= 0.25f ? 255 : (int)(d * 1020);
                    img[i] = (uint32_t)(v * 0x010101);
                }
                char pth[600];
                snprintf(pth, sizeof pth, "%s_%s_%c.png", prefix, nm, side == 1 ? 'l' : 'r');
                png_write_rgb(pth, img, pw, ph, pw, 1);
            }
        }
        else if (!strncmp(a, "upflip:", 7)) {
            /* upflip:MAX:SEED:NAME (3.0): the flippers flicked at random until the ball is in the top third of the table
             * (pb_focus_y), then both held: the table's picture NAME_up.png, let go: NAME_dn.png (the flippers out of the
             * console's view must move too) */
            char nm[64] = "upflip";
            if (sscanf(a + 7, "%d:%d", &n, &seed) < 2) { fprintf(stderr, "upflip:MAX:SEED:NAME\n"); continue; }
            const char *c3 = strchr(strchr(a + 7, ':') + 1, ':');
            if (c3) snprintf(nm, sizeof nm, "%s", c3 + 1);
            srand((unsigned)seed);
            int k = 0, fw = 0, fh = 0, st;
            for (; k < n; k++) {
                if (k % 6 == 0) {
                    pad &= (uint8_t)~(GBC_LEFT | GBC_A);
                    if (rand() % 100 < 40) pad |= GBC_LEFT;
                    if (rand() % 100 < 40) pad |= GBC_A;
                    if (rand() % 100 < 3) pad |= GBC_A;
                }
                frame();
                if (!app.pb) continue;
                pb_frame(app.pb, &fw, &fh, &st);
                int fy = pb_focus_y(app.pb);
                if (k > 300 && fy >= 0 && fh > 200 && fy < fh * 0.3) break;
            }
            pad &= (uint8_t)~(GBC_LEFT | GBC_A);
            for (int j = 0; j < 12; j++) frame();
            printf("upflip: ball up after %d frames\n", k);
            if (!app.pb) continue;
            const uint32_t *px;
            char pth[600];
            px = pb_frame(app.pb, &fw, &fh, &st);
            snprintf(pth, sizeof pth, "%s_%s_dn.png", prefix, nm);
            png_write_rgb(pth, px, fw, fh, st, 1);
            pad |= GBC_LEFT | GBC_A;
            for (int j = 0; j < 8; j++) frame();
            px = pb_frame(app.pb, &fw, &fh, &st);
            snprintf(pth, sizeof pth, "%s_%s_up.png", prefix, nm);
            png_write_rgb(pth, px, fw, fh, st, 1);
            pad &= (uint8_t)~(GBC_LEFT | GBC_A);
            frame();
        }
        else if (!strncmp(a, "c:", 2)) {
            /* the image before scaling to the screen: pixel perfect at any integer zoom */
            app_build(&app, &list);
            int fw, fh, stride;
            const uint32_t *px = app_frame(&app, &fw, &fh, &stride);
            char p[600];
            snprintf(p, sizeof p, "%s_%s.png", prefix, a + 2);
            if (px) png_write_rgb(p, px, fw, fh, stride, 1);
        } else if (sscanf(a, "cs:%d:", &n) == 1 && strchr(a + 3, ':')) {
            /* N frames in a row, each one as c: does (NAME_000.png...) */
            const char *nm = strchr(a + 3, ':') + 1;
            for (int k = 0; k < n; k++) {
                frame();
                app_build(&app, &list);
                int fw, fh, stride;
                const uint32_t *px = app_frame(&app, &fw, &fh, &stride);
                char p[600];
                snprintf(p, sizeof p, "%s_%s_%03d.png", prefix, nm, k);
                if (px) png_write_rgb(p, px, fw, fh, stride, 1);
            }
        } else if ((!strncmp(a, "catch:", 6) || !strncmp(a, "evo:", 4)) && app.pb) {
            force_kind = a[0] == 'c' ? 1 : 2;
            force_half = strstr(a, "bottom") != NULL;
            if (!force_hooked) gbc_add_hook(&app.pb->g, 0, R_ResolveGameObjectCollisions, hk_force, NULL);
            force_hooked = true;
        } else if (!strncmp(a, "audio:", 6)) {
            if (audio_out) fclose(audio_out);
            audio_out = fopen(a + 6, "wb");
        } else if (!strncmp(a, "rec:", 4)) {
            if (!strcmp(a + 4, "off")) rec_name[0] = 0;
            else {
                snprintf(rec_name, sizeof rec_name, "%s", a + 4);
                char *c = strchr(rec_name, ':');
                rec_special = c && !strcmp(c + 1, "special");
                if (c) *c = 0;
            }
        } else if (!strcmp(a, "nodeflicker")) {
            app.scr.no_deflicker = true;
        } else if (!strcmp(a, "cries") && app.pb) {
            gbc_add_hook(&app.pb->g, B_PlayCry, R_PlayCry, hk_cry_log, NULL);
            gbc_add_hook(&app.pb->g, B_PlayCry, PBR->R_CryPlayer, hk_cry_log, (void *)1);
            gbc_add_hook(&app.pb->g, B_PlayCry, 0x4054, hk_cry_log, (void *)2);   /* after the call of the sample player (both ROMs) */
        } else if (sscanf(a, "vtrace:%d:%d:%d:%d", &vt_t0, &vt_t1, &vt_f0, &vt_f1) == 4 && app.pb) {
            app.pb->g.vram_fn = vtrace_fn;
        } else if (!strcmp(a, "vlog") && app.pb) {
            app.pb->g.vram_fn = vlog_fn;
            vlog_on = true;
        } else if (sscanf(a, "up:%d", &n) == 1) {
            up_after = n;
        } else if (sscanf(a, "hit:%d", &n) == 1) {
            hit_every = n;
        } else if (sscanf(a, "tr:%d", &n) == 1 && app.pb) {
            /* N frames, each one with the window's position and the ball's (the status bar) */
            for (int k = 0; k < n; k++) {
                frame();
                GBC *g = &app.pb->g;
                printf("tr %4d stage %2d hWY %3d WY %3d LCDC %02X ball %3d,%3d  D4B3-D4BE:", k, gbc_read(g, W_CurrentStage),
                       gbc_read(g, H_WY), g->s.io[0x4A], g->s.io[0x40],
                       gbc_read(g, W_BallXPos + 1), gbc_read(g, W_BallYPos + 1));
                for (int i = 0; i < 12; i++) printf(" %02X", gbc_read(g, (uint16_t)(0xD4B3 + i)));
                printf("  KEY1 %02X", g->s.io[0x4D]);
                printf("\n");
            }
        } else if (sscanf(a, "table:%d", &n) == 1) {
            table_wanted = n;
        } else if (sscanf(a, "bonus:%d", &n) == 1) {
            /* as the "go to bonus" reward of the slot, once the ball is in the bottom half */
            GBC *g = app.pb ? &app.pb->g : NULL;
            int k = 0;
            for (; g && k < 20000; k++) {
                uint8_t st = gbc_read(g, W_CurrentStage);
                if (gbc_read(g, W_CurrentScreen) == SCREEN_PINBALL_GAME && IS_BOTTOM(st) && !gbc_read(g, W_InSpecialMode) &&
                    gbc_read(g, W_PinballIsVisible) && !gbc_read(g, W_GoingToBonusStage))
                    break;
                frame();
            }
            if (!g || k == 20000) { fprintf(stderr, "bonus %d: the ball never reached a table\n", n); continue; }
            gbc_write(g, W_GoingToBonusStage, 1);                              /* wGoingToBonusStage */
            gbc_write(g, W_MoveToNextScreenState, 1);
            gbc_write(g, W_NextStage, (uint8_t)n);                     /* wNextStage */
        }
        else if (sscanf(a, "glitch:%d:%d", &n, &seed) == 2) {
            srand((unsigned)seed);
            for (int k = 0; k < n; k++) {
                if (k % 6 == 0) {
                    app_touch(&app, UI_CANCEL, 0, 0, 0);
                    if (rand() % 100 < 45) flip_touch(1, ND_LFLIP);
                    if (rand() % 100 < 45) flip_touch(2, ND_RFLIP);
                }
                if (k % 600 == 300 && app.pb && !pb_in_game(app.pb)) { pad |= GBC_A; frame(); pad &= (uint8_t)~GBC_A; }
                frame();
                glitch_frame(k);
            }
            app_touch(&app, UI_CANCEL, 0, 0, 0);
            printf("glitch: %ld odd pictures in %d frames\n", gl_found, n);
        }
        else if (sscanf(a, "perf:%d:%d", &n, &seed) == 2) {
            /* as bot:, each frame timed: app_run_frame (the game, its picture's background), then
             * app_build + app_frame (the controls, the picture shown), as the Android glue does */
            srand((unsigned)seed);
            double sum[2] = { 0, 0 }, mx[2] = { 0, 0 };
#ifdef APP_PROF
            memset(app_prof, 0, sizeof app_prof);
#endif
            long mxf[2] = { 0, 0 }, hist[2][24] = { { 0 } };
            for (int k = 0; k < n; k++) {
                if (k % 6 == 0) {
                    app_touch(&app, UI_CANCEL, 0, 0, 0);
                    if (rand() % 100 < 45) flip_touch(1, ND_LFLIP);
                    if (rand() % 100 < 45) flip_touch(2, ND_RFLIP);
                }
                double t0 = now_ms();
                frame();
                double t1 = now_ms();
                app_build(&app, &list);
                int fw, fh, stride;
                app_frame(&app, &fw, &fh, &stride);
                double t2 = now_ms(), d[2] = { t1 - t0, t2 - t1 };
                for (int i = 0; i < 2; i++) {
                    sum[i] += d[i];
                    if (d[i] > mx[i]) { mx[i] = d[i]; mxf[i] = frames; }
                    int b = (int)(d[i] * 8);
                    hist[i][b < 23 ? b : 23]++;
                }
            }
            app_touch(&app, UI_CANCEL, 0, 0, 0);
            static const char *const what[2] = { "app_run_frame", "app_build + app_frame" };
            for (int i = 0; i < 2; i++) {
                printf("perf %s: mean %.3f ms, max %.2f ms (frame %ld); by 1/8 ms:", what[i], sum[i] / (n ? n : 1), mx[i], mxf[i]);
                for (int b = 0; b < 24; b++) if (hist[i][b]) printf(" %.3f:%ld", b / 8.0, hist[i][b]);
                printf("\n");
            }
#ifdef APP_PROF
            printf("perf parts: the game %.3f ms, the flicker filter %.3f ms, the background %.3f ms a frame\n",
                   app_prof[0] / (n ? n : 1), app_prof[1] / (n ? n : 1), app_prof[2] / (n ? n : 1));
#endif
        }
        else if (!strcmp(a, "fit")) {
            /* how the game's picture sits on the screen: its size on screen, the share of the width and of the
             * room above the controls it covers */
            const NdLayout *L = &app.ui.nd;
            int lw = 0, lh = 0;
            if (app.pb) pb_layout_size(app.pb, &lw, &lh);
            float s = L->scale;
            float room = L->play_h * s;
            printf("fit: %s view, field %d: layout %dx%d, picture %dx%d at %.2f screen px a game px -> %.0fx%.0f px; "
                   "%.0f%% of the width, %.0f%% of the room above the controls (%.0f px), controls %.0f px\n",
                   app.ui.full_width ? "FULL WIDTH" : "WHOLE TABLE", app.ui.field, lw, lh, L->gw, L->gh, s, L->gw * s, L->gh * s,
                   100.0 * L->gw * s / app.ui.W, 100.0 * L->gh * s / room, room, app.ui.H - room);
        }
        else if (!strcmp(a, "view")) {
            /* as VIEW in the menu: WHOLE TABLE / FULL WIDTH (not saved) */
            app.ui.full_width = !app.ui.full_width;
            app.ui.wcam = -1;
            if (app.pb) pb_set_full_width(app.pb, app.ui.full_width);
            printf("view: %s\n", app.ui.full_width ? "FULL WIDTH" : "WHOLE TABLE");
        }
        else if (!strncmp(a, "go:", 3)) {
            /* go:MAX:SEQ: into a table: the keys of SEQ (s START, a A, b B, u d l r) in turn, one every 50 frames,
             * until the game is played (or MAX frames) */
            char sq[32] = "s";
            sscanf(a + 3, "%d:%31s", &n, sq);
            int k = 0, i = 0;
            for (; k < n && !app.ui.field; k += 50, i++) {
                char ch = sq[i % strlen(sq)];
                uint8_t b = ch == 's' ? GBC_START : ch == 'a' ? GBC_A : ch == 'b' ? GBC_B : ch == 'u' ? GBC_UP : ch == 'd' ? GBC_DOWN :
                            ch == 'l' ? GBC_LEFT : ch == 'r' ? GBC_RIGHT : 0;
                pad |= b;
                for (int j = 0; j < 6; j++) frame();
                pad &= (uint8_t)~b;
                for (int j = 0; j < 44 && !app.ui.field; j++) frame();
            }
            printf("go: %s after %d frames\n", app.ui.field ? "playing" : "not playing", k);
        }
        else if (!strncmp(a, "flick:", 6)) {
            /* flick:N:SEED:NAME: the bot plays N frames; a pixel blinks at a frame when it has the colour of two frames
             * before, the frame between a different one. Counted on the game's picture (raw) and as shown (its 30 Hz
             * flicker mixed): the averages, the worst frame shown, heat maps NAME_raw.png NAME_shown.png, NAME_worst.png */
            char nm[64] = "flick";
            if (sscanf(a + 6, "%d:%d:%63s", &n, &seed, nm) < 2) { fprintf(stderr, "flick:N:SEED:NAME\n"); continue; }
            srand((unsigned)seed);
            enum { FW = 320, FH = 1100 };
            static uint32_t r1[FW * FH], r2[FW * FH], s1[FW * FH], s2[FW * FH], r3[FW * FH], s3[FW * FH];
            static uint16_t hr[FW * FH], hs[FW * FH];
            memset(hr, 0, sizeof hr); memset(hs, 0, sizeof hs);
            int pw = -1, ph = -1, have = 0, worst_f = -1;
            long tr = 0, ts = 0, worst = 0, counted = 0, cam_rev = 0;
            for (int k = 0; k < n; k++) {
                if (k % 6 == 0) {
                    app_touch(&app, UI_CANCEL, 0, 0, 0);
                    if (rand() % 100 < 45) flip_touch(1, ND_LFLIP);
                    if (rand() % 100 < 45) flip_touch(2, ND_RFLIP);
                }
                frame();
                if (!app.pb) continue;
                int w, h, st;
                const uint32_t *px = pb_frame(app.pb, &w, &h, &st);
                const uint32_t *sh = app.scr.shown;
                int vst = w;
                if (app.ui.full_width && app.scr.view_px && app.ui.wcam >= 0) {   /* FULL WIDTH: what is shown is the view */
                    w = app.scr.view_w; h = app.scr.view_h; sh = app.scr.view_px; vst = app.scr.view_stride;
                    px = sh; st = vst;
                    static int c1 = -9, c2 = -9;
                    int c = app.ui.wcam_row;
                    if (c == c2 && c != c1) cam_rev++;
                    c2 = c1; c1 = c;
                }
                if (!px || w > FW || h > FH) continue;
                if (w != pw || h != ph) { pw = w; ph = h; have = 0; memset(hr, 0, sizeof hr); memset(hs, 0, sizeof hs); tr = ts = 0; counted = 0; worst = 0; }
                long br = 0, bs = 0;
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        size_t i = (size_t)y * w + x;
                        uint32_t c = px[(size_t)y * st + x], cs = sh ? sh[(size_t)y * vst + x] : c;
                        if (have >= 3) {                          /* A B A B: it keeps alternating */
                            if (r2[i] == c && r3[i] == r1[i] && r1[i] != c) { br++; if (hr[i] < 65535) hr[i]++; }
                            if (s2[i] == cs && s3[i] == s1[i] && s1[i] != cs) { bs++; if (hs[i] < 65535) hs[i]++; }
                        }
                        r3[i] = r2[i]; r2[i] = r1[i]; r1[i] = c; s3[i] = s2[i]; s2[i] = s1[i]; s1[i] = cs;
                    }
                {
                    static int sf0 = -2, sf1 = -2;
                    if (sf0 == -2) { const char *e = getenv("FLICK_SAVE"); if (!e || sscanf(e, "%d:%d", &sf0, &sf1) != 2) sf0 = sf1 = -1; }
                    if (k >= sf0 && k <= sf1) {
                        char q[600];
                        snprintf(q, sizeof q, "%s%s_f%d.png", prefix, nm, k);
                        png_write_rgb(q, sh ? sh : px, w, h, sh ? vst : st, 2);
                        printf("frame %d: %dx%d wcam %.2f focus %d field %d\n", k, w, h, app.ui.wcam, app.ui.focus_y, app.ui.field);
                    }
                }
                if (have < 3) { have++; continue; }
                tr += br; ts += bs; counted++;
                if (bs > worst) { worst = bs; worst_f = k; char q[96]; snprintf(q, sizeof q, "%s_worst", nm); shot(q); }
            }
            app_touch(&app, UI_CANCEL, 0, 0, 0);
            printf("flick %s: %ld frames of %dx%d (play %d): blinking pixels a frame, raw %.1f, shown %.1f; worst shown %ld at frame %d; camera back and forth %ld times\n",
                   nm, counted, pw, ph, app.ui.field, counted ? (double)tr / counted : 0, counted ? (double)ts / counted : 0, worst, worst_f, cam_rev);
            for (int m = 0; m < 2 && pw > 0; m++) {
                const uint16_t *hh = m ? hs : hr;
                uint32_t *img = (uint32_t *)malloc((size_t)pw * ph * 4);
                const uint32_t *base = m ? s1 : r1;
                for (int i = 0; i < pw * ph; i++) {
                    int v = counted ? hh[i] * 255 * 4 / (int)(counted + 1) : 0;
                    if (v > 255) v = 255;
                    uint32_t g = base[i], gr = (((g >> 16) & 255) + ((g >> 8) & 255) + (g & 255)) / 9;
                    img[i] = v ? ((uint32_t)v << 16) | ((uint32_t)(v / 3) << 8) : (gr << 16) | (gr << 8) | gr;
                }
                char q[600];
                snprintf(q, sizeof q, "%s%s_%s.png", prefix, nm, m ? "shown" : "raw");
                png_write_rgb(q, img, pw, ph, pw, 1);
                free(img);
            }
        }
        else if (sscanf(a, "bot:%d:%d", &n, &seed) == 2) {
            srand((unsigned)seed);
            for (int k = 0; k < n; k++) {
                if (k % 6 == 0) {
                    app_touch(&app, UI_CANCEL, 0, 0, 0);
                    if (rand() % 100 < 45) flip_touch(1, ND_LFLIP);
                    if (rand() % 100 < 45) flip_touch(2, ND_RFLIP);
                }
                frame();
            }
            app_touch(&app, UI_CANCEL, 0, 0, 0);
        } else fprintf(stderr, "unknown command %s\n", a);
    }
    printf("frames=%ld game=%d menu=%d screen=%d quit=%d loudest=%d\n", frames, app_has_game(&app), app.ui.menu_open,
           app.pb ? pb_screen(app.pb) : -1, app.quit, loudest);
    app_free(&app);
    return 0;
}
