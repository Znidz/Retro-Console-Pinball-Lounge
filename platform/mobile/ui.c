/*
 * ui.c - touch interface of the mobile version (platform independent).
 *
 * One display: the whole screen is one picture drawn in the pixels of the game, the game as
 * wide as the screen at the top, what it shows continued below it and the keys over that
 * (platform/mobile/design.c). During a game, a finger on the game tilts the table (its left third:
 * the left tilt, its middle: the upper tilt, its right third: the right tilt) or plays the flippers
 * (its left and right halves), as the option GAME TOUCH says. With the controls hidden (CONTROLS), the
 * screen under the game plays the flippers (B and A in the game's menus) and the game is touched as
 * GAME TOUCH says (in the game's menus, its thirds are the left arrow, up and the right arrow).
 */
#include "ui.h"
#include "../../src/front/font5x7.h"
#include "../../src/game/pinball.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define COL_BG        0xFF0E1115u
#define COL_TEXT      0xFFEDEDEDu
#define COL_DIM       0xFF98A1ACu
#define COL_ACCENT    0xFFF2C14Eu

#define NMENU UI_MENU_ITEMS

/* ------------------------------------------------------------------ display list */

static float text_w(const char *s, float px) { int n = utf8_len(s); return n > 0 ? (n * FONT_CELL_W - 1) * px : 0; }

/* one line of text, top-left at (x, y) */
static void push_text(UiList *l, float x, float y, float px, uint32_t c, const char *s)
{
    size_t len = strlen(s);
    if (l->n >= UI_MAX_ITEMS || l->text_n + (int)len + 1 > UI_TEXT_ARENA) return;
    UiItem *it = &l->item[l->n++];
    memset(it, 0, sizeof *it);
    it->kind = UI_TEXT;
    it->x = x; it->y = y;
    it->w = text_w(s, px);
    it->h = FONT_H * px;
    it->color = c;
    it->px = px;
    it->text = l->text_n;
    memcpy(l->text + l->text_n, s, len + 1);
    l->text_n += (int)len + 1;
}

static void push_text_c(UiList *l, float cx, float cy, float px, uint32_t c, const char *s)
{
    push_text(l, floorf(cx - text_w(s, px) / 2 + 0.5f), floorf(cy - FONT_H * px / 2 + 0.5f), px, c, s);
}

/* word-wrapped paragraph, centred; returns the height used (l == NULL: measure only) */
static float push_para(UiList *l, float cx, float y, float maxw, float px, uint32_t c, const char *s)
{
    int maxc = (int)(maxw / (FONT_CELL_W * px));
    if (maxc < 8) maxc = 8;
    char line[256];
    float y0 = y;
    const char *p = s;
    while (*p) {
        /* take words while they fit */
        const char *best = NULL, *q = p;
        int cols = 0;
        while (*q && *q != '\n') {
            const char *w = q;
            int wc = 0;
            while (*w && *w != ' ' && *w != '\n') { utf8_next(&w); wc++; }
            if (cols + (cols ? 1 : 0) + wc > maxc && cols) break;
            cols += (cols ? 1 : 0) + wc;
            best = w;
            q = w;
            if (*q == ' ') q++;
            if (cols >= maxc) break;
        }
        if (!best) best = q;                    /* empty line */
        size_t n = (size_t)(best - p);
        if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, p, n);
        line[n] = 0;
        if (n && l) push_text_c(l, cx, y + FONT_H * px / 2, px, c, line);
        y += FONT_CELL_H * px * 1.15f;
        p = best;
        while (*p == ' ') p++;
        if (*p == '\n') p++;
    }
    return y - y0;
}

static float pxsize(float v) { return v < 1 ? 1 : floorf(v); }

/* ------------------------------------------------------------------ layout */

void ui_init(Ui *ui)
{
    memset(ui, 0, sizeof *ui);
    font_init();
    ui->vibration = true;
    ui->sound = true;
    ui->touch_mode = UI_TOUCH_TILT;
    ui->menu_hot = -1;
    for (int i = 0; i < UI_MAX_POINTERS; i++) { ui->ptr[i].id = -1; ui->ptr[i].key = -1; }
}

void ui_set_insets(Ui *ui, int top, int bottom, int left, int right, int corner)
{
    if (top == ui->inset_t && bottom == ui->inset_b && left == ui->inset_l && right == ui->inset_r && corner == ui->corner) return;
    ui->inset_t = top; ui->inset_b = bottom; ui->inset_l = left; ui->inset_r = right; ui->corner = corner;
    if (ui->W > 0 && ui->H > 0) ui_layout(ui, ui->W, ui->H);
}

void ui_layout(Ui *ui, int W, int H)
{
    ui->W = W;
    ui->H = H;
    ui->nd_fw = ui->nd_fh = 0;                          /* the layout follows the image */
}

/* the screen is laid out for the image being shown (table or Game Boy screen) and what
 * continues it (the TILT pad sits under the funnel of the tables) */
static void nd_update(Ui *ui, int fw, int fh)
{
    int scene = ui->scene;
    if (fw <= 0 || fh <= 0) { fw = PB_FIELD_W_NARROW; fh = PB_FIELD_H; }
    /* FLIPPAD: an 8BitDo FlipPad covers the bottom of the screen: the game and MENU / START in the part above it, no touch
     * controls (the pad has the buttons) */
    bool hidden = (ui->hide_controls && ui->tee) || ui->flippad;
    int H = ui->flippad ? (int)(ui->H * UI_FLIPPAD_TOP) : ui->H, ib = ui->flippad ? 0 : ui->inset_b;
    int lw = ui->lay_w, lh = ui->lay_h;
    if (fw == ui->nd_fw && fh == ui->nd_fh && lw == ui->nd_lw && lh == ui->nd_lh && scene == ui->nd_sc && ui->nd.sw == ui->W && ui->nd.sh == H && ui->nd.tee == ui->tee &&
        ui->nd.hidden == hidden && ui->nd.split == ui->flippad) return;
    nd_layout(&ui->nd, ui->W, H, ui->inset_t, ib, ui->corner, fw, fh, scene, ui->tee, hidden, lw, lh, ui->flippad);
    ui->nd.sides = nd_sides_for(ui->sides, ui->walls_ok);
    ui->nd_lw = lw;
    ui->nd_lh = lh;
    ui->nd_fw = fw;
    ui->nd_fh = fh;
    ui->nd_sc = scene;
}

void ui_nd_prepare(Ui *ui, int fw, int fh, int scene, bool tee) { ui->scene = scene; ui->tee = tee; nd_update(ui, fw, fh); }

/* ------------------------------------------------------------------ menu */

/* in the letters of the game's menus */
static const char *menu_label(const Ui *ui, int i)
{
    switch (i) {
    case UI_ENTRY_RESUME: return "RESUME";
    case UI_ENTRY_RESTART: return "RESTART GAME";
    case UI_ENTRY_GAME: return "CHANGE GAME";
    case UI_ENTRY_QUICKSAVE: return "QUICK SAVE";
    case UI_ENTRY_QUICKLOAD: return "LOAD QUICK SAVE";
    case UI_ENTRY_VIEW: return ui->full_width && ui->view_ok ? "VIEW : FULL WIDTH" : "VIEW : WHOLE TABLE";
    case UI_ENTRY_SIDES: {
        int sd = nd_sides_for(ui->sides, ui->walls_ok);
        return sd == ND_SIDES_BLUR ? "SIDES : BLUR" : sd == ND_SIDES_FRAME ? "SIDES : FRAME" : sd == ND_SIDES_WALLS ? "SIDES : WALLS" : "SIDES : BLANK";
    }
    case UI_ENTRY_CONTROLS: return ui->flippad ? "CONTROLS : FLIPPAD" : ui->hide_controls ? "CONTROLS : HIDDEN" : "CONTROLS : SHOWN";
    case UI_ENTRY_TOUCH: return ui->touch_mode == UI_TOUCH_FLIPPERS ? "GAME TOUCH : FLIPPERS" : ui->touch_mode == UI_TOUCH_OFF ? "GAME TOUCH : OFF" : "GAME TOUCH : TILT";
    case UI_ENTRY_MOTION: return ui->motion ? "MOTION TILT : ON" : "MOTION TILT : OFF";
    case UI_ENTRY_VIBRATION: return ui->vibration ? "VIBRATION : ON" : "VIBRATION : OFF";
    case UI_ENTRY_SOUND: return ui->sound ? "SOUND : ON" : "SOUND : OFF";
    case UI_ENTRY_FILTER: return ui->filter == UI_FILTER_DOT ? "SCREEN FILTER : DOT" : ui->filter == UI_FILTER_LCD ? "SCREEN FILTER : LCD" : "SCREEN FILTER : NONE";
    case UI_ENTRY_COLORS: return ui->colors == UI_COLORS_BW ? "COLOURS : BLACK & WHITE" : ui->colors == UI_COLORS_GREEN ? "COLOURS : GAME BOY GREEN" : "COLOURS : ORIGINAL";
    case UI_ENTRY_ABOUT: return "ABOUT";
    default: return "QUIT";
    }
}

/* the group of an entry: the game's actions, the settings, ABOUT and QUIT (a gap between them) */
static int menu_group(int i)
{
    return i < UI_ENTRY_VIEW ? 0 : i < UI_ENTRY_ABOUT ? 1 : 2;
}

/* the rows of the menu: its entries, but those the platform has not (ui->menu_hide) */
static int menu_rows(const Ui *ui, int *entry)
{
    int n = 0;
    for (int i = 0; i < NMENU; i++) if (!(ui->menu_hide & (1u << i))) entry[n++] = i;
    return n;
}

static int row_action(const Ui *ui, int row);

/* the picture leaves room at the sides of the screen (SIDES does something) */
bool ui_has_sides(const Ui *ui) { return ui->nd.scale > 0 && !ui->nd.split && ui->nd.gw < ui->nd.cw - 2; }

static const int menu_action[NMENU] = {           /* by UI_ENTRY_* */
    [UI_ENTRY_RESUME] = UI_ACT_RESUME, [UI_ENTRY_RESTART] = UI_ACT_RESET, [UI_ENTRY_GAME] = UI_ACT_NEXT_GAME,
    [UI_ENTRY_QUICKSAVE] = UI_ACT_QUICKSAVE, [UI_ENTRY_QUICKLOAD] = UI_ACT_QUICKLOAD,
    [UI_ENTRY_VIEW] = UI_ACT_TOGGLE_VIEW, [UI_ENTRY_SIDES] = UI_ACT_TOGGLE_SIDES, [UI_ENTRY_CONTROLS] = UI_ACT_TOGGLE_CONTROLS, [UI_ENTRY_TOUCH] = UI_ACT_NEXT_TOUCH,
    [UI_ENTRY_MOTION] = UI_ACT_TOGGLE_MOTION, [UI_ENTRY_VIBRATION] = UI_ACT_TOGGLE_VIBRATION, [UI_ENTRY_SOUND] = UI_ACT_TOGGLE_SOUND,
    [UI_ENTRY_FILTER] = UI_ACT_NEXT_FILTER, [UI_ENTRY_COLORS] = UI_ACT_NEXT_COLORS,
    [UI_ENTRY_ABOUT] = UI_ACT_ABOUT, [UI_ENTRY_QUIT] = UI_ACT_QUIT
};

/* the pages ABOUT (2.7: under the entries of the menu, which then went past the bottom of a phone's
 * screen; 2.9: three pages, an empty line between two subjects) */
static const char *MENU_HINT =
    "VIEW: WHOLE TABLE: all the table at once. FULL WIDTH: the table as wide as the screen, scrolling with the ball "
    "(each game keeps its own choice; greyed when the whole table already fits).\n\n"
    "SIDES: beside a table narrower than the screen: BLANK; WALLS: its walls continued (where they tile); "
    "FRAME: a frame made in its colours (the others); BLUR: a blurred copy of it.\n\n"
    "CONTROLS: HIDDEN: in a game, MENU and START only; under the game, the halves of the screen play the "
    "flippers.\n\n"
    "CONTROLS: FLIPPAD: for an 8BitDo FlipPad on the bottom of the screen: the game above it, MENU and START "
    "only; the pad's buttons play.\n\n"
    "Tap for more.";
static const char *MENU_HINT2 =
    "GAME TOUCH: TILT: the left, middle or right third of the game gives the left, upper or right tilt. "
    "FLIPPERS: its halves play the flippers.\n\n"
    "MOTION TILT: tap a side of the phone, even lightly, to tilt that way; shake it up and down for the "
    "upper tilt.\n\n"
    "CHANGE GAME: the games added; + ADD GAMES for ROMs, patches or zips of them, + ADD FOLDER for a folder of them.\n\n"
    "Tap for more.";
static const char *MENU_CREDITS = "Made by Reinhard Sharapov 2026. Controls after a design by Gianchy3000. Pokémon Pinball "
    "Generations by RainbowDevs (formerly TPPDevs).";
/* the copyright lines of the game's own copyright screen and the trademarks
 * ("Copyright" in words: the font of the menus has no room for a readable sign) */
#define RIGHTS_GB \
    "Super Robot Pinball: Copyright 1999 Banpresto, Jupiter Corp. " \
    "Pokémon Pinball: Copyright 1995-1999 Nintendo, Creatures Inc., GAME FREAK inc. Copyright 1999 " \
    "HAL Laboratory, Inc., Jupiter Corp. Pokémon, Pokémon character names and Game Boy Color are " \
    "trademarks of Nintendo. Kirby's Pinball Land: Copyright 1993 HAL Laboratory, Inc., Nintendo. Revenge of the 'Gator: "\
    "Copyright HAL Laboratory, Inc., licensed by Nintendo. The Little Mermaid II: Pinball Frenzy: Copyright 2000 Disney; " \
    "Left Field Productions, Nintendo."
#define RIGHTS_MD \
    "Psycho Pinball: Copyright 1994 Codemasters Software Co. Ltd. " \
    "Devil Crash MD: Copyright 1990 Naxat Soft, 1991 Technosoft. Dragon's Revenge: Copyright 1993 Tengen, Inc. Mega Drive " \
    "and Genesis are trademarks of Sega. The Mega Drive is Genesis Plus GX: Copyright 1998-2003 Charles MacDonald, " \
    "2007-2026 Eke-Eke, some portions copyright Nicola Salmoria and the MAME team (its licence: not for sale)."
static const char *MENU_RIGHTS = RIGHTS_GB, *MENU_RIGHTS_MD = RIGHTS_MD;

UiRect ui_menu_item(const Ui *ui, int i)
{
    /* the entry in screen pixels (centre of the row) */
    UiRect none = { 0, 0, 0, 0 };
    if (ui->nd.scale <= 0) return none;
    NdState st;
    ui_nd_state(ui, &st);
    st.menu_open = true;
    for (float y = 0; y < ui->H; y += ui->nd.scale * 0.5f) {
        bool in;
        if (nd_menu_hit(&ui->nd, &st, ui->W / 2.0f, y, &in) == i) {
            float y1 = y;
            while (y1 < ui->H && nd_menu_hit(&ui->nd, &st, ui->W / 2.0f, y1, &in) == i) y1 += 1;
            UiRect r = { ui->W * 0.1f, y, ui->W * 0.8f, y1 - y };
            return r;
        }
    }
    return none;
}

void ui_open_menu(Ui *ui, bool open)
{
    ui->menu_open = open;
    ui->about_open = false;
    ui->about_page = 0;
    ui->menu_hot = -1;
    ui->menu_sel = -1;
    for (int i = 0; i < UI_MAX_POINTERS; i++) { ui->ptr[i].id = -1; ui->ptr[i].active = false; ui->ptr[i].buttons = 0; ui->ptr[i].key = -1; }
    ui->touch_buttons = 0;
}

void ui_toast(Ui *ui, const char *msg, double seconds)
{
    snprintf(ui->toast, sizeof ui->toast, "%s", msg);
    ui->toast_until = ui->now + seconds;
}

/* ------------------------------------------------------------------ touches */

static void haptic(Ui *ui, int kind) { if (kind > ui->haptic) ui->haptic = kind; }

/* under the game picture, with the controls hidden: where the flipper keys would be */
static bool under_game(const Ui *ui, float y)
{
    float gx, gy, gw, gh;
    nd_game_rect(&ui->nd, &gx, &gy, &gw, &gh);
    return ui->nd.hidden && y >= gy + gh;
}

/* the point is on the game, where a finger tilts the table or plays the flippers (GAME TOUCH): the
 * flippers during a game (its menus included: the right half is A), the tilts while it is played (the
 * controls hidden: in the game's menus too, as its arrows); the controls hidden, the screen under the
 * game too (the flipper keys), MENU and START apart */
static bool on_play(const Ui *ui, float x, float y)
{
    if (ui->no_rom || !ui->in_game) return false;
    uint8_t d;
    if (nd_hit_zones(&ui->nd, x, y, &d, true) >= 0) return false;      /* the flipper zones: in every game, always (3.0) */
    if (under_game(ui, y)) return true;
    float gx, gy, gw, gh;
    nd_play_rect(&ui->nd, &gx, &gy, &gw, &gh);
    bool on = ui->touch_mode == UI_TOUCH_FLIPPERS || (ui->touch_mode == UI_TOUCH_TILT && (ui->field || ui->nd.hidden));
    return on && x >= gx && x < gx + gw && y >= gy && y < gy + gh;
}

/* The buttons of a key. In Super Robot Pinball the pad of the table is one nudge (UP) whichever side it is touched
 * on; the keys are the same as the Pokémon games'. */
uint8_t ui_tilt_buttons(const Ui *ui, uint8_t dirs)
{
    if (ui->gator) return 0;
    if (ui->kirby) return (uint8_t)((dirs & (ND_DIR_LEFT | ND_DIR_UP) ? ND_GB_UP : 0) | (dirs & ND_DIR_RIGHT ? ND_GB_B : 0));
    if (ui->srp) return ND_GB_UP;
    return nd_key_buttons(ND_PAD, dirs, true, true);
}

static uint8_t key_buttons(const Ui *ui, int key, uint8_t dirs, bool tee)
{
    if ((ui->srp || ui->kirby || ui->gator) && ui->field && key == ND_PAD) return ui_tilt_buttons(ui, dirs ? dirs : ND_DIR_UP);
    return nd_key_buttons(key, dirs, ui->field, tee);
}

/* What a finger coming down on the game does (on_play): a flipper by the half it is on; a tilt by the
 * third of the game it is on (left, middle: the upper tilt, right; 2.9, the user's design), shown on the
 * TILT pad; in the game's menus (the controls hidden), the left arrow, up, the right arrow. Under the
 * game with the controls hidden, the flipper keys (B and A in the game's menus). */
static uint8_t play_zone(const Ui *ui, float x, float y, int *key, uint8_t *dirs)
{
    float gx, gy, gw, gh;
    nd_game_rect(&ui->nd, &gx, &gy, &gw, &gh);
    bool left = x < gx + gw * 0.5f;
    if (under_game(ui, y)) {
        *key = left ? ND_LFLIP : ND_RFLIP;
        *dirs = 0;
        return key_buttons(ui, *key, 0, ui->tee);
    }
    if (ui->touch_mode == UI_TOUCH_FLIPPERS) {
        *key = left ? ND_LFLIP : ND_RFLIP;
        *dirs = 0;
        return left ? GBC_LEFT : GBC_A;
    }
    *key = ND_PAD;
    *dirs = x < gx + gw / 3.0f ? ND_DIR_LEFT : x < gx + gw * 2.0f / 3.0f ? ND_DIR_UP : ND_DIR_RIGHT;
    return key_buttons(ui, ND_PAD, *dirs, true);
}

/* The key under the finger and the Game Boy buttons it presses. A finger that came down on the game
 * (play) keeps what it did there wherever it slides (down onto the controls too); elsewhere the
 * controls only (nd_hit). On the table, the pad tilts it (left: the left tilt, right: the right tilt,
 * up: the upper tilt), as the game's default keys (DOWN, B, SELECT); elsewhere it is the directional pad
 * (its centre: SELECT), and the flipper keys are B (left) and A (right). */
static uint8_t control_at(Ui *ui, float x, float y, bool play, int *key)
{
    *key = -1;
    if (ui->no_rom || ui->picker) return 0;
    if (play) {
        uint8_t dirs;
        return play_zone(ui, x, y, key, &dirs);
    }
    uint8_t dirs;
    int k = nd_hit_zones(&ui->nd, x, y, &dirs, true);                /* the bottom corners: the flipper keys, always */
    *key = k;
    return key_buttons(ui, k, dirs, ui->tee);
}

uint8_t ui_hit_test(Ui *ui, float x, float y, int *key)
{
    nd_update(ui, ui->nd_fw, ui->nd_fh);
    return control_at(ui, x, y, on_play(ui, x, y), key);
}

static void recompute(Ui *ui)
{
    uint8_t m = 0;
    for (int i = 0; i < UI_MAX_POINTERS; i++) if (ui->ptr[i].active) m |= ui->ptr[i].buttons;
    ui->touch_buttons = m;
}

static int menu_hit(Ui *ui, float x, float y, bool *in)
{
    NdState st;
    ui_nd_state(ui, &st);
    st.menu_open = true;
    return nd_menu_hit(&ui->nd, &st, x, y, in);
}

/* ------------------------------------------------------------------ the game picker */

static const char *const PICK_NAME[UI_PICK_GAMES] = { "POKéMON PINBALL", "POKéMON PINBALL GENERATIONS", "SUPER ROBOT PINBALL",
                                                       "LITTLE MERMAID II", "KIRBY'S PINBALL LAND", "REVENGE OF THE 'GATOR",
                                                       "PSYCHO PINBALL", "DEVIL CRASH MD", "DRAGON'S REVENGE" };
static const char *const PICK_NAME_SHORT[UI_PICK_GAMES] = { "POKéMON PINBALL", "PKMN PINBALL GENERATIONS", "SUPER ROBOT PINBALL",
                                                             "MERMAID II", "KIRBY'S PINBALL LAND", "REVENGE OF THE 'GATOR",
                                                             "PSYCHO PINBALL", "DEVIL CRASH MD", "DRAGON'S REVENGE" };

/* the button of game i: x, y, w, h (the same for the drawing and the touches) */
static UiRect pick_rect(const Ui *ui, int i)
{
    float m = ui->W * 0.07f;
    if (ui->inset_l > m) m = (float)ui->inset_l;
    if (ui->inset_r > m) m = (float)ui->inset_r;
    /* the games and ADD A GAME between the title and the help under them, at most as tall as for six games */
    float px = floorf(ui->W / 190.0f);
    if (px < 2) px = 2;
    float top = (float)ui->inset_t + ui->H * 0.07f + FONT_H * px * 8.2f;      /* under CHOOSE A GAME (draw_picker) */
    float bottom = ui->H - ui->inset_b - ui->H * 0.11f;
    float row = fminf(ui->H * 0.089f, (bottom - top) / (UI_PICK_GAMES + 1));
    float w = ui->W - 2 * m, h = row * 0.84f, gap = row - h;
    UiRect r = { m, top + i * (h + gap), w, h };
    return r;
}

/* the buttons under the games: ADD A GAME, or ADD GAMES and ADD A FOLDER side by side (k: 0, 1) */
static UiRect add_rect(const Ui *ui, int k)
{
    UiRect r = pick_rect(ui, UI_PICK_GAMES);
    r.h *= 0.72f;
    if (!ui->can_folder) return r;
    float gap = r.w * 0.04f;
    r.w = (r.w - gap) / 2;
    if (k) r.x += r.w + gap;
    return r;
}

/* the game under (x, y), UI_PICK_GAMES: ADD A GAME (or ADD GAMES), UI_PICK_GAMES + 1: ADD A FOLDER, -1: none */
static int pick_hit(const Ui *ui, float x, float y)
{
    for (int i = 0; i < UI_PICK_GAMES; i++) {
        UiRect r = pick_rect(ui, i);
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return i;
    }
    for (int k = 0; k < (ui->can_folder ? 2 : 1); k++) {
        UiRect r = add_rect(ui, k);
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return UI_PICK_GAMES + k;
    }
    return -1;
}

static void push_box(UiList *l, UiRect r, float radius, uint32_t fill, uint32_t border, float bw)
{
    if (l->n >= UI_MAX_ITEMS) return;
    UiItem *it = &l->item[l->n++];
    memset(it, 0, sizeof *it);
    it->kind = UI_SHAPE;
    it->x = r.x; it->y = r.y; it->w = r.w; it->h = r.h;
    it->radius = radius;
    it->color = fill;
    it->border = border;
    it->border_w = bw;
}

static void draw_picker(const Ui *ui, UiList *l)
{
    float px = floorf(ui->W / 190.0f);
    if (px < 2) px = 2;
    float cx = ui->W / 2.0f, y = (float)ui->inset_t + ui->H * 0.07f;
    float ts = fminf(px * 4, floorf(ui->W * 0.92f / text_w("Retro Console Pinball Lounge", 1.0f)));      /* as large as fits */
    push_text_c(l, cx, y + FONT_H * px * 2, ts, COL_ACCENT, "Retro Console Pinball Lounge");
    push_text_c(l, cx, y + FONT_H * px * 6.4f, px * 1.5f, COL_DIM, "CHOOSE A GAME");
    for (int i = 0; i < UI_PICK_GAMES; i++) {
        UiRect r = pick_rect(ui, i);
        bool on = ui->picker_installed[i], hot = ui->picker_hot == i;
        uint32_t fill = !on ? 0xFF141922u : hot ? 0xFF3A4350u : 0xFF222A35u;
        uint32_t border = !on ? 0xFF2A3340u : i == ui->picker_current ? COL_ACCENT : 0xFF566274u;
        push_box(l, r, r.h * 0.22f, fill, border, px * 1.5f);
        float tpx = px * 1.5f;
        const char *name = PICK_NAME[i];
        if (text_w(name, tpx) > r.w - 2 * px * 6) name = PICK_NAME_SHORT[i];
        while (tpx > px && text_w(name, tpx) > r.w - 2 * px * 6) tpx -= 0.5f;
        bool sub = !on || i == ui->picker_current;
        push_text_c(l, r.x + r.w / 2, r.y + r.h * (sub ? 0.34f : 0.5f), tpx, on ? COL_TEXT : COL_DIM, name);
        if (!on) push_text_c(l, r.x + r.w / 2, r.y + r.h * 0.74f, px * 0.9f, COL_DIM, "NOT INSTALLED");
        else if (i == ui->picker_current)
            push_text_c(l, r.x + r.w / 2, r.y + r.h * 0.74f, px * 0.9f, COL_ACCENT, "LAST PLAYED");
    }
    UiRect ar = add_rect(ui, 0);
    for (int k = 0; k < (ui->can_folder ? 2 : 1); k++) {
        UiRect r = add_rect(ui, k);
        const char *label = !ui->can_folder ? "+ ADD A GAME" : k ? "+ ADD FOLDER" : "+ ADD GAMES";
        float tp = px * 1.5f;
        while (tp > px && text_w(label, tp) > r.w - 2 * px * 3) tp -= 0.5f;
        push_box(l, r, r.h * 0.3f, ui->picker_hot == UI_PICK_GAMES + k ? 0xFF3A4350u : 0xFF1B2330u, COL_ACCENT, px * 1.5f);
        push_text_c(l, r.x + r.w / 2, r.y + r.h * 0.5f, tp, COL_ACCENT, label);
    }
    float yy = ar.y + ar.h + ui->H * 0.025f;
    yy += push_para(l, cx, yy, ui->W * 0.84f, px, COL_DIM, ui->can_folder ?
                    "Choose ROM files or zips, or a folder: all its games are added, and new ones each time the app starts. "
                    "Patches (.ips, .bps) are applied." :
                    "Choose a game's ROM file (.gbc, .gb, .md, .bin or a .zip of it). A colour patch (.ips or .bps) is kept and applied to its game. It all stays inside this app.");
}

void ui_touch(Ui *ui, int action, int id, float x, float y)
{
    if (ui->picker && action != UI_CANCEL) {
        int h = pick_hit(ui, x, y);
        if (action == UI_DOWN) ui->picker_hot = h >= 0 && (h >= UI_PICK_GAMES || ui->picker_installed[h]) ? h : -1;
        else if (action == UI_MOVE) { if (ui->picker_hot >= 0 && h != ui->picker_hot) ui->picker_hot = -1; }
        else if (action == UI_UP) {
            if (ui->picker_hot >= 0 && h == ui->picker_hot) {
                ui->pending_action = h == UI_PICK_GAMES ? UI_ACT_ADD_GAME : h == UI_PICK_GAMES + 1 ? UI_ACT_ADD_FOLDER :
                                     UI_ACT_PICK_GAME + h;
                haptic(ui, UI_HAPTIC_CLICK);
            }
            ui->picker_hot = -1;
        }
        return;
    }

    if (action == UI_CANCEL) {
        for (int i = 0; i < UI_MAX_POINTERS; i++) { ui->ptr[i].active = false; ui->ptr[i].id = -1; ui->ptr[i].buttons = 0; ui->ptr[i].key = -1; }
        ui->menu_hot = -1;
        recompute(ui);
        return;
    }
    nd_update(ui, ui->nd_fw, ui->nd_fh);
    if (ui->menu_open && ui->about_open) {
        if (action == UI_UP) {                          /* its next page, then back to the menu */
            if (ui->about_page < UI_ABOUT_PAGES - 1) ui->about_page++;
            else { ui->about_open = false; ui->about_page = 0; }
            haptic(ui, UI_HAPTIC_TICK);
        }
        return;
    }
    if (ui->menu_open) {
        bool in;
        if (action == UI_DOWN) {
            ui->menu_hot = menu_hit(ui, x, y, &in);
            if (ui->menu_hot < 0 && !in) ui->pending_action = UI_ACT_RESUME;
            else if (ui->menu_hot >= 0) haptic(ui, UI_HAPTIC_TICK);
        } else if (action == UI_MOVE) {
            if (ui->menu_hot >= 0 && menu_hit(ui, x, y, &in) != ui->menu_hot) ui->menu_hot = -1;
        } else if (action == UI_UP) {
            if (ui->menu_hot >= 0 && menu_hit(ui, x, y, &in) == ui->menu_hot) {
                ui->pending_action = row_action(ui, ui->menu_hot);
                haptic(ui, UI_HAPTIC_CLICK);
            }
            ui->menu_hot = -1;
        }
        return;
    }

    int slot = -1;
    for (int i = 0; i < UI_MAX_POINTERS; i++) if (ui->ptr[i].active && ui->ptr[i].id == id) { slot = i; break; }
    if (action == UI_DOWN) {
        uint8_t dirs;
        if (!ui->no_rom && nd_hit(&ui->nd, x, y, &dirs) == ND_MENU) {
            ui->pending_action = UI_ACT_OPEN_MENU;
            ui->press[ND_MENU] = 1;
            haptic(ui, UI_HAPTIC_CLICK);
            return;
        }
        if (slot < 0) for (int i = 0; i < UI_MAX_POINTERS; i++) if (!ui->ptr[i].active) { slot = i; break; }
        if (slot < 0) return;
        ui->ptr[slot].active = true;
        ui->ptr[slot].id = id;
        ui->ptr[slot].buttons = 0;
        ui->ptr[slot].key = -1;
        ui->ptr[slot].play = on_play(ui, x, y);
        if (ui->ptr[slot].play) {                       /* what it does there, wherever it slides */
            uint8_t zd;
            ui->ptr[slot].zone = play_zone(ui, x, y, &ui->ptr[slot].zone_key, &zd);
        }
    }
    if (slot < 0) return;
    if (action == UI_UP) {
        ui->ptr[slot].active = false;
        ui->ptr[slot].id = -1;
        ui->ptr[slot].buttons = 0;
        ui->ptr[slot].key = -1;
    } else {
        int key = -1;
        uint8_t b;
        if (ui->ptr[slot].play) { b = ui->ptr[slot].zone; key = ui->ptr[slot].zone_key; }
        else b = control_at(ui, x, y, false, &key);
        int old = ui->ptr[slot].key;
        if (action == UI_MOVE && !ui->ptr[slot].play) {
            /* a finger on a flipper key keeps it while it slides (a thumb rolls, leaves the key a
             * little), unless it reaches the other key (up to 2.5 the flipper fell back at once);
             * MENU opens only where a finger comes down */
            if ((old == ND_LFLIP || old == ND_RFLIP) && key != ND_LFLIP && key != ND_RFLIP) {
                key = old;
                b = ui->ptr[slot].buttons;
            } else if (key == ND_MENU) {
                key = -1;
                b = 0;
            }
        }
        if (b & ~ui->ptr[slot].buttons) {
            /* a new press: a click, lighter for the tilts */
            bool tilt = ui->field && key == ND_PAD;
            haptic(ui, tilt ? UI_HAPTIC_TICK : UI_HAPTIC_CLICK);
        }
        ui->ptr[slot].buttons = b;
        ui->ptr[slot].key = key;
        ui->ptr[slot].x = x;
        ui->ptr[slot].y = y;
    }
    recompute(ui);
}

void ui_set_external_buttons(Ui *ui, uint8_t b)
{
    uint8_t pressed = (uint8_t)(b & ~ui->ext_buttons);
    ui->ext_buttons = b;
    /* a flipper pressed on a gamepad (an 8BitDo FlipPad...) clicks as a flipper key touched does: every game, the phone
     * vibrating (the flippers: LEFT and A, Kirby's DOWN too) */
    uint8_t flip = (uint8_t)(GBC_LEFT | GBC_A | (ui->kirby || ui->gator ? GBC_DOWN : 0) | (ui->gator ? GBC_B | GBC_UP | GBC_RIGHT : 0));
    if (!ui->menu_open && ui->field && (pressed & flip)) haptic(ui, UI_HAPTIC_CLICK);
    if (!ui->menu_open || !pressed) return;
    if (ui->about_open) {                               /* A, START: its next page, then the menu; B: the menu */
        if ((pressed & (GBC_A | GBC_START)) && ui->about_page < UI_ABOUT_PAGES - 1) ui->about_page++;
        else if (pressed & (GBC_A | GBC_B | GBC_START)) { ui->about_open = false; ui->about_page = 0; }
        return;
    }
    /* the menu with a gamepad or a keyboard */
    int entry[NMENU], n = menu_rows(ui, entry);
    if (pressed & GBC_UP) ui->menu_sel = ui->menu_sel <= 0 ? n - 1 : ui->menu_sel - 1;
    if (pressed & GBC_DOWN) ui->menu_sel = ui->menu_sel < 0 || ui->menu_sel >= n - 1 ? 0 : ui->menu_sel + 1;
    if ((pressed & (GBC_A | GBC_START)) && ui->menu_sel >= 0) ui->pending_action = row_action(ui, ui->menu_sel);
    if (pressed & GBC_B) ui->pending_action = UI_ACT_RESUME;
}

static int row_action(const Ui *ui, int row)
{
    int entry[NMENU], n = menu_rows(ui, entry);
    return row >= 0 && row < n ? menu_action[entry[row]] : UI_ACT_NONE;
}

uint8_t ui_buttons(const Ui *ui) { return ui->menu_open ? 0 : (uint8_t)(ui->touch_buttons | ui->ext_buttons); }

int ui_take_action(Ui *ui)
{
    int a = ui->pending_action;
    ui->pending_action = UI_ACT_NONE;
    return a;
}

/* ------------------------------------------------------------------ what the screen shows */

void ui_nd_state(const Ui *ui, NdState *st)
{
    memset(st, 0, sizeof *st);
    /* the colours of the table while the game is on it (or on one of its bonus stages), else the
     * menus'; on the table, its flipper keys and TILT pad only while the flippers are played (the
     * score count at the end of a ball, the pause menu: B, A and the directional pad) */
    st->set = !ui->in_game ? ND_SET_GREY : nd_set_of_table(ui->table);
    st->letters = !ui->field;
    float target[ND_NBTN];
    nd_targets((uint8_t)(ui->touch_buttons | ui->ext_buttons), ui->field, ui->tee, ui->menu_open, target, &st->pad_dirs);
    for (int i = 0; i < ND_NBTN; i++) st->press[i] = ui->press[i];
    st->menu_open = ui->menu_open;
    if (ui->about_open) {
        /* the page ABOUT: no entries, the texts */
        st->menu_n = 0;
        st->menu_hot = -1;
        static const char *const titles[UI_ABOUT_PAGES] = { "ABOUT 1/5", "ABOUT 2/5", "ABOUT 3/5", "ABOUT 4/5", "ABOUT 5/5" };
        int page = ui->about_page < UI_ABOUT_PAGES ? ui->about_page : 0;
        st->menu_title = titles[page];
        if (page == 0) st->menu_hint = ui->about_hint ? ui->about_hint : MENU_HINT;
        else if (page == 1) st->menu_hint = MENU_HINT2;  /* the rest of the settings */
        else if (page == 2) {                            /* the app, the Game Boy games */
            st->menu_hint = MENU_CREDITS;
            st->menu_credits = MENU_RIGHTS;
            st->menu_rights = "Tap for more.";
        } else if (page == 3) {                          /* the Mega Drive games, its emulator */
            st->menu_hint = MENU_RIGHTS_MD;
            st->menu_credits = "Tap for more.";
        } else {
            st->menu_hint = ui->info[0] ? ui->info : "Nothing measured yet.";
            st->menu_credits = "Tap to go back.";
        }
    } else {
        int entry[NMENU];
        st->menu_n = menu_rows(ui, entry);
        if (st->menu_n > ND_MENU_MAX) st->menu_n = ND_MENU_MAX;      /* never a row without its label */
        st->menu_hot = ui->menu_hot >= 0 ? ui->menu_hot : ui->menu_sel;
        st->menu_title = "Retro Console Pinball Lounge";
        for (int i = 0; i < st->menu_n && i < ND_MENU_MAX; i++) {
            st->menu_label[i] = menu_label(ui, entry[i]);
            st->menu_group[i] = (unsigned char)menu_group(entry[i]);
            if (entry[i] == UI_ENTRY_VIEW && !ui->view_ok) st->menu_off |= 1u << i;
            if (entry[i] == UI_ENTRY_SIDES && !ui_has_sides(ui)) st->menu_off |= 1u << i;
        }
    }
    if (ui->toast[0] && ui->now < ui->toast_until) st->toast = ui->toast;
}

/* ------------------------------------------------------------------ no ROM yet */

#define HOW_TO_IMPORT \
    "Copy it to the phone, then in your file manager, tap it and choose \"Open with\" " \
    "Retro Console Pinball Lounge (or \"Share\" to Retro Console Pinball Lounge).\n\n"

/* the explanation, with the platform's way to open a ROM (Ui.no_rom_how) */
static const char *no_rom_msg(const Ui *ui)
{
    static char buf[3072];
    snprintf(buf, sizeof buf, "%s%s%s",
             "Retro Console Pinball Lounge plays the ROMs of your own cartridges, which are not included. Game Boy: Super "
             "Robot Pinball (English patch), Pokémon Pinball (US) and Generations 1.6, Kirby's Pinball Land, Revenge of the "
             "'Gator and Little Mermaid II. Mega Drive: Psycho Pinball, Devil Crash MD and Dragon's Revenge. Colour and "
             "Generations patches (.ips, .bps) are applied to their games.\n\n",
             ui->no_rom_how ? ui->no_rom_how : HOW_TO_IMPORT,
             "The app keeps its own copy: you only have to do it once.\n\n"
             "From Pinball NS by Reinhard Sharapov 2026. " RIGHTS_GB " " RIGHTS_MD);
    return buf;
}

#define NO_ROM_SUB "Super Robot Pinball, the whole table"

/* the width the text may take: the screen less its side margins (the cut-out, the rounded
 * corners, and a little room) */
static float no_rom_width(const Ui *ui)
{
    float m = ui->W * 0.05f;
    if (ui->inset_l > m) m = (float)ui->inset_l;
    if (ui->inset_r > m) m = (float)ui->inset_r;
    if (ui->corner * 0.3f > m) m = ui->corner * 0.3f;
    return ui->W - 2 * m;
}

/* title, explanation, and the reason of a refused file, every line wrapped to the width; returns
 * the height used */
static float no_rom_layout(const Ui *ui, UiList *l, float px)
{
    float top = (float)ui->inset_t + ui->H * 0.04f;
    float cx = ui->W / 2.0f, w = no_rom_width(ui);
    float y = top;
    y += push_para(l, cx, y, w, px * 2, COL_ACCENT, "Retro Console Pinball Lounge");
    y += FONT_CELL_H * px * 0.4f;
    y += push_para(l, cx, y, w, px, COL_DIM, NO_ROM_SUB);
    y += FONT_CELL_H * px;
    y += push_para(l, cx, y, w, px, COL_TEXT, no_rom_msg(ui));
    if (ui->no_rom_detail[0]) {
        y += FONT_CELL_H * px;
        y += push_para(l, cx, y, w, px, COL_ACCENT, ui->no_rom_detail);
    }
    return y - top;
}

/* the font as large as possible with everything on the screen: lines no wider than the screen
 * (the longest word included) and the whole under the top cut-out, above the bottom one */
static bool no_rom_fits(const Ui *ui, float px)
{
    float w = no_rom_width(ui);
    if (text_w("Retro Console Pinball Lounge", px * 2) > w || text_w(NO_ROM_SUB, px) > w) return false;   /* each on one line */
    return no_rom_layout(ui, NULL, px) <= ui->H - ui->inset_t - ui->inset_b - ui->H * 0.06f;
}

static void draw_no_rom(const Ui *ui, UiList *l)
{
    float px = pxsize(ui->W / (30.0f * FONT_CELL_W));
    while (px > 1 && !no_rom_fits(ui, px)) px -= 1;
    no_rom_layout(ui, l, px);
}

/* FLIPPAD: the zoomed view. The picture is at the right of the canvas (nd_layout, split); the room on its left gets the part
 * of it around the ball, as wide as that room, following the ball smoothly; the part shown is outlined on the picture. A
 * picture the zoomed view shows whole (a menu, a screen of the Game Boy's size) is shown that way only, in the middle. */
static void flippad_view(Ui *ui, UiList *l)
{
    const NdLayout *L = &ui->nd;
    float s = L->scale, m = (float)ui->W * 0.015f;
    float top = (float)ui->inset_t + m, bottom = fminf(L->btn[ND_MENU].y, L->btn[ND_PAD].y) * s - m;   /* above the controls */
    float zw = L->gx * s - 2 * m, room = bottom - top;
    if (zw < 8 || room < 8 || l->n + 8 > UI_MAX_ITEMS) return;
    float z = zw / L->gw, rows = room / z;
    bool whole = rows >= L->gh;
    if (whole) {                                        /* all of it: as large as fits, across the whole width */
        z = fminf(((float)ui->W - 2 * m) / L->gw, room / L->gh);
        rows = (float)L->gh;
        zw = L->gw * z;
    }
    float target = ui->focus_y >= 0 ? (float)ui->focus_y : L->gh * 0.5f;
    ui->cam += (target - ui->cam) * 0.18f;
    if (ui->cam < 0 || ui->cam > L->gh) ui->cam = target;
    float y0 = ui->cam - rows * 0.5f;
    if (y0 > L->gh - rows) y0 = L->gh - rows;
    if (y0 < 0) y0 = 0;
    const UiItem *pic = &l->item[l->n - 1];
    if (whole) {                                        /* the small picture hidden under the large one */
        UiItem *bg = &l->item[l->n++];
        memset(bg, 0, sizeof *bg);
        bg->kind = UI_SHAPE;
        bg->x = 0; bg->y = 0; bg->w = (float)ui->W; bg->h = bottom + m * 0.5f;
        bg->color = 0xFF000000u;
    }
    UiItem *it = &l->item[l->n++];
    *it = *pic;
    it->x = whole ? ((float)ui->W - zw) / 2 : m;
    it->y = top;
    it->w = zw;
    it->h = rows * z;
    it->sx0 = (float)L->gx; it->sx1 = (float)(L->gx + L->gw);
    it->sy0 = L->gy + y0;   it->sy1 = L->gy + y0 + rows;
    if (!whole) {
        UiRect r = { L->gx * s, (L->gy + y0) * s, L->gw * s, rows * s };
        push_box(l, r, 0, 0x00000000u, 0xC0FFFFFFu, fmaxf(2.0f, s * 0.6f));
    }
    /* black under the pictures, but MENU and START (the colour the game's picture continues with does not belong here) */
    float cb = it->y + it->h, pb = whole ? cb : (L->gy + L->gh) * s, xr = whole ? 0 : L->gx * s - 1;
    const NdRect *mn = &L->btn[ND_MENU], *st = &L->btn[ND_START];
    float py0 = mn->y * s - 2, py1 = (mn->y + mn->h + 2) * s, end = L->ch * s;
    UiRect cover[5] = { { 0, cb, xr, py0 - cb }, { xr, pb, (float)ui->W - xr, py0 - pb }, { 0, py0, mn->x * s - 2, py1 - py0 },
                        { (st->x + st->w) * s + 2, py0, (float)ui->W, py1 - py0 }, { 0, py1, (float)ui->W, end - py1 } };
    if (whole) cover[0].w = (float)ui->W;
    for (int k = 0; k < 5; k++)
        if (cover[k].w > 0 && cover[k].h > 0 && l->n < UI_MAX_ITEMS) push_box(l, cover[k], 0, 0xFF000000u, 0, 0);
}

void ui_build(Ui *ui, UiList *l, int fw, int fh)
{
    l->n = 0;
    l->text_n = 0;

    if (ui->no_rom || ui->picker) {
        UiItem *it = &l->item[l->n++];
        memset(it, 0, sizeof *it);
        it->kind = UI_SHAPE;
        it->w = (float)ui->W;
        it->h = (float)ui->H;
        it->color = COL_BG;
        if (ui->picker) draw_picker(ui, l);
        else draw_no_rom(ui, l);
        return;
    }
    /* one picture: the canvas made by the app (app_frame) */
    nd_update(ui, fw, fh);
    float target[ND_NBTN];
    uint8_t dirs;
    nd_targets((uint8_t)(ui->touch_buttons | ui->ext_buttons), ui->field, ui->tee, ui->menu_open, target, &dirs);
    nd_animate(ui->press, target);
    UiItem *it = &l->item[l->n++];
    memset(it, 0, sizeof *it);
    it->kind = UI_GAME;
    it->w = ui->nd.cw * ui->nd.scale;
    it->h = ui->nd.ch * ui->nd.scale;
    /* the filter and the colours: the whole picture alike, the controls and the menu as the game */
    it->filter = ui->filter;
    it->colors = ui->colors;
    it->fx0 = 0;
    it->fy0 = 0;
    it->fx1 = (float)ui->nd.cw;
    it->fy1 = (float)ui->nd.ch;
    if (ui->nd.split && !ui->menu_open) flippad_view(ui, l);
}
