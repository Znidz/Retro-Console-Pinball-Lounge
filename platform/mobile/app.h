/*
 * app.h - logic of the mobile version, independent of the platform: the ROM (import,
 * storage), save data, suspend/resume, quick saves, settings, the in-app menu, the
 * audio ring buffer. The Android glue (and the Linux test tool) drive it.
 */
#ifndef PB_APP_H
#define PB_APP_H

#include "ui.h"
#include "screen.h"
#include "../../src/game/pinball.h"
#include <stdatomic.h>

#define APP_RING 32768              /* audio ring, stereo frames (power of two; room for the peaks of a
                                     * card that takes its samples late, Bluetooth: see pacing.h) */

/* A file to write, handed to the writer thread of the platform (app_io_run): the storage can
 * take tens of milliseconds (fsync), which the game thread must never wait for. */
/* the games of the app, each with its own ROM and saves */
enum { APP_GAME_POKEMON = 0, APP_GAME_GENERATIONS = 1, APP_GAME_SRP = 2,
       APP_GAME_MERMAID = 3, APP_GAME_KIRBY = 4, APP_GAME_GATOR = 5,       /* these three: srp_plain_game + 2 */
       APP_GAME_PSYCHO = 6, APP_GAME_DEVIL = 7, APP_GAME_DRAGON = 8, APP_GAME_CRUE = 9,     /* the Mega Drive's: pb_md_rom + 5 */
       APP_GAME_BATTLE = 10, APP_GAME_JAKI = 11, APP_GAME_DREAMS = 12, APP_GAME_FANTASIES = 13,           /* the Super Nintendo's: pb_sn_rom + 9 */
       APP_GAME_RUBY = 14,          /* 4.2: the Game Boy Advance's: Pokemon Pinball Ruby & Sapphire */
       APP_GAMES };

/* 3.8: put aside (the user's wish: fewer games, done well). Their code stays, and their numbers and files; the app does not
 * list them, start them or add them. To work on them: make ALL_GAMES=1 */
#ifdef APP_ALL_GAMES
#define APP_ASIDE 0u
#else
#define APP_ASIDE ((1u << APP_GAME_DRAGON) | (1u << APP_GAME_CRUE) | (1u << APP_GAME_JAKI) | (1u << APP_GAME_DREAMS) | \
                   (1u << APP_GAME_FANTASIES))
#endif

/* 5.0: a game being played, for the leaderboard: its best score so far, presses of a flipper, a quick save loaded; the flippers held in the last frame */
typedef struct { int64_t best; int keys; bool spoiled; uint8_t was; } ScoreRun;
enum { NET_NONE = 0, NET_SEND, NET_LOOK };

typedef struct {
    _Atomic int state;              /* 0: free, 1: waiting for the writer */
    bool failed;                    /* the last write failed (it is done again) */
    char path[600];
    size_t size;
    uint8_t data[0x8000];
} AppWrite;

typedef struct {
    Pinball *pb;                    /* NULL until a valid ROM is known */
    uint8_t *rom;
    size_t rom_size;
    int game;                       /* the game played: APP_GAME_* */
    bool gen;                       /* game == APP_GAME_GENERATIONS (kept for the tools) */
    bool installed[APP_GAMES];      /* the ROMs installed, by APP_GAME_* */
    uint32_t wide;                  /* VIEW: FULL WIDTH, by game (bit APP_GAME_*) */
    uint32_t dmg;                   /* 4.0: the games (bits, APP_GAME_*) with the green screen: the original ROM, not the one with a colour patch */
    bool original;                  /* that ROM is played: its saves have names of their own */
    int filter[2];                  /* 4.0: UI_FILTER_*: for the Game Boy's games, for those of a television (pb_on_tv) */
    uint32_t wide_set;              /* the games whose VIEW the player chose (the others: APP_WIDE_DEFAULT) */
    Ui ui;
    char dir[512];                  /* private storage of the app */
    uint32_t rate;
    double now;
    uint8_t sav_last[0x8000];
    size_t sav_last_size;
    double next_sav_check;
    /* audio: produced by app_run_frame, consumed by the audio thread. ring_w is only written
     * by the game thread, ring_r only by the audio thread; the game thread asks for the
     * waiting samples to be dropped (new game) with ring_flush. */
    int16_t ring[APP_RING * 2];
    _Atomic uint32_t ring_w, ring_r;
    atomic_bool ring_flush;
    _Atomic uint32_t ring_drop;     /* frames for the audio thread to skip (app_audio_drop) */
    atomic_int soft;                /* LOW PASS FILTER: 0 off, 1 light, 2 strong */
    int32_t soft_y[2];              /* its last sample, left and right, 12 bits more (the audio thread's) */
    bool motion_lent;               /* 4.4: MOTION TILT came on with the controls hidden: off again after them */
    PbFeel feel;                    /* 4.5: the strongest thing felt since app_take_feel, for the platform */
    bool vibration_test;            /* VIBRATION turned on: the platform makes a pulse */
    bool quit;                      /* the player chose "QUIT" */
    bool pick_request;              /* ADD A GAME: the platform opens its file picker (the file comes back to app_import_rom) */
    bool folder_request;            /* ADD A FOLDER: the platform opens its folder picker (app_batch_begin, the files, app_batch_end) */
    /* a batch of files (a folder, several files chosen): each game found is installed, none started, and one message
     * says what was added at the end. A game installed already is left as it is; a file that is no game is skipped. */
    bool batch, batch_auto;
    int batch_added;
    bool batch_original;            /* Pokemon Pinball is one of them: not counted if Generations comes with it (app_shown) */
    bool sound_changed;             /* the platform must open/close its audio stream */
    NdScreen scr;                   /* the whole screen, one picture (screen.h) */
    uint32_t frame_seq;
    /* files written by the writer thread of the platform: io_async set, io_wake wakes it */
    AppWrite io[2];
    bool io_async;
    void (*io_wake)(void);
    /* 5.0: the online leaderboard (board.h) */
    ScoreRun run;                   /* the game being played */
    int64_t unsent[APP_GAMES];      /* each game's best score that has not been sent */
    int64_t ended;                  /* a game just ended with this score, for a front-end that shows it (it sets 0) */
    bool told, look;                /* said once that a NAME is needed; the board was asked for */
    int net, net_game;              /* what the platform is asking the server (NET_*), for which game */
    int64_t net_score;
    double net_next;                /* no sending before this time */
    bool name_request;              /* NAME: the platform asks for one (app_set_name) */
    int test_bonus;                 /* test builds: bonus stage asked for (app_test_command) */
} MobileApp;

/* VIEW: FULL WIDTH at first for Devil Crash (its table and panel) and Dragon's Revenge (tall for its width) */
#define APP_WIDE_DEFAULT ((1u << APP_GAME_PSYCHO) | (1u << APP_GAME_BATTLE) | (1u << APP_GAME_DEVIL) | (1u << APP_GAME_DRAGON) | \
                          (1u << APP_GAME_CRUE) | (1u << APP_GAME_JAKI))   /* Psycho: 3.0; Jaki Crush: 3.5 */

int  app_init(MobileApp *a, const char *dir, uint32_t sample_rate);
void app_free(MobileApp *a);
/* a ROM opened with the app: the US Pokemon Pinball, Pokemon Pinball Generations 1.6, or the IPS patch
 * of Generations (applied to the US ROM installed) */
bool app_import_rom(MobileApp *a, const uint8_t *data, size_t size);
/* the same, with the file's name (a patch file is for the game its name speaks of); IPS and BPS patches are kept and applied
 * to the original ROM of their game, now or when it is added */
bool app_import_rom_named(MobileApp *a, const uint8_t *data, size_t size, const char *name);
/* the game of this ROM (or of this patch of Generations) is installed already */
bool app_has_rom(const MobileApp *a, const uint8_t *data, size_t size);
/* a batch of files (see MobileApp.batch); auto_scan: the folder chosen before, looked at again as the app starts (says
 * nothing when nothing is new) */
void app_batch_begin(MobileApp *a, bool auto_scan);
void app_batch_end(MobileApp *a);
/* 4.6: the game is installed and offered to play: not Pokemon Pinball where Generations is, which has its two tables and two more (the
 * user's wish). Its ROM and its saves stay: the patch of Generations is applied to that ROM */
bool app_shown(const MobileApp *a, int game);
bool app_has_game(const MobileApp *a);
bool app_running(const MobileApp *a);           /* game loaded and not in the menu */
void app_layout(MobileApp *a, int width, int height);
void app_touch(MobileApp *a, int action, int id, float x, float y);
void app_set_pad(MobileApp *a, uint8_t buttons);
void app_back(MobileApp *a);                    /* back key: opens / closes the menu */
void app_run_frame(MobileApp *a);
void app_update(MobileApp *a, double now);      /* menu actions, periodic saves */
void app_suspend(MobileApp *a);                 /* going to background: save everything */
/* 4.5: what the ball hit since the last call (pb_feel), as strong as VIBRATION says; false: nothing */
bool app_take_feel(MobileApp *a, PbFeel *f);
int  app_take_haptic(MobileApp *a);             /* feedback requested by the UI (UI_HAPTIC_*) */
/* screen under the system (camera cut-out), radius of the rounded corners of the screen */
void app_set_insets(MobileApp *a, int top, int bottom, int left, int right, int corner);
uint32_t app_audio_queued(MobileApp *a);
void app_audio_pad(MobileApp *a, uint32_t level);             /* silence up to `level` waiting frames */
void app_audio_drop(MobileApp *a, uint32_t frames);           /* the oldest frames waiting skipped */
void app_set_audio_rate(MobileApp *a, double rate);           /* see pb_set_audio_rate */
void app_io_run(MobileApp *a);                                /* the writer thread: the files waiting */
void app_io_wait(MobileApp *a);                               /* until they are written (before a save) */
int  app_audio_pull(MobileApp *a, int16_t *out, int frames);   /* audio thread */
/* 5.0: the leaderboard, see board.h */
void app_set_name(MobileApp *a, const char *name);
void app_score_sent(MobileApp *a, int game);
void app_score_url(const MobileApp *a, int game, char *out, size_t n);
bool app_take_net(MobileApp *a, char *url, size_t un, char *body, size_t bn);
void app_net_done(MobileApp *a, int status, const char *text);
void app_build(MobileApp *a, UiList *list);
/* the picture to show: the whole screen, in the pixels of the game (design.h) */
const uint32_t *app_frame(MobileApp *a, int *w, int *h, int *stride);
#ifdef PNS_TEST
/* test builds only (the APK for the Android emulator of the PC, tools/emu.sh): "bonus N" sends
 * the ball to the bonus stage N the next time it is on a table, as the slot's reward */
void app_test_command(MobileApp *a, const char *cmd);
#endif

#endif
