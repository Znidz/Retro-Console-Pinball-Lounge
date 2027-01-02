/*
 * ui.h - touch interface of the mobile version (platform independent).
 *
 * The screen is sent to the platform as a display list: one picture in the pixels of the game, the controls over it in
 * their own (platform/mobile/design.h), then the menu, its pages and the messages, in rounded rectangles and text, as the
 * game picker (3.1: one look, one size, whatever game is under them). Touches are given to ui_touch(); the resulting
 * Game Boy buttons are read with ui_buttons(), menu choices with ui_take_action().
 */
#ifndef PB_UI_H
#define PB_UI_H

#include <stdbool.h>
#include <stdint.h>
#include "design.h"

enum { UI_SHAPE = 0, UI_TEXT = 1, UI_GAME = 2 };

typedef struct {
    int kind;
    float x, y, w, h;      /* pixels */
    float radius;          /* corner radius (shape) */
    uint32_t color;        /* 0xAARRGGBB: fill (shape) or text colour */
    uint32_t border;       /* border colour (shape) */
    float border_w;
    int text;              /* offset of the UTF-8 text in UiList.text (text) */
    float px;              /* size of one font pixel (text) */
    int filter;            /* the game image: UI_FILTER_* over the part fx0,fy0..fx1,fy1 (its pixels) */
    float fx0, fy0, fx1, fy1;
    float sx0, sy0, sx1, sy1;  /* UI_GAME: the part of the image drawn (its pixels); sx1 == 0: all of it */
    int colors;            /* the game image: UI_COLORS_* (all of it) */
    bool keyed;            /* the game image: a control, nothing drawn where the image's top byte is 0 (3.1) */
} UiItem;

#define UI_MAX_ITEMS 320
#define UI_TEXT_ARENA 12288

typedef struct {
    UiItem item[UI_MAX_ITEMS];
    int n;
    char text[UI_TEXT_ARENA];
    int text_n;
} UiList;

enum {
    UI_ACT_NONE = 0, UI_ACT_RESUME, UI_ACT_QUICKSAVE, UI_ACT_QUICKLOAD, UI_ACT_TOGGLE_VIBRATION,
    UI_ACT_TOGGLE_SOUND, UI_ACT_NEXT_SOFT, UI_ACT_RESET, UI_ACT_QUIT, UI_ACT_OPEN_MENU, UI_ACT_TOGGLE_MOTION, UI_ACT_NEXT_FILTER,
    UI_ACT_NEXT_TOUCH, UI_ACT_ABOUT, UI_ACT_NEXT_GAME, UI_ACT_TOGGLE_CONTROLS, UI_ACT_TOGGLE_VIEW,
    UI_ACT_NEXT_PAD_EDGE,
    UI_ACT_TOGGLE_SIDES, /* SIDES: BLANK, WALLS or FRAME, BLUR (3.0) */
    UI_ACT_ADD_GAME,     /* the picker's ADD A GAME */
    UI_ACT_ADD_FOLDER,   /* the picker's ADD A FOLDER (Ui.can_folder) */
    UI_ACT_BOARD, UI_ACT_NAME,      /* 5.0: LEADERBOARD, NAME */
    UI_ACT_PICK_GAME     /* + the game (APP_GAME_*): chosen on the picker */
};
/* an 8BitDo FlipPad on the phone's USB port (3.2): its top edge above the phone's bottom edge, measured on 8BitDo's drawing of
 * it (70 x 66.5 mm); a little more is kept free, as the pad stands over the glass and is seen from above it (mm) */
#define UI_FLIPPAD_MM 57.0f
#define UI_FLIPPAD_MARGIN_MM 2.0f
#define UI_PAD_ADJ_MAX 6              /* PAD EDGE: -6 to +6 mm, in steps of 2 */
#define UI_GAMES 15                 /* the games' numbers (APP_GAME_* of app.h) */
#ifdef APP_ALL_GAMES
#define UI_PICK_GAMES 15            /* the rows of the picker */
#else
#define UI_PICK_GAMES 10            /* 3.8: five games put aside (APP_ASIDE) */
#endif

#define UI_MENU_ITEMS 19
#define UI_ABOUT_PAGES 6

/* what a finger on the game does during a game (2.8): the tilts (2.9, the user's design: its left
 * third the left tilt, its middle the upper tilt, its right third the right tilt, from top to bottom;
 * 2.8 after Gianchy3000's: its top the upper tilt, its bottom left and right the side ones), the
 * flippers (its left and right halves), nothing */
enum { UI_TOUCH_TILT = 0, UI_TOUCH_FLIPPERS, UI_TOUCH_OFF, UI_TOUCHES };

/* the screen filters of the game (the classic ones of the emulators): none (sharp pixels), dots
 * (each pixel a round dot, a little glow between them), LCD (the grid of a liquid crystal screen,
 * the red, green and blue of each cell side by side). 4.0, the user's wish: those two for the Game Boy, DOT at first; for the
 * consoles of a television, none at first, or a cathode ray tube (crt_look.h): SCAN its lines alone; SVIDEO a good set and a good
 * cable: its grille, some light around what is bright, colours a little wide, a faint grain; RF the aerial's cable: soft, colours that
 * run, noise */
enum { UI_FILTER_NONE = 0, UI_FILTER_DOT, UI_FILTER_LCD, UI_FILTER_SCAN, UI_FILTER_SVIDEO, UI_FILTER_RF,
       UI_FILTER_GBC, UI_FILTER_DMG,    /* the screens of the two Game Boys (lcd_look.h): the colour one for all their games; the green one for those that
                                         * were made for it (Kirby, 'Gator), played then as they were, without their colour patch */
       UI_FILTERS };
static inline bool ui_filter_crt(int f) { return f >= UI_FILTER_SCAN && f <= UI_FILTER_RF; }
static inline bool ui_filter_lcd(int f) { return f == UI_FILTER_GBC || f == UI_FILTER_DMG; }
int ui_filter_next(int filter, bool tv, bool dmg);      /* the one after it, for a console of the television, for a game of the first Game Boy */
const char *ui_filter_name(int filter);
/* the colours of the screen: the game's own (a Game Boy Color), black and white, the four greens of
 * the first Game Boy's screen (in shades between them) */
enum { UI_COLORS_ORIGINAL = 0, UI_COLORS_BW, UI_COLORS_GREEN, UI_COLORSETS };

/* haptic feedback requested by the interface (strongest of the frame) */
enum { UI_VIBRATION_OFF = 0, UI_VIBRATION_FULL, UI_VIBRATION_LIGHT };
enum { UI_HAPTIC_NONE = 0, UI_HAPTIC_TICK = 1, UI_HAPTIC_CLICK = 2, UI_HAPTIC_HEAVY = 3 };

/* touch actions */
enum { UI_DOWN = 0, UI_UP = 1, UI_MOVE = 2, UI_CANCEL = 3 };

#define UI_MAX_POINTERS 10

typedef struct { float x, y, w, h; } UiRect;

typedef struct {
    /* screen and layout (design.h), made for the game image being shown */
    int W, H;
    NdLayout nd;
    int nd_lw, nd_lh, nd_fw, nd_fh, nd_sc;        /* game image and scene the layout was made for */
    int scene;                      /* what continues the game now (ND_SCENE_*, set by the app) */
    float press[ND_NBTN];           /* key animations */
    int inset_t, inset_b, inset_l, inset_r;   /* screen covered by the system (cut-out) */
    int corner;                     /* radius of the rounded corners of the screen */
    /* input */
    /* the fingers: `play` one that came down on the game (a flipper or a tilt, by where it came down,
     * wherever it slides: `zone`, the buttons it presses) */
    struct { int id; float x, y; bool active, play; uint8_t buttons, zone; int key, zone_key; bool swipe; float x0, y0; } ptr[UI_MAX_POINTERS];    /* swipe: may still nudge */
    uint8_t nudge;                  /* 4.4: the buttons of a nudge by a swipe, and the frames of the game they are still held (ui_ran) */
    int nudge_left;
    uint8_t touch_buttons, ext_buttons;
    bool in_game;                   /* the pinball screen (the table, its menus, its bonus stages) */
    bool srp;                       /* Super Robot Pinball is the game: its one nudge is UP, whichever side the pad is touched */
    bool kirby;                     /* Kirby's Pinball Land: its shakes are UP (from the left) and B (from the right) */
    bool gator;                     /* Revenge of the 'Gator: no tilt (the directions are its left flipper, B its right one) */
    int lay_w, lay_h;               /* pb_layout_size */
    bool field;                     /* the table or a bonus stage is played: its keys, the TILT pad */
    bool tee;                       /* the layout of a game (design.h: NdLayout.tee), set by the app */
    int table;                      /* the table played, or the last one (PB_TABLE_*) */
    int haptic;                     /* feedback requested (UI_HAPTIC_*), strongest first */
    /* menu */
    bool menu_open;
    int about_page;                 /* its page shown (ui.c: about_page_text; the last one, the measures, only once there are) */
    bool about_open;                /* the menu shows its page ABOUT (the explanations, the author, the
                                     * rights, what the platform measured): a tap goes back */
    int menu_hot;                   /* item under the finger, -1 none */
    int menu_sel;                   /* item chosen with a gamepad / keyboard, -1 none */
    int pending_action;
    bool unseen;                    /* 4.1: the next frame's picture will not be shown (a late front-end does two frames, and shows the second) */
    int view_rows;                  /* 4.0: the rows shown, in either view, chosen by the front-end (handhelds); 0: FULL WIDTH's, what the phone's layout leaves */
    /* settings shown in the menu */
    int vibration;                  /* UI_VIBRATION_* (4.5: LIGHT too; 1 was ON) */
    bool sound;
    int soft;                       /* LOW PASS FILTER (5.7): 0 off, 1 light, 2 strong */
    bool motion;                    /* tilt by moving the phone (the platform's accelerometer) */
    int touch_mode;                 /* UI_TOUCH_*: what a finger on the game does */
    bool hide_controls;             /* CONTROLS: HIDDEN (2.9): during a game, MENU and START only (design.h) */
    int focus_y;                    /* the row of the game's picture to follow (the ball), -1: none (pb_focus_y) */
    bool full_width;                /* VIEW: FULL WIDTH (this game's choice): a tall table as wide as the screen, scrolled to
                                       follow the ball (screen.c), else WHOLE TABLE */
    bool view_ok;                   /* VIEW does something for this game (a table taller than the screen's shape) */
    int sides;                      /* SIDES: ND_SIDES_* beside a picture narrower than the screen (chosen) */
    PbTheme theme;                  /* 4.4: how the buttons look (pb_theme) */
    int con_w;                      /* 4.4: the width of the console's own screen, in its pixels */
    bool tv;                        /* 4.0: a console of the television is played (pb_on_tv): no CONSOLE for its sides */
    bool walls_ok;                  /* this game's walls tile (Kirby, Gator): WALLS for it, else FRAME (app.c) */
    float wcam;                     /* FULL WIDTH: the table's row at the top of the part shown (-1: not yet) */
    float wvel;                     /* FULL WIDTH: how far the view moved in the last frame */
    int wcam_row;                   /* FULL WIDTH: the row shown (moves once wcam is a whole row away: no 1-row wobble) */
    int wfocus, wcand, wcand_n;     /* FULL WIDTH: the ball's row followed; a jump is followed once it lasts 2 frames */
    bool flippad;                   /* CONTROLS: FLIPPAD: an 8BitDo FlipPad covers the bottom of the screen, under ui_pad_top(): the game
                                     * fits above it, MENU and START only (the pad's buttons play) */
    int pad_adj;                    /* PAD EDGE: the pad's top edge that many mm higher (+) or lower (-) than computed (a case) */
    float px_mm;                    /* the platform: the screen's pixels a mm (0: not known, a phone of the usual width) */
    float bezel_mm;                 /* the platform: from the screen's bottom to the phone's (0: not known) */
    /* set by the platform: the entries of the menu it has not (bit i: entry i; the desktop versions:
     * no MOTION TILT), the first page ABOUT in its words (NULL: the phone's) */
    uint32_t menu_hide;
    const char *about_hint;
    const char *no_rom_how;         /* how to open a ROM there, for the screen without a ROM (NULL: the phone's) */
    bool game_gen;                  /* the game played is Pokemon Pinball Generations */
    bool other_game;                /* the other game is installed too (the menu switches) */
    int filter;                     /* UI_FILTER_* */
    int colors;                     /* UI_COLORS_* */
    /* 5.0: the leaderboard (board.h) */
    bool can_board;                 /* the platform can ask the server: LEADERBOARD and NAME in the menu */
    char name[11];                  /* the player's, "" : none */
    bool board_open;                /* the menu shows the board; a tap goes back */
    int board_tab;                  /* today, this week, this month, all time; -1: the first with a score */
    const char *board_title;        /* its game's name */
    char board[2560];               /* the server's answer (worker.js), or '?' and what to say */
    char info[256];                 /* what the platform measured, shown on the page ABOUT */
    /* messages */
    char toast[160];
    double toast_until, now;
    /* the game picker (start, and the menu entry GAME): the games, the ones installed tappable */
    bool picker;
    bool picker_installed[UI_GAMES];
    bool picker_hidden[UI_GAMES];   /* 4.6: no row for this one (app_shown) */
    bool can_folder;                /* the platform can read a folder of games: ADD A FOLDER beside ADD GAMES */
    int picker_current;             /* the game played last, or -1 */
    int picker_hot;
    /* no game yet: explanation screen */
    bool no_rom;
    char no_rom_detail[560];
} Ui;

void ui_init(Ui *ui);
void ui_layout(Ui *ui, int width, int height);
void ui_touch(Ui *ui, int action, int id, float x, float y);
void ui_set_external_buttons(Ui *ui, uint8_t buttons);   /* gamepad / keyboard */
uint8_t ui_buttons(const Ui *ui);
void ui_ran(Ui *ui);                /* a frame of the game was run with them */
/* tools: what a finger coming down at (x, y) would press (*key: the control, -1 none) */
uint8_t ui_hit_test(Ui *ui, float x, float y, int *key);
int  ui_take_action(Ui *ui);
/* the entries of the menu, by their UI_ACT_* (the platform's menus) */
/* the menu's entries, in its order (3.0: the game's actions, then the settings, then ABOUT and QUIT) */
enum { UI_ENTRY_RESUME = 0, UI_ENTRY_RESTART, UI_ENTRY_GAME, UI_ENTRY_QUICKSAVE, UI_ENTRY_QUICKLOAD, UI_ENTRY_BOARD,
       UI_ENTRY_VIEW, UI_ENTRY_SIDES, UI_ENTRY_CONTROLS, UI_ENTRY_PAD_EDGE /* with FLIPPAD only */, UI_ENTRY_TOUCH, UI_ENTRY_MOTION, UI_ENTRY_VIBRATION, UI_ENTRY_SOUND, UI_ENTRY_SOFT,
       UI_ENTRY_FILTER, UI_ENTRY_NAME,
       UI_ENTRY_ABOUT, UI_ENTRY_QUIT };
void ui_open_menu(Ui *ui, bool open);
void ui_toast(Ui *ui, const char *msg, double seconds);
/* build the display list; frame_w/h: size of the current game image (0: no game) */
void ui_build(Ui *ui, UiList *list, int frame_w, int frame_h);
/* what the screen shows (after ui_build) */
void ui_nd_state(const Ui *ui, NdState *st);
void ui_nd_prepare(Ui *ui, int frame_w, int frame_h, int scene, bool tee);   /* lays the screen out for this image */
void ui_set_insets(Ui *ui, int top, int bottom, int left, int right, int corner);
UiRect ui_menu_item(const Ui *ui, int i);                /* row i of the menu as shown */
int ui_pad_top(const Ui *ui);                            /* FLIPPAD: the screen's rows above the pad */
bool ui_has_sides(const Ui *ui);                        /* room beside the picture: SIDES applies */

/* the game buttons of a tilt (ND_DIR_LEFT, _UP, _RIGHT) on a table: the pad of the table and the motion tilt */
uint8_t ui_tilt_buttons(const Ui *ui, uint8_t dirs);

#endif
