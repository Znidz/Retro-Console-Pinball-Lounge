/*
 * app.c - logic of the mobile version (see app.h).
 *
 * Files kept in the private storage of the app:
 *   (each game has its own set, with a prefix but Pokemon Pinball's: game_path)
 *   rom.gbc        the ROM the player imported
 *   pinball.sav    the cartridge save (high scores, Pokedex, saved game)
 *   suspend.state  the whole machine when the app went to the background
 *   quick.state    the quick save of the menu
 *   table.map      a streamed Mega Drive table as last seen (3.0: Psycho Pinball, Dragon's Revenge)
 *   settings.txt   vibration / sound / motion tilt / game touch / screen filter / the
 *                  game played / the last table played (keys of its bonus stages) / controls / PAD EDGE /
 *                  SIDES / VIEW by game (wide, wideset: a bit a game)
 */
#define _POSIX_C_SOURCE 200809L
#include "app.h"
#include "../../src/ag/ag.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>

/* ------------------------------------------------------------------ files */

/* A file in the app's own folder */
static void path_of(const MobileApp *a, const char *name, char *out, size_t n)
{
    snprintf(out, n, "%s/%s", a->dir, name);
}

/* the files of each game: the original's have no prefix (its saves stay where they were) */
static void game_path(const MobileApp *a, int game, const char *name, char *out, size_t n)
{
    static const char *const prefix[APP_GAMES] = { "", "gen_", "srp_", "mer_", "kir_", "gat_", "psy_", "dev_", "drg_", "cru_",
                                                    "bat_", "jak_", "drm_", "fan_", "prs_" };
    /* 4.0: the original of a game played with a colour patch is another game for its saves */
    bool other = a->original && game == a->game && (!strcmp(name, "pinball.sav") || !strcmp(name, "suspend.state") || !strcmp(name, "quick.state"));
    snprintf(out, n, "%s/%s%s%s", a->dir, prefix[game], other ? "dmg_" : "", name);
}

/* Whether a file can be opened */
static bool file_exists(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (f) fclose(f);
    return f != NULL;
}

/* A whole file (malloc). NULL: not there, empty, or larger than `max` */
static uint8_t *read_all(const char *path, size_t *size, size_t max)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return NULL; }
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || (size_t)n > max) { fclose(f); return NULL; }
    uint8_t *d = (uint8_t *)malloc((size_t)n);
    if (d && fread(d, 1, (size_t)n, f) != (size_t)n) { free(d); d = NULL; }
    fclose(f);
    if (d) *size = (size_t)n;
    return d;
}

/* Written beside, then renamed: if the phone stops in the middle, the old file is still whole */
static bool write_all(const char *path, const void *data, size_t size)
{
    char tmp[600];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(data, 1, size, f) == size;
    ok = (fflush(f) == 0) && ok;
    ok = (fsync(fileno(f)) == 0) && ok;
    ok = (fclose(f) == 0) && ok;
    if (!ok) { remove(tmp); return false; }
    return rename(tmp, path) == 0;
}

/* the file `path` with `data`, by the writer thread when the platform has one (a->io_async),
 * else now. False if it cannot be taken now (the previous one of this slot is still waiting):
 * the caller tries again later. */
static bool write_later(MobileApp *a, int slot, const char *path, const void *data, size_t size)
{
    AppWrite *w = &a->io[slot];
    if (!a->io_async) return write_all(path, data, size);
    if (size > sizeof w->data || atomic_load_explicit(&w->state, memory_order_acquire)) return false;
    snprintf(w->path, sizeof w->path, "%s", path);
    memcpy(w->data, data, size);
    w->size = size;
    atomic_store_explicit(&w->state, 1, memory_order_release);
    if (a->io_wake) a->io_wake();
    return true;
}

/* The writer thread's work: the files waiting are written */
void app_io_run(MobileApp *a)
{
    for (int i = 0; i < 2; i++) {
        AppWrite *w = &a->io[i];
        if (!atomic_load_explicit(&w->state, memory_order_acquire)) continue;
        w->failed = !write_all(w->path, w->data, w->size);
        atomic_store_explicit(&w->state, 0, memory_order_release);
    }
}

/* Waits until they are (the app is about to stop, or to read one of them) */
void app_io_wait(MobileApp *a)
{
    for (int t = 0; t < 3000; t++) {                    /* 3 s at most */
        if (!atomic_load_explicit(&a->io[0].state, memory_order_acquire) &&
            !atomic_load_explicit(&a->io[1].state, memory_order_acquire)) return;
        if (a->io_wake) a->io_wake();
        struct timespec ms = { 0, 1000000 };
        nanosleep(&ms, NULL);
    }
}

/* ------------------------------------------------------------------ settings */

/* settings.txt: a name and a number a line. What is missing keeps its value: an older version's file is fine */
static void settings_load(MobileApp *a)
{
    char p[600];
    path_of(a, "settings.txt", p, sizeof p);
    size_t n;
    char *d = (char *)read_all(p, &n, 4096);
    if (!d) return;
    char buf[4097];
    memcpy(buf, d, n);
    buf[n] = 0;
    free(d);
    { const char *v = strstr(buf, "vibration="); if (v && v[10] >= '0' && v[10] <= '0' + UI_VIBRATION_LIGHT) a->ui.vibration = v[10] - '0'; }
    if (strstr(buf, "sound=0")) a->ui.sound = false;
    { const char *lp = strstr(buf, "lowpass="); if (lp && lp[8] >= '0' && lp[8] <= '2') a->ui.soft = lp[8] - '0'; }
    if (strstr(buf, "motion=1")) a->ui.motion = true;
    /* what a finger on the game does; up to 2.7 "touch=" (the flippers on or off): off stays off */
    const char *t = strstr(buf, "screen=");
    if (t && t[7] >= '0' && t[7] < '0' + UI_TOUCHES) a->ui.touch_mode = t[7] - '0';
    else if (strstr(buf, "touch=0")) a->ui.touch_mode = UI_TOUCH_OFF;
    { const char *g = strstr(buf, "game="); if (g && g[5] >= '0' && g[5] <= '9' && atoi(g + 5) < APP_GAMES) a->game = atoi(g + 5); }
    { const char *sd = strstr(buf, "sides="); if (sd && sd[6] >= '0' && sd[6] < '0' + ND_SIDES_N) a->ui.sides = sd[6] - '0'; }   /* 3.0 */
    if (strstr(buf, "controls=1")) a->ui.hide_controls = true;
    if (strstr(buf, "controls=2")) a->ui.flippad = true;
    { const char *pe = strstr(buf, "padedge=");                 /* 3.2 */
      int v = pe ? atoi(pe + 8) : 0;
      if (v >= -UI_PAD_ADJ_MAX && v <= UI_PAD_ADJ_MAX && v % 2 == 0) a->ui.pad_adj = v; }
    /* 4.0: a filter for the Game Boy's games (DOT at first; before, NONE was: only one that was chosen stays), one for a television's */
    const char *f = strstr(buf, "filtergb=");
    if (f && f[9] >= '0' && (f[9] <= '0' + UI_FILTER_LCD || f[9] == '0' + UI_FILTER_GBC)) a->filter[0] = f[9] - '0';
    else if ((f = strstr(buf, "\nfilter=")) && (f[8] == '1' || f[8] == '2')) a->filter[0] = f[8] - '0';
    f = strstr(buf, "filtertv=");
    if (f && (f[9] == '0' || (f[9] >= '0' + UI_FILTER_SCAN && f[9] <= '0' + UI_FILTER_RF))) a->filter[1] = f[9] - '0';
    f = strstr(buf, "\ndmg=");
    a->dmg = f ? (uint32_t)strtoul(f + 5, NULL, 10) : 0;
    t = strstr(buf, "table=");
    if (t && t[6] >= '0' && t[6] < '0' + PB_TABLES) a->ui.table = t[6] - '0';
    t = strstr(buf, "wideset=");
    uint32_t set = t ? (uint32_t)strtoul(t + 8, NULL, 10) : 0;
    t = strstr(buf, "\nwide=");
    uint32_t wide = t ? (uint32_t)strtoul(t + 6, NULL, 10) : 0;
    /* 3.0: Psycho Pinball starts in FULL WIDTH, once also where VIEW was set for it before (the player asked for it) */
    bool d5 = strstr(buf, "defaults=5") != NULL, d4 = d5 || strstr(buf, "defaults=4") != NULL, d3 = d4 || strstr(buf, "defaults=3") != NULL;
    if (!d5 && a->ui.hide_controls) a->ui.motion = true;         /* 4.4: the phone moved is a nudge where there is no pad to press */
    if (!d3) set &= ~(1u << APP_GAME_PSYCHO);
    if (!d4) set &= ~(1u << APP_GAME_DEVIL);           /* 3.0: Devil Crash back in FULL WIDTH (its panel in a row there) */
    a->wide_set = set;
    a->wide = (wide & set) | (APP_WIDE_DEFAULT & ~set);  /* the games not chosen: the default */
}

/* settings.txt, written by the writer thread */
static void settings_save(MobileApp *a)
{
    char p[600], buf[384];
    path_of(a, "settings.txt", p, sizeof p);
    int n = snprintf(buf, sizeof buf, "vibration=%d\nsound=%d\nmotion=%d\nscreen=%d\nfiltergb=%d\nfiltertv=%d\ndmg=%u\ngame=%d\ntable=%d\ncontrols=%d\nwide=%u\nwideset=%u\ndefaults=5\nsides=%d\npadedge=%d\nlowpass=%d\n",
                     a->ui.vibration, a->ui.sound ? 1 : 0, a->ui.motion ? 1 : 0, a->ui.touch_mode,
                     a->filter[0], a->filter[1], (unsigned)a->dmg, a->game, a->ui.table, a->ui.flippad ? 2 : a->ui.hide_controls ? 1 : 0,
                     (unsigned)a->wide, (unsigned)a->wide_set, a->ui.sides, a->ui.pad_adj, a->ui.soft);
    if (!write_later(a, 1, p, buf, (size_t)n)) {         /* the previous one still waits: after it */
        app_io_wait(a);
        write_later(a, 1, p, buf, (size_t)n);
    }
}

/* ------------------------------------------------------------------ save data */

/* The game's cartridge save */
static void sram_load(MobileApp *a)
{
    app_io_wait(a);                                     /* a save being written: the new one */
    char p[600];
    game_path(a, a->game, "pinball.sav", p, sizeof p);
    size_t n;
    uint8_t *d = read_all(p, &n, 0x8000);
    if (d) { pb_load_sram(a->pb, d, n); free(d); }
    const uint8_t *s = pb_sram(a->pb, &a->sav_last_size);
    if (a->sav_last_size > sizeof a->sav_last) a->sav_last_size = sizeof a->sav_last;
    memcpy(a->sav_last, s, a->sav_last_size);
}

/* The cartridge save written if it has changed, by the writer thread */
static void sram_flush(MobileApp *a)
{
    if (!a->pb) return;
    size_t n;
    const uint8_t *s = pb_sram(a->pb, &n);
    if (n == 0 || n > sizeof a->sav_last) return;
    if (!atomic_load_explicit(&a->io[0].state, memory_order_acquire) && a->io[0].failed) { a->io[0].failed = false; a->sav_last_size = 0; }   /* written again */
    if (n == a->sav_last_size && memcmp(s, a->sav_last, n) == 0) return;
    char p[600];
    game_path(a, a->game, "pinball.sav", p, sizeof p);
    if (write_later(a, 0, p, s, n)) { memcpy(a->sav_last, s, n); a->sav_last_size = n; }
}

/* the cartridge save on the disk now, after the writes waiting (the game is about to be replaced
 * or restarted: it reads the save again) */
static void sram_flush_now(MobileApp *a)
{
    app_io_wait(a);
    bool async = a->io_async;
    a->io_async = false;
    sram_flush(a);
    a->io_async = async;
}

/* The whole console at this moment, in a file of the game's folder */
static bool state_save(MobileApp *a, const char *name)
{
    if (!a->pb) return false;
    size_t n = pb_snapshot_size(a->pb);
    void *buf = malloc(n);
    if (!buf) return false;
    pb_snapshot_save(a->pb, buf);
    char p[600];
    game_path(a, a->game, name, p, sizeof p);
    bool ok = write_all(p, buf, n);
    free(buf);
    return ok;
}

/* And back. false: no file, or one that does not fit */
static bool state_load(MobileApp *a, const char *name)
{
    if (!a->pb) return false;
    char p[600];
    game_path(a, a->game, name, p, sizeof p);
    size_t n;
    uint8_t *d = read_all(p, &n, 64u << 20);
    if (!d) return false;
    bool ok = pb_snapshot_load(a->pb, d, n) == 0;
    free(d);
    return ok;
}

#include "board.h"

/* ------------------------------------------------------------------ the game */

bool app_shown(const MobileApp *a, int g) { return a->installed[g] && !(g == APP_GAME_POKEMON && a->installed[APP_GAME_GENERATIONS]); }

/* what the picker and the menu know of the games installed */
static void sync_picker(MobileApp *a)
{
    int n = 0;
    for (int g = 0; g < APP_GAMES; g++) { a->ui.picker_installed[g] = app_shown(a, g); n += a->installed[g]; }
    a->ui.picker_hidden[APP_GAME_POKEMON] = a->installed[APP_GAME_GENERATIONS];
    a->ui.other_game = n > 0;
}

/* start the game with the ROM in a->rom (already checked) */
static bool start_game(MobileApp *a, bool resume)
{
    if (a->pb) { pb_free(a->pb); free(a->pb); a->pb = NULL; }
    Pinball *pb = (Pinball *)calloc(1, sizeof(Pinball));
    if (!pb) return false;
    if (pb_init(pb, a->rom, a->rom_size, a->rate) != 0) {
        snprintf(a->ui.no_rom_detail, sizeof a->ui.no_rom_detail,
                 "The game could not be started (not enough memory, or a damaged ROM file).");
        pb_free(pb);
        free(pb);
        return false;
    }
    a->pb = pb;
    a->ui.filter = a->dmg >> a->game & 1 ? UI_FILTER_DMG : a->filter[pb_on_tv(pb)];
    a->ui.tv = pb_on_tv(pb);
    a->ui.full_width = (a->wide >> a->game) & 1;  /* VIEW: this game's */
    a->ui.wcam = -1;
    pb_set_full_width(pb, a->ui.full_width || a->ui.flippad);   /* FLIPPAD: always (3.0) */
    nd_set_flipper(NULL);                       /* the flipper keys: the same flipper in every game (3.1) */
    pb_set_narrow(pb, true);                    /* the table at its original width, always */
    pb_set_antilag(pb, true);                   /* no frame skipped by the game (see pinball.h) */
    pb_set_double_speed(pb, true);              /* the double speed of Generations, original ROM too */
    pb_set_frame_palettes(pb, true);            /* no picture torn by a change of colours */
    pb_set_hold(pb, true);                      /* the screen off (loadings): the last picture stays */
    pb_set_audio_highpass(pb, GBC_HIGHPASS_FRONT);      /* the bass of the music (gbc.h) */
    screen_reset(&a->scr, a->ui.table);
    sram_load(a);
    {   /* 3.0: a streamed Mega Drive table as it was last seen (not black where the camera has not been yet) */
        char p[600];
        game_path(a, a->game, "table.map", p, sizeof p);
        size_t n;
        uint8_t *d = read_all(p, &n, 8u << 20);
        if (d) { pb_load_table_memo(pb, d, n); free(d); }
    }
    if (resume) {
        /* The suspended game is used once: if it made the app crash, the next start must not
         * load it again (the cartridge save is kept). It is written again at the next suspend. */
        state_load(a, "suspend.state");
        char p[600];
        game_path(a, a->game, "suspend.state", p, sizeof p);
        remove(p);
    }
    run_load(a, resume);
    a->ui.no_rom = false;
    a->gen = a->game == APP_GAME_GENERATIONS;
    a->ui.game_gen = a->gen;
    a->ui.picker = false;
    a->ui.picker_current = a->game;
    sync_picker(a);
    a->ui.no_rom_detail[0] = 0;
    atomic_store_explicit(&a->ring_flush, true, memory_order_release);   /* old samples: dropped by the audio thread */
    return true;
}

static void pick_game(MobileApp *a, int game);

/* The app at its start: settings, the games installed, the last one played, or the list. `dir`: the app's own folder */
int app_init(MobileApp *a, const char *dir, uint32_t rate)
{
    memset(a, 0, sizeof *a);
    snprintf(a->dir, sizeof a->dir, "%s", dir);
    a->rate = rate ? rate : 48000;
    screen_init(&a->scr);
    ui_init(&a->ui);
    a->wide = APP_WIDE_DEFAULT;
    a->filter[0] = UI_FILTER_DOT;               /* 4.0: the user's wish */
    a->ui.sides = ND_SIDES_BLUR;
    settings_load(a);
    atomic_store(&a->soft, a->ui.soft);
    board_load(a);
    a->ui.no_rom = true;
    char p[600];
    int count = 0, only = 0;
    for (int g = 0; g < APP_GAMES; g++) {
        game_path(a, g, "rom.gbc", p, sizeof p);
        a->installed[g] = !(APP_ASIDE >> g & 1) && file_exists(p);
    }
    for (int g = 0; g < APP_GAMES; g++) if (app_shown(a, g)) { count++; only = g; }
    a->gen = a->game == APP_GAME_GENERATIONS;
    a->ui.picker_current = app_shown(a, a->game) ? a->game : -1;
    sync_picker(a);
    if (count == 1) {                                   /* one game only: nothing to choose */
        pick_game(a, only);
    } else {                                            /* the picker, at the start (with no game: to add one) */
        a->ui.no_rom = false;
        a->ui.picker = true;
        a->ui.picker_hot = -1;
    }
    return 0;
}

/* The game and the screen freed */
void app_free(MobileApp *a)
{
    if (a->pb) { pb_free(a->pb); free(a->pb); a->pb = NULL; }
    free(a->rom);
    a->rom = NULL;
    screen_free(&a->scr);
}


/* ------------------------------------------------------------------ .zip files
 * A game often comes zipped: the first ROM or patch in the archive is taken out (stored or deflated). The inflate
 * is the usual canonical-Huffman one, small rather than fast. */

typedef struct { const uint8_t *in; size_t len, pos; uint32_t bits; int nbits; uint8_t *out; size_t cap, n; int err; } Inflate;
typedef struct { short count[16]; short symbol[288]; } Huff;

/* DEFLATE (a zip's compression), the smallest that works: the next `need` bits */
static int inf_bits(Inflate *s, int need)
{
    uint32_t v = s->bits;
    while (s->nbits < need) {
        if (s->pos >= s->len) { s->err = 1; return 0; }
        v |= (uint32_t)s->in[s->pos++] << s->nbits;
        s->nbits += 8;
    }
    s->bits = v >> need;
    s->nbits -= need;
    return (int)(v & ((1u << need) - 1));
}

/* The next symbol of a Huffman code */
static int inf_decode(Inflate *s, const Huff *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len <= 15; len++) {
        code |= inf_bits(s, 1);
        int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
        if (s->err) return -1;
    }
    return -1;
}

/* A Huffman code from the lengths of its symbols. Not 0: the lengths make no complete code */
static int inf_build(Huff *h, const short *length, int n)
{
    short offs[16];
    for (int len = 0; len <= 15; len++) h->count[len] = 0;
    for (int sym = 0; sym < n; sym++) h->count[length[sym]]++;
    if (h->count[0] == n) return 0;
    int left = 1;
    for (int len = 1; len <= 15; len++) { left <<= 1; left -= h->count[len]; if (left < 0) return left; }
    offs[1] = 0;
    for (int len = 1; len < 15; len++) offs[len + 1] = (short)(offs[len] + h->count[len]);
    for (int sym = 0; sym < n; sym++) if (length[sym]) h->symbol[offs[length[sym]]++] = (short)sym;
    return left;
}

/* A block's bytes and copies, until its end */
static int inf_codes(Inflate *s, const Huff *lc, const Huff *dc)
{
    static const short lens[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
    static const short lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
    static const short dists[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
    static const short dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
    for (;;) {
        int sym = inf_decode(s, lc);
        if (sym < 0 || s->err) return -1;
        if (sym < 256) {
            if (s->n >= s->cap) return -1;
            s->out[s->n++] = (uint8_t)sym;
        } else if (sym == 256) {
            return 0;
        } else {
            sym -= 257;
            if (sym >= 29) return -1;
            int len = lens[sym] + inf_bits(s, lext[sym]);
            int ds = inf_decode(s, dc);
            if (ds < 0 || ds >= 30) return -1;
            size_t dist = (size_t)dists[ds] + (size_t)inf_bits(s, dext[ds]);
            if (s->err || dist > s->n || s->n + (size_t)len > s->cap) return -1;
            for (int i = 0; i < len; i++, s->n++) s->out[s->n] = s->out[s->n - dist];
        }
    }
}

/* A file of a zip unpacked. Not 0: damaged, or larger than `cap` */
static int inflate_raw(const uint8_t *in, size_t len, uint8_t *out, size_t cap, size_t *outn)
{
    Inflate s = { in, len, 0, 0, 0, out, cap, 0, 0 };
    int last;
    do {
        last = inf_bits(&s, 1);
        int type = inf_bits(&s, 2);
        if (s.err) return -1;
        if (type == 0) {
            s.bits = 0; s.nbits = 0;
            if (s.pos + 4 > s.len) return -1;
            unsigned n = s.in[s.pos] | (unsigned)s.in[s.pos + 1] << 8;
            s.pos += 4;
            if (s.pos + n > s.len || s.n + n > s.cap) return -1;
            memcpy(s.out + s.n, s.in + s.pos, n);
            s.n += n; s.pos += n;
        } else if (type == 1) {
            static Huff lc, dc;
            static bool built;
            if (!built) {
                short l[288];
                int i = 0;
                for (; i < 144; i++) l[i] = 8;
                for (; i < 256; i++) l[i] = 9;
                for (; i < 280; i++) l[i] = 7;
                for (; i < 288; i++) l[i] = 8;
                inf_build(&lc, l, 288);
                for (i = 0; i < 30; i++) l[i] = 5;
                inf_build(&dc, l, 30);
                built = true;
            }
            if (inf_codes(&s, &lc, &dc)) return -1;
        } else if (type == 2) {
            static const short order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            short lengths[320];
            Huff lc, dc;
            int nlen = inf_bits(&s, 5) + 257, ndist = inf_bits(&s, 5) + 1, ncode = inf_bits(&s, 4) + 4;
            if (s.err || nlen > 286 || ndist > 30) return -1;
            int idx = 0;
            for (; idx < ncode; idx++) lengths[order[idx]] = (short)inf_bits(&s, 3);
            for (; idx < 19; idx++) lengths[order[idx]] = 0;
            if (inf_build(&lc, lengths, 19) != 0) return -1;
            idx = 0;
            while (idx < nlen + ndist) {
                int sym = inf_decode(&s, &lc);
                if (sym < 0 || s.err) return -1;
                if (sym < 16) lengths[idx++] = (short)sym;
                else {
                    int prev = 0, rep;
                    if (sym == 16) { if (idx == 0) return -1; prev = lengths[idx - 1]; rep = 3 + inf_bits(&s, 2); }
                    else if (sym == 17) rep = 3 + inf_bits(&s, 3);
                    else rep = 11 + inf_bits(&s, 7);
                    if (idx + rep > nlen + ndist) return -1;
                    while (rep--) lengths[idx++] = (short)prev;
                }
            }
            if (lengths[256] == 0) return -1;
            if (inf_build(&lc, lengths, nlen) < 0 || inf_build(&dc, lengths + nlen, ndist) < 0) return -1;
            if (inf_codes(&s, &lc, &dc)) return -1;
        } else {
            return -1;
        }
    } while (!last);
    *outn = s.n;
    return 0;
}

static uint32_t rd16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

/* A file name ends so, in small or capital letters */
static bool name_has_ext(const uint8_t *nm, size_t n, const char *ext)
{
    size_t e = strlen(ext);
    if (n < e) return false;
    for (size_t i = 0; i < e; i++) {
        int c = nm[n - e + i];
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c != ext[i]) return false;
    }
    return true;
}

/* The nth game file (pass 0: .gbc .gb) or patch (pass 1: .ips .bps) of a zip, or NULL; the caller frees it */
static uint8_t *zip_entry(const uint8_t *z, size_t n, int pass, int nth, size_t *out_size)
{
    if (n < 22) return NULL;
    size_t e = n - 22;
    for (;; e--) { if (rd32(z + e) == 0x06054B50u) break; if (e == 0 || n - e > 0x10000 + 22) return NULL; }
    size_t cd = rd32(z + e + 16), count = rd16(z + e + 10);
    for (size_t k = 0; k < count && cd + 46 <= n; k++) {
        if (rd32(z + cd) != 0x02014B50u) return NULL;
        unsigned method = rd16(z + cd + 10);
        size_t csize = rd32(z + cd + 20), usize = rd32(z + cd + 24), nl = rd16(z + cd + 28), xl = rd16(z + cd + 30), cl = rd16(z + cd + 32);
        size_t lh = rd32(z + cd + 42);
        const uint8_t *nm = z + cd + 46;
        cd += 46 + nl + xl + cl;
        if (cd > n) return NULL;
        bool rom = name_has_ext(nm, nl, ".gbc") || name_has_ext(nm, nl, ".gb") || name_has_ext(nm, nl, ".md") ||
                   name_has_ext(nm, nl, ".bin") || name_has_ext(nm, nl, ".gen") ||     /* Game Boy, Mega Drive */
                   name_has_ext(nm, nl, ".sfc") || name_has_ext(nm, nl, ".smc") ||     /* Super Nintendo */
                   name_has_ext(nm, nl, ".gba");
        if (pass == 0 ? !rom : !(name_has_ext(nm, nl, ".ips") || name_has_ext(nm, nl, ".bps"))) continue;
        if (nth > 0) { nth--; continue; }
        if (usize == 0 || usize > (16u << 20) || lh + 30 > n || rd32(z + lh) != 0x04034B50u) continue;
        size_t data = lh + 30 + rd16(z + lh + 26) + rd16(z + lh + 28);
        if (data > n || csize > n - data) continue;
        uint8_t *out = (uint8_t *)malloc(usize);
        if (!out) return NULL;
        size_t got = 0;
        if (method == 0 && csize == usize) { memcpy(out, z + data, usize); got = usize; }
        else if (method != 8 || inflate_raw(z + data, csize, out, usize, &got) != 0 || got != usize) { free(out); continue; }
        *out_size = got;
        return out;
    }
    return NULL;
}

/* An IPS patch ("PATCH", records: 3 bytes of offset, 2 of size, the data, or a size 0 and 2 bytes of
 * count and the byte repeated, "EOF", maybe 3 bytes of the new size) applied to a ROM: the patched copy
 * (malloc), or NULL if the patch is damaged. */
static uint8_t *ips_apply(const uint8_t *rom, size_t rom_size, const uint8_t *ips, size_t n, size_t *out_size)
{
    const size_t max = 8u << 20;
    if (n < 8 || memcmp(ips, "PATCH", 5) != 0 || rom_size > max) return NULL;
    uint8_t *out = (uint8_t *)calloc(1, max);
    if (!out) return NULL;
    memcpy(out, rom, rom_size);
    size_t size = rom_size, i = 5;
    for (;;) {
        if (i + 3 > n) { free(out); return NULL; }
        if (!memcmp(ips + i, "EOF", 3)) {
            i += 3;
            if (i + 3 <= n) size = (size_t)ips[i] << 16 | (size_t)ips[i + 1] << 8 | ips[i + 2];
            break;
        }
        if (i + 5 > n) { free(out); return NULL; }
        size_t off = (size_t)ips[i] << 16 | (size_t)ips[i + 1] << 8 | ips[i + 2], len = (size_t)ips[i + 3] << 8 | ips[i + 4];
        i += 5;
        if (len) {
            if (i + len > n || off + len > max) { free(out); return NULL; }
            memcpy(out + off, ips + i, len);
            i += len;
        } else {
            if (i + 3 > n) { free(out); return NULL; }
            len = (size_t)ips[i] << 8 | ips[i + 1];
            if (off + len > max) { free(out); return NULL; }
            memset(out + off, ips[i + 2], len);
            i += 3;
        }
        if (off + len > size) size = off + len;
    }
    *out_size = size;
    return out;
}

/* ------------------------------------------------------------------ patches
 * A colour patch (Kirby's Pinball Land DX, Revenge of the 'Gator Gold...) is not part of the app: the player adds the
 * patch file as he adds a ROM. It is kept (patch_N.bin: the game it is for, then the patch) and applied to the original
 * ROM of its game, now or when that ROM is added later. The original ROM is kept as base.gbc, the patched game is rom.gbc. */

#define PATCH_SLOTS 8

static const char *const GAME_NAME[APP_GAMES] = { "Pokémon Pinball", "Pokémon Pinball Generations", "Super Robot Pinball",
                                                   "Little Mermaid II Pinball Frenzy", "Kirby's Pinball Land", "Revenge of the 'Gator",
                                                   "Psycho Pinball", "Devil Crash MD", "Dragon's Revenge", "Crüe Ball",
                                                   "Battle Pinball", "Jaki Crush", "Pinball Dreams", "Pinball Fantasies", "Pokémon Pinball Ruby & Sapphire" };

/* The checksum of zip files and BPS patches */
static uint32_t crc32_of(const uint8_t *d, size_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) {
        c ^= d[i];
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static bool is_ips(const uint8_t *d, size_t n) { return n >= 8 && !memcmp(d, "PATCH", 5); }
static bool is_bps(const uint8_t *d, size_t n) { return n >= 19 && !memcmp(d, "BPS1", 4); }

/* a number of a BPS patch (variable length) */
static bool bps_num(const uint8_t *p, size_t end, size_t *i, uint64_t *out)
{
    uint64_t v = 0, shift = 1;
    for (;;) {
        if (*i >= end || shift > (1ull << 56)) return false;
        uint8_t x = p[(*i)++];
        v += (uint64_t)(x & 0x7F) * shift;
        if (x & 0x80) break;
        shift <<= 7;
        v += shift;
    }
    *out = v;
    return true;
}

/* A BPS patch applied to `src`: the patched copy (malloc), or NULL when the patch is damaged or is not for this ROM
 * (its checksums say: the ROM it needs, the patch itself and the result). */
static uint8_t *bps_apply(const uint8_t *src, size_t sn, const uint8_t *p, size_t n, size_t *out_n)
{
    if (!is_bps(p, n) || crc32_of(p, n - 4) != le32(p + n - 4) || crc32_of(src, sn) != le32(p + n - 12)) return NULL;
    size_t end = n - 12, i = 4;
    uint64_t ssz, tsz, msz;
    if (!bps_num(p, end, &i, &ssz) || !bps_num(p, end, &i, &tsz) || !bps_num(p, end, &i, &msz)) return NULL;
    if (ssz != sn || tsz == 0 || tsz > (8u << 20) || msz > end - i) return NULL;
    i += (size_t)msz;
    uint8_t *o = (uint8_t *)calloc(1, (size_t)tsz);
    if (!o) return NULL;
    size_t op = 0;
    int64_t srel = 0, trel = 0;
    while (i < end) {
        uint64_t c, d;
        if (!bps_num(p, end, &i, &c)) goto bad;
        uint64_t len = (c >> 2) + 1;
        if (len > tsz - op) goto bad;
        switch (c & 3) {
        case 0: if (op + len > sn) goto bad; memcpy(o + op, src + op, (size_t)len); op += (size_t)len; break;
        case 1: if (len > end - i) goto bad; memcpy(o + op, p + i, (size_t)len); i += (size_t)len; op += (size_t)len; break;
        case 2:
            if (!bps_num(p, end, &i, &d)) goto bad;
            srel += (d & 1) ? -(int64_t)(d >> 1) : (int64_t)(d >> 1);
            if (srel < 0 || (uint64_t)srel + len > sn) goto bad;
            memcpy(o + op, src + srel, (size_t)len);
            srel += (int64_t)len; op += (size_t)len;
            break;
        default:
            if (!bps_num(p, end, &i, &d)) goto bad;
            trel += (d & 1) ? -(int64_t)(d >> 1) : (int64_t)(d >> 1);
            if (trel < 0) goto bad;
            for (uint64_t k = 0; k < len; k++, trel++, op++) {
                if ((size_t)trel >= op) goto bad;
                o[op] = o[trel];
            }
        }
    }
    if (op != tsz || crc32_of(o, op) != le32(p + n - 8)) goto bad;
    *out_n = op;
    return o;
bad:
    free(o);
    return NULL;
}

/* the game a file name speaks of ("Kirby's Pinball Land DX.bps"): the APP_GAME_* of the three games with colour patches, or -1 */
static int name_hint(const char *name)
{
    if (!name) return -1;
    char low[160];
    size_t i = 0;
    for (; name[i] && i < sizeof low - 1; i++) low[i] = (char)((name[i] >= 'A' && name[i] <= 'Z') ? name[i] + 32 : name[i]);
    low[i] = 0;
    if (strstr(low, "kirby")) return APP_GAME_KIRBY;
    if (strstr(low, "gator")) return APP_GAME_GATOR;
    if (strstr(low, "mermaid") || strstr(low, "frenzy")) return APP_GAME_MERMAID;
    return -1;
}

/* the patched ROM of the original ROM `base` of game `game` (malloc), or NULL when the patch is not for it. A BPS patch
 * says so itself (the checksum of the ROM it needs); an IPS one does not: the result must still be that game, and not much
 * larger than it (the patch of Pokemon Pinball Generations must not be taken for a patch of a small game). */
static uint8_t *patch_for_base(const uint8_t *base, size_t bn, int game, const uint8_t *p, size_t pn, size_t *out_n)
{
    uint8_t *r = NULL;
    if (is_bps(p, pn)) r = bps_apply(base, bn, p, pn, out_n);
    else if (is_ips(p, pn)) r = ips_apply(base, bn, p, pn, out_n);
    if (!r) return NULL;
    size_t limit = is_bps(p, pn) ? (size_t)8 << 20 : bn >= 0x80000 ? bn + bn / 2 : bn * 4;
    if (srp_plain_game(r, *out_n) != game - 2 || *out_n > limit) { free(r); return NULL; }
    return r;
}

static void patch_path(const MobileApp *a, int k, char *out, size_t n) { snprintf(out, n, "%s/patch_%d.bin", a->dir, k); }

/* the patch kept in slot k: its game (APP_GAME_*, or -1: not known yet) and the patch (malloc; the whole file otherwise) */
static uint8_t *patch_load(const MobileApp *a, int k, int *game, size_t *n)
{
    char p[600];
    patch_path(a, k, p, sizeof p);
    size_t m;
    uint8_t *d = read_all(p, &m, 4u << 20);
    if (!d || m < 9) { free(d); return NULL; }
    *game = d[0] == 0xFF ? -1 : d[0];
    *n = m - 1;
    memmove(d, d + 1, m - 1);
    return d;
}

/* A patch kept in the app, to be applied when the ROM of its game comes */
static void patch_store(MobileApp *a, const uint8_t *d, size_t n, int game)
{
    char p[600];
    for (int k = 0; k < PATCH_SLOTS; k++) {              /* the same patch already: only the game it is for may be new */
        int g;
        size_t m;
        uint8_t *x = patch_load(a, k, &g, &m);
        bool same = x && m == n && !memcmp(x, d, n);
        free(x);
        if (same) {
            if (g != game && game >= 0) {
                uint8_t *w = (uint8_t *)malloc(n + 1);
                if (w) { w[0] = (uint8_t)game; memcpy(w + 1, d, n); patch_path(a, k, p, sizeof p); write_all(p, w, n + 1); free(w); }
            }
            return;
        }
    }
    int slot = -1;
    for (int k = 0; k < PATCH_SLOTS && slot < 0; k++) { patch_path(a, k, p, sizeof p); if (!file_exists(p)) slot = k; }
    if (slot < 0) {                                       /* full: the oldest goes */
        char q[600];
        patch_path(a, 0, p, sizeof p);
        remove(p);
        for (int k = 1; k < PATCH_SLOTS; k++) { patch_path(a, k, p, sizeof p); patch_path(a, k - 1, q, sizeof q); rename(p, q); }
        slot = PATCH_SLOTS - 1;
    }
    uint8_t *w = (uint8_t *)malloc(n + 1);
    if (!w) return;
    w[0] = game >= 0 ? (uint8_t)game : 0xFF;
    memcpy(w + 1, d, n);
    patch_path(a, slot, p, sizeof p);
    write_all(p, w, n + 1);
    free(w);
}

/* the original ROM of a game with colour patches (malloc), or NULL when it is not installed */
static uint8_t *base_rom(const MobileApp *a, int game, size_t *n)
{
    if (!a->installed[game]) return NULL;
    char p[600];
    game_path(a, game, "base.gbc", p, sizeof p);
    uint8_t *d = read_all(p, n, 8u << 20);
    if (!d) { game_path(a, game, "rom.gbc", p, sizeof p); d = read_all(p, n, 8u << 20); }
    return d;
}

/* 4.0: the games of the first Game Boy that have colour patches: played with it, or as they were */
static bool two_kinds(int game) { return game == APP_GAME_KIRBY || game == APP_GAME_GATOR; }

/* 1: a ROM with colours, 0: of the first Game Boy, -1: none */
static int kind_of(const MobileApp *a, int game, const char *name)
{
    char p[600];
    size_t n;
    game_path(a, game, name, p, sizeof p);
    uint8_t *d = read_all(p, &n, 8u << 20);
    int k = d && n > 0x143 ? d[0x143] >> 7 : -1;
    free(d);
    return k;
}

/* the original ROM of such a game (malloc), when the one installed is another, with colours */
static uint8_t *first_kind(const MobileApp *a, int game, size_t *n)
{
    char p[600];
    if (!two_kinds(game) || kind_of(a, game, "base.gbc") != 0 || kind_of(a, game, "rom.gbc") != 1) return NULL;
    game_path(a, game, "base.gbc", p, sizeof p);
    return read_all(p, n, 8u << 20);
}

/* a ROM of the other kind than the one installed, not known yet: the original (kept beside it), or the one with colours (to install) */
static bool other_kind(const MobileApp *a, int game, const uint8_t *data, size_t size)
{
    if (!two_kinds(game) || !a->installed[game] || size < 0x144) return false;
    int have = kind_of(a, game, "rom.gbc");
    return data[0x143] & 0x80 ? have == 0 : have == 1 && kind_of(a, game, "base.gbc") != 0;
}

/* the one with colours comes to a game played as it was: its saves till now are the original's */
static void saves_to_original(const MobileApp *a, int game)
{
    static const char *const NAME[3][2] = { { "pinball.sav", "dmg_pinball.sav" }, { "suspend.state", "dmg_suspend.state" }, { "quick.state", "dmg_quick.state" } };
    for (int i = 0; i < 3; i++) {
        char p[600], q[600];
        game_path(a, game, NAME[i][0], p, sizeof p);
        game_path(a, game, NAME[i][1], q, sizeof q);
        if (!file_exists(q)) rename(p, q);
    }
}

/* ------------------------------------------------------------------ importing */

/* a message of the import: none during a batch (one message at its end) */
static void say(MobileApp *a, const char *msg, int seconds) { if (!a->batch) ui_toast(&a->ui, msg, seconds); }

/* A ROM (checked here), installed as game `game`'s and started. `base`: the original ROM it was made from by a patch
 * (kept as base.gbc, rom.gbc being the patched game); for a game with colour patches the ROM itself, when it has none. */
static bool install_rom(MobileApp *a, const uint8_t *data, size_t size, bool patched, const uint8_t *base, size_t base_n)
{
    char sha[41];
    pb_sha1_hex(data, size, sha);
    const PbRom *rom = pb_rom_profile(sha);
    bool gen = rom && rom->id == PB_ROM_GENERATIONS;
    int plain = srp_plain_game(data, size), mdg = pb_md_rom(data, size), sng = pb_sn_rom(data, size), agg = pb_ag_rom(data, size);
    int game = agg ? APP_GAME_RUBY : sng ? APP_GAME_BATTLE + sng - SNT_BATTLE : mdg ? APP_GAME_PSYCHO + mdg - MDT_PSYCHO :
               gen ? APP_GAME_GENERATIONS : srp_rom_ok(data, size) ? APP_GAME_SRP : plain ? 2 + plain : APP_GAME_POKEMON;
    if (APP_ASIDE >> game & 1) {
        char msg[96];
        snprintf(msg, sizeof msg, "%s is not supported for now", GAME_NAME[game]);
        say(a, msg, 4);
        return false;
    }
    bool other = !patched && other_kind(a, game, data, size);
    if (other && !(data[0x143] & 0x80)) {
        char b[600];
        game_path(a, game, "base.gbc", b, sizeof b);
        if (write_all(b, data, size)) { say(a, "Original version added: GAME BOY GREEN in SCREEN FILTER plays it", 5); return true; }
    }
    if (a->batch && a->installed[game] && !patched && !other) return true;      /* installed already: left as it is */
    if (a->rom && a->pb && game == a->game && a->rom_size == size && memcmp(a->rom, data, size) == 0) {
        say(a, "This ROM is already installed", 3);
        return true;
    }
    /* checked by starting it, apart (the Mega Drive is one machine, maybe the one played now: its ROM is checked by
     * its header) */
    bool head = md_is_rom(data, size) || sn_is_rom(data, size, NULL) || ag_is_rom(data, size, NULL);     /* the Super Nintendo's and the Game Boy
                                                                             * Advance's too (many machines) */
    Pinball *probe = head ? NULL : (Pinball *)calloc(1, sizeof(Pinball));
    if (!probe && !head) return false;
    int bad = probe ? pb_init(probe, data, size, a->rate) : !mdg && !sng && !agg;
    if (bad && !a->batch) {
        snprintf(a->ui.no_rom_detail, sizeof a->ui.no_rom_detail,
                 "This file is not a ROM Retro Console Pinball Lounge knows (SHA-1 %.12s...). It needs Super Robot Pinball (English patch), "
                 "Pokémon Pinball, US version (USA, Australia), Pokémon Pinball Generations 1.6, Little Mermaid II Pinball Frenzy, "
                 "Kirby's Pinball Land, Revenge of the 'Gator, or on the Mega Drive Psycho Pinball or Devil Crash MD, "
                 "or on the Super Nintendo Battle Pinball, or on the Game Boy Advance Pokémon Pinball Ruby & Sapphire (USA).", sha);
        if (a->pb || a->ui.picker) say(a, patched ? "The patched ROM is not a game Retro Console Pinball Lounge supports" : a->ui.picker ? "This file is not a game Retro Console Pinball Lounge supports" : "This file is not the right ROM", 4);
    }
    if (probe) { pb_free(probe); free(probe); }
    if (bad) return false;

    uint8_t *copy = (uint8_t *)malloc(size);
    if (!copy) return false;
    memcpy(copy, data, size);
    char p[600];
    game_path(a, game, "rom.gbc", p, sizeof p);
    write_all(p, copy, size);
    if (plain) {                                         /* the original ROM, for the patches added later */
        game_path(a, game, "base.gbc", p, sizeof p);
        if (base) write_all(p, base, base_n); else if (!patched && !(other && file_exists(p))) write_all(p, data, size);     /* (other: the original stays) */
    }
    bool behind = game == APP_GAME_POKEMON && a->installed[APP_GAME_GENERATIONS];        /* (not shown: app_shown) */
    if (a->batch || behind) {                           /* installed, not started */
        if (other) saves_to_original(a, game);
        free(copy);
        a->installed[game] = true;
        if (behind) say(a, "Pokémon Pinball kept. Pokémon Pinball Generations is shown in its place", 5);
        else if (!(gen && a->batch_original)) a->batch_added++;
        if (game == APP_GAME_POKEMON) a->batch_original = !behind;
        return true;
    }
    if (a->pb) app_suspend(a);                          /* the game played: kept to come back to */
    sram_flush_now(a);
    if (a->pb) { pb_free(a->pb); free(a->pb); a->pb = NULL; }
    free(a->rom);
    a->rom = copy;
    a->rom_size = size;
    a->installed[game] = true;
    a->original = false;
    if (other) saves_to_original(a, game);
    a->dmg &= ~(1u << game);
    a->game = game;
    a->gen = gen;
    settings_save(a);
    if (!start_game(a, false)) return false;
    char msg[96];
    snprintf(msg, sizeof msg, patched && plain ? "%s installed, with its patch. Have fun!" : "%s installed. Have fun!", GAME_NAME[game]);
    say(a, game == APP_GAME_MERMAID ? "Mermaid II installed. Early support: some graphics are wrong" : msg, 5);
    return true;
}

/* Pokemon Pinball Generations (malloc) if this IPS patch makes it of this ROM, else NULL */
static uint8_t *generations(const uint8_t *us, size_t n, const uint8_t *ips, size_t size, size_t *pn)
{
    *pn = 0;
    uint8_t *gen = ips_apply(us, n, ips, size, pn);
    if (!gen) return NULL;
    char sha[41];
    pb_sha1_hex(gen, *pn, sha);
    const PbRom *r = pb_rom_profile(sha);
    if (r && r->id == PB_ROM_GENERATIONS) return gen;
    free(gen);
    return NULL;
}

/* A patch file opened: for the game its name speaks of, or the one its checksum says, or the only one of the games it
 * can be for. Kept, and applied now when the original ROM is installed, else when it is added. */
static bool import_patch(MobileApp *a, const uint8_t *data, size_t size, const char *name)
{
    /* the patch of Pokemon Pinball Generations (IPS, for the US ROM) */
    if (is_ips(data, size) && a->installed[APP_GAME_POKEMON]) {
        size_t n, pn;
        char p[600];
        game_path(a, APP_GAME_POKEMON, "rom.gbc", p, sizeof p);
        uint8_t *us = read_all(p, &n, 8u << 20), *gen = us ? generations(us, n, data, size, &pn) : NULL;
        free(us);
        if (gen) {                                      /* (in a folder looked at again: installed already) */
            bool ok = (a->batch && a->installed[APP_GAME_GENERATIONS]) || install_rom(a, gen, pn, true, NULL, 0);
            free(gen);
            return ok;
        }
    }
    if (a->batch)                                       /* a patch kept already (the folder looked at again): nothing to do */
        for (int k = 0; k < PATCH_SLOTS; k++) {
            int pg;
            size_t pn;
            uint8_t *pt = patch_load(a, k, &pg, &pn);
            bool same = pt && pn == size && memcmp(pt, data, size) == 0;
            free(pt);
            if (same) return true;
        }
    int want = name_hint(name);
    uint8_t *base[APP_GAMES] = { 0 };
    size_t bn[APP_GAMES] = { 0 };
    int pick = -1, tried = 0;
    for (int g = APP_GAME_MERMAID; g < APP_GAMES; g++) {
        if ((want >= 0 && g != want) || g == APP_GAME_RUBY) continue;
        base[g] = base_rom(a, g, &bn[g]);
        if (!base[g]) continue;
        if (is_bps(data, size)) {                         /* its checksum picks the game */
            size_t on;
            uint8_t *r = patch_for_base(base[g], bn[g], g, data, size, &on);
            if (r) { free(r); pick = g; break; }
        } else { tried++; pick = g; }
    }
    if (want >= 0) pick = base[want] ? want : -1;
    else if (!is_bps(data, size) && tried != 1) pick = -1;      /* IPS: no checksum, so no guess between games */
    bool ok = true;
    if (pick >= 0) {
        size_t on;
        uint8_t *r = patch_for_base(base[pick], bn[pick], pick, data, size, &on);
        if (!r && want < 0 && !a->installed[APP_GAME_POKEMON]) {        /* 4.6: Generations' maybe, its ROM still to come */
            patch_store(a, data, size, -1);
            say(a, "Patch kept. Now add the ROM of its game", 5);
        } else if (!r) {
            say(a, "This patch does not fit the ROM of that game", 5);
            ok = false;
        } else {
            patch_store(a, data, size, pick);
            ok = install_rom(a, r, on, true, base[pick], bn[pick]);
            free(r);
        }
    } else if (want >= 0 || is_bps(data, size) || tried) {
        patch_store(a, data, size, want >= 0 ? want : -1);
        char msg[160];
        snprintf(msg, sizeof msg, want >= 0 ? "Patch kept. Add the original %s ROM and it is applied" : "Patch kept. Add the original ROM of its game and it is applied", want >= 0 ? GAME_NAME[want] : "");
        say(a, msg, 5);
    } else {
        patch_store(a, data, size, -1);
        say(a, "Patch kept. Now add the ROM of its game: Pokémon Pinball, Kirby, Gator or Mermaid", 6);
    }
    for (int g = 0; g < APP_GAMES; g++) free(base[g]);
    return ok;
}

/* A file the player gives: a zip, a patch or a ROM. What it is, is seen from what is in it, never from its extension */
bool app_import_rom_named(MobileApp *a, const uint8_t *data, size_t size, const char *name)
{
    if (size >= 4 && !memcmp(data, "PK\3\4", 4)) {                /* a zip: the game inside it */
        bool any = false, ok = false;                               /* its games first, then its patches */
        for (int pass = 0; pass < 2; pass++)
            for (int k = 0; k < 8; k++) {
                size_t n = 0;
                uint8_t *inner = zip_entry(data, size, pass, k, &n);
                if (!inner) break;
                any = true;
                ok = app_import_rom_named(a, inner, n, name) || ok;
                free(inner);
            }
        if (!any) say(a, "No game file (.gbc, .gb, .gba, .md, .bin, .gen, .sfc, .smc) or patch (.ips, .bps) found in this zip", 4);
        return ok;
    }
    if (is_ips(data, size) || is_bps(data, size)) return import_patch(a, data, size, name);
    int plain = srp_plain_game(data, size);
    if (plain) {                                                    /* a patch kept for this game: applied to the ROM added */
        int game = 2 + plain;
        if (a->batch && a->installed[game]) return install_rom(a, data, size, false, NULL, 0);      /* left as it is, or its other kind added */
        for (int k = PATCH_SLOTS - 1; k >= 0; k--) {
            int pg;
            size_t pn, on;
            uint8_t *pt = patch_load(a, k, &pg, &pn);
            if (!pt) continue;
            uint8_t *r = pg < 0 || pg == game ? patch_for_base(data, size, game, pt, pn, &on) : NULL;
            free(pt);
            if (r) { bool ok = install_rom(a, r, on, true, data, size); free(r); return ok; }
        }
    }
    char sha[41];
    pb_sha1_hex(data, size, sha);
    const PbRom *rom = pb_rom_profile(sha);
    if (rom && rom->id != PB_ROM_GENERATIONS && !a->installed[APP_GAME_GENERATIONS])        /* 4.6: Generations' patch came before the ROM */
        for (int k = PATCH_SLOTS - 1; k >= 0; k--) {
            int pg;
            size_t pn, gn;
            uint8_t *pt = patch_load(a, k, &pg, &pn), *gen = pt && is_ips(pt, pn) ? generations(data, size, pt, pn, &gn) : NULL;
            free(pt);
            if (!gen) continue;
            bool batch = a->batch, ok;
            a->batch = true;                                        /* (the original: installed, not started) */
            ok = install_rom(a, data, size, false, NULL, 0);
            a->batch = batch;
            ok = ok && install_rom(a, gen, gn, true, NULL, 0);
            free(gen);
            return ok;
        }
    return install_rom(a, data, size, false, NULL, 0);
}

bool app_import_rom(MobileApp *a, const uint8_t *data, size_t size) { return app_import_rom_named(a, data, size, NULL); }

/* Whether this game is installed: a folder looked at again leaves it alone */
bool app_has_rom(const MobileApp *a, const uint8_t *data, size_t size)
{
    if (is_ips(data, size) || is_bps(data, size)) return false;      /* a patch is always taken (it is kept, and applied) */
    char sha[41];
    pb_sha1_hex(data, size, sha);
    const PbRom *rom = pb_rom_profile(sha);
    if (!rom && srp_rom_ok(data, size)) return a->installed[APP_GAME_SRP];
    int mdg = pb_md_rom(data, size);
    if (mdg) return a->installed[APP_GAME_PSYCHO + mdg - MDT_PSYCHO] || (APP_ASIDE >> (APP_GAME_PSYCHO + mdg - MDT_PSYCHO) & 1);   /* (put aside: nothing to add) */
    int sng = pb_sn_rom(data, size);
    if (sng) return a->installed[APP_GAME_BATTLE + sng - SNT_BATTLE] || (APP_ASIDE >> (APP_GAME_BATTLE + sng - SNT_BATTLE) & 1);
    if (pb_ag_rom(data, size)) return a->installed[APP_GAME_RUBY];
    int plain = srp_plain_game(data, size);
    if (!rom && plain) return a->installed[2 + plain] && !other_kind(a, 2 + plain, data, size);
    return rom && a->installed[rom->id == PB_ROM_GENERATIONS ? APP_GAME_GENERATIONS : APP_GAME_POKEMON];
}

/* Several files at once: the games are installed, none is started */
void app_batch_begin(MobileApp *a, bool auto_scan)
{
    a->batch = true;
    a->batch_auto = auto_scan;
    a->batch_added = 0;
    a->batch_original = false;
}

/* And one message says how many were new */
void app_batch_end(MobileApp *a)
{
    if (!a->batch) return;
    int n = a->batch_added;
    a->batch = false;
    sync_picker(a);
    if (n > 0) {
        char msg[96];
        const char *from = a->batch_auto ? " from your folder" : "";
        if (n == 1) snprintf(msg, sizeof msg, "1 new game added%s", from);
        else snprintf(msg, sizeof msg, "%d new games added%s", n, from);
        if (!a->pb || a->ui.no_rom) {                    /* no game played: the picker, to choose one */
            a->ui.no_rom = false;
            a->ui.picker = true;
            a->ui.picker_hot = -1;
        }
        ui_toast(&a->ui, msg, 5);
    } else if (!a->batch_auto) {
        ui_toast(&a->ui, "No new game found there (games installed already are kept as they are)", 5);
    }
}

/* the game chosen on the picker: the one played is suspended (it is found again as it was), the
 * chosen one resumed */
static void pick_game(MobileApp *a, int game)
{
    char p[600];
    size_t n;
    uint8_t *d = a->installed[game] && a->dmg >> game & 1 ? first_kind(a, game, &n) : NULL;
    bool original = d != NULL;
    game_path(a, game, "rom.gbc", p, sizeof p);
    if (!d) d = a->installed[game] ? read_all(p, &n, 8u << 20) : NULL;
    if (!d) { ui_toast(&a->ui, "That game is not installed: open its ROM with Retro Console Pinball Lounge", 4); return; }
    if (a->pb) app_suspend(a);
    if (a->pb) { pb_free(a->pb); free(a->pb); a->pb = NULL; }
    free(a->rom);
    a->rom = d;
    a->rom_size = n;
    a->game = game;
    a->original = original;
    a->gen = game == APP_GAME_GENERATIONS;
    settings_save(a);
    ui_open_menu(&a->ui, false);
    if (start_game(a, true)) ui_toast(&a->ui, GAME_NAME[game], 2);
}

/* the look just chosen wants the other ROM of this game: it is played, from where it was left (the one played till now is kept too) */
static void change_kind(MobileApp *a)
{
    bool want = a->dmg >> a->game & 1;
    if (!two_kinds(a->game) || want == a->original) return;
    if (want) {
        size_t n;
        uint8_t *d = first_kind(a, a->game, &n);
        if (!d) {                                       /* (or the ROM played is the original already) */
            if (a->rom && a->rom_size > 0x143 && a->rom[0x143] & 0x80) ui_toast(&a->ui, "Add the original ROM too, to play it without its colours", 4);
            return;
        }
        free(d);
    }
    bool menu = a->ui.menu_open;
    pick_game(a, a->game);
    if (menu) ui_open_menu(&a->ui, true);
    if (a->pb) ui_toast(&a->ui, want ? "Original Game Boy version" : "Colour version", 3);
}

/* back to the picker (the menu entry CHANGE GAME): the game played is suspended */
static void open_picker(MobileApp *a)
{
    if (a->pb) { app_suspend(a); pb_free(a->pb); free(a->pb); a->pb = NULL; }
    ui_open_menu(&a->ui, false);
    sync_picker(a);
    a->ui.picker_current = app_shown(a, a->game) ? a->game : -1;
    a->ui.picker_hot = -1;
    a->ui.picker = true;
    a->ui.no_rom = false;
}

bool app_has_game(const MobileApp *a) { return a->pb != NULL; }

bool app_running(const MobileApp *a) { return a->pb && !a->ui.menu_open; }

void app_layout(MobileApp *a, int w, int h) { ui_layout(&a->ui, w, h); }

void app_touch(MobileApp *a, int action, int id, float x, float y) { ui_touch(&a->ui, action, id, x, y); }

void app_set_pad(MobileApp *a, uint8_t b) { ui_set_external_buttons(&a->ui, b); }

/* The parts of the screen the phone keeps (camera, rounded corners, its own bars) */
void app_set_insets(MobileApp *a, int top, int bottom, int left, int right, int corner)
{
    ui_set_insets(&a->ui, top, bottom, left, right, corner);
}

/* The phone's back key: the menu, or out of it */
void app_back(MobileApp *a)
{
    if (a->ui.picker) return;                           /* the picker: no menu there */
    if (a->ui.menu_open && a->ui.board_open) { a->ui.board_open = false; return; }
    if (a->ui.menu_open && a->ui.about_open) { a->ui.about_open = false; a->ui.about_page = 0; return; }   /* ABOUT: the menu again */
    ui_open_menu(&a->ui, !a->ui.menu_open);
    if (a->ui.menu_open) a->ui.menu_sel = 0;          /* keys: the first entry is selected */
}

/* The strongest hit of the ball since the last call; none twice */
bool app_take_feel(MobileApp *a, PbFeel *f)
{
    *f = a->feel;
    a->feel = (PbFeel){ PB_FEEL_NONE, 0, 0 };
    return f->kind != PB_FEEL_NONE;
}

/* What a key touched should feel like; none twice */
int app_take_haptic(MobileApp *a)
{
    int h = a->ui.haptic;
    a->ui.haptic = UI_HAPTIC_NONE;
    return a->ui.vibration ? h : UI_HAPTIC_NONE;
}

/* ------------------------------------------------------------------ frames and audio */

#ifdef PNS_TEST
/* Tests only: sends a game of Pokemon Pinball into a bonus stage */
void app_test_command(MobileApp *a, const char *cmd)
{
    int n;
    if (sscanf(cmd, "bonus %d", &n) == 1) a->test_bonus = n;
}

/* as tools/uisim's bonus:N, once the ball is in the bottom half of a table */
#define PBR (a->pb->rom)
/* Tests only: done as soon as the game can */
static void test_step(MobileApp *a)
{
    if (a->pb->srp || a->pb->md || a->pb->sn || a->pb->ag) { a->test_bonus = 0; return; }
    GBC *g = &a->pb->g;
    uint8_t st = gbc_read(g, W_CurrentStage);
    if (gbc_read(g, W_CurrentScreen) == SCREEN_PINBALL_GAME && pb_stage_table(a->pb, st) >= 0 && (st & 1) &&
        !gbc_read(g, W_InSpecialMode) && gbc_read(g, W_PinballIsVisible) && !gbc_read(g, W_GoingToBonusStage)) {
        gbc_write(g, W_GoingToBonusStage, 1);
        gbc_write(g, W_MoveToNextScreenState, 1);
        gbc_write(g, W_NextStage, (uint8_t)a->test_bonus);
        a->test_bonus = 0;
    }
}
#undef PBR
#endif

#ifdef APP_PROF
/* tools (uisim perf): milliseconds spent in the game's frames, the picture (the filter of its
 * flicker, the composition of its background) */
double app_prof[3];
/* A clock in ms, for the measures of a build with PNS_PROF */
static double prof_now(void)
{
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}
#define PROF(i, stmt) do { double t0_ = prof_now(); stmt; app_prof[i] += prof_now() - t0_; } while (0)
#else
#define PROF(i, stmt) stmt
#endif

/* A frame of the game: buttons in; sound, picture and hits out */
void app_run_frame(MobileApp *a)
{
    if (!app_running(a)) return;
    screen_context(&a->scr, a->pb, &a->ui);
#ifdef PNS_TEST
    if (a->test_bonus) test_step(a);
#endif
    screen_rows(&a->scr, a->pb, &a->ui);
    PROF(0, pb_run_frame(a->pb, ui_buttons(&a->ui)));
    run_step(a, ui_buttons(&a->ui));
    ui_ran(&a->ui);
    a->frame_seq++;
    PROF(1, screen_new_picture(&a->scr, a->pb, &a->ui));
    int16_t tmp[4096];
    int n;
    while ((n = pb_audio(a->pb, tmp, 2048)) > 0) {
        if (!a->ui.sound) continue;
        uint32_t w = atomic_load_explicit(&a->ring_w, memory_order_relaxed);
        uint32_t r = atomic_load_explicit(&a->ring_r, memory_order_acquire);
        uint32_t room = APP_RING - (w - r);
        if ((uint32_t)n > room) n = (int)room;       /* far ahead of the sound card: drop */
        for (int i = 0; i < n; i++) {
            uint32_t k = (w + (uint32_t)i) & (APP_RING - 1);
            a->ring[k * 2] = tmp[i * 2];
            a->ring[k * 2 + 1] = tmp[i * 2 + 1];
        }
        atomic_store_explicit(&a->ring_w, w + (uint32_t)n, memory_order_release);
    }
    PbFeel f = pb_feel(a->pb);
    if (f.kind && a->ui.vibration == UI_VIBRATION_LIGHT) {
        if (f.kind == PB_FEEL_TAP && f.strength < 90) f.kind = PB_FEEL_NONE;
        f.strength = (uint8_t)(f.strength / 2);
    }
    if (f.kind && a->ui.vibration && (f.kind > a->feel.kind || (f.kind == a->feel.kind && f.strength > a->feel.strength))) a->feel = f;
}

/* Silence added until this much sound waits: after a pause, room for the sound card */
void app_audio_pad(MobileApp *a, uint32_t level)
{
    uint32_t w = atomic_load_explicit(&a->ring_w, memory_order_relaxed);
    uint32_t r = atomic_load_explicit(&a->ring_r, memory_order_acquire);
    if (level > APP_RING / 2) level = APP_RING / 2;
    if (w - r >= level) return;
    for (uint32_t i = w - r; i < level; i++) {
        uint32_t k = (r + i) & (APP_RING - 1);
        a->ring[k * 2] = a->ring[k * 2 + 1] = 0;
    }
    atomic_store_explicit(&a->ring_w, r + level, memory_order_release);
}

/* That much of the sound waiting is thrown away: too late to be heard in time */
void app_audio_drop(MobileApp *a, uint32_t frames)
{
    atomic_store_explicit(&a->ring_drop, frames, memory_order_release);    /* done by the audio thread */
}

/* The sound a little faster or slower, to stay in step with the device's (pacing.h) */
void app_set_audio_rate(MobileApp *a, double rate)
{
    if (a->pb) pb_set_audio_rate(a->pb, rate);
}

/* How much sound waits to be heard */
uint32_t app_audio_queued(MobileApp *a)
{
    return atomic_load_explicit(&a->ring_w, memory_order_acquire) - atomic_load_explicit(&a->ring_r, memory_order_acquire);
}

/* LOW PASS FILTER (4.9 on the handhelds, 5.7 everywhere and LIGHT at first: the user's wish, "a bit of the top end taking off"): the
 * highs softened, 6 dB an octave. It is the Mega Drive core's own (src/md/gpgx/system.c, off there: only that console would have it),
 * on the sound of every game: LIGHT is its usual 60%, from about 4 kHz on, STRONG 80%, from about 1.7 kHz. What is under that keeps
 * its loudness, and nothing can be louder than it was. On the sound card's thread */
static void low_pass(MobileApp *a, int16_t *s, int n)
{
    static const int KEEP[3] = { 0, 19661, 26214 };         /* of 32768: what stays of the sample before */
    const int keep = KEEP[atomic_load_explicit(&a->soft, memory_order_relaxed)];
    int32_t *y = a->soft_y;                                 /* (12 bits more: a quiet sound does not stick) */
    if (!keep) { if (n > 0) for (int c = 0; c < 2; c++) y[c] = s[(n - 1) * 2 + c] * 4096; return; }     /* (turned on later: from where the sound is) */
    for (int i = 0; i < n * 2; i++) {
        int32_t x = s[i] * 4096;
        y[i & 1] = (int32_t)(x + ((int64_t)y[i & 1] - x) * keep / 32768);
        s[i] = (int16_t)((y[i & 1] + 2048) >> 12);
    }
}

/* Called by the device's sound thread: the next `frames` of sound; silence for what is missing */
int app_audio_pull(MobileApp *a, int16_t *out, int frames)
{
    uint32_t r = atomic_load_explicit(&a->ring_r, memory_order_relaxed);
    uint32_t w = atomic_load_explicit(&a->ring_w, memory_order_acquire);
    if (atomic_exchange_explicit(&a->ring_flush, false, memory_order_acq_rel)) r = w;
    uint32_t drop = atomic_exchange_explicit(&a->ring_drop, 0, memory_order_acq_rel);
    if (drop) r += drop < w - r ? drop : w - r;
    uint32_t avail = w - r;
    int n = (uint32_t)frames < avail ? frames : (int)avail;
    for (int i = 0; i < n; i++) {
        uint32_t k = (r + (uint32_t)i) & (APP_RING - 1);
        out[i * 2] = a->ring[k * 2];
        out[i * 2 + 1] = a->ring[k * 2 + 1];
    }
    if (n < frames) memset(out + n * 2, 0, (size_t)(frames - n) * 4);     /* underrun: silence */
    atomic_store_explicit(&a->ring_r, r + (uint32_t)n, memory_order_release);
    low_pass(a, out, frames);
    return n;
}

/* ------------------------------------------------------------------ the game's key configuration */

/* The touch keys press the buttons of the game's default key configuration: another one, made in
 * the game or kept by a cartridge save, is put back (pb_fix_key_config), and out of a game the
 * game is restarted, so that it writes its own defaults in the cartridge save. */
static void keys_guard(MobileApp *a)
{
    if (!a->pb) return;
    int r = pb_fix_key_config(a->pb);
    if (!r) return;
    sram_flush_now(a);
    if (r == 2) start_game(a, false);
    ui_toast(&a->ui, "Game key config reset to the defaults", 4);
}

/* ------------------------------------------------------------------ menu, timers */

/* Once a picture, before the frame: what the menu asked for, the messages, the files to write */
void app_update(MobileApp *a, double now)
{
    a->now = now;
    a->ui.now = now;
    /* VIEW does something when the table is taller than the screen's shape (with some room: the controls) */
    {
        int lw = 0, lh = 0;
        if (a->pb) pb_layout_size(a->pb, &lw, &lh);
        a->ui.view_ok = lw > 0 && lh > 0 && a->ui.W > 0 && (float)lh / lw > 0.8f * (float)a->ui.H / a->ui.W &&
                        !a->ui.flippad;                 /* FLIPPAD: always the width (3.0) */
        a->ui.walls_ok = a->pb && (pb_is_kirby(a->pb) || pb_is_gator(a->pb));   /* the tables whose walls tile (3.0) */
    }
    int act = ui_take_action(&a->ui);
    if (act >= UI_ACT_PICK_GAME && act < UI_ACT_PICK_GAME + APP_GAMES) {
        pick_game(a, act - UI_ACT_PICK_GAME);
        act = UI_ACT_NONE;
    }
    switch (act) {
    case UI_ACT_ADD_GAME: a->pick_request = true; break;
    case UI_ACT_ADD_FOLDER: a->folder_request = true; break;
    case UI_ACT_OPEN_MENU: ui_open_menu(&a->ui, true); break;
    case UI_ACT_RESUME: ui_open_menu(&a->ui, false); break;
    case UI_ACT_QUICKSAVE:
        if (!a->pb) { ui_toast(&a->ui, "No game running", 3); break; }
        ui_open_menu(&a->ui, false);
        ui_toast(&a->ui, state_save(a, "quick.state") ? "Quick save made" : "Quick save failed", 3);
        break;
    case UI_ACT_QUICKLOAD:
        if (!a->pb) { ui_toast(&a->ui, "No game running", 3); break; }
        ui_open_menu(&a->ui, false);
        if (state_load(a, "quick.state")) {
            a->run = (ScoreRun){ .best = pb_score(a->pb), .spoiled = pb_score(a->pb) > 0 };        /* (board.h) */
            ui_toast(&a->ui, "Quick save loaded", 3);
        } else ui_toast(&a->ui, "No quick save yet", 3);
        break;
    case UI_ACT_TOGGLE_VIBRATION:
        a->ui.vibration = a->ui.vibration == UI_VIBRATION_FULL ? UI_VIBRATION_LIGHT : a->ui.vibration ? UI_VIBRATION_OFF : UI_VIBRATION_FULL;
        a->vibration_test = a->ui.vibration != UI_VIBRATION_OFF;            /* a pulse: the player feels whether it works */
        settings_save(a);
        break;
    case UI_ACT_TOGGLE_SOUND:
        a->ui.sound = !a->ui.sound;
        a->sound_changed = true;
        settings_save(a);
        break;
    case UI_ACT_NEXT_SOFT:
        a->ui.soft = (a->ui.soft + 1) % 3;
        atomic_store(&a->soft, a->ui.soft);
        settings_save(a);
        break;
    case UI_ACT_TOGGLE_MOTION:
        a->ui.motion = !a->ui.motion;
        a->motion_lent = false;
        settings_save(a);
        break;
    case UI_ACT_NEXT_FILTER:
        if (!a->pb) break;
        a->ui.filter = ui_filter_next(a->ui.filter, a->ui.tv, two_kinds(a->game));
        if (a->ui.filter == UI_FILTER_DMG) a->dmg |= 1u << a->game;
        else { a->dmg &= ~(1u << a->game); a->filter[a->ui.tv] = a->ui.filter; }
        change_kind(a);
        settings_save(a);
        break;
    case UI_ACT_NEXT_TOUCH:
        a->ui.touch_mode = (a->ui.touch_mode + 1) % UI_TOUCHES;
        settings_save(a);
        break;
    case UI_ACT_TOGGLE_VIEW:                           /* WHOLE TABLE, FULL WIDTH: this game's */
        if (!a->ui.view_ok) { ui_toast(&a->ui, a->ui.flippad ? "FLIPPAD always fills the width" : "The whole table already fits", 2); break; }
        a->ui.full_width = !a->ui.full_width;
        a->ui.wcam = -1;
        a->wide = (a->wide & ~(1u << a->game)) | (a->ui.full_width ? 1u << a->game : 0);
        a->wide_set |= 1u << a->game;
        if (a->pb) pb_set_full_width(a->pb, a->ui.full_width || a->ui.flippad);
        settings_save(a);
        break;
    case UI_ACT_TOGGLE_SIDES:
        if (!ui_has_sides(&a->ui)) { ui_toast(&a->ui, "The table already fills the width", 2); break; }
        {   /* BLANK, WALLS (where they tile) or FRAME (elsewhere), BLUR, CONSOLE (Game Boy), BLANK... */
            int sd = nd_sides_for(a->ui.sides, a->ui.walls_ok, a->ui.tv);
            a->ui.sides = sd == ND_SIDES_BLANK ? (a->ui.walls_ok ? ND_SIDES_WALLS : ND_SIDES_FRAME)
                        : sd == ND_SIDES_BLUR ? (a->ui.tv ? ND_SIDES_BLANK : ND_SIDES_CONSOLE) : sd == ND_SIDES_CONSOLE ? ND_SIDES_BLANK : ND_SIDES_BLUR;
        }
        settings_save(a);
        break;
    case UI_ACT_TOGGLE_CONTROLS:                       /* SHOWN, HIDDEN, FLIPPAD */
        if (a->ui.flippad) a->ui.flippad = a->ui.hide_controls = false;
        else if (a->ui.hide_controls) {
            a->ui.flippad = true;
            if (a->motion_lent) a->ui.motion = a->motion_lent = false;
        } else {                                       /* 4.4: with no pad to press, the phone moved nudges the table (MOTION TILT, that the menu still sets) */
            a->ui.hide_controls = true;
            a->motion_lent = !a->ui.motion;
            a->ui.motion = true;
        }
        a->ui.wcam = -1;
        if (a->pb) pb_set_full_width(a->pb, a->ui.full_width || a->ui.flippad);
        settings_save(a);
        break;
    case UI_ACT_NEXT_PAD_EDGE:                         /* AUTO, +2 .. +6 MM, -6 .. -2 MM, AUTO */
        a->ui.pad_adj = a->ui.pad_adj >= UI_PAD_ADJ_MAX ? -UI_PAD_ADJ_MAX : a->ui.pad_adj + 2;
        a->ui.wcam = -1;
        settings_save(a);
        break;
    case UI_ACT_NEXT_GAME:
        open_picker(a);
        break;
    case UI_ACT_BOARD:
        a->ui.board_title = GAME_NAME[a->game];
        board_open(a);
        break;
    case UI_ACT_NAME: a->name_request = true; break;
    case UI_ACT_ABOUT:
        a->ui.about_open = true;
        a->ui.about_page = 0;
        a->ui.menu_hot = -1;
        break;
    case UI_ACT_RESET:
        ui_open_menu(&a->ui, false);
        if (a->rom) {
            run_end(a);
            sram_flush_now(a);
            char p[600];
            game_path(a, a->game, "suspend.state", p, sizeof p);
            remove(p);
            start_game(a, false);
            ui_toast(&a->ui, "Game restarted", 2);
        }
        break;
    case UI_ACT_QUIT:
        ui_open_menu(&a->ui, false);
        a->quit = true;
        break;
    default:
        break;
    }
    if (a->pb && now >= a->next_sav_check) {
        a->next_sav_check = now + 1.0;
        keys_guard(a);
        sram_flush(a);
    }
}

/* The app may be stopped from here on: the game as it is, its save and the settings are written */
void app_suspend(MobileApp *a)
{
    if (!a->pb) return;
    sram_flush_now(a);                                  /* everything now: the app may stop */
    bool async = a->io_async;
    a->io_async = false;
    state_save(a, "suspend.state");
    run_save(a);
    settings_save(a);
    size_t n;
    uint8_t *m = pb_table_memo(a->pb, &n, false);       /* 3.0: the streamed table's picture, if it has new lines */
    if (m) {
        char p[600];
        game_path(a, a->game, "table.map", p, sizeof p);
        write_all(p, m, n);
        free(m);
    }
    a->io_async = async;
}

void app_build(MobileApp *a, UiList *l) { screen_build(&a->scr, a->pb, &a->ui, l); }

const uint32_t *app_frame(MobileApp *a, int *w, int *h, int *stride) { return screen_frame(&a->scr, a->pb, &a->ui, w, h, stride); }
