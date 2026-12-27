/*
 * design.h - the screen of the Android version ("New Design"): one picture in the pixels of
 * the game, as wide as the game (the table at its original width, 160 pixels).
 *
 * The game is shown as wide as the screen; nothing is added on its left and right. The tables
 * are at the top; the screens of the Game Boy's size (title, menus, Pokedex, high scores, bonus
 * stages) are centred in the part of the screen above the controls. Around the game, what it
 * shows continues, made of its own graphics:
 *   - the Red and Blue tables: the frame of the table closes under the status bar (lines,
 *     rivets or screws, the funnel of the drain, the launch lane of the Blue table);
 *   - the bonus stages: their background pattern above and below, the drain lane below, drawn
 *     with the stage's own tiles and palettes (so they fade with it);
 *   - the other screens: their background colour, above and below.
 * Over it, at the bottom, the controls in the colours of the table played (the blue keys of the Red
 * table, the green ones of the Blue table, the gold and navy ones of the Gold and Silver tables of
 * Generations), on the table and in its bonus stages; the grey keys of the menus (B, A, directional
 * pad) everywhere else. 2.8 (after an idea of Gianchy3000, issue 3 of the project): two large flipper
 * keys, each one the whole quarter of the screen beside the pad, under the game; during a game the pad
 * is a "T" (the up arm, the bar of TILT with its left and right arrows), MENU and START under its bar,
 * away from the thumbs; in the menus of the game, a whole directional pad, MENU and START under it.
 * SELECT is the centre of the directional pad (on the table, the upper tilt is the up arm and TILT).
 * 2.9 (the user's designs): the keys a little smaller (40 pixels), level with the middle of the pad,
 * the game's own flipper in them (its tiles in the ROM), the screws of the Blue table beside the up arm;
 * a finger presses a key only on its picture; the controls can be hidden during a game (MENU and START
 * stay).
 */
#ifndef PB_DESIGN_H
#define PB_DESIGN_H

#include <stdbool.h>
#include <stdint.h>
#include "../../src/game/pinball.h"

#define ND_HOLE   0x01000000u
#define ND_W      160                  /* width of the game: the canvas is as wide as it */
/* SIDES: beside a picture narrower than the screen (3.0): black, its walls continued (the tables whose walls tile: Kirby,
 * Gator), a frame made in its colours (the others), a blurred copy of it */
enum { ND_SIDES_BLANK = 0, ND_SIDES_BLUR = 1, ND_SIDES_FRAME = 2, ND_SIDES_WALLS = 3,
       ND_SIDES_CONSOLE = 4,    /* 4.0: the case of a handheld console (shell.h), for the Game Boy's games */
       ND_SIDES_N = 5 };
/* the one a game gets: WALLS where its walls tile, FRAME elsewhere (each in the other's place) */
static inline int nd_sides_for(int sides, bool walls_ok, bool tv)
{
    if (sides == ND_SIDES_CONSOLE && tv) return ND_SIDES_BLUR;
    if (sides == ND_SIDES_WALLS && !walls_ok) return ND_SIDES_FRAME;
    if (sides == ND_SIDES_FRAME && walls_ok) return ND_SIDES_WALLS;
    return sides;
}

#define ND_MAX_W  1024                 /* canvas size limits (game pixels) */
#define ND_MAX_H  1024

enum { ND_LFLIP = 0, ND_RFLIP, ND_PAD, ND_MENU, ND_START, ND_NBTN };
/* what continues the game below it */
enum { ND_SCENE_SCREEN = 0, ND_SCENE_RED, ND_SCENE_BLUE, ND_SCENE_STAGE };

/* directions of the pad (as the Game Boy buttons) */
#define ND_DIR_RIGHT 0x01
#define ND_DIR_LEFT  0x02
#define ND_DIR_UP    0x04
#define ND_DIR_DOWN  0x08

/* the controls' pictures, under the canvas in the image given to the renderer (nd_render_controls): their rows, after one
 * that repeats the canvas's last (its smoothed edge) */
#define ND_STRIP_H   70

/* Game Boy buttons, as the joypad bits of the emulator (GBC_*) */
#define ND_GB_A      0x01
#define ND_GB_B      0x02
#define ND_GB_SELECT 0x04
#define ND_GB_START  0x08
#define ND_GB_RIGHT  0x10
#define ND_GB_LEFT   0x20
#define ND_GB_UP     0x40
#define ND_GB_DOWN   0x80

typedef struct { int x, y, w, h; } NdRect;

typedef struct {
    int sw, sh;                        /* screen (pixels) */
    float scale;                       /* screen pixels per canvas pixel */
    /* the controls (3.1): laid out and drawn in pixels of their own, cs screen pixels each whatever the game's are: the
     * same size, at the same place, in every game and on all its screens; dw x db: the screen in those pixels (db: down to
     * a bottom cut-out) */
    float cs;
    int dw, db;
    int cw, ch;                        /* canvas (game pixels), covering the screen */
    int vh;                            /* its whole rows on screen (the last one can be cut) */
    int bottom;                        /* the controls end there (above a bottom cut-out) */
    int gx, gy, gw, gh;                /* the game image in the canvas */
    int corner;                        /* rounded corners of the screen (canvas pixels) */
    int scene;                         /* ND_SCENE_*: the panel of a table, a stage, a screen */
    int play_h;                        /* the game is touched from the top down to there; the controls below */
    bool tee;                          /* during a game: the pad is a "T" (no down arm), MENU and START under its bar */
    bool hidden;                       /* the controls hidden during a game (2.9): MENU and START only, at the bottom */
    bool corners;                      /* 4.4: hidden by the player's choice (not for a FlipPad): the bottom corners play the flippers all the same */
    int sides;                         /* beside a picture narrower than the screen (3.0): ND_SIDES_*, as this game has it */
    int sys;                           /* 4.4: PB_SYS_*: the shape of the flipper buttons */
    int block;                         /* 4.4: BLUR: its pixels, in the canvas's (0: 1) */
    bool old;                          /* CONSOLE: the one of the green screen (4.0) */
    bool holes;                        /* 4.0: a front-end that makes BLUR itself (handhelds: by the graphics chip): what it would be on, and what
                                        * nothing continues, is ND_HOLE */
    NdRect btn[ND_NBTN];               /* controls (their own pixels: cs), from the top left of the screen; the pad: the box
                                        * of its cross */
} NdLayout;

/* the console is drawn: there is room beside the picture, and no panel of the game's under it */
static inline bool nd_shell(const NdLayout *L)
{
    return L->sides == ND_SIDES_CONSOLE && L->gw >= 32 && L->gw < L->cw - 2 && L->scene != ND_SCENE_RED && L->scene != ND_SCENE_BLUE;
}

typedef struct {
    PbTheme theme;                     /* 4.4: the console they look like, and their colours (pb_theme) */
    bool letters;                      /* the keys are B and A and the pad a directional pad (the
                                        * game's menus, its score count), not the flippers and TILT */
    float press[ND_NBTN];              /* 0 released .. 1 pressed (animated by the caller) */
    uint8_t pad_dirs;                  /* directions of the pad pressed (ND_DIR_*) */
} NdState;

/* Layout for a screen of sw x sh pixels (inset_t / inset_b: covered by a camera cut-out;
 * corner: radius of its rounded corners), a game image of gw x gh and what is shown under it
 * (nd_scene: the TILT pad sits under the funnel of the tables); tee: during a game, hidden: its
 * controls hidden (see NdLayout; with them, a short screen gives the game more room). */
/* lw x lh: the size the layout is made for, whatever picture is shown (pb_layout_size: a game whose table is a tall picture):
 * one scale for all its screens, that fits the table and the controls, and the controls always at the same place (over the
 * playfield where a picture is taller); 0 x 0: the picture's own size */
/* FULL WIDTH: the rows of a picture lw wide that fit the screen with the controls under it, at the screen's width */
int nd_full_width_rows(int sw, int sh, int inset_t, int inset_b, int lw, bool hidden);
void nd_layout(NdLayout *L, int sw, int sh, int inset_t, int inset_b, int corner, int gw, int gh, int scene, bool tee, bool hidden,
               int lw, int lh);
/* the game's own flipper in the flipper keys: its tiles in the ROM played (18 tiles of 16 bytes,
 * pb_flipper_tiles), NULL: a flipper drawn by this program (the icon) */
void nd_set_flipper(const uint8_t *tiles);
/* what continues the game image (of height gh) of the screen pb shows */
int  nd_scene(const Pinball *pb, int gh);

/* The canvas (L->cw x L->ch pixels, 0x00RRGGBB, stride L->cw), in two parts.
 * nd_render_game: what comes with a picture of the game, made once per picture, just after it
 * (bg): the game and what continues it around it. pb gives what the game showed (pb_view: screen,
 * stage) and its video memory for the extended stages. fade: how far the picture is faded to white
 * and to black (measured on it): the drawn parts follow it.
 * nd_render_controls: the image given to the renderer (out: L->cw x (L->ch + ND_STRIP_H)): bg, and under it the controls,
 * each in its own pixels, the top byte 255 where it is drawn and 0 around it. nd_sprite says where each goes. */
void nd_render_game(const NdLayout *L, const Pinball *pb, const uint32_t *game, int game_stride, uint32_t *bg, int fade[2]);
void nd_render_controls(const NdLayout *L, const NdState *st, const uint32_t *bg, uint32_t *out);
/* control i (ND_*): its picture in that image (src) and its place on the screen, in screen pixels; false: not shown */
bool nd_sprite(const NdLayout *L, int i, NdRect *src, float *x, float *y, float *w, float *h);
/* the top of the controls, in screen pixels */
float nd_controls_top(const NdLayout *L);

/* the control under a screen point (-1: none), below the game only, on what is drawn of it (2.9: the
 * octagon of a flipper key, the arm of the pad, the rounded box of a pill); the controls hidden, MENU and
 * START only. For the pad, the arm under the point (ND_DIR_*; 0: its centre). */
int  nd_hit(const NdLayout *L, float sx, float sy, uint8_t *dirs);
/* the same with the corners of the screen as large flipper areas (zones: on the table) */
int  nd_hit_zones(const NdLayout *L, float sx, float sy, uint8_t *dirs, bool zones);
/* the game image in screen pixels */
void nd_game_rect(const NdLayout *L, float *x, float *y, float *w, float *h);
/* where a finger plays on the game (GAME TOUCH), in screen pixels: as wide as the game, from the top
 * of the screen down to the controls (or to the bottom of the table); the controls hidden, the whole
 * screen */
void nd_play_rect(const NdLayout *L, float *x, float *y, float *w, float *h);

/* The Game Boy buttons a key presses. On the table (field), the pad tilts it as the game's
 * default keys (left: DOWN, the left tilt; right: B, the right tilt; up: SELECT, the upper
 * tilt) and the flipper keys are LEFT and A; elsewhere the pad is the directional pad (its
 * centre: SELECT) and the keys are B and A. The "T" of the game's own menus (tee, not field: the
 * pause menu, SAVE over CANCEL) has no down arm: its left arrow is also UP, its right one DOWN. */
uint8_t nd_key_buttons(int key, uint8_t dirs, bool field, bool tee);
/* the keys shown pressed for the Game Boy buttons pressed (touch, gamepad): 1 or 0 per key,
 * and the directions of the pad */
void nd_targets(uint8_t buttons, bool field, bool tee, bool menu_open, float target[ND_NBTN], uint8_t *dirs);
/* moves the key animations towards their targets: a press shows at once, a release in a few
 * frames (the flipper falls back) */
void nd_animate(float press[ND_NBTN], const float target[ND_NBTN]);

/* 4.4: a colour of BLUR (v: red, green, blue, 0..255) as an old console would show it, at its pixel x, y (0 or more): few shades, and those
 * between two made of both, in a pattern. The brightness alone is stepped: with each colour by itself, greys were red and green dots */
static inline uint32_t nd_coarse(const float v[3], int x, int y)
{
    static const uint8_t DITHER[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    const float step = 255.0f / 15, l = v[0] * 0.3f + v[1] * 0.6f + v[2] * 0.1f;
    float m = l > 0.5f ? (float)(int)(l / step + ((float)DITHER[y & 3][x & 3] + 0.5f) / 16) * step / l : 0;
    uint32_t out = 0;
    for (int k = 0; k < 3; k++) { int q = (int)(v[k] * m + 0.5f); out = out << 8 | (uint32_t)(q > 255 ? 255 : q); }
    return out;
}

/* the icon of the app: the right flipper key of the Blue table, n x n (as on screen: n = ND_ICON;
 * 8..64), 0xAARRGGBB, the cut corners of the octagon transparent */
#define ND_ICON 32
void nd_icon(uint32_t *out, int n);

#endif
