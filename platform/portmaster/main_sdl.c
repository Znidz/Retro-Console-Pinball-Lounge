/*
 * main_sdl.c - the version for handhelds with buttons and a wide screen (PortMaster), with SDL2.
 *
 *   pinball-lounge [-data DIR] [-roms DIR]... [-look DIR]... [-size WxH] [-script FILE]
 *
 * The app is the phone's (platform/mobile/app.c: the ROMs, the saves, the settings), without its picture: no phone around the
 * game, no controls on the screen. Two views, each game remembers its own (the user's design):
 *   WHOLE TABLE   all of it, or what the screen has room for, following the ball (WIDE VIEW); the first one of the small tables
 *   CLOSE-UP      as wide as the screen, following the ball; the first one of the big ones
 * always with a whole number of the screen's pixels for each of the game's, 1, 2, 3 (the user's rule: never a size between);
 * and the picture can be turned a quarter, for a device held upright. Nothing here knows the size of the screen: 640 x 480 is
 * only the most usual one.
 *
 * -roms: a folder of games, every file tried; -look: one of a whole console's games, only those with a name we know.
 * -size, -script: tests on a PC (see script_run).
 */
#define _GNU_SOURCE
#include "sdl_dyn.h"
#include "crt_gl.h"
#include "qr.h"
#include "../mobile/shell.h"
#include "../mobile/app.h"
#include "../mobile/version.h"
#include "../../src/front/pacing.h"
#include "../../src/front/font5x7.h"
#include <dirent.h>
#include <math.h>
#include <pthread.h>
#include <semaphore.h>
#include <signal.h>
#include <stdlib.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define AUDIO_RATE   48000
#define AUDIO_TARGET 2048

static MobileApp app;
static SDL_Window *win;
static SDL_Renderer *ren;
static int out_w, out_h;                /* the screen */
static int scr_w, scr_h;                /* the picture made for it: turned, its sides change places */
static volatile sig_atomic_t stop;

/* turn: 0, 1 (its top to the right), 2 (to the left). sides: 0 black, 1 filled, 2 a console, for the Game Boy's games. tv, stretch: WIDTH, a bit for each game (APP_GAME_*). soft: LOW PASS FILTER (4.9), 0 off, 1, 2 */
static struct { int turn, sides, swap_ab, fps, soft; unsigned tv, stretch; } set = { .sides = 1, .fps = 1 };

/* A clock in seconds */
static double now_s(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + t.tv_nsec / 1e9;
}

static void on_signal(int s) { (void)s; stop = 1; }

/* ------------------------------------------------------------------ settings of this version */

static void port_path(char *out, size_t n) { snprintf(out, n, "%s/handheld.txt", app.dir); }

/* This version's own settings; the rest are in app.c's */
static void port_load(void)
{
    char p[600], k[32];
    int v;
    port_path(p, sizeof p);
    FILE *f = fopen(p, "r");
    if (!f) return;
    while (fscanf(f, "%31s %d", k, &v) == 2) {
        if (!strcmp(k, "turn") && v >= 0 && v < 3) set.turn = v;
        if (!strcmp(k, "sides") && v >= 0 && v < 3) set.sides = v;
        if (!strcmp(k, "swap_ab")) set.swap_ab = v != 0;
        if (!strcmp(k, "fps")) set.fps = v != 0;
        if (!strcmp(k, "soft") && v >= 0 && v < 3) set.soft = v;
        if (!strcmp(k, "tv")) set.tv = (unsigned)v;
        if (!strcmp(k, "stretch")) set.stretch = (unsigned)v;
    }
    fclose(f);
}

/* The same, written */
static void port_save(void)
{
    char p[600];
    port_path(p, sizeof p);
    FILE *f = fopen(p, "w");
    if (!f) return;
    fprintf(f, "turn %d\nsides %d\nswap_ab %d\nfps %d\nsoft %d\ntv %d\nstretch %d\n", set.turn, set.sides, set.swap_ab, set.fps, set.soft, (int)set.tv, (int)set.stretch);
    fclose(f);
}

/* ------------------------------------------------------------------ the writer thread, the sound */

static sem_t io_sem;
static atomic_bool io_quit;
static void io_wake(void) { sem_post(&io_sem); }
/* The writer thread: files are never written on the game's */
static void *io_main(void *u)
{
    (void)u;
    while (!atomic_load(&io_quit)) { sem_wait(&io_sem); app_io_run(&app); }
    return NULL;
}

static SDL_AudioDeviceID card;
static _Atomic uint64_t pulled;
static atomic_long gaps;
static atomic_bool playing;
static SoundPacer sound;
static Pacer pacer;

/* LOW PASS FILTER (4.9, the user's wish): the highs softened, 6 dB an octave. It is the Mega Drive core's own (src/md/gpgx/system.c, off there: only that
 * console would have it), on the sound of every game: LIGHT is its usual 60%, from about 4 kHz on, STRONG 80%, from about 1.7 kHz. What is under that
 * keeps its loudness, and nothing can be louder than it was. On the sound card's thread */
static atomic_int lpf;
static void low_pass(int16_t *s, int n)
{
    static const int KEEP[3] = { 0, 19661, 26214 };                 /* of 32768: what stays of the sample before */
    static int32_t y[2];                                            /* with 12 bits more, so that a quiet sound does not stick */
    const int keep = KEEP[atomic_load_explicit(&lpf, memory_order_relaxed)];
    if (!keep) { if (n > 0) for (int c = 0; c < 2; c++) y[c] = s[(n - 1) * 2 + c] * 4096; return; }     /* (turned on later: from where the sound is) */
    for (int i = 0; i < n * 2; i++) {
        int32_t x = s[i] * 4096;
        y[i & 1] = (int32_t)(x + ((int64_t)y[i & 1] - x) * keep / 32768);
        s[i] = (int16_t)((y[i & 1] + 2048) >> 12);
    }
}

/* SDL asks for sound */
static void audio_cb(void *u, Uint8 *out, int bytes)
{
    (void)u;
    int n = bytes / 4;
    if (app_audio_pull(&app, (int16_t *)out, n) < n && atomic_load(&playing)) atomic_fetch_add(&gaps, 1);
    low_pass((int16_t *)out, n);
    atomic_fetch_add(&pulled, (uint64_t)n);
}

/* The sound card, at 48000 Hz whatever it has */
static void audio_open(void)
{
    SDL_AudioSpec want, have;
    memset(&want, 0, sizeof want);
    want.freq = AUDIO_RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = audio_cb;
    card = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);           /* (converted by SDL if the card wants another) */
    if (!card) { printf("sound: none (%s)\n", SDL_GetError()); return; }
    printf("sound: %d Hz, %d frames at once\n", have.freq, have.samples);
    sound_reset(&sound, AUDIO_RATE, AUDIO_TARGET);
    sound_restart(&sound, now_s());
    SDL_PauseAudioDevice(card, 0);
}

/* The game's sound kept in step with the card's clock (pacing.h) */
static int audio_pace(double t, int left)
{
    if (!card) return SOUND_KEEP;
    double rate, pad;
    uint32_t queued = app_audio_queued(&app);
    int act = sound_pace(&sound, &pacer, t, (double)atomic_load(&pulled), queued, left, &rate, &pad);
    if (act == SOUND_PAD) app_audio_pad(&app, queued + (uint32_t)pad);
    else if (act == SOUND_FLUSH) atomic_store(&app.ring_flush, true);
    else if (act == SOUND_TRIM) app_audio_drop(&app, (uint32_t)pad);
    app_set_audio_rate(&app, rate);
    return act;
}

/* ------------------------------------------------------------------ the games' files */

/* A file of a size a ROM can have */
static uint8_t *read_file(const char *path, size_t *n)
{
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 64 || st.st_size > (8 << 20)) return NULL;
    FILE *f = fopen(path, "rb");
    uint8_t *d = f ? malloc((size_t)st.st_size) : NULL;
    if (d && fread(d, 1, (size_t)st.st_size, f) != (size_t)st.st_size) { free(d); d = NULL; }
    if (f) fclose(f);
    *n = (size_t)st.st_size;
    return d;
}

/* Worth opening, by its name's end */
static bool known_ext(const char *name)
{
    static const char *const EXT[] = { ".gb", ".gbc", ".gba", ".sgb", ".md", ".gen", ".bin", ".smd", ".sfc", ".smc", ".zip", ".ips", ".bps" };
    const char *e = strrchr(name, '.');
    for (size_t i = 0; e && i < sizeof EXT / sizeof *EXT; i++) if (!strcasecmp(e, EXT[i])) return true;
    return false;
}

/* In a folder that has other games too: one of the pinball ones, by its name */
static bool known_name(const char *name)
{
    static const char *const WORD[] = { "pinball", "gator", "devil", "psycho", "frenzy" };
    for (size_t i = 0; i < sizeof WORD / sizeof *WORD; i++) if (strcasestr(name, WORD[i])) return true;
    return false;
}

/* the ROMs first, the patches after them (a patch needs its ROM) */
static void scan(const char *dir, bool all)
{
    for (int pass = 0; pass < 2; pass++) {
        DIR *d = opendir(dir);
        if (!d) return;
        struct dirent *e;
        while ((e = readdir(d))) {
            const char *x = strrchr(e->d_name, '.');
            bool patch = x && (!strcasecmp(x, ".ips") || !strcasecmp(x, ".bps"));
            if (e->d_name[0] == '.' || patch != (pass == 1) || !known_ext(e->d_name) || (!all && !known_name(e->d_name))) continue;
            char p[1024];
            snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
            size_t n;
            uint8_t *data = read_file(p, &n);
            if (!data) continue;
            if (!app_has_rom(&app, data, n)) {
                bool ok = app_import_rom_named(&app, data, n, e->d_name);
                if (all || ok) printf("%s: %s\n", e->d_name, ok ? "added" : "not one of the games");
            }
            free(data);
        }
        closedir(d);
    }
}

/* ------------------------------------------------------------------ text and boxes: a small picture over the game's */

static uint32_t *ov;                    /* 0xAARRGGBB */
static int ov_w, ov_h, ov_k;            /* its size; how many pixels of the screen one of its is */
static bool ov_used;                    /* something is on it */
static SDL_Texture *ov_tex;

#define INK   0xFFF4F1E8u
#define DIM   0xFF9A98A6u
#define GOLD  0xFFFFC24Au
#define PANEL 0xE0141420u

/* A rectangle of the overlay (menu, messages) */
static void box(int x, int y, int w, int h, uint32_t c)
{
    ov_used = true;
    for (int j = y < 0 ? 0 : y; j < y + h && j < ov_h; j++) for (int i = x < 0 ? 0 : x; i < x + w && i < ov_w; i++) ov[j * ov_w + i] = c;
}

static int text_w(const char *s) { return utf8_len(s) * FONT_CELL_W - 1; }

/* A text of the overlay */
static void text(int x, int y, const char *s, uint32_t c)
{
    ov_used = true;
    while (*s) {
        const FontGlyph *g = font_glyph(utf8_next(&s));
        for (int r = 0; r < FONT_ROWS; r++)
            for (int b = 0; b < FONT_W; b++)
                if (g->rows[r] >> (FONT_W - 1 - b) & 1) {
                    int px = x + b, py = y + r;
                    if (px >= 0 && px < ov_w && py >= 0 && py < ov_h) ov[py * ov_w + px] = c;
                }
        x += FONT_CELL_W;
    }
}

/* ------------------------------------------------------------------ the picture */

static SDL_Texture *tex[3], *glow, *page, *wide;               /* the game's, by turns; the light beside it; the screen, to turn */
static int tex_w, tex_h, tex_at;
static bool shell_lost, lost;          /* lost: the graphics chip has forgotten its pictures */

/* A picture for SDL; NULL: the graphics chip has no room for it */
static SDL_Texture *texture_of(uint32_t format, int w, int h, int access, bool smooth)
{
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, smooth ? "1" : "0");
    SDL_Texture *t = SDL_CreateTexture(ren, format, access, w, h);
    if (!t) printf("no picture of %d x %d: %s\n", w, h, SDL_GetError());
    return t;
}

static SDL_Texture *texture(int w, int h, int access, bool smooth) { return texture_of(SDL_PIXELFORMAT_ARGB8888, w, h, access, smooth); }

static void drop(SDL_Texture **t) { if (*t) SDL_DestroyTexture(*t); *t = NULL; }

/* the screen's size, or how it is turned, has changed */
static void screen_size(void)
{
    SDL_GetRendererOutputSize(ren, &out_w, &out_h);
    scr_w = set.turn ? out_h : out_w;
    scr_h = set.turn ? out_w : out_h;
    int least = scr_w < scr_h ? scr_w : scr_h;
    ov_k = (least + 80) / 200;
    if (ov_k < 1) ov_k = 1;
    ov_w = scr_w / ov_k;
    ov_h = scr_h / ov_k;
    free(ov);
    ov = calloc((size_t)ov_w * ov_h, 4);
    drop(&ov_tex);
    ov_tex = texture(ov_w, ov_h, SDL_TEXTUREACCESS_STREAMING, false);
    if (ov_tex) SDL_SetTextureBlendMode(ov_tex, SDL_BLENDMODE_BLEND);
    drop(&page);
    if (set.turn) page = texture_of(SDL_PIXELFORMAT_ABGR8888, scr_w, scr_h, SDL_TEXTUREACCESS_TARGET, false);     /* red first, as OpenGL writes it (crt_gl.h) */
    app_layout(&app, scr_w, scr_h);
    app.ui.wcam = -1;
}

/* CLOSE-UP: how many pixels of the screen one of the game's is: whole, as wide as it goes with enough of the table in sight */
static int close_zoom(int w)
{
    int rows = w >= 240 ? 200 : 140, z = scr_w / w;
    while (z > 1 && scr_h / z < rows) z--;
    return z < 1 ? 1 : z;
}

/* WHOLE TABLE: the same for all of it. A table higher than the screen even at one for one is not made smaller (its pixels would be lost):
 * as much as goes, following the ball */
static int table_w, table_h;                /* pb_layout_size: of all of it */
static int whole_zoom(void)
{
    if (table_w <= 0 || table_h <= 0) return 1;
    int zx = scr_w / table_w, zy = scr_h / table_h, z = zx < zy ? zx : zy;
    return z < 1 ? 1 : z;
}

static int table_zoom(void) { return app.ui.full_width ? close_zoom(table_w) : whole_zoom(); }

/* WIDTH: how much wider the picture is made, w of the game's pixels at zoom (its height stays a whole size: the user's rule).
 *   TV         as the console's pixels were on a television of its time: wider for the Super Nintendo, a little narrower for the Mega Drive
 *   STRETCHED  towards the screen's sides in CLOSE-UP; WHOLE TABLE has the same shape, not the screen's width: a table four times as wide
 * Never so much that the ball is not round any more (the user's rule). Every game draws it as wide as high, 9 to 16 pixels, so it is as oval as
 * the picture is wide: a seventh more at most, what the televisions themselves did to the Super Nintendo's */
#define OVAL_MOST (8.0f / 7)
/* How much wider than high the pixels are shown, for WIDTH: ORIGINAL, TV or STRETCHED. The ball stays round enough
 * (OVAL_MOST) */
static float widened(int w, int zoom, bool table)
{
    unsigned bit = app.game >= 0 && app.game < 32 ? 1u << app.game : 0;
    float most = (float)scr_w / (float)(w * zoom), r = 1;
    if (set.stretch & bit) r = table ? (float)scr_w / (float)(w * close_zoom(w)) : most;
    else if (set.tv & bit) r = pb_pixel_aspect(app.pb);
    if (r > OVAL_MOST) r = OVAL_MOST;
    if (r < 1 / OVAL_MOST) r = 1 / OVAL_MOST;
    if (r > most) r = most;
    return fabsf(r - 1) * (float)(w * zoom) < 2 ? 1 : r;
}

/* The next WIDTH; TV only where a television's pixels were not square */
static void next_width(int by)
{
    if (!app.pb || app.game < 0 || app.game >= 32) return;
    unsigned bit = 1u << app.game;
    int n = pb_pixel_aspect(app.pb) != 1 ? 3 : 2, at = set.stretch & bit ? n - 1 : set.tv & bit ? 1 : 0;
    at = (at + by + n) % n;
    set.tv &= ~bit;
    set.stretch &= ~bit;
    if (at == n - 1) set.stretch |= bit;
    else if (at) set.tv |= bit;
}

/* The view's name in the menu, with how many times the game's pixels are enlarged */
static const char *view_name(void)
{
    static char s[32];
    snprintf(s, sizeof s, "%s %dX", app.ui.full_width ? "CLOSE-UP" : table_h * whole_zoom() > scr_h ? "WIDE VIEW" : "WHOLE TABLE", table_zoom());
    return s;
}

static long tick;                       /* frames of the program */

/* the walls of a table (Kirby, 'Gator) as wide as the screen, of the whole of it: chosen in the part that CLOSE-UP shows, the bricks changed
 * as it moved. Made again only when the table's own edges change (its colours, a creature against a wall). The rows shown are cut from it */
#define WALLS_KEPT 4                    /* 4.3: a light that blinks at the edge makes two of them in turn */
#define WALLS_WAIT 10                   /* frames before they are made again for something that passes there, in the same light */
static uint32_t *walls;
static unsigned walls_made;             /* which they are: another number for each */
static bool walls_of(int cw, int gx)
{
    enum { EDGE = 32 };                     /* the columns that nd_render_game looks at */
    static struct { uint32_t *px; size_t room; int w, h, light; uint64_t sum; unsigned id; long used; } kept[WALLS_KEPT], *now;
    static long made_at;
    static unsigned ids;
    const NdScreen *s = &app.scr;
    int w = s->src_w, h = s->src_h;
    if (!s->src_px || w < 2 * EDGE || h > ND_MAX_H) return false;
    uint64_t sum = 14695981039346656037u;
    int bright = 0;
    for (int y = 0; y < h; y++) {
        const uint32_t *p = s->src_px + (size_t)y * s->src_stride;
        uint64_t a[4], b[4];
        for (int x = 0; x < EDGE; x += 8) {             /* two pixels a number, the sides together */
            memcpy(a, p + x, 32);
            memcpy(b, p + w - EDGE + x, 32);
            for (int k = 0; k < 4; k++) sum = (sum ^ a[k] ^ (b[k] << 7 | b[k] >> 57)) * 1099511628211u;
        }
        bright += (int)((p[0] >> 8 & 255) + (p[7] >> 8 & 255) + (p[w - 1] >> 8 & 255) + (p[w - 4] >> 8 & 255));
    }
    bright /= h;
    if (now && now->w == cw && now->h == h && (now->sum == sum || (tick - made_at < WALLS_WAIT && abs(bright - now->light) < 24))) return true;
    int at = 0;
    for (int i = 0; i < WALLS_KEPT; i++) {
        if (kept[i].px && kept[i].w == cw && kept[i].h == h && kept[i].sum == sum) {
            now = &kept[i];
            now->used = tick;
            walls = now->px;
            walls_made = now->id;
            return true;
        }
        if (kept[i].used < kept[at].used) at = i;
    }
    if (kept[at].room < (size_t)cw * h) {
        uint32_t *n = realloc(kept[at].px, (size_t)cw * h * 4);
        if (!n) return false;
        kept[at].px = n;
        kept[at].room = (size_t)cw * h;
    }
    now = &kept[at];
    now->w = cw;
    now->h = h;
    now->sum = sum;
    now->light = bright;
    now->used = made_at = tick;
    now->id = walls_made = ++ids;
    walls = now->px;
    NdLayout L;
    memset(&L, 0, sizeof L);
    L.cw = cw; L.ch = h; L.play_h = h;
    L.gx = gx; L.gw = w; L.gh = h;
    L.sides = ND_SIDES_WALLS;
    L.holes = true;
    int fade[2];
    nd_render_game(&L, app.pb, s->src_px, s->src_stride, walls, fade);
    return true;
}

/* what is wall, opaque; a hole, clear */
static void solid(uint32_t *o, const uint32_t *s, int n)
{
    for (int x = 0; x < n; x++) o[x] = s[x] & 0xFF000000u ? 0 : s[x] | 0xFF000000u;
}

/* what continues the picture up to the screen's edges, in its own pixels (the user's wish: the pattern goes on where there is one, else
 * the blur): a wall of bricks (Kirby, 'Gator), the grid, the floor, the boards off the tables (pb_backdrop_beside), one colour, a gradient
 * (design.c: as on a phone). Where nothing does, a hole: the light below is seen through it. NULL: nothing at all */
static uint32_t *around;
static int around_w, around_h, around_x, around_y;
static bool around_same;                /* as in the frame before: a table's walls stand still, unless it scrolls */
static bool around_whole;               /* 5.4: it is all over the screen: no light is seen beside the picture */
static bool continued(const uint32_t *px, int w, int h, int stride, float zx, int zoom, bool table)
{
    static size_t cap;
    static int key[6];
    static unsigned kept[5];                /* off the tables: the background it was made from, their sizes (0: another) */
    int cw = (int)ceilf((float)scr_w / zx - 0.01f), ch = (scr_h + zoom - 1) / zoom;
    bool all = table || (cw <= ND_MAX_W && ch <= ND_MAX_H);
    around_same = around_whole = false;
    if (table) kept[0] = 0;
    if (!table) key[0] = 0;
    if (!table && cw > ND_MAX_W) cw = ND_MAX_W;     /* (walls are repeated beyond) */
    if (!table && ch > ND_MAX_H) ch = ND_MAX_H;
    if ((cw - w) & 1) cw++;                 /* as much on either side: the picture stays in the middle */
    if ((ch - h) & 1) ch++;
    if (cw < w || ch < h || (cw <= w && ch <= h) || (!table && (cw > ND_MAX_W || ch > ND_MAX_H))) return false;
    if (table && !app.ui.walls_ok) return false;
    if (cap < (size_t)cw * ch) {
        uint32_t *n = realloc(around, (size_t)cw * ch * 4);
        if (!n) return false;
        around = n;
        cap = (size_t)cw * ch;
    }
    around_w = cw;
    around_h = ch;
    around_x = (cw - w) / 2;
    around_y = (ch - h) / 2;
    int bw, bh;
    const uint32_t *back = table ? NULL : pb_backdrop(app.pb, &bw, &bh);
    unsigned made = back ? pb_backdrop_made(app.pb) : 0;
    if (made && made == kept[0] && kept[1] == (unsigned)cw && kept[2] == (unsigned)ch && kept[3] == (unsigned)w && kept[4] == (unsigned)h) {        /* 5.4: only the picture's own edges, under it, may have changed */
        around_same = around_whole = true;
        for (int y = 0; y < h; y++) {
            uint32_t *o = around + (size_t)(around_y + y) * cw + around_x;
            const uint32_t *p = px + (size_t)y * stride;
            for (int k = 0; k < 4; k++) {
                int x = k < 2 ? k : w - 4 + k;
                uint32_t c = p[x] | 0xFF000000u;
                if (o[x] != c) { o[x] = c; around_same = false; }
            }
        }
        return true;
    }
    kept[0] = 0;
    if (table) {
        int side = around_x < (ND_MAX_W - w) / 2 ? around_x : (ND_MAX_W - w) / 2, ww = w + 2 * side, tiles = side / 8 * 8;
        if (tiles < 8 || !walls_of(ww, side)) return false;
        int y0, y1;
        bool l, r;
        pb_table_edges(app.pb, &y0, &y1, &l, &r);
        int bottom = app.scr.src_h - y1, mid = h - y0 - bottom, cam = app.ui.wcam >= 0 ? app.ui.wcam_row : 0;
        if (cam > y1 - y0 - mid) cam = y1 - y0 - mid;
        if (cam < 0) cam = 0;
        if (key[0] == cw && key[1] == ch && key[2] == cam && key[3] == (int)walls_made && key[4] == h && key[5] == y0) return around_same = true;
        bool sides = key[0] == cw && key[1] == ch && key[4] == h && key[5] == y0;        /* (4.3) under the picture nothing changes but its edges */
        key[0] = cw; key[1] = ch; key[2] = cam; key[3] = (int)walls_made; key[4] = h; key[5] = y0;
        for (int y = 0; y < ch; y++) {
            int v = y - around_y, from = v + cam;                       /* (full_width_view, screen.c) */
            /* over the table, under it, beside its score: the wall goes on, in its rows of 8, from those nearest */
            if (v < y0) from = y0 + (((v - y0) % 8) + 8) % 8 + 8 * ((y0 - 1 - v) / 8 % 4);
            else if (v >= y0 + mid) { int d = v - y0 - mid; from = y1 - 8 + d % 8 - 8 * (d / 8 % 4); }
            const uint32_t *line = walls + (size_t)from * ww;
            uint32_t *o = around + (size_t)y * cw;
            if (v >= 0 && v < h && side == around_x) {                  /* beside the picture, all of it made (4.3) */
                solid(o, line, side + 2);
                solid(o + side + w - 2, line + side + w - 2, side + 2);
                if (!sides) for (int x = side + 2; x < side + w - 2; x++) o[x] = 0xFF000000u;
                continue;
            }
            for (int x = 0; x < cw; x++) {
                int u = x - around_x;                                   /* from the picture's left */
                if (u >= 0 && u < w && v >= 0 && v < h) {               /* under the picture: its edges only, for a width between two sizes */
                    o[x] = u < 2 || u >= w - 2 ? line[side + u] : 0;    /* (a line was seen where they met) */
                    continue;
                }
                if (u < -side) u = -1 - (-1 - u) % tiles;               /* further than was made */
                else if (u >= w + side) u = w + (u - w) % tiles;
                else if (u >= 0 && u < w) u = -tiles + u % tiles;       /* over and under it: the left side's */
                o[x] = line[side + u];
            }
            solid(o, o, cw);
        }
        return true;
    } else if (!back || !pb_backdrop_beside(app.pb, around, cw, ch, around_x, around_y)) {
        if (back) {                         /* above and below it only */
            for (int y = 0; y < ch; y++) {
                uint32_t *o = around + (size_t)y * cw;
                for (int x = 0; x < cw; x++) o[x] = ND_HOLE;
                memcpy(o + around_x, back + (size_t)((((y - around_y) % bh) + bh) % bh) * bw, (size_t)(w < bw ? w : bw) * 4);
            }
        } else {
            NdLayout L;
            memset(&L, 0, sizeof L);
            L.cw = cw; L.ch = ch; L.play_h = ch;
            L.gx = around_x; L.gy = around_y; L.gw = w; L.gh = h;
            L.sides = ND_SIDES_BLUR;
            L.holes = true;
            int fade[2];
            nd_render_game(&L, app.pb, px, stride, around, fade);
            /* lines that go to the edge (Pokemon's high scores) go on. What stands at one of the edges (its arrow) is not a line: there, the other's */
            if (around_x > 0 && h <= ND_MAX_H && around[(size_t)(around_y + h / 2) * cw] == ND_HOLE) {
                enum { EDGE = 3 };
                static bool line[2][ND_MAX_H];
                int bad[2] = { 0, 0 };
                for (int side = 0; side < 2; side++)
                    for (int y = 0; y < h; y++) {
                        const uint32_t *p = px + (size_t)y * stride + (side ? w - EDGE : 0);
                        line[side][y] = p[0] == p[1] && p[0] == p[2];
                        bad[side] += !line[side][y];
                    }
                for (int y = 0; y < h && (!bad[0] || !bad[1]) && bad[0] + bad[1] < h / 6; y++)
                    for (int side = 0; side < 2; side++) {
                        uint32_t *o = around + (size_t)(around_y + y) * cw + (side ? around_x + w : 0);
                        uint32_t c = px[(size_t)y * stride + (line[side][y] == (side == 1) ? w - 1 : 0)] & 0xFFFFFFu;
                        for (int x = 0; x < (side ? cw - around_x - w : around_x); x++) o[x] = c;
                    }
            }
        }
    } else {
        around_whole = all;
        if (all && made) { kept[0] = made; kept[1] = (unsigned)cw; kept[2] = (unsigned)ch; kept[3] = (unsigned)w; kept[4] = (unsigned)h; }
    }
    for (int y = 0; y < h && !table; y++) {                             /* the same off the tables */
        uint32_t *o = around + (size_t)(around_y + y) * cw + around_x;
        const uint32_t *p = px + (size_t)y * stride;
        for (int k = 0; k < 2; k++) { o[k] = p[k] & 0xFFFFFFu; o[w - 1 - k] = p[w - 1 - k] & 0xFFFFFFu; }
    }
    for (int i = 0; i < cw * ch; i++) around[i] = around[i] & 0xFF000000u ? 0 : around[i] | 0xFF000000u;
    return true;
}

/* the screen's sides beside a picture narrower than it: its own light, soft and dim (a few points of it, the ones between worked out), following
 * it slowly: what flashes on the table does not flash there. 4.4 (the user's wish): in pixels as large as the picture's,
 * in a console's few colours (nd_coarse): spread by the graphics chip it was as fine as the screen. An eighth of its
 * rows are made in a frame, where the picture is not, and it is shown once they all are */
#define GLOW_W 16
#define GLOW_H 12
#define GLOW_PARTS 8
static void put_wide(SDL_Texture *t, int w, int h, int zoom, bool between, const SDL_Rect *at);
static uint32_t *glow_px;               /* its picture, its size and its place on the screen */
static int glow_w, glow_h;
static SDL_Rect glow_at;
static bool glow_new;
static bool glow_old;                   /* 5.4: it was not followed for a while: it starts from the picture as it is, not from what was there before */
/* The light the game's picture throws on what is beside it. `shaded`: the shaders draw it, not SDL (4.8: up to 4.7 both did, one over the other) */
static void light(const uint32_t *px, int w, int h, int stride, int zoom, float zx, const SDL_Rect *at, bool shaded)
{
    static float was[GLOW_H][GLOW_W][3];
    for (int y = 0; y < GLOW_H; y++)
        for (int x = 0; x < GLOW_W; x++) {
            uint32_t s[3] = { 0 };
            for (int j = 0; j < 6; j++)
                for (int i = 0; i < 6; i++) {
                    uint32_t c = px[(size_t)((y * 6 + j) * h / (GLOW_H * 6)) * stride + (x * 6 + i) * w / (GLOW_W * 6)];
                    s[0] += c >> 16 & 255; s[1] += c >> 8 & 255; s[2] += c & 255;
                }
            for (int k = 0; k < 3; k++) {
                float *o = &was[y][x][k];
                *o += ((float)s[k] / 36.0f * 0.42f - *o) * (glow_old ? 1 : 0.06f);
            }
        }
    /* its pixels: the picture's own, in line with them, so that a look of an old screen goes over both alike; where those are of one pixel of the
     * screen (WIDE VIEW), as large as the console's own screen would have them here */
    int cw, ch, z = zoom;
    if (zoom < 2) {
        pb_console_size(app.pb, &cw, &ch);
        z = scr_w / cw < scr_h / ch ? scr_w / cw : scr_h / ch;
        if (z < 1) z = 1;
        zx = (float)z;
    }
    static int gz, part;
    static SDL_Rect gat;
    static bool sent;                       /* SDL has it as it is */
    const int left = (int)ceilf((float)at->x / zx - 0.01f), up = at->y > 0 ? (at->y + z - 1) / z : 0;
    const int nw = left + (int)ceilf((float)(scr_w - at->x) / zx - 0.01f), nh = up + (scr_h - at->y + z - 1) / z;
    bool all = glow_old;
    glow_old = false;
    if (!glow || !glow_px || nw != glow_w || nh != glow_h || z != gz || memcmp(&gat, at, sizeof gat)) {
        if (nw != glow_w || nh != glow_h) drop(&glow);
        uint32_t *n = realloc(glow_px, (size_t)nw * nh * 4);
        if (!n) return;
        glow_px = n;
        glow_w = nw; glow_h = nh; gz = z; gat = *at;
        glow_at = (SDL_Rect){ at->x - (int)lroundf((float)left * zx), at->y - up * z, (int)lroundf((float)nw * zx), nh * z };
        part = 0;
        all = true;
        if (!glow) glow = texture(glow_w, glow_h, SDL_TEXTUREACCESS_STREAMING, false);
        if (!glow) return;
        SDL_SetTextureBlendMode(glow, SDL_BLENDMODE_NONE);
    }
    const int in0 = left, in1 = left + (int)((float)at->w / zx), top = up, end = up + at->h / z;
    for (int y = all ? 0 : glow_h * part / GLOW_PARTS; y < (all ? glow_h : glow_h * (part + 1) / GLOW_PARTS); y++) {
        float gy = ((float)y + 0.5f) * GLOW_H / (float)glow_h - 0.5f, line[GLOW_W][3];
        int y0 = gy < 0 ? 0 : (int)gy, y1 = y0 + 1 < GLOW_H ? y0 + 1 : GLOW_H - 1;
        float ty = gy < 0 ? 0 : gy - (float)y0;
        for (int x = 0; x < GLOW_W; x++) for (int k = 0; k < 3; k++) line[x][k] = was[y0][x][k] + (was[y1][x][k] - was[y0][x][k]) * ty;
        uint32_t *o = glow_px + (size_t)y * glow_w;
        for (int x = 0; x < glow_w; x++) {
            if (x == in0 && y >= top && y < end) {      /* the picture is over it */
                for (; x < in1 && x < glow_w; x++) o[x] = 0xFF000000u;
                if (x >= glow_w) break;
            }
            float gx = ((float)x + 0.5f) * GLOW_W / (float)glow_w - 0.5f, c[3];
            int x0 = gx < 0 ? 0 : (int)gx, x1 = x0 + 1 < GLOW_W ? x0 + 1 : GLOW_W - 1;
            float tx = gx < 0 ? 0 : gx - (float)x0;
            for (int k = 0; k < 3; k++) c[k] = line[x0][k] + (line[x1][k] - line[x0][k]) * tx;
            o[x] = 0xFF000000u | nd_coarse(c, x, y);
        }
    }
    if (!all) part = (part + 1) % GLOW_PARTS;
    glow_new = !part || all;
    if (glow_new) sent = false;
    if (shaded) return;
    if (!sent) SDL_UpdateTexture(glow, NULL, glow_px, glow_w * 4);
    sent = true;
    put_wide(glow, glow_w, glow_h, z, fabsf(zx - (float)z) > 0.001f, &glow_at);
}

/* a picture of w x h of the game's pixels in its place. Not a whole number of times as wide: made larger in whole pixels first, then brought to its
 * width: all the columns look the same, only their edges are softened a little. Its lines stay whole */
static void put_wide(SDL_Texture *t, int w, int h, int zoom, bool between, const SDL_Rect *at)
{
    static int was_w, was_h;
    int n = (at->w + w - 1) / w, W = w * n, H = h * zoom;
    if (between && n < 2) n = 2, W = w * n;
    if (between) {
        if (!wide || W > was_w || H > was_h) {
            drop(&wide);
            wide = texture(was_w = W > was_w ? W : was_w, was_h = H > was_h ? H : was_h, SDL_TEXTUREACCESS_TARGET, true);
        }
        if (wide && SDL_SetRenderTarget(ren, wide) == 0) {
            SDL_Rect all = { 0, 0, W, H };
            SDL_BlendMode blend = SDL_BLENDMODE_NONE;
            SDL_GetTextureBlendMode(t, &blend);
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_NONE);
            SDL_RenderCopy(ren, t, NULL, &all);
            SDL_SetTextureBlendMode(t, blend);
            SDL_SetRenderTarget(ren, set.turn ? page : NULL);
            SDL_SetTextureBlendMode(wide, blend);
            SDL_RenderCopy(ren, wide, &all, at);
            return;
        }
    }
    SDL_RenderCopy(ren, t, NULL, at);
}

/* ------------------------------------------------------------------ the look of an old screen (UI_FILTER_*, ui.h)
 *
 * The television's is the phone's shader (crt_gl.h). The Game Boy's, and a television's where there is no OpenGL, are what SDL's own drawing
 * can do, which is also quicker than the phone's nine fetches a pixel: the picture multiplied by a mask (what
 * each pixel of the screen lets through of the game's pixel it is in), and the light of the picture, softened, through another one added to
 * it (what the neighbours light, and what makes up for the light lost). Nothing at 1x: a dot, or a line and its gap, needs two pixels. */
static void look_at(int filter, float fx, float fy, int zoom, int X, float m[3], float light[3])
{
    if (filter == UI_FILTER_DOT) {
        float x = fx - 0.5f, y = fy - 0.5f, own = 1.07f * expf(-2.4f * sqrtf(x * x + y * y)), all = 0;
        if (zoom == 2) {                    /* four pixels, none in the middle: the first is the dot */
            x += 0.25f; y += 0.25f;
            own = 1.07f * expf(-2.4f * sqrtf(x * x + y * y));
        }
        for (int j = -1; j <= 1; j++)
            for (int i = -1; i <= 1; i++) if (i || j) all += expf(-2.4f * sqrtf((x - i) * (x - i) + (y - j) * (y - j)));
        for (int k = 0; k < 3; k++) { m[k] = own; light[k] = 0.65f * all; }
    } else if (filter == UI_FILTER_LCD) {
        for (int k = 0; k < 3; k++) {       /* (two pixels are not three colours: white went green) */
            m[k] = 1.4f * (0.75f + (zoom > 2 ? 0.25f * cosf(6.2831853f * (fx - (2 * k + 1) / 6.0f)) : 0)) * (fy > 1 - 1.01f / zoom ? 0.55f : 1);
            light[k] = 0;
        }
    } else if (ui_filter_lcd(filter)) {     /* the colours are those of the picture already (screen_colours) */
        float line = filter == UI_FILTER_DMG ? 0.93f : 0.8f, side = filter == UI_FILTER_DMG ? 0.93f : 0.96f;
        for (int k = 0; k < 3; k++) {
            m[k] = (fy > 1 - 1.01f / zoom ? line : 1) * (fx > 1 - 1.01f / zoom ? side : 1);
            light[k] = 0;
        }
    } else {
        float gap = fy - (1 - 0.5f / (zoom > 4 ? 4 : zoom)), deep = filter == UI_FILTER_SCAN ? 0.58f : 0.45f;
        float line = 1 - deep * expf(-gap * gap / (0.15f * 0.15f));         /* dark between two lines */
        for (int k = 0; k < 3; k++) {
            m[k] = line;
            light[k] = filter == UI_FILTER_SCAN ? 0.2f : 0.38f;
            if (filter != UI_FILTER_SCAN && X % 3 != k) m[k] *= 0.6f;
        }
    }
    for (int k = 0; k < 3; k++)
        if (m[k] > 1) { light[k] += m[k] - 1; m[k] = 1; }
}

/* a Game Boy's screen where there is no OpenGL: its colours, made here (a picture has few of them: those met are kept) */
static void screen_cell(const void *of, float x, float y, float c[3])
{
    uint32_t p = *(const uint32_t *)of;
    (void)x; (void)y;
    for (int k = 0; k < 3; k++) c[k] = (float)(p >> (16 - 8 * k) & 255) / 255;
}

/* The picture in the colours of a Game Boy's screen; only what changed is made again */
static const uint32_t *screen_colours(const uint32_t *px, int w, int h, int stride, int which)
{
    static uint32_t *out[2], was[1024], is[1024];
    static size_t room[2];
    static int made = -1;
    size_t need = (size_t)w * h;
    if (need > room[which]) {
        uint32_t *more = realloc(out[which], need * 4);
        if (!more) return NULL;
        out[which] = more;
        room[which] = need;
    }
    LcdLook L = lcd_look(app.ui.filter, 1, 1);
    if (made != app.ui.filter) { made = app.ui.filter; for (int i = 0; i < 1024; i++) was[i] = 1; }     /* (a colour no picture has: see its fourth byte) */
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t p = px[(size_t)y * stride + x], key = (p & 0xFFFFFF) | 0x01000000u, i = ((p & 0xFFFFFF) * 2654435761u) >> 22;
            if (was[i] != key) {
                uint32_t rgb = p & 0xFFFFFF, v = 0;
                float c[3];
                lcd_pixel(&L, screen_cell, &rgb, 0.5f, 0.5f, c);
                for (int k = 0; k < 3; k++) v = v << 8 | (uint32_t)(fminf(fmaxf(c[k], 0), 1) * 255 + 0.5f);
                was[i] = key;
                is[i] = v;
            }
            out[which][(size_t)y * w + x] = is[i] | (p & 0xFF000000u);
        }
    return out[which];
}

static bool look_ok(int zoom) { return app.ui.filter != UI_FILTER_NONE && zoom >= 2; }

static SDL_Texture *mask[2], *lit, *soft;   /* the two masks, as large as the screen; the light, as it is made; the picture, softened */
static int mask_key[6];

/* Another filter or another size: the masks are made again */
static void look_drop(void)
{
    drop(&mask[0]); drop(&mask[1]); drop(&lit); drop(&soft);
    mask_key[0] = 0;
}

/* The pattern of the screen (lines, dots), once for a size, for a device without shaders */
static bool look_made(int zoom, float zx, const SDL_Rect *at)
{
    int key[6] = { app.ui.filter, scr_w, scr_h, zoom, at->x * 4096 + ((at->y % zoom) + zoom) % zoom, (int)lroundf(zx * 1000) };
    if (mask[0] && mask[1] && !memcmp(key, mask_key, sizeof key)) return true;
    drop(&mask[0]); drop(&mask[1]);
    uint32_t *px[2] = { malloc((size_t)scr_w * scr_h * 4), malloc((size_t)scr_w * scr_h * 4) };
    int again = zoom;                       /* lines before the mask repeats */
    int top = ((at->y % zoom) + zoom) % zoom, parts = fabsf(zx - roundf(zx)) < 0.001f ? 1 : 4;
    for (int y = 0; px[0] && px[1] && y < scr_h; y++)
        for (int x = 0; x < scr_w; x++) {
            size_t o = (size_t)y * scr_w + x;
            if (y >= again) { px[0][o] = px[0][o - (size_t)again * scr_w]; px[1][o] = px[1][o - (size_t)again * scr_w]; continue; }
            float m[3] = { 0, 0, 0 }, l[3] = { 0, 0, 0 };
            for (int i = 0; i < parts; i++) {                               /* (a width between two sizes: the mean over the pixel) */
                float u = ((float)(x - at->x) + ((float)i + 0.5f) / (float)parts) / zx, a[3], b[3];
                look_at(app.ui.filter, u - floorf(u), ((float)((y - top + zoom) % zoom) + 0.5f) / (float)zoom, zoom, x, a, b);
                for (int k = 0; k < 3; k++) { m[k] += a[k] / (float)parts; l[k] += b[k] / (float)parts; }
            }
            px[0][o] = px[1][o] = 0xFF;
            for (int k = 0; k < 3; k++) {
                px[0][o] = px[0][o] << 8 | (uint32_t)(fminf(m[k], 1) * 255 + 0.5f);
                px[1][o] = px[1][o] << 8 | (uint32_t)(fminf(l[k], 1) * 255 + 0.5f);
            }
        }
    for (int i = 0; i < 2; i++) {
        if (px[0] && px[1]) mask[i] = texture(scr_w, scr_h, SDL_TEXTUREACCESS_STATIC, false);
        if (mask[i]) {
            SDL_UpdateTexture(mask[i], NULL, px[i], scr_w * 4);
            if (SDL_SetTextureBlendMode(mask[i], SDL_BLENDMODE_MOD) != 0) drop(&mask[i]);
        }
    }
    free(px[0]); free(px[1]);
    memcpy(mask_key, key, sizeof key);
    return mask[0] && mask[1];
}

/* over the picture just drawn, px; wall (or none) and its place: what is around it, that has the same look */
static void look(const uint32_t *px, int w, int h, int stride, int zoom, float zx, const SDL_Rect *at, SDL_Texture *wall, const SDL_Rect *walls_at, bool lights, bool alone)
{
    static int sw, sh;
    if (!look_ok(zoom) || !look_made(zoom, zx, at)) return;
    if (!lit) lit = texture(scr_w, scr_h, SDL_TEXTUREACCESS_TARGET, false);
    if (!soft || sw != w || sh != h) { drop(&soft); soft = texture_of(SDL_PIXELFORMAT_RGB888, sw = w, sh = h, SDL_TEXTUREACCESS_STREAMING, true); }     /* opaque: a light of weight 0 adds nothing */
    const SDL_Rect *part = alone ? at : NULL;               /* a console around it has no such look */
    SDL_RenderCopy(ren, mask[0], part, part);
    if (!lit || !soft) return;
    SDL_UpdateTexture(soft, NULL, px, stride * 4);
    SDL_SetTextureBlendMode(soft, SDL_BLENDMODE_NONE);
    if (SDL_SetRenderTarget(ren, lit) != 0) return;
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    if (lights && glow) SDL_RenderCopy(ren, glow, NULL, &glow_at);        /* 4.4: the blur too */
    if (wall) SDL_RenderCopy(ren, wall, NULL, walls_at);
    SDL_RenderCopy(ren, soft, NULL, at);
    SDL_RenderCopy(ren, mask[1], NULL, NULL);
    SDL_SetRenderTarget(ren, set.turn ? page : NULL);
    SDL_SetTextureBlendMode(lit, SDL_BLENDMODE_ADD);
    SDL_RenderCopy(ren, lit, part, part);
}

/* The game's picture on the screen: only in whole multiples of its pixels, then WIDTH, the light and the filter */
static void draw_game(void)
{
    const NdScreen *s = &app.scr;
    if (!app.pb || !s->view_px || s->view_w <= 0) return;
    int w = s->view_w, h = s->view_h, stride = s->view_stride, y0, y1;
    bool l, r;
    const uint32_t *px = s->view_px;
    bool table = pb_table_edges(app.pb, &y0, &y1, &l, &r);
    int fit = scr_w / w < scr_h / h ? scr_w / w : scr_h / h, zoom = table ? table_zoom() : fit;
    if (zoom > fit) zoom = fit;             /* (the view just changed: its picture is the next one) */
    if (zoom < 1) zoom = 1;
    float more = widened(w, zoom, table), zx = more * (float)zoom;
    SDL_Rect at = { 0, 0, (int)lroundf((float)w * zx), h * zoom };
    at.x = (scr_w - at.w) / 2;
    at.y = (scr_h - at.h) / 2;
    SDL_Texture *beside = NULL;
    SDL_Rect wall_at = { 0, 0, 0, 0 };
    bool walled = false, lit_up = false;
    /* 4.4 (the user's wish): the blur has the look of an old screen as the picture does; the shaders make its colours then */
    bool shaded = (ui_filter_crt(app.ui.filter) || ui_filter_lcd(app.ui.filter)) && zoom >= 2 && crt_gl_init(ren);
    bool console = set.sides == 2 && !app.ui.tv && at.w < scr_w - 1;
    if (console) {
        static SDL_Texture *shell;
        static int key[7];
        int now[7] = { scr_w, scr_h, at.x, at.y, at.w, at.h, app.ui.filter == UI_FILTER_DMG };
        if (!shell || shell_lost || memcmp(key, now, sizeof key)) {
            uint32_t *p = malloc((size_t)scr_w * scr_h * 4);
            if (!shell_lost) drop(&shell);
            shell_lost = false;
            shell = p ? texture(scr_w, scr_h, SDL_TEXTUREACCESS_STATIC, false) : NULL;
            if (p) shell_draw(p, scr_w, scr_h, at.x, at.y, at.w, at.h, (float)(scr_w < scr_h ? scr_w : scr_h) / 240.0f, now[6]);
            if (shell) { SDL_UpdateTexture(shell, NULL, p, scr_w * 4); SDL_SetTextureBlendMode(shell, SDL_BLENDMODE_NONE); }
            free(p);
            memcpy(key, now, sizeof key);
        }
        if (shell) SDL_RenderCopy(ren, shell, NULL, NULL);
    } else if (set.sides && (at.w < scr_w - 1 || at.h < scr_h - 1)) {
        walled = continued(px, w, h, stride, zx, zoom, table);
        if (!walled || (!table && !around_whole)) {             /* (a table's own walls go to the edges of the screen: no light is seen, 4.8; a stage's floor too, 5.4) */
            const uint32_t *tinted = ui_filter_lcd(app.ui.filter) && !shaded ? screen_colours(px, w, h, stride, 0) : NULL;
            light(tinted ? tinted : px, w, h, tinted ? w : stride, zoom, zx, &at, shaded);
            lit_up = glow != NULL;
        } else glow_old = true;
        wall_at = (SDL_Rect){ at.x - (int)lroundf((float)around_x * zx), at.y - around_y * zoom, (int)lroundf((float)around_w * zx), around_h * zoom };
    }
    if (ui_filter_crt(app.ui.filter) || ui_filter_lcd(app.ui.filter)) {
        static unsigned frame;
        CrtPart part[3], *first = part;
        int n = 0;
        if (lit_up && shaded) part[n++] = (CrtPart){ CG_LIGHT, glow_px, glow_w, glow_h, glow_w, !glow_new, false, (float)glow_at.x, (float)glow_at.y, zx, (float)zoom };
        CrtPart over[2] = { { CG_WALL, around, around_w, around_h, around_w, around_same, true, (float)wall_at.x, (float)wall_at.y, zx, (float)zoom },
                            { CG_GAME, px, w, h, stride, false, false, (float)at.x, (float)at.y, zx, (float)zoom } };
        if (walled) part[n++] = over[0];
        part[n++] = over[1];
        if (crt_gl_draw(ren, first, n, scr_w, scr_h, set.turn != 0, app.ui.filter, ++frame)) return;
    }
    if (ui_filter_lcd(app.ui.filter)) {     /* no OpenGL: see screen_colours */
        const uint32_t *t = screen_colours(px, w, h, stride, 0);
        if (t) { px = t; stride = w; }
    }
    if (walled) {
        static int wall_look;               /* the look it was made for */
        static SDL_Texture *wall;
        static int ww, wh;
        bool made = !wall || ww != around_w || wh != around_h || lost;
        if (made) {
            if (!lost) drop(&wall);
            lost = false;
            wall = texture(ww = around_w, wh = around_h, SDL_TEXTUREACCESS_STREAMING, false);
            if (wall) SDL_SetTextureBlendMode(wall, SDL_BLENDMODE_BLEND);
        }
        if (wall && (made || !around_same || wall_look != app.ui.filter)) {
            const uint32_t *t = ui_filter_lcd(app.ui.filter) ? screen_colours(around, around_w, around_h, around_w, 1) : NULL;
            SDL_UpdateTexture(wall, NULL, t ? t : around, around_w * 4);
            wall_look = app.ui.filter;
        }
        if (wall) put_wide(wall, around_w, around_h, zoom, more != 1, &wall_at);
        beside = wall;
    }
    if (tex_w != w || tex_h != h) {
        for (int i = 0; i < 3; i++) drop(&tex[i]);
        tex_w = w;
        tex_h = h;
    }
    tex_at = (tex_at + 1) % 3;              /* (4.8: not the one the graphics chip may still be reading: it would be waited for) */
    if (!tex[tex_at]) tex[tex_at] = texture(w, h, SDL_TEXTUREACCESS_STREAMING, false);
    SDL_Texture *now = tex[tex_at];
    if (!now) return;
    SDL_SetTextureBlendMode(now, SDL_BLENDMODE_NONE);           /* (the game's pixels have no alpha) */
    SDL_UpdateTexture(now, NULL, px, stride * 4);
    put_wide(now, w, h, zoom, more != 1, &at);
    look(px, w, h, stride, zoom, zx, &at, beside, &wall_at, lit_up, console);
}

/* ------------------------------------------------------------------ the buttons */

enum { K_UP = 1, K_DOWN = 2, K_LEFT = 4, K_RIGHT = 8, K_A = 16, K_B = 32, K_X = 64, K_Y = 128, K_L1 = 256, K_R1 = 512, K_L2 = 1024,
       K_R2 = 2048, K_START = 4096, K_SELECT = 8192, K_STICK = 16384, K_GUIDE = 32768 };

static SDL_GameController *pads[4];
static uint32_t keyboard, scripted;     /* K_*, of the tests on a PC */
static bool trace;                      /* tests: what the game gets, printed as it changes */
static float script_lx, script_ly, script_ry, key_lx, key_ly, key_ry;

/* What the ball hits, felt (4.5: pb_feel). The motors of the handheld or of a gamepad, where SDL knows of them: the heavy one for bumpers, the light one for walls and flippers. They take
 * their time to turn: nothing shorter than 30 ms. A new one ends the one before: not a long one for a wall */
static void feel(const PbFeel *f, double t)
{
    static double until;
    static int kind;
    if (!dyn_rumble || (t < until && f->kind < kind)) return;
    static const struct { float low, high; int ms; } AS[] = {
        [PB_FEEL_TAP] = { 0, 0.7f, 30 }, [PB_FEEL_FLIP] = { 0.15f, 0.8f, 35 }, [PB_FEEL_RATTLE] = { 0.2f, 0.6f, 0 }, [PB_FEEL_HIT] = { 0.5f, 0.7f, 50 },
        [PB_FEEL_BUMP] = { 0.9f, 0.8f, 65 }, [PB_FEEL_THUD] = { 1, 0.3f, 130 }, [PB_FEEL_LONG] = { 0.7f, 0.4f, 0 } };
    int ms = AS[f->kind].ms ? AS[f->kind].ms : f->frames * 1000 / 60;
    until = t + ms / 1000.0;
    kind = f->kind;
    for (int i = 0; i < 4; i++)
        if (pads[i]) dyn_rumble(pads[i], (Uint16)(AS[f->kind].low * (float)f->strength * 257), (Uint16)(AS[f->kind].high * (float)f->strength * 257), (Uint32)ms);
}

static struct {
    uint32_t held, hit;                 /* K_* held; gone down since the last look */
    uint32_t menus;                     /* pressed in a menu: not the game's until let go */
    float lx, ly, ry;                   /* the left stick; the right one, down: 1 */
    bool nudged;                        /* the left stick has not come back to its middle yet */
    uint8_t dirs;                       /* the nudge going on (ND_DIR_*), and its frames left */
    int left;
    int pull, tap;                      /* the plunger: frames pulled; frames left of a tap of its key */
    bool select_used;                   /* SELECT was held for another button */
} in;

/* A stick, -1 to 1 */
static float axis(int i, SDL_GameControllerAxis a)
{
    float v = SDL_GameControllerGetAxis(pads[i], a) / 32767.0f;
    return v < -1 ? -1 : v;
}

/* The buttons held on every gamepad, as ours */
static void pads_read(void)
{
    static const struct { SDL_GameControllerButton b; uint32_t k; } MAP[] = {
        { SDL_CONTROLLER_BUTTON_DPAD_UP, K_UP }, { SDL_CONTROLLER_BUTTON_DPAD_DOWN, K_DOWN }, { SDL_CONTROLLER_BUTTON_DPAD_LEFT, K_LEFT },
        { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, K_RIGHT }, { SDL_CONTROLLER_BUTTON_A, K_A }, { SDL_CONTROLLER_BUTTON_B, K_B },
        { SDL_CONTROLLER_BUTTON_X, K_X }, { SDL_CONTROLLER_BUTTON_Y, K_Y }, { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, K_L1 },
        { SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, K_R1 }, { SDL_CONTROLLER_BUTTON_START, K_START }, { SDL_CONTROLLER_BUTTON_BACK, K_SELECT },
        { SDL_CONTROLLER_BUTTON_LEFTSTICK, K_STICK }, { SDL_CONTROLLER_BUTTON_RIGHTSTICK, K_STICK }, { SDL_CONTROLLER_BUTTON_GUIDE, K_GUIDE } };
    uint32_t k = keyboard | scripted;
    float lx = key_lx + script_lx, ly = key_ly + script_ly, ry = key_ry + script_ry;
    for (int i = 0; i < 4; i++) {
        if (!pads[i]) continue;
        for (size_t j = 0; j < sizeof MAP / sizeof *MAP; j++) if (SDL_GameControllerGetButton(pads[i], MAP[j].b)) k |= MAP[j].k;
        if (axis(i, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 0.3f) k |= K_L2;
        if (axis(i, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 0.3f) k |= K_R2;
        float x = axis(i, SDL_CONTROLLER_AXIS_LEFTX), y = axis(i, SDL_CONTROLLER_AXIS_LEFTY), r = axis(i, SDL_CONTROLLER_AXIS_RIGHTY);
        if (fabsf(x) > fabsf(lx)) lx = x;
        if (fabsf(y) > fabsf(ly)) ly = y;
        if (r > ry) ry = r;
    }
    if (set.swap_ab) k = (k & ~(uint32_t)(K_A | K_B)) | (k & K_A ? K_B : 0) | (k & K_B ? K_A : 0);
    in.hit |= k & ~in.held;
    in.held = k;
    in.menus &= k;
    if (app.ui.menu_open || app.ui.picker) in.menus = k;
    in.lx = lx;
    in.ly = ly;
    in.ry = ry;
}

/* what the game gets for its next frame. The buttons are those of a gamepad on the phone: the directions, A, B, START as they are,
 * L1 L2 and the left arrow the left flipper, R1 R2 and A the right one, Y SELECT. On a table the sticks too: the left one
 * nudges the way it is pushed, one nudge a push (held, it would tilt the table); the right one pulled down is the plunger,
 * in the games that have one */
static uint8_t game_buttons(void)
{
    uint32_t k = in.held & ~in.menus;
    uint8_t b = 0;
    if (k & (K_L1 | K_L2 | K_LEFT)) b |= GBC_LEFT;
    if (k & (K_R1 | K_R2 | K_A)) b |= GBC_A;
    if (k & (K_B | K_X)) b |= GBC_B;
    if (k & K_UP) b |= GBC_UP;
    if (k & K_DOWN) b |= GBC_DOWN;
    if (k & K_RIGHT) b |= GBC_RIGHT;
    if (k & K_START && !(k & K_SELECT)) b |= GBC_START;
    if (k & K_Y) b |= GBC_SELECT;
    bool pull = false;
    if (app.ui.field) {
        float far = fabsf(in.lx) > fabsf(in.ly) ? fabsf(in.lx) : fabsf(in.ly);
        if (far < 0.35f) in.nudged = false;
        if (far > 0.6f && !in.nudged) {
            in.nudged = true;
            in.dirs = fabsf(in.lx) >= fabsf(in.ly) ? (in.lx < 0 ? ND_DIR_LEFT : ND_DIR_RIGHT) : in.ly < 0 ? ND_DIR_UP : 0;
            in.left = 8;
        }
        if (in.left > 0) { in.left--; b |= ui_tilt_buttons(&app.ui, in.dirs); }
        int kind = pb_plunger(app.pb);
        if (in.ry > 0.35f && kind != PB_PLUNGER_NONE) { in.pull++; pull = kind == PB_PLUNGER_SPRING; }
        else if (in.pull) {
            if (kind == PB_PLUNGER_TAP) in.tap = 6;             /* one strength, as the key goes down: as the stick is let go */
            in.pull = 0;
        }
        if (in.tap > 0) { in.tap--; pull = true; }
    } else {
        in.pull = in.tap = in.left = 0;
        in.nudged = true;
        if (in.lx < -0.5f) b |= GBC_LEFT;
        if (in.lx > 0.5f) b |= GBC_RIGHT;
        if (in.ly < -0.5f) b |= GBC_UP;
        if (in.ly > 0.5f) b |= GBC_DOWN;
    }
    pb_set_plunger(app.pb, pull);
    static int told = -1;
    if (trace && told != (b | pull << 8)) printf("%ld: the game gets %02X%s\n", tick, b, pull ? ", its plunger pulled" : "");
    told = b | pull << 8;
    return b;
}

/* ------------------------------------------------------------------ the menu, the list of games */

static const char *const GAMES[APP_GAMES] = { "Pokemon Pinball", "Pokemon Pinball Generations", "Super Robot Pinball", "Little Mermaid II",
    "Kirby's Pinball Land", "Revenge of the 'Gator", "Psycho Pinball", "Devil Crash MD", "Dragon's Revenge", "Crue Ball", "Battle Pinball",
    "Jaki Crush", "Pinball Dreams", "Pinball Fantasies", "Pokemon Ruby & Sapphire" };

enum { M_RESUME, M_VIEW, M_WIDTH, M_LOOK, M_SAVE, M_LOAD, M_GAME, M_TURN, M_SIDES, M_SWAP, M_SOFT, M_FPS, M_BOARD, M_NAME, M_RESTART, M_QUIT, M_N };
static int menu_at, list_at;
static bool sure;                       /* START AGAIN: chosen once, asked once more */
static enum { O_MENU, O_BOARD, O_NAME } over;   /* 5.0: what the menu shows: itself, the leaderboard's QR code, the letters of NAME */
static char name_now[11];               /* the name being chosen, 10 letters with their spaces, */
static int name_at;                     /* and the one that changes */

/* a direction held: again after a while, then quickly; -1, 0 or 1 */
static int step(double t)
{
    static double next;
    static int was;
    int d = in.held & K_UP || in.ly < -0.6f ? -1 : in.held & K_DOWN || in.ly > 0.6f ? 1 : 0;
    if (d == 0) { was = 0; return 0; }
    if (d == was && t < next) return 0;
    next = t + (d == was ? 0.11 : 0.38);
    was = d;
    return d;
}

static void act(int a) { app.ui.pending_action = a; app_update(&app, now_s()); }

/* The menu opened or closed */
static void open_menu(bool on)
{
    ui_open_menu(&app.ui, on);
    menu_at = 0;
    sure = false;
    over = O_MENU;
    if (on) app_suspend(&app);              /* a handheld is switched off from anywhere: the game is safe from here */
}

/* The picture turned, for a screen that is mounted on its side */
static void turn(int by)
{
    set.turn = (set.turn + by + 3) % 3;
    screen_size();
    port_save();
}

/* A row of the menu, with its value */
static void menu_row(int i, char *out, size_t n)
{
    static const char *const TURN[] = { "OFF", "RIGHT", "LEFT" };
    static const char *const NAME[M_N] = { "RESUME", NULL, NULL, NULL, "QUICK SAVE", "QUICK LOAD", "CHANGE GAME", NULL, NULL, NULL, NULL, NULL, "LEADERBOARD", NULL, NULL, "QUIT" };
    switch (i) {
    case M_VIEW: snprintf(out, n, "VIEW: %s", view_name()); break;
    case M_WIDTH: {
        const NdScreen *s = &app.scr;
        unsigned bit = app.game >= 0 && app.game < 32 ? 1u << app.game : 0;
        int y0, y1, more = 0;
        bool l, r;
        if (app.pb && s->view_w > 0 && s->view_h > 0) {
            bool table = pb_table_edges(app.pb, &y0, &y1, &l, &r);
            int zx = scr_w / s->view_w, zy = scr_h / s->view_h, z = table ? table_zoom() : zx < zy ? zx : zy;
            more = (int)lroundf((widened(s->view_w, z < 1 ? 1 : z, table) - 1) * 100);
        }
        const char *name = set.stretch & bit ? "STRETCHED" : set.tv & bit ? "TV" : "ORIGINAL";
        if (name[0] == 'O') snprintf(out, n, "WIDTH: %s", name);
        else snprintf(out, n, "WIDTH: %s %+d%%", name, more);
        break;
    }
    case M_LOOK: snprintf(out, n, "SCREEN: %s%s", ui_filter_name(app.ui.filter), !app.ui.filter || table_zoom() > 1 ? "" : app.ui.filter < UI_FILTER_SVIDEO ? " (NOT AT 1X)" : app.ui.filter < UI_FILTER_GBC ? " (NO LINES AT 1X)" : " (NO DOTS AT 1X)"); break;
    case M_TURN: snprintf(out, n, "TURN THE PICTURE: %s", TURN[set.turn]); break;
    case M_SIDES: snprintf(out, n, "SIDES: %s", !set.sides ? "BLACK" : set.sides == 2 && !app.ui.tv ? "CONSOLE" : "FILLED"); break;
    case M_SWAP: snprintf(out, n, "SWAP A AND B: %s", set.swap_ab ? "ON" : "OFF"); break;
    case M_SOFT: snprintf(out, n, "LOW PASS FILTER: %s", set.soft > 1 ? "STRONG" : set.soft ? "LIGHT" : "OFF"); break;
    case M_FPS: snprintf(out, n, "SPEED COUNTER: %s", set.fps ? "ON" : "OFF"); break;
    case M_BOARD: snprintf(out, n, "LEADERBOARD%s", app.game >= 0 && app.unsent[app.game] > 0 ? ": A SCORE TO SEND" : ""); break;
    case M_NAME: snprintf(out, n, "NAME: %s", app.ui.name[0] ? app.ui.name : "NOT SET"); break;
    case M_RESTART: snprintf(out, n, "%s", sure ? "START AGAIN: PRESS A ONCE MORE" : "START AGAIN"); break;
    default: snprintf(out, n, "%s", NAME[i]); break;
    }
}

/* NAME: up and down change a letter, left and right go to another, as in an arcade */
static void name_keys(int d)
{
    static const char ABC[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.!-";
    const int n = (int)sizeof ABC - 1;
    if (d) {
        const char *p = strchr(ABC, name_now[name_at]);
        name_now[name_at] = ABC[((p ? (int)(p - ABC) : 0) + d + n) % n];        /* (down: the next one) */
    }
    if (in.hit & K_LEFT) name_at = (name_at + 9) % 10;
    if (in.hit & K_RIGHT) name_at = (name_at + 1) % 10;
    if (in.hit & (K_A | K_START)) { app_set_name(&app, name_now); over = O_MENU; }
    if (in.hit & (K_B | K_SELECT | K_GUIDE)) over = O_MENU;
}

/* The menu's keys */
static void menu_keys(double t)
{
    int d = step(t);
    if (over == O_NAME) { name_keys(d); return; }
    if (over == O_BOARD) {
        if (in.hit & (K_A | K_START) && app.unsent[app.game] > 0) app_score_sent(&app, app.game);      /* then the code of the boards */
        else if (in.hit & (K_A | K_START | K_B | K_SELECT | K_GUIDE)) over = O_MENU;
        return;
    }
    if (d) { menu_at = (menu_at + d + M_N) % M_N; sure = false; }
    if (in.hit & (K_B | K_SELECT | K_GUIDE)) { open_menu(false); return; }
    int side = in.hit & K_LEFT ? -1 : in.hit & K_RIGHT ? 1 : 0;
    bool ok = in.hit & (K_A | K_START);
    if (!ok && !(side && (menu_at == M_VIEW || menu_at == M_WIDTH || menu_at == M_LOOK || (menu_at >= M_TURN && menu_at <= M_FPS)))) return;
    switch (menu_at) {
    case M_RESUME: open_menu(false); break;
    case M_VIEW: act(UI_ACT_TOGGLE_VIEW); break;
    case M_WIDTH: next_width(side ? side : 1); port_save(); break;
    case M_LOOK: act(UI_ACT_NEXT_FILTER); break;
    case M_SAVE: act(UI_ACT_QUICKSAVE); break;
    case M_LOAD: act(UI_ACT_QUICKLOAD); break;
    case M_GAME: act(UI_ACT_NEXT_GAME); break;
    case M_TURN: turn(side ? side : 1); break;
    case M_SIDES: set.sides = app.ui.tv ? !set.sides : (set.sides + (side < 0 ? 2 : 1)) % 3; port_save(); break;
    case M_SWAP: set.swap_ab = !set.swap_ab; in.held = ~0u; port_save(); break;
    case M_SOFT: set.soft = (set.soft + (side < 0 ? 2 : 1)) % 3; atomic_store(&lpf, set.soft); port_save(); break;
    case M_FPS: set.fps = !set.fps; port_save(); break;
    case M_BOARD: over = O_BOARD; break;
    case M_NAME: over = O_NAME; name_at = 0; snprintf(name_now, sizeof name_now, "%-10s", app.ui.name); break;
    case M_RESTART: if (sure) act(UI_ACT_RESET); sure = !sure; break;
    case M_QUIT: act(UI_ACT_QUIT); break;
    }
}

/* a panel with its title and n rows, the row `at` lit; its first row's place */
static void panel(const char *title, int n, int wide, int *x, int *y, int *gap)
{
    int rows = n * FONT_CELL_H + 22, room = ov_h - 8;
    *gap = FONT_CELL_H + (room - rows) / (n + 1);
    if (*gap > FONT_CELL_H + 5) *gap = FONT_CELL_H + 5;
    if (*gap * n + 26 > ov_h) *gap = (ov_h - 26) / n;           /* (5.0: 16 rows on a screen of 480 x 320) */
    int h = *gap * n + 24, w = wide + 28;
    if (w > ov_w) w = ov_w;
    int x0 = (ov_w - w) / 2, y0 = (ov_h - h) / 2;
    if (y0 < 0) y0 = 0;
    box(x0 - 1, y0 - 1, w + 2, h + 2, GOLD);
    box(x0, y0, w, h, 0xFF141420u);
    text((ov_w - text_w(title)) / 2, y0 + 6, title, GOLD);
    *x = x0 + 16;
    *y = y0 + 20;
}

/* a score with its commas */
static void score_text(char *out, size_t n, int64_t v)
{
    char d[24];
    int k = snprintf(d, sizeof d, "%lld", (long long)v);
    size_t o = 0;
    for (int i = 0; i < k && o + 2 < n; i++) { if (i && (k - i) % 3 == 0) out[o++] = ','; out[o++] = d[i]; }
    out[o] = 0;
}

/* LEADERBOARD: a handheld seldom has a network, a phone's camera has: a code that opens the page to send the score, or the boards */
static void draw_code(void)
{
    char url[256], s[64], v[32];
    const bool sends = app.unsent[app.game] > 0;
    static Qr q;
    static char made[256];
    app_score_url(&app, app.game, url, sizeof url);
    if (strcmp(url, made)) { if (!qr_make(&q, url)) return; snprintf(made, sizeof made, "%s", url); }
    const int all = QR_SIZE + 8, lines = 4 * (FONT_CELL_H + 2) + 10;        /* (four white squares around it: a camera needs them) */
    int z = (ov_h - lines - 6) / all, side;
    if (z * all > ov_w - 12) z = (ov_w - 12) / all;
    if (z < 1) z = 1;
    side = z * all;
    int w = side + 20 > 250 ? side + 20 : 250, h = side + lines;
    if (w > ov_w) w = ov_w;
    int x0 = (ov_w - w) / 2, y0 = (ov_h - h) / 2;
    box(x0 - 1, y0 - 1, w + 2, h + 2, GOLD);
    box(x0, y0, w, h, 0xFF141420u);
    score_text(v, sizeof v, app.unsent[app.game]);
    snprintf(s, sizeof s, sends ? "YOUR BEST: %s" : "LEADERBOARD", v);
    text((ov_w - text_w(s)) / 2, y0 + 5, s, GOLD);
    int qx = (ov_w - side) / 2, qy = y0 + 5 + FONT_CELL_H + 4;
    box(qx, qy, side, side, 0xFFFFFFFFu);
    for (int y = 0; y < QR_SIZE; y++) for (int x = 0; x < QR_SIZE; x++) if (q.dark[y][x]) box(qx + (x + 4) * z, qy + (y + 4) * z, z, z, 0xFF000000u);
    const char *a = sends ? "Scan it with a phone to send it" : "Scan it with a phone to see it", *b = sends ? "A: sent   B: later" : "B: back";
    text((ov_w - text_w(a)) / 2, qy + side + 5, a, INK);
    text((ov_w - text_w(b)) / 2, qy + side + 5 + FONT_CELL_H + 2, b, DIM);
}

/* NAME */
static void draw_name(void)
{
    int x, y, gap;
    panel("YOUR NAME", 5, 208, &x, &y, &gap);
    int cell = FONT_CELL_W * 2, x0 = (ov_w - cell * 10) / 2;
    for (int i = 0; i < 10; i++) {
        char c[2] = { name_now[i], 0 };
        text(x0 + i * cell + (cell - FONT_CELL_W) / 2, y + gap / 2, c, i == name_at ? GOLD : INK);
        box(x0 + i * cell + 1, y + gap / 2 + FONT_CELL_H + 1, cell - 2, 1, i == name_at ? GOLD : DIM);
    }
    static const char *const SAY[] = { "Up, down: letter  Left, right: next", "Everyone sees it: use a nickname", "A: done   B: cancel" };
    for (int i = 0; i < 3; i++) text((ov_w - text_w(SAY[i])) / 2, y + (i + 2) * gap, SAY[i], DIM);
}

/* The menu */
static void draw_menu(void)
{
    if (over == O_BOARD) { draw_code(); return; }
    if (over == O_NAME) { draw_name(); return; }
    int x, y, gap;
    panel(app.game >= 0 && app.game < APP_GAMES ? GAMES[app.game] : "", M_N, 186, &x, &y, &gap);
    for (int i = 0; i < M_N; i++) {
        char s[64];
        menu_row(i, s, sizeof s);
        if (i == menu_at) text(x - 10, y + i * gap, ">", GOLD);
        text(x, y + i * gap, s, i == menu_at ? INK : DIM);
    }
    const char *v = "V" LOUNGE_VERSION;                             /* on the last row, at its end */
    text((ov_w + 186 + 28) / 2 - 12 - text_w(v), y + (M_N - 1) * gap, v, DIM);
}

/* The games to choose from */
static int games_here(int *list)
{
    int n = 0;
    for (int g = 0; g < APP_GAMES; g++) if (app_shown(&app, g)) list[n++] = g;
    return n;
}

/* The list's keys */
static void pick_keys(double t)
{
    int list[APP_GAMES], n = games_here(list), d = step(t);
    if (in.hit & (K_GUIDE | K_SELECT) || (n == 0 && in.hit & (K_A | K_B | K_START))) { app.quit = true; return; }
    if (n == 0) return;
    if (list_at >= n) list_at = n - 1;
    list_at = (list_at + d + n) % n;
    if (in.hit & (K_A | K_START)) act(UI_ACT_PICK_GAME + list[list_at]);
}

/* The list of games, or how to add the first one */
static void draw_picker(void)
{
    int list[APP_GAMES], n = games_here(list), x, y, gap;
    if (n == 0) {
        static const char *const SAY[] = { "NO GAMES YET", "", "Copy your own ROMs into", "the folder", "ports/pinball-lounge/roms", "then start again.", "", "Any button: quit" };
        panel("RETRO CONSOLE PINBALL LOUNGE", 8, 180, &x, &y, &gap);
        for (int i = 0; i < 8; i++) text((ov_w - text_w(SAY[i])) / 2, y + i * gap, SAY[i], i == 0 || i == 4 ? INK : DIM);
        return;
    }
    panel("RETRO CONSOLE PINBALL LOUNGE", n + 1, 180, &x, &y, &gap);
    for (int i = 0; i < n; i++) {
        if (i == list_at) text(x - 10, y + i * gap, ">", GOLD);
        text(x, y + i * gap, GAMES[list[i]], i == list_at ? INK : DIM);
    }
    text(x, y + n * gap + 1, "A: play   SELECT: quit   V" LOUNGE_VERSION, DIM);
}

/* ------------------------------------------------------------------ what it takes, for the counter and for log.txt */

static struct { double t0, sum, max; int refreshes, frames; long gaps0; double fps, mean, worst; } stat_;

static double game10;                   /* of it, the game's own part (the rest: its picture put on the screen) */
/* The speed the system runs the processor and the graphics chip at now, in MHz: a handheld saving its battery is slow for a reason of its own (4.8) */
static const char *clocks(void)
{
    static const char *const AT[] = { "/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", "/sys/class/devfreq/ff400000.gpu/cur_freq" };
    static char out[64];
    long v[2] = { 0, 0 };
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(AT[i], "r");
        if (!f) continue;
        if (fscanf(f, "%ld", &v[i]) != 1) v[i] = 0;
        fclose(f);
    }
    snprintf(out, sizeof out, "processor %ld MHz, graphics %ld MHz", v[0] / 1000, v[1] / 1000000);
    return out;
}

static double wait10;                   /* the time SDL_RenderPresent took: the screen's own pace, or a graphics chip that is late (4.8) */
static void measure(double t, double work, int frames)
{
    static double told, sum10, max10;
    static long n10, f10;
    if (frames < 0) { stat_.t0 = 0; told = 0; return; }           /* a pause */
    if (stat_.t0 <= 0) { memset(&stat_, 0, sizeof stat_); stat_.t0 = t; }
    if (told <= 0) { told = t; sum10 = max10 = game10 = wait10 = 0; n10 = f10 = 0; }
    stat_.sum += work;
    if (work > stat_.max) stat_.max = work;
    stat_.refreshes++;
    stat_.frames += frames;
    double dt = t - stat_.t0;
    if (dt < 1) return;
    stat_.fps = stat_.frames / dt;
    stat_.mean = stat_.sum / stat_.refreshes * 1000;
    stat_.worst = stat_.max * 1000;
    sum10 += stat_.sum;
    if (stat_.max > max10) max10 = stat_.max;
    n10 += stat_.refreshes;
    f10 += stat_.frames;
    stat_.t0 = t;
    stat_.sum = stat_.max = 0;
    stat_.refreshes = stat_.frames = 0;
    if (t - told < 10) return;
    printf("%-28s %-11s %5.2f pictures a second, %5.2f frames of the game; work %5.2f ms (the game %5.2f), at most %5.2f; the screen %5.2f; %ld gaps in the sound; %s; %s\n",
           GAMES[app.game], app.ui.full_width ? "close-up" : "whole", n10 / (t - told), f10 / (t - told), sum10 / n10 * 1000, game10 / n10 * 1000,
           max10 * 1000, wait10 / n10 * 1000, atomic_load(&gaps), ui_filter_name(app.ui.filter), clocks());
    fflush(stdout);
    told = t;
    sum10 = max10 = game10 = wait10 = 0;
    n10 = f10 = 0;
}

/* What is over the game: the list, the menu, the plunger's gauge, messages, the speed */
static void draw_over(double t)
{
    static bool shown;
    if (shown) memset(ov, 0, (size_t)ov_w * ov_h * 4);
    ov_used = false;
    if (app.ui.picker || !app.pb) draw_picker();
    else if (app.ui.menu_open) draw_menu();
    else {
        if (in.pull && app.ui.field) {                              /* the plunger pulled: how far, in a second */
            int h = ov_h / 3, y = ov_h - h - 10, x = ov_w - 14, d = in.pull > 60 ? 60 : in.pull;
            if (pb_plunger(app.pb) == PB_PLUNGER_TAP) d = in.pull > 10 ? 60 : in.pull * 6;
            box(x - 1, y - 1, 8, h + 2, PANEL);
            box(x, y, 6, h * d / 60, d >= 60 ? 0xFFFF5A4Au : GOLD);
            box(x - 2, y + h * d / 60, 10, 3, INK);
        }
        if (set.fps && stat_.fps > 0) {
            char s[64];
            snprintf(s, sizeof s, "%.0f  %.1f/%.0f ms", stat_.fps, stat_.mean, stat_.worst);
            box(0, 0, text_w(s) + 5, FONT_CELL_H + 2, PANEL);
            text(2, 2, s, stat_.fps > 58.5 ? 0xFF8CE08Cu : 0xFFFF8A6Au);
        }
    }
    if (app.ui.toast[0] && t < app.ui.toast_until) {
        char s[160];
        snprintf(s, sizeof s, "%s", app.ui.toast);
        int most = (ov_w - 12) / FONT_CELL_W;
        while (utf8_len(s) > most && strrchr(s, ' ')) *strrchr(s, ' ') = 0;      /* a small screen: whole words */
        int w = text_w(s) + 12, x = (ov_w - w) / 2, y = ov_h - 24;
        box(x, y, w, 16, PANEL);
        text(x + 6, y + 4, s, INK);
    }
    shown = ov_used;
    if (!ov_used || !ov_tex) return;
    SDL_UpdateTexture(ov_tex, NULL, ov, ov_w * 4);
    SDL_Rect at = { 0, 0, ov_w * ov_k, ov_h * ov_k };
    SDL_RenderCopy(ren, ov_tex, NULL, &at);
}

/* ------------------------------------------------------------------ tests on a PC: a script, one order a line, by the game's frames */

/*   F down K     from the frame F of the program on: the button K held (K_*: up down left right a b x y l1 r1 l2 r2 start select stick)
 *   F up K       let go
 *   F lx V, F ly V, F ry V    a stick
 *   F shot FILE  the screen as it is, a PPM
 *   F game N     the game N (APP_GAME_*); F state FILE   a snapshot of it (pb_snapshot_load); F act N   a menu's action (UI_ACT_*)
 *   F turn N
 *   F width N    WIDTH, N further   F sides N   SIDES
 *   F step N     from here N frames of the game a picture, whatever the clock (0: the clock again): two runs do the same
 *   F mark       a call of bench_mark, for a tool that counts between two of them
 *   F quit */
static FILE *script;
static int steps;

__attribute__((noinline)) void bench_mark(void) { __asm__ volatile(""); }
static char shot[300];

/* tests: a file of commands takes the place of the player (NOTES.md) */
static void script_run(void)
{
    static long at = -1;
    static char cmd[16], arg[280];
    static const char *const NAME[] = { "up", "down", "left", "right", "a", "b", "x", "y", "l1", "r1", "l2", "r2", "start", "select", "stick" };
    while (script) {
        if (at < 0) {
            char line[320];
            if (!fgets(line, sizeof line, script)) { fclose(script); script = NULL; return; }
            arg[0] = 0;
            if (sscanf(line, "%ld %15s %279s", &at, cmd, arg) < 2) { at = -1; continue; }
        }
        if (tick < at) return;
        at = -1;
        for (int i = 0; i < 15; i++) if (!strcmp(arg, NAME[i])) {
            if (!strcmp(cmd, "down")) scripted |= 1u << i;
            if (!strcmp(cmd, "up")) scripted &= ~(1u << i);
        }
        if (!strcmp(cmd, "lx")) script_lx = (float)atof(arg);
        if (!strcmp(cmd, "ly")) script_ly = (float)atof(arg);
        if (!strcmp(cmd, "ry")) script_ry = (float)atof(arg);
        if (!strcmp(cmd, "shot")) snprintf(shot, sizeof shot, "%s", arg);
        if (!strcmp(cmd, "game")) act(UI_ACT_PICK_GAME + atoi(arg));
        if (!strcmp(cmd, "act")) act(atoi(arg));
        if (!strcmp(cmd, "turn")) turn(atoi(arg));
        if (!strcmp(cmd, "sides")) set.sides = atoi(arg);
        if (!strcmp(cmd, "width")) next_width(atoi(arg));
        if (!strcmp(cmd, "state") && app.pb) {
            size_t n = pb_snapshot_size(app.pb);
            FILE *f = fopen(arg, "rb");
            uint8_t *d = malloc(n);
            if (f && d && fread(d, 1, n, f) == n) printf("%s: %s\n", arg, pb_snapshot_load(app.pb, d, n) == 0 ? "loaded" : "not for this game");
            free(d);
            if (f) fclose(f);
        }
        if (!strcmp(cmd, "step")) steps = atoi(arg);
        if (!strcmp(cmd, "mark")) bench_mark();
        if (!strcmp(cmd, "trace")) trace = atoi(arg) != 0;
        if (!strcmp(cmd, "quit")) stop = 1;
    }
}

/* tests: the screen written in a file */
static void take_shot(void)
{
    if (!shot[0]) return;
    uint8_t *d = malloc((size_t)out_w * out_h * 3);
    if (d && SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_RGB24, d, out_w * 3) == 0) {
        FILE *f = fopen(shot, "wb");
        if (f) { fprintf(f, "P6 %d %d 255\n", out_w, out_h); fwrite(d, 3, (size_t)out_w * out_h, f); fclose(f); }
    }
    free(d);
    shot[0] = 0;
}

/* ------------------------------------------------------------------ */

/* The keyboard of a computer, to try this version there */
static void key(SDL_Keycode c, bool down)
{
    static const struct { SDL_Keycode c; uint32_t k; } MAP[] = { { SDLK_UP, K_UP }, { SDLK_DOWN, K_DOWN }, { SDLK_LEFT, K_LEFT }, { SDLK_RIGHT, K_RIGHT },
        { SDLK_x, K_A }, { SDLK_c, K_B }, { SDLK_s, K_X }, { SDLK_d, K_Y }, { SDLK_z, K_L1 }, { SDLK_m, K_R1 }, { SDLK_LSHIFT, K_L2 },
        { SDLK_RSHIFT, K_R2 }, { SDLK_RETURN, K_START }, { SDLK_ESCAPE, K_SELECT }, { SDLK_TAB, K_STICK } };
    for (size_t i = 0; i < sizeof MAP / sizeof *MAP; i++) if (MAP[i].c == c) keyboard = down ? keyboard | MAP[i].k : keyboard & ~MAP[i].k;
    float v = down ? 1.0f : 0.0f;
    if (c == SDLK_j) key_lx = -v;
    if (c == SDLK_l) key_lx = v;
    if (c == SDLK_i) key_ly = -v;
    if (c == SDLK_SPACE) key_ry = v;
}

/* What SDL has to say */
static void events(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT: stop = 1; break;
        case SDL_WINDOWEVENT: if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) screen_size(); break;
        case SDL_KEYDOWN: if (!e.key.repeat) key(e.key.keysym.sym, true); break;
        case SDL_KEYUP: key(e.key.keysym.sym, false); break;
        case SDL_CONTROLLERDEVICEADDED:
            for (int i = 0; i < 4; i++) if (!pads[i]) {
                pads[i] = SDL_GameControllerOpen(e.cdevice.which);
                if (pads[i]) printf("buttons: %s\n", SDL_GameControllerName(pads[i]));
                break;
            }
            break;
        case SDL_CONTROLLERDEVICEREMOVED:
            for (int i = 0; i < 4; i++) if (pads[i] && !SDL_GameControllerGetAttached(pads[i])) { SDL_GameControllerClose(pads[i]); pads[i] = NULL; }
            break;
        case SDL_RENDER_TARGETS_RESET: case SDL_RENDER_DEVICE_RESET:
            for (int i = 0; i < 3; i++) drop(&tex[i]);
            drop(&glow); drop(&wide); look_drop(); crt_gl_lost(); shell_lost = true;
            lost = true;
            screen_size();
            break;
        default: break;
        }
    }
}

/* The window, the whole screen on a handheld */
static bool video_open(int w, int h)
{
    SDL_DisplayMode m;
    Uint32 flags = 0;
    if (!w) {
        flags = SDL_WINDOW_FULLSCREEN_DESKTOP;
        w = 640;
        h = 480;
        if (SDL_GetCurrentDisplayMode(0, &m) == 0 && m.w > 0) { w = m.w; h = m.h; printf("screen: %d x %d, %d Hz\n", m.w, m.h, m.refresh_rate); }
    }
    win = SDL_CreateWindow("Retro Console Pinball Lounge", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags);
    if (!win) { fprintf(stderr, "no window: %s\n", SDL_GetError()); return false; }
    ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
    if (!ren) { fprintf(stderr, "no renderer: %s\n", SDL_GetError()); return false; }
    SDL_RendererInfo i;
    if (SDL_GetRendererInfo(ren, &i) == 0) printf("drawn by: %s (%s)%s\n", i.name, SDL_GetCurrentVideoDriver(), i.flags & SDL_RENDERER_PRESENTVSYNC ? ", with the screen" : "");
    SDL_ShowCursor(0);
    screen_size();
    printf("picture: %d x %d\n", out_w, out_h);
    return true;
}

/* before each frame of the game: its view. A game started since the last one (the picker, START AGAIN): what this version wants of it */
static void game_ready(void)
{
    static const Pinball *was;
    if (app.pb != was) {
        was = app.pb;
        pb_set_narrow(app.pb, false);           /* Pokemon's launch lane in its picture: there is room */
        app.ui.wcam = -1;
        measure(0, 0, -1);
        memset(&in.nudged, 0, sizeof in - offsetof(__typeof__(in), nudged));
        in.nudged = true;
    }
    /* the picture of FULL WIDTH in both views: Pokemon's can be followed, Devil Crash's has its panel in a row over the table (beside it,
     * the whole table was off the middle) */
    pb_set_full_width(app.pb, true);
    int w, h, stride;
    pb_frame(app.pb, &w, &h, &stride);
    pb_layout_size(app.pb, &table_w, &table_h);
    app.ui.view_rows = table_w > 0 ? scr_h / table_zoom() : 0;
}

/* The options, the ROMs of the folders, then a frame at a time until the end */
int main(int argc, char **argv)
{
    const char *data = "data", *dirs[24];
    bool all[24];
    int nd = 0, w = 0, h = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "-data")) data = argv[i + 1];
        else if ((!strcmp(argv[i], "-roms") || !strcmp(argv[i], "-look")) && nd < 24) { all[nd] = argv[i][1] == 'r'; dirs[nd++] = argv[i + 1]; }
        else if (!strcmp(argv[i], "-size")) sscanf(argv[i + 1], "%dx%d", &w, &h);
        else if (!strcmp(argv[i], "-script")) script = fopen(argv[i + 1], "r");
    }
    mkdir(data, 0755);
    printf("Retro Console Pinball Lounge " LOUNGE_VERSION ", handheld\n");
    if (!sdl_load()) return 1;
    SDL_version v;
    SDL_GetVersion(&v);
    SDL_SetHint("SDL_GAMECONTROLLER_USE_BUTTON_LABELS", "0");       /* PortMaster's own table of buttons says what is where */
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 1; }
    printf("SDL %d.%d.%d\n", v.major, v.minor, v.patch);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    signal(SIGHUP, on_signal);

    app_init(&app, data, AUDIO_RATE);
    /* the phone's picture is not made: only the part of the game's to show (screen.c: view_px) */
    free(app.scr.canvas);
    free(app.scr.bg);
    app.scr.canvas = app.scr.bg = NULL;
    app.ui.hide_controls = true;
    app.ui.flippad = false;
    app.ui.sound = true;                        /* the device has its own buttons for it */
    app.ui.vibration = UI_VIBRATION_FULL;
    static const int CLOSE[] = { APP_GAME_GATOR, APP_GAME_RUBY };       /* tall ones: CLOSE-UP at first (Ruby & Sapphire: it is quicker too) */
    for (int i = 0; i < 2; i++) {
        if (app.wide_set >> CLOSE[i] & 1) continue;
        app.wide |= 1u << CLOSE[i];
        if (app.pb && app.game == CLOSE[i]) { app.ui.full_width = true; pb_set_full_width(app.pb, true); }
    }
    port_load();
    atomic_store(&lpf, set.soft);
    if (!video_open(w, h)) return 1;
    for (int i = 0; i < SDL_NumJoysticks(); i++)
        if (!SDL_IsGameController(i)) printf("buttons: %s is not in the table of buttons\n", SDL_JoystickNameForIndex(i) ? SDL_JoystickNameForIndex(i) : "?");
    app_batch_begin(&app, true);
    for (int i = 0; i < nd; i++) scan(dirs[i], all[i]);
    app_batch_end(&app);

    sem_init(&io_sem, 0, 0);
    pthread_t io;
    app.io_wake = io_wake;
    app.io_async = pthread_create(&io, NULL, io_main, NULL) == 0;
    bool io_on = app.io_async;
    audio_open();
    pacer_reset(&pacer);
    bool was = false;
    double vsync = now_s();
    for (int g = 0, n = 0; g < APP_GAMES; g++) if (app_shown(&app, g)) { if (g == app.game) list_at = n; n++; }

    while (!stop && !app.quit) {
        double t = now_s();
        script_run();
        events();
        pads_read();
        if (app.ui.picker || !app.pb) pick_keys(t);
        else if (app.ui.menu_open) menu_keys(t);
        if (app.ended > 0) {                    /* 5.0: a game has just ended (board.h) */
            char v[32], m[96];
            score_text(v, sizeof v, app.ended);
            snprintf(m, sizeof m, app.ended >= app.unsent[app.game] ? "%s: LEADERBOARD in the menu" : "%s: your best to send is higher", v);
            ui_toast(&app.ui, m, 5);
            app.ended = 0;
        }
        else {
            /* SELECT alone: the menu, as it is let go; with START: quit, as in every port; a stick pressed: the other view */
            static bool sel;
            if (in.hit & K_SELECT) in.select_used = false;
            if (in.held & K_SELECT && in.held & K_START) { app.quit = true; break; }
            if (in.held & K_SELECT && in.hit & ~(uint32_t)K_SELECT) in.select_used = true;
            if ((sel && !(in.held & K_SELECT) && !in.select_used) || in.hit & K_GUIDE) open_menu(true);
            sel = in.held & K_SELECT;
            if (in.hit & K_STICK) { act(UI_ACT_TOGGLE_VIEW); if (app.ui.view_ok) ui_toast(&app.ui, view_name(), 1.5); }
        }
        in.hit = 0;
        bool run = app_running(&app) && !app.ui.picker;
        atomic_store(&playing, run);
        int n = 0;
        if (run) {
            if (!was) { pacer_restart(&pacer); if (card) sound_restart(&sound, t); }
            n = pacer_frames(&pacer, vsync, 2);
            if (steps) n = steps;
            bool extra = false;
            for (int i = 0; i < n; i++) {
                if (audio_pace(t, n - i) == SOUND_EXTRA && !extra && !steps) { extra = true; n++; }
                game_ready();
                app_set_pad(&app, game_buttons());
                app.ui.unseen = i + 1 < n;      /* (late: the first of two is not shown) */
                app_run_frame(&app);
            }
            game10 += now_s() - t;
        }
        app_update(&app, t);
        app_take_haptic(&app);
        PbFeel hit;
        if (app_take_feel(&app, &hit) && run) feel(&hit, t);
        if (set.turn && page) SDL_SetRenderTarget(ren, page);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        if (!app.ui.picker) draw_game();
        draw_over(t);
        if (set.turn && page) {
            SDL_SetRenderTarget(ren, NULL);
            SDL_RenderClear(ren);
            SDL_Rect at = { (out_w - scr_w) / 2, (out_h - scr_h) / 2, scr_w, scr_h };
            SDL_RenderCopyEx(ren, page, NULL, &at, set.turn == 1 ? 90 : -90, NULL, SDL_FLIP_NONE);
        }
        take_shot();
        measure(t, now_s() - t, run ? n : -1);
        double shown = now_s();
        SDL_RenderPresent(ren);
        wait10 += now_s() - shown;
        vsync = now_s();
        if (vsync - t < 0.004 && !steps) {                                    /* no refresh to wait for: 60 a second by the clock */
            double left = 1.0 / 60 - (vsync - t);
            struct timespec ts = { 0, (long)(left * 1e9) };
            nanosleep(&ts, NULL);
            vsync = now_s();
        }
        was = run;
        tick++;
    }

    atomic_store(&playing, false);
    if (card) SDL_CloseAudioDevice(card);
    if (io_on) { app_io_wait(&app); atomic_store(&io_quit, true); sem_post(&io_sem); pthread_join(io, NULL); app.io_async = false; }
    app_suspend(&app);
    port_save();
    printf("saved, bye\n");
    app_free(&app);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
