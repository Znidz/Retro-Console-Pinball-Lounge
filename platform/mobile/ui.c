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
#include "version.h"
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
#define COL_OFF       0xFF59626Fu          /* a setting that does nothing for this game */
#define COL_PANEL     0xFF141922u
#define COL_ROW       0xFF222A35u
#define COL_HOT       0xFF3A4350u
#define COL_EDGE      0xFF566274u
#define COL_LINE      0xFF2A3340u

#define NMENU UI_MENU_ITEMS
_Static_assert(NMENU == UI_ENTRY_QUIT + 1, "a row for each entry");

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

/* A text centred on a point */
static void push_text_c(UiList *l, float cx, float cy, float px, uint32_t c, const char *s)
{
    push_text(l, floorf(cx - text_w(s, px) / 2 + 0.5f), floorf(cy - FONT_H * px / 2 + 0.5f), px, c, s);
}

/* word-wrapped paragraph, centred on x, or (left) from x; returns the height used (l == NULL: measure only) */
static float push_para_at(UiList *l, float cx, float y, float maxw, float px, uint32_t c, const char *s, bool left)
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
        if (n && l && left) push_text(l, floorf(cx), floorf(y + 0.5f), px, c, line);
        else if (n && l) push_text_c(l, cx, y + FONT_H * px / 2, px, c, line);
        y += FONT_CELL_H * px * 1.15f;
        p = best;
        while (*p == ' ') p++;
        if (*p == '\n') p++;
    }
    return y - y0;
}

/* A paragraph centred, its lines cut at `maxw`. Returns where the next one starts */
static float push_para(UiList *l, float cx, float y, float maxw, float px, uint32_t c, const char *s)
{
    return push_para_at(l, cx, y, maxw, px, c, s, false);
}

/* A box with a border and round corners */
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

/* a steel pinball, d across (the menu's mark) */
static void push_ball(UiList *l, float cx, float cy, float d)
{
    push_box(l, (UiRect){ cx - d / 2, cy - d / 2, d, d }, d / 2, 0xFF9098A8u, 0xFF5A6270u, d * 0.1f);
    push_box(l, (UiRect){ cx - d * 0.28f, cy - d * 0.30f, d * 0.40f, d * 0.40f }, d * 0.2f, 0xFFD4D9E2u, 0, 0);
    push_box(l, (UiRect){ cx - d * 0.21f, cy - d * 0.23f, d * 0.18f, d * 0.18f }, d * 0.09f, 0xFFFFFFFFu, 0, 0);
}

static float pxsize(float v) { return v < 1 ? 1 : floorf(v); }

/* ------------------------------------------------------------------ layout */

/* The interface as at the first start */
void ui_init(Ui *ui)
{
    memset(ui, 0, sizeof *ui);
    font_init();
    ui->vibration = UI_VIBRATION_FULL;
    ui->sound = true;
    ui->soft = 1;
    ui->touch_mode = UI_TOUCH_TILT;
    ui->menu_hot = -1;
    for (int i = 0; i < UI_MAX_POINTERS; i++) { ui->ptr[i].id = -1; ui->ptr[i].key = -1; }
}

/* The parts of the screen the phone keeps */
void ui_set_insets(Ui *ui, int top, int bottom, int left, int right, int corner)
{
    if (top == ui->inset_t && bottom == ui->inset_b && left == ui->inset_l && right == ui->inset_r && corner == ui->corner) return;
    ui->inset_t = top; ui->inset_b = bottom; ui->inset_l = left; ui->inset_r = right; ui->corner = corner;
    if (ui->W > 0 && ui->H > 0) ui_layout(ui, ui->W, ui->H);
}

/* The screen's size */
void ui_layout(Ui *ui, int W, int H)
{
    ui->W = W;
    ui->H = H;
    ui->nd_fw = ui->nd_fh = 0;                          /* the layout follows the image */
}

/* FLIPPAD: the rows of the screen above the pad: its top edge is UI_FLIPPAD_MM above the phone's bottom edge, the screen starts
 * bezel_mm above that. 41 to 80 % of the screen, whatever the phone says of itself */
int ui_pad_top(const Ui *ui)
{
    float mm = ui->px_mm > 0 ? ui->px_mm : ui->W / 65.0f, bezel = ui->bezel_mm > 0 ? ui->bezel_mm : 3.5f;
    float top = ui->H - (UI_FLIPPAD_MM + UI_FLIPPAD_MARGIN_MM + ui->pad_adj - bezel) * mm;
    float lo = ui->H * 0.41f, hi = ui->H * 0.80f;
    return (int)(top < lo ? lo : top > hi ? hi : top);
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
    int H = ui->flippad ? ui_pad_top(ui) : ui->H, ib = ui->flippad ? 0 : ui->inset_b;
    int lw = ui->lay_w, lh = ui->lay_h;
    /* 3.4: a picture much shorter than the game's table (a cutscene, a menu, the board of a battle) is as wide as the screen,
     * like the table: at the table's scale it was a small picture between two strips */
    if (lw > 0 && fh < lh * 3 / 4 && scene == ND_SCENE_SCREEN) { lw = fw; lh = fh; }
    if (fw == ui->nd_fw && fh == ui->nd_fh && lw == ui->nd_lw && lh == ui->nd_lh && scene == ui->nd_sc && ui->nd.sw == ui->W && ui->nd.sh == H && ui->nd.tee == ui->tee &&
        ui->nd.hidden == hidden && ui->nd.corners == (hidden && !ui->flippad) && ui->nd.sides == nd_sides_for(ui->sides, ui->walls_ok, ui->tv) &&
        ui->nd.old == (ui->filter == UI_FILTER_DMG) && ui->nd.sys == ui->theme.sys) return;   /* sides: 3.4, SIDES showed only later */
    /* 3.0: no small picture beside a zoomed one: the table at the width of the screen, scrolled (FULL WIDTH, screen.c) */
    nd_layout(&ui->nd, ui->W, H, ui->inset_t, ib, ui->corner, fw, fh, scene, ui->tee, hidden, lw, lh);
    ui->nd.sides = nd_sides_for(ui->sides, ui->walls_ok, ui->tv);
    ui->nd.old = ui->filter == UI_FILTER_DMG;
    ui->nd.sys = ui->theme.sys;
    ui->nd.corners = hidden && !ui->flippad;
    ui->nd.block = ui->con_w > 0 ? (int)((float)ui->nd.cw / ui->con_w + 0.8f)      /* a little larger rather than smaller */ : 1;
    ui->nd_lw = lw;
    ui->nd_lh = lh;
    ui->nd_fw = fw;
    ui->nd_fh = fh;
    ui->nd_sc = scene;
}

void ui_nd_prepare(Ui *ui, int fw, int fh, int scene, bool tee) { ui->scene = scene; ui->tee = tee; nd_update(ui, fw, fh); }

/* ------------------------------------------------------------------ menu */

/* the name of an entry and, for a setting, what it is set to (NULL: none) */
static const char *menu_label(const Ui *ui, int i, const char **value)
{
    *value = NULL;
    switch (i) {
    case UI_ENTRY_RESUME: return "RESUME";
    case UI_ENTRY_RESTART: return "RESTART GAME";
    case UI_ENTRY_GAME: return "CHANGE GAME";
    case UI_ENTRY_QUICKSAVE: return "QUICK SAVE";
    case UI_ENTRY_QUICKLOAD: return "LOAD QUICK SAVE";
    case UI_ENTRY_VIEW: *value = ui->flippad || (ui->full_width && ui->view_ok) ? "FULL WIDTH" : "WHOLE TABLE"; return "VIEW";
    case UI_ENTRY_SIDES: {
        int sd = nd_sides_for(ui->sides, ui->walls_ok, ui->tv);
        *value = sd == ND_SIDES_BLUR ? "BLUR" : sd == ND_SIDES_FRAME ? "FRAME" : sd == ND_SIDES_WALLS ? "WALLS" : sd == ND_SIDES_CONSOLE ? "CONSOLE" : "BLANK";
        return "SIDES";
    }
    case UI_ENTRY_CONTROLS: *value = ui->flippad ? "FLIPPAD" : ui->hide_controls ? "HIDDEN" : "SHOWN"; return "CONTROLS";
    case UI_ENTRY_PAD_EDGE: {
        static const char *const MM[] = { "-6 MM", "-4 MM", "-2 MM", "AUTO", "+2 MM", "+4 MM", "+6 MM" };
        *value = MM[(ui->pad_adj + UI_PAD_ADJ_MAX) / 2];
        return "PAD EDGE";
    }
    case UI_ENTRY_TOUCH: *value = ui->touch_mode == UI_TOUCH_FLIPPERS ? "FLIPPERS" : ui->touch_mode == UI_TOUCH_OFF ? "OFF" : "TILT"; return "GAME TOUCH";
    case UI_ENTRY_MOTION: *value = ui->motion ? "ON" : "OFF"; return "MOTION TILT";
    case UI_ENTRY_VIBRATION: *value = ui->vibration == UI_VIBRATION_FULL ? "FULL" : ui->vibration ? "LIGHT" : "OFF"; return "VIBRATION";
    case UI_ENTRY_SOUND: *value = ui->sound ? "ON" : "OFF"; return "SOUND";
    case UI_ENTRY_SOFT: *value = ui->soft > 1 ? "STRONG" : ui->soft ? "LIGHT" : "OFF"; return "LOW PASS FILTER";
    case UI_ENTRY_FILTER: *value = ui_filter_name(ui->filter); return "SCREEN FILTER";
    case UI_ENTRY_BOARD: return "LEADERBOARD";
    case UI_ENTRY_NAME: *value = ui->name[0] ? ui->name : "NOT SET"; return "NAME";
    case UI_ENTRY_ABOUT: *value = "VERSION " LOUNGE_VERSION; return "ABOUT";
    default: return "QUIT";
    }
}

/* A filter's name in the menu */
const char *ui_filter_name(int filter)
{
    static const char *const NAME[UI_FILTERS] = { "NONE", "DOT", "LCD", "SCANLINES", "CRT S-VIDEO", "CRT RF", "GAME BOY COLOR", "GAME BOY GREEN" };
    return NAME[filter >= 0 && filter < UI_FILTERS ? filter : 0];
}

/* The filter after this one, of those for this console. `dmg`: GAME BOY GREEN has the ROM it needs */
int ui_filter_next(int filter, bool tv, bool dmg)
{
    static const int GB[] = { UI_FILTER_DOT, UI_FILTER_LCD, UI_FILTER_GBC, UI_FILTER_DMG, UI_FILTER_NONE };
    static const int TV[] = { UI_FILTER_SCAN, UI_FILTER_SVIDEO, UI_FILTER_RF, UI_FILTER_NONE };
    const int *of = tv ? TV : GB;
    int n = tv ? 4 : 5, i = 0;
    while (i < n && of[i] != filter) i++;
    i = i >= n - 1 ? 0 : i + 1;
    if (of[i] == UI_FILTER_DMG && !dmg) i++;
    return of[i];
}

/* it does nothing for the game played: greyed */
static bool menu_off(const Ui *ui, int i)
{
    return (i == UI_ENTRY_VIEW && !ui->view_ok) || (i == UI_ENTRY_SIDES && !ui_has_sides(ui));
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
    for (int i = 0; i < NMENU; i++) if (!(ui->menu_hide & (1u << i)) && (i != UI_ENTRY_PAD_EDGE || ui->flippad) && ((i != UI_ENTRY_BOARD && i != UI_ENTRY_NAME) || ui->can_board)) entry[n++] = i;
    return n;
}

static int row_action(const Ui *ui, int row);

/* a score with its commas */
static void score_text(char *out, size_t n, long long v)
{
    char d[32];
    int k = snprintf(d, sizeof d, "%lld", v);
    size_t o = 0;
    for (int i = 0; i < k && o + 2 < n; i++) {
        if (i && (k - i) % 3 == 0) out[o++] = ',';
        out[o++] = d[i];
    }
    out[o] = 0;
}

/* the picture leaves room at the sides of the screen (SIDES does something) */
bool ui_has_sides(const Ui *ui) { return ui->nd.scale > 0 && ui->nd.gw < ui->nd.cw - 2; }

static const int menu_action[NMENU] = {           /* by UI_ENTRY_* */
    [UI_ENTRY_RESUME] = UI_ACT_RESUME, [UI_ENTRY_RESTART] = UI_ACT_RESET, [UI_ENTRY_GAME] = UI_ACT_NEXT_GAME,
    [UI_ENTRY_QUICKSAVE] = UI_ACT_QUICKSAVE, [UI_ENTRY_QUICKLOAD] = UI_ACT_QUICKLOAD,
    [UI_ENTRY_VIEW] = UI_ACT_TOGGLE_VIEW, [UI_ENTRY_SIDES] = UI_ACT_TOGGLE_SIDES, [UI_ENTRY_CONTROLS] = UI_ACT_TOGGLE_CONTROLS, [UI_ENTRY_PAD_EDGE] = UI_ACT_NEXT_PAD_EDGE, [UI_ENTRY_TOUCH] = UI_ACT_NEXT_TOUCH,
    [UI_ENTRY_MOTION] = UI_ACT_TOGGLE_MOTION, [UI_ENTRY_VIBRATION] = UI_ACT_TOGGLE_VIBRATION, [UI_ENTRY_SOUND] = UI_ACT_TOGGLE_SOUND, [UI_ENTRY_SOFT] = UI_ACT_NEXT_SOFT,
    [UI_ENTRY_FILTER] = UI_ACT_NEXT_FILTER, [UI_ENTRY_BOARD] = UI_ACT_BOARD, [UI_ENTRY_NAME] = UI_ACT_NAME,
    [UI_ENTRY_ABOUT] = UI_ACT_ABOUT, [UI_ENTRY_QUIT] = UI_ACT_QUIT
};

/* The pages ABOUT: a subject a line, its name before a '|', then what it is (3.1). */
static const char *const ABOUT_SCREEN =
    "VIEW|WHOLE TABLE: all the table at once. FULL WIDTH: as wide as the screen, scrolling with the ball. Each game keeps its "
    "own. Grey: the whole table already fits.\n"
    "SIDES|What is beside a table narrower than the screen. BLUR: a blurred copy of it. FRAME: a frame in its colours. "
    "WALLS: its walls continued, for the games whose walls allow it. CONSOLE: a handheld console around it, for Game Boy games. BLANK: black.\n"
    "SCREEN FILTER|Game Boy games: DOT, LCD, GAME BOY COLOR, and for Kirby and 'Gator GAME BOY GREEN, which plays them without their colour patch. Mega Drive and Super Nintendo games: an old television. SCANLINES: its lines only. "
    "CRT S-VIDEO: a good set and cable. CRT RF: an aerial cable, soft and noisy.\n"
    "CHANGE GAME|The games added. + ADD GAMES takes ROMs, patches or zips of them; + ADD FOLDER a folder of them.";
static const char *const ABOUT_CONTROLS =
    "THE FLIPPERS|Tap the bottom left and right of the screen, in every game.\n"
    "CONTROLS|HIDDEN: MENU and START only. The bottom left and right still play the flippers, a swipe above them nudges the table that way, and so does moving the phone (MOTION TILT). FLIPPAD: for an 8BitDo FlipPad on "
    "the bottom of the phone; the game stays above it.\n"
    "PAD EDGE|With FLIPPAD: AUTO puts the game just above the pad. + if the pad still covers some of it, - if there is a gap.\n"
    "GAME TOUCH|A finger on the table. TILT: its left, middle or right third tilts that way (a swipe, with the controls hidden). FLIPPERS: its halves play the "
    "flippers.\n"
    "MOTION TILT|Tap a side of the phone to tilt that way; shake it up and down for the upper tilt.\n"
    "VIBRATION|What the ball hits, harder or softer: walls, flippers, bumpers. LIGHT: half as strong, without the lightest.";
static const char *MENU_CREDITS = "THE APP|From Pinball NS, made by Reinhard Sharapov 2026. The television is CRTS by Timothy Lottes, the colour screen lcd3x by Gigaherz and gbc-color by hunterk and Pokefan531, adapted. Controls after a design by Gianchy3000. "
    "Pokémon Pinball Generations by RainbowDevs (formerly TPPDevs).\n";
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
    "Devil Crash MD: Copyright 1990 Naxat Soft, 1991 Technosoft. Mega Drive " \
    "and Genesis are trademarks of Sega. The Mega Drive is Genesis Plus GX: Copyright 1998-2003 Charles MacDonald, " \
    "2007-2026 Eke-Eke, some portions copyright Nicola Salmoria and the MAME team (its licence: not for sale)."
#define RIGHTS_SN \
    "Battle Pinball: Copyright 1995 Banpresto, Ishimori Pro, Toei, Tsuburaya Pro, Sotsu Agency, Sunrise. " \
    "Super Nintendo is a trademark of Nintendo. The Super Nintendo is LakeSnes: " \
    "Copyright 2021-2023 angelo_wf, 2024-2025 dinkc64 (MIT licence)."

/* ---- the menu's box and rows (3.1): the size of the screen's, not of the game's picture */
typedef struct { UiRect box; float px, tpx, head, row, gap; int entry[NMENU], n; } MenuBox;

/* the panel's sides: as wide as the picker's buttons, at most as wide as its text needs on a tablet */
static float panel_w(const Ui *ui, float px)
{
    float w = ui->W * 0.88f, most = px * 230;
    float l = (float)ui->inset_l, r = (float)ui->inset_r;
    if (w > ui->W - 2 * fmaxf(l, r) - px * 4) w = ui->W - 2 * fmaxf(l, r) - px * 4;
    return floorf(w > most ? most : w);
}

/* the size of a letter's pixel in the menu, its pages and the messages: whole screen pixels, about 30 letters across a phone */
static float ui_px(const Ui *ui)
{
    float side = fminf((float)ui->W, ui->H * 0.56f);
    return pxsize(side / 190.0f);
}

/* the bottom of the part of the screen the menu may take: above an 8BitDo FlipPad (its buttons play the menu) */
static float free_bottom(const Ui *ui) { return ui->flippad && !ui->picker ? (float)ui_pad_top(ui) : (float)(ui->H - ui->inset_b) - ui->H * 0.02f; }

/* The size of the title's letters: as large as fits, twice the text's at most */
static float title_px(float w, float px)
{
    float t = pxsize((w - px * 40) / text_w("Retro Console Pinball Lounge", 1.0f));
    return t > px * 2 ? px * 2 : t;
}

/* The menu's rows, as large as the screen allows */
static void menu_layout(const Ui *ui, MenuBox *m)
{
    memset(m, 0, sizeof *m);
    m->n = menu_rows(ui, m->entry);
    float px = ui_px(ui), top = ui->inset_t + ui->H * (ui->flippad ? 0.005f : 0.02f), room = free_bottom(ui) - top;
    int groups = 0;
    for (int i = 1; i < m->n; i++) groups += menu_group(m->entry[i]) != menu_group(m->entry[i - 1]);
    for (;; px -= 1) {
        m->px = px;
        m->head = px * 26;
        m->gap = px * 7;
        m->row = floorf((room - m->head - groups * m->gap - px * 8) / m->n);
        if (m->row > px * 19) m->row = px * 19;          /* a finger's height */
        if (m->row >= px * 11 || px <= 1) break;
    }
    float w = panel_w(ui, px), h = m->head + m->n * m->row + groups * m->gap + px * 8;
    m->tpx = title_px(w, px);
    m->box = (UiRect){ floorf((ui->W - w) / 2), floorf(top + (room - h) / 2), w, h };
}

/* Where a row is; groups of rows have a gap between them */
static UiRect menu_row_rect(const MenuBox *m, int i)
{
    float y = m->box.y + m->head + m->px * 4 + i * m->row;
    for (int k = 1; k <= i; k++) if (menu_group(m->entry[k]) != menu_group(m->entry[k - 1])) y += m->gap;
    return (UiRect){ m->box.x + m->px * 4, y, m->box.w - m->px * 8, m->row };
}

/* The same for the tests, which touch the menu as a finger does */
UiRect ui_menu_item(const Ui *ui, int i)
{
    MenuBox m;
    menu_layout(ui, &m);
    if (i < 0 || i >= m.n) return (UiRect){ 0, 0, 0, 0 };
    return menu_row_rect(&m, i);
}

/* the row under a finger (-1: none), and whether it is in the box */
static int menu_hit(const Ui *ui, float x, float y, bool *in)
{
    MenuBox m;
    menu_layout(ui, &m);
    *in = x >= m.box.x && x < m.box.x + m.box.w && y >= m.box.y && y < m.box.y + m.box.h;
    for (int i = 0; i < m.n; i++) {
        UiRect r = menu_row_rect(&m, i);
        if (x >= m.box.x && x < m.box.x + m.box.w && y >= r.y && y < r.y + r.h) return i;
    }
    return -1;
}

/* everything behind it darkened, its box and its title bar */
static void push_panel(const Ui *ui, UiList *l, UiRect b, float px, float head, float tpx, const char *title)
{
    push_box(l, (UiRect){ 0, 0, (float)ui->W, (float)ui->H }, 0, 0xB4000000u, 0, 0);
    push_box(l, b, px * 5, COL_PANEL, COL_EDGE, px);
    push_text_c(l, b.x + b.w / 2, b.y + head / 2, tpx, COL_ACCENT, title);
    float d = px * 9, tw = text_w(title, tpx);
    push_ball(l, b.x + b.w / 2 - tw / 2 - d * 1.1f, b.y + head / 2, d);
    push_ball(l, b.x + b.w / 2 + tw / 2 + d * 1.1f, b.y + head / 2, d);
    push_box(l, (UiRect){ b.x + px * 6, b.y + head - px, b.w - px * 12, px }, 0, COL_LINE, 0, 0);
}

/* The menu */
static void draw_menu(const Ui *ui, UiList *l)
{
    MenuBox m;
    menu_layout(ui, &m);
    float px = m.px;
    push_panel(ui, l, m.box, px, m.head, m.tpx, "Retro Console Pinball Lounge");
    int hot = ui->menu_hot >= 0 ? ui->menu_hot : ui->menu_sel;
    for (int i = 0; i < m.n; i++) {
        UiRect r = menu_row_rect(&m, i);
        const char *value, *name = menu_label(ui, m.entry[i], &value);
        bool off = menu_off(ui, m.entry[i]);
        if (i > 0 && menu_group(m.entry[i]) != menu_group(m.entry[i - 1]))
            push_box(l, (UiRect){ r.x + px * 2, r.y - m.gap / 2 - px / 2, r.w - px * 4, px }, 0, COL_LINE, 0, 0);
        if (i == hot) push_box(l, r, px * 3, COL_HOT, 0, 0);
        float cy = r.y + r.h / 2;
        push_text(l, r.x + px * 6, floorf(cy - FONT_H * px / 2 + 0.5f), px, off ? COL_OFF : COL_TEXT, name);
        if (value) push_text(l, r.x + r.w - px * 6 - text_w(value, px), floorf(cy - FONT_H * px / 2 + 0.5f), px, off ? COL_OFF : COL_ACCENT, value);
    }
}

/* ---- the pages ABOUT */
static int about_pages(const Ui *ui) { return ui->info[0] ? UI_ABOUT_PAGES : UI_ABOUT_PAGES - 1; }

/* The pages of ABOUT */
static const char *about_page_text(const Ui *ui, int page, const char **title)
{
    static char buf[2048];
    switch (page) {
    case 0: *title = "THE SCREEN"; return ABOUT_SCREEN;
    case 1: *title = "THE CONTROLS"; return ui->about_hint ? ui->about_hint : ABOUT_CONTROLS;
    case 2: *title = "CREDITS"; snprintf(buf, sizeof buf, "%s%s", MENU_CREDITS, RIGHTS_GB); return buf;
    case 3: *title = "CREDITS"; return RIGHTS_MD;
    case 4: *title = "CREDITS"; return RIGHTS_SN;
    default: *title = "THIS PHONE"; return ui->info;
    }
}

/* its subjects: the name in gold, the text under it; l NULL: measured only */
static float about_text(UiList *l, float x, float y, float w, float px, const char *s)
{
    float y0 = y;
    static char part[1024];
    while (*s) {
        const char *e = strchr(s, '\n'), *bar;
        size_t n = e ? (size_t)(e - s) : strlen(s);
        if (n >= sizeof part) n = sizeof part - 1;
        memcpy(part, s, n);
        part[n] = 0;
        bar = strchr(part, '|');
        if (bar) {
            char name[64];
            snprintf(name, sizeof name, "%.*s", (int)(bar - part) < 63 ? (int)(bar - part) : 63, part);
            y += push_para_at(l, x, y, w, px, COL_ACCENT, name, true) + px;
        }
        y += push_para_at(l, x, y, w, px, COL_TEXT, bar ? bar + 1 : part, true) + (bar ? px * 7 : 0);
        s += n;
        if (*s == '\n') s++;
    }
    return y - y0;
}

/* A page of ABOUT, its letters as large as fit */
static void draw_about(const Ui *ui, UiList *l)
{
    int pages = about_pages(ui), page = ui->about_page < pages ? ui->about_page : pages - 1;
    const char *title, *s = about_page_text(ui, page, &title);
    char head[48];
    snprintf(head, sizeof head, "%s  %d/%d", title, page + 1, pages);
    float px = ui_px(ui), top = ui->inset_t + ui->H * (ui->flippad ? 0.005f : 0.02f), room = free_bottom(ui) - top;
    float w = panel_w(ui, px), h = 0, headh, foot;
    bool body = false;
    for (;; px -= 1) {                                  /* the text as large as fits, one size for all the pages */
        headh = px * 26;
        foot = px * 22;
        h = 0;
        body = true;
        for (int p = 0; p < pages; p++) {
            const char *t, *q = about_page_text(ui, p, &t);
            float th = about_text(NULL, 0, 0, w - px * 20, px, q);
            if (th > h) h = th;
        }
        if (headh + px * 6 + h + foot <= room || px <= 1) break;
    }
    (void)body;
    s = about_page_text(ui, page, &title);              /* (the pages share a buffer) */
    h += headh + px * 6 + foot;
    UiRect b = { floorf((ui->W - w) / 2), floorf(top + (room - h) / 2), w, h };
    push_panel(ui, l, b, px, headh, px * 1.0f, head);
    about_text(l, b.x + px * 10, b.y + headh + px * 6, w - px * 20, px, s);
    push_text_c(l, b.x + b.w / 2, b.y + b.h - foot / 2, px, COL_DIM, page + 1 < pages ? "TAP FOR MORE" : "TAP TO GO BACK");
}

/* 5.0: the leaderboard's page: its box, its letters' size, its rows (5.1: under four tabs) */
typedef struct { UiRect box; float px, row, head; } BoardBox;
static void board_layout(const Ui *ui, BoardBox *m)
{
    float px = ui_px(ui), top = ui->inset_t + ui->H * (ui->flippad ? 0.005f : 0.02f), room = free_bottom(ui) - top, w, h;
    for (;; px -= 1) {
        w = panel_w(ui, px); m->row = px * 15; m->head = px * 62;
        h = m->head + 10 * m->row + px * 40;
        if (h <= room || px <= 1) break;
    }
    m->px = px;
    m->box = (UiRect){ floorf((ui->W - w) / 2), floorf(top + (room - h) / 2), w, h };
}

static const char *const BOARD_TAB[4] = { "TODAY", "WEEK", "MONTH", "ALL TIME" }, *const BOARD_KEY[4] = { "#today ", "#week ", "#month ", "#all " };

/* a tab: as wide as its word asks, all of them filling the box */
static UiRect board_tab_rect(const BoardBox *m, int k)
{
    float px = m->px, all = 0, x = m->box.x + px * 8, w = 0, gap = px * 3, words = 0;
    for (int i = 0; i < 4; i++) words += text_w(BOARD_TAB[i], px);
    all = m->box.w - px * 16 - 3 * gap;
    for (int i = 0; i <= k; i++) { if (i) x += w + gap; w = text_w(BOARD_TAB[i], px) + (all - words) / 4; }
    return (UiRect){ x, m->box.y + px * 40, w, px * 16 };
}

/* the tab shown, and what the server said of it: rank, how many, the best score; its lines. NULL: no answer yet */
static const char *board_of(const Ui *ui, int k, int *rank, int *all, long long *best)
{
    const char *p = ui->board[0] == '#' ? strstr(ui->board, BOARD_KEY[k]) : NULL;
    if (!p || sscanf(p + strlen(BOARD_KEY[k]), "%d %d %lld", rank, all, best) != 3) return NULL;
    p = strchr(p, '\n');
    return p ? p + 1 : "";
}

static int board_shown(const Ui *ui)
{
    int rank, all;
    long long best;
    if (ui->board_tab >= 0) return ui->board_tab;
    for (int k = 0; k < 4; k++) if (board_of(ui, k, &rank, &all, &best) && all) return k;
    return 0;
}

/* The ten best of the game played, and the player's place */
static void draw_board(const Ui *ui, UiList *l)
{
    static const char *const NONE[4] = { "No scores today yet. Yours could be the first!", "No scores this week yet. Yours could be the first!",
                                         "No scores this month yet. Yours could be the first!", "No scores yet. Yours could be the first!" };
    static const char *const WHEN[4] = { "today", "this week", "this month", "of all time" };
    BoardBox m;
    board_layout(ui, &m);
    const UiRect b = m.box;
    const float px = m.px, w = b.w;
    push_panel(ui, l, b, px, px * 26, px, "LEADERBOARD");
    push_text_c(l, b.x + w / 2, b.y + px * 33, px, COL_DIM, ui->board_title);
    int k = board_shown(ui), rank = 0, all = 0;
    for (int i = 0; i < 4; i++) {
        UiRect r = board_tab_rect(&m, i);
        push_box(l, r, px * 3, i == k ? COL_HOT : COL_ROW, i == k ? COL_ACCENT : COL_EDGE, px);
        push_text_c(l, r.x + r.w / 2, r.y + r.h / 2, px, i == k ? COL_ACCENT : COL_DIM, BOARD_TAB[i]);
    }
    float y = b.y + m.head + px * 4, x0 = b.x + px * 10, x1 = b.x + w - px * 10;
    long long best = 0;
    char s[80], n[32];
    const char *p = board_of(ui, k, &rank, &all, &best);
    if (!p) push_para(l, b.x + w / 2, y + 3 * m.row, w - px * 30, px, COL_TEXT, ui->board[0] == '?' ? ui->board + 1 : "");
    else {
        for (int i = 0; *p && *p != '#' && i < 10; i++, y += m.row) {
            char name[24] = "";
            long long score = 0;
            if (sscanf(p, "%23[^\t]\t%lld", name, &score) != 2) break;
            uint32_t c = i + 1 == rank ? COL_ACCENT : COL_TEXT;
            snprintf(s, sizeof s, "%d", i + 1);
            push_text(l, x0 + px * 12 - text_w(s, px), y, px, COL_DIM, s);
            push_text(l, x0 + px * 20, y, px, c, name);
            score_text(s, sizeof s, score);
            push_text(l, x1 - text_w(s, px), y, px, c, s);
            if (!(p = strchr(p, '\n'))) break;
            p++;
        }
        if (!all) push_para(l, b.x + w / 2, b.y + m.head + 3 * m.row, w - px * 30, px, COL_TEXT, NONE[k]);
        score_text(n, sizeof n, best);
        if (!ui->name[0]) snprintf(s, sizeof s, "Set your NAME to be here");
        else if (rank) snprintf(s, sizeof s, "%s: number %d %s", ui->name, rank, WHEN[k]);
        else snprintf(s, sizeof s, "%s: no score here yet", ui->name);
        push_text_c(l, b.x + w / 2, b.y + b.h - px * 27, px, COL_ACCENT, s);
    }
    push_text_c(l, b.x + w / 2, b.y + b.h - px * 11, px, COL_DIM, "TAP TO GO BACK");
}

/* A tap on the page: a tab, or back to the menu */
static void board_tap(Ui *ui, float x, float y)
{
    BoardBox m;
    board_layout(ui, &m);
    for (int k = 0; k < 4; k++) {
        UiRect r = board_tab_rect(&m, k);
        if (x >= r.x - m.px * 1.5f && x < r.x + r.w + m.px * 1.5f && y >= r.y - m.px * 6 && y < r.y + r.h + m.px * 6) { ui->board_tab = k; return; }
    }
    ui->board_open = false;
}

/* The next page, or back to the menu after the last */
static void about_next(Ui *ui)
{
    if (ui->about_page < about_pages(ui) - 1) ui->about_page++;
    else { ui->about_open = false; ui->about_page = 0; }
}

/* ---- a message: at the top, clear of the flippers, over any screen (the picker's too) */
static void draw_toast(const Ui *ui, UiList *l)
{
    if (!ui->toast[0] || ui->now >= ui->toast_until) return;
    float px = ui_px(ui), most = panel_w(ui, px) - px * 20;
    float w = text_w(ui->toast, px);
    if (w > most) w = most;
    float h = push_para(NULL, 0, 0, w + px * 2, px, 0, ui->toast);
    UiRect b = { floorf((ui->W - w) / 2 - px * 9), ui->inset_t + ui->H * 0.015f, w + px * 18, h + px * 10 };
    if (ui->picker) b.y = ui->H - ui->inset_b - ui->H * 0.02f - b.h;            /* under the games there: its title is at the top */
    push_box(l, b, px * 5, 0xF8141922u, COL_ACCENT, px);
    push_para(l, ui->W / 2.0f, b.y + px * 6, w + px * 2, px, COL_TEXT, ui->toast);
}

/* The menu opened or closed; the fingers down before no longer count */
void ui_open_menu(Ui *ui, bool open)
{
    ui->menu_open = open;
    ui->about_open = ui->board_open = false;
    ui->about_page = 0;
    ui->menu_hot = -1;
    ui->menu_sel = -1;
    for (int i = 0; i < UI_MAX_POINTERS; i++) { ui->ptr[i].id = -1; ui->ptr[i].active = false; ui->ptr[i].buttons = 0; ui->ptr[i].key = -1; }
    ui->touch_buttons = 0;
}

/* A short message at the bottom of the screen */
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

/* The console's buttons for a control touched: not the same on a table and in a menu */
static uint8_t key_buttons(const Ui *ui, int key, uint8_t dirs, bool tee)
{
    if ((ui->srp || ui->kirby || ui->gator) && ui->field && key == ND_PAD) return ui_tilt_buttons(ui, dirs ? dirs : ND_DIR_UP);
    return nd_key_buttons(key, dirs, ui->field, tee);
}

/* 4.4 (the user's wish): the controls hidden, a finger above the corners of the flippers nudges the table by a swipe, the way it goes, once for each
 * time it comes down; not by a tap, which was one more nudge at each flip that came down too high. While the table is played: in the game's menus
 * a tap is an arrow, as before */
#define NUDGE_FRAMES 8
static bool swipes(const Ui *ui, float y) { return ui->nd.corners && ui->field && ui->touch_mode == UI_TOUCH_TILT && !under_game(ui, y); }

/* Controls hidden: a finger moved across the middle of the screen nudges the table that way */
static void swipe(Ui *ui, int slot, float x, float y)
{
    float dx = x - ui->ptr[slot].x0, dy = y - ui->ptr[slot].y0, far = ui->W * 0.055f;      /* about 4 mm */
    if (fabsf(dx) < far && fabsf(dy) < far) return;
    ui->ptr[slot].swipe = false;
    /* no game has a nudge down: the straight one, up, for both */
    uint8_t b = ui_tilt_buttons(ui, fabsf(dx) > fabsf(dy) ? (dx < 0 ? ND_DIR_LEFT : ND_DIR_RIGHT) : ND_DIR_UP);
    if (!b || ui->nudge_left > 0) return;
    ui->nudge = b;
    ui->nudge_left = NUDGE_FRAMES;
    haptic(ui, UI_HAPTIC_HEAVY);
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

/* Which control is at a point, and its buttons */
uint8_t ui_hit_test(Ui *ui, float x, float y, int *key)
{
    nd_update(ui, ui->nd_fw, ui->nd_fh);
    return control_at(ui, x, y, on_play(ui, x, y), key);
}

/* The buttons of all the fingers together */
static void recompute(Ui *ui)
{
    uint8_t m = 0;
    for (int i = 0; i < UI_MAX_POINTERS; i++) if (ui->ptr[i].active) m |= ui->ptr[i].buttons;
    ui->touch_buttons = m;
}

/* ------------------------------------------------------------------ the game picker */

/* short enough for one size of letters on every button (3.1) */
static const struct { int game; const char *name; } PICK[UI_PICK_GAMES] = {
    { 0, "POKÉMON PINBALL" }, { 1, "POKÉMON GENERATIONS" }, { 14, "POKÉMON RUBY & SAPPHIRE" }, { 2, "SUPER ROBOT PINBALL" }, { 3, "LITTLE MERMAID II" },
    { 4, "KIRBY'S PINBALL LAND" }, { 5, "REVENGE OF THE 'GATOR" }, { 6, "PSYCHO PINBALL" }, { 7, "DEVIL CRASH MD" },
    { 10, "BATTLE PINBALL" },
#ifdef APP_ALL_GAMES
    { 8, "DRAGON'S REVENGE" }, { 9, "CRUE BALL" }, { 11, "JAKI CRUSH" }, { 12, "PINBALL DREAMS" }, { 13, "PINBALL FANTASIES" },
#endif
};

/* the rows shown, as indexes in PICK (4.6: Pokemon Pinball has none where Generations is) */
static int pick_rows(const Ui *ui, int *row)
{
    int n = 0;
    for (int i = 0; i < UI_PICK_GAMES; i++) if (!ui->picker_hidden[PICK[i].game]) row[n++] = i;
    return n;
}

/* the button of row i: x, y, w, h (the same for the drawing and the touches) */
static UiRect pick_rect(const Ui *ui, int i)
{
    float m = ui->W * 0.07f;
    if (ui->inset_l > m) m = (float)ui->inset_l;
    if (ui->inset_r > m) m = (float)ui->inset_r;
    /* the games and ADD A GAME between the title and the help under them, at most as tall as for six games */
    float px = ui_px(ui);
    if (ui->W - 2 * m > px * 230) m = floorf((ui->W - px * 230) / 2);           /* a tablet: no wider than the menu's box */
    float top = (float)ui->inset_t + ui->H * 0.04f + px * 46;                   /* under CHOOSE A GAME (draw_picker) */
    float bottom = ui->H - ui->inset_b - ui->H * 0.02f - px * 52;               /* over the help */
    int rows[UI_PICK_GAMES];
    float row = fminf(px * 38, (bottom - top) / (pick_rows(ui, rows) + 1));
    float w = ui->W - 2 * m, h = floorf(row * 0.84f), gap = row - h;
    UiRect r = { m, top + i * (h + gap), w, h };
    return r;
}

/* the buttons under the games: ADD A GAME, or ADD GAMES and ADD A FOLDER side by side (k: 0, 1) */
static UiRect add_rect(const Ui *ui, int k)
{
    int rows[UI_PICK_GAMES];
    UiRect r = pick_rect(ui, pick_rows(ui, rows));
    r.h *= 0.72f;
    if (!ui->can_folder) return r;
    float gap = r.w * 0.04f;
    r.w = (r.w - gap) / 2;
    if (k) r.x += r.w + gap;
    return r;
}

/* the game under (x, y): its index in PICK; UI_PICK_GAMES: ADD A GAME (or ADD GAMES), UI_PICK_GAMES + 1: ADD A FOLDER, -1: none */
static int pick_hit(const Ui *ui, float x, float y)
{
    int rows[UI_PICK_GAMES], n = pick_rows(ui, rows);
    for (int i = 0; i < n; i++) {
        UiRect r = pick_rect(ui, i);
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return rows[i];
    }
    for (int k = 0; k < (ui->can_folder ? 2 : 1); k++) {
        UiRect r = add_rect(ui, k);
        if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h) return UI_PICK_GAMES + k;
    }
    return -1;
}

/* The list of games */
static void draw_picker(const Ui *ui, UiList *l)
{
    float px = ui_px(ui), cx = ui->W / 2.0f, y = (float)ui->inset_t + ui->H * 0.04f;
    UiRect r0 = pick_rect(ui, 0);
    float ts = title_px(r0.w + px * 20, px), d = px * 9, tw = text_w("Retro Console Pinball Lounge", ts);
    push_text_c(l, cx, y + px * 9, ts, COL_ACCENT, "Retro Console Pinball Lounge");
    push_ball(l, cx - tw / 2 - d * 1.1f, y + px * 9, d);
    push_ball(l, cx + tw / 2 + d * 1.1f, y + px * 9, d);
    push_text_c(l, cx, y + px * 32, px, COL_DIM, "CHOOSE A GAME  -  VERSION " LOUNGE_VERSION);
    /* one size for every name: whole pixels, the largest the longest one fits in */
    float inner = r0.w - 2 * px * 6, big = px * 2;
    for (int i = 0; i < UI_PICK_GAMES; i++) while (big > px && text_w(PICK[i].name, big) > inner) big -= 1;
    if (r0.h < (FONT_H * big + FONT_H * px + px * 9)) big = px;                 /* short rows: a name and its line under it */
    bool line = r0.h < 2 * FONT_H * px + px * 9;                                /* shorter: both on one line, at its two ends (3.5) */
    int rows[UI_PICK_GAMES], n = pick_rows(ui, rows);
    for (int k = 0; k < n; k++) {
        int i = rows[k];
        UiRect r = pick_rect(ui, k);
        bool on = ui->picker_installed[PICK[i].game], hot = ui->picker_hot == i, last = on && PICK[i].game == ui->picker_current;
        push_box(l, r, px * 5, !on ? COL_PANEL : hot ? COL_HOT : COL_ROW, !on ? COL_LINE : last ? COL_ACCENT : COL_EDGE, px);
        const char *sub = !on ? "NOT ADDED" : last ? "LAST PLAYED" : NULL;
        if (line) {
            if (sub && text_w(PICK[i].name, px) + text_w(sub, px) + px * 18 > r.w) sub = on ? "LAST" : "";      /* a long name */
            push_text(l, r.x + px * 6, floorf(r.y + (r.h - FONT_H * px) / 2 + 0.5f), px, on ? COL_TEXT : COL_OFF, PICK[i].name);
            if (sub) push_text(l, r.x + r.w - px * 6 - text_w(sub, px), floorf(r.y + (r.h - FONT_H * px) / 2 + 0.5f), px, on ? COL_ACCENT : COL_OFF, sub);
            continue;
        }
        float block = FONT_H * big + (sub ? px * 4 + FONT_H * px : 0), ty = r.y + (r.h - block) / 2;
        push_text_c(l, r.x + r.w / 2, ty + FONT_H * big / 2, big, on ? COL_TEXT : COL_OFF, PICK[i].name);
        if (sub) push_text_c(l, r.x + r.w / 2, ty + FONT_H * big + px * 4 + FONT_H * px / 2, px, on ? COL_ACCENT : COL_OFF, sub);
    }
    UiRect ar = add_rect(ui, 0);
    for (int k = 0; k < (ui->can_folder ? 2 : 1); k++) {
        UiRect r = add_rect(ui, k);
        const char *label = !ui->can_folder ? "+ ADD A GAME" : k ? "+ ADD FOLDER" : "+ ADD GAMES";
        push_box(l, r, px * 5, ui->picker_hot == UI_PICK_GAMES + k ? COL_HOT : COL_PANEL, COL_ACCENT, px);
        push_text_c(l, r.x + r.w / 2, r.y + r.h * 0.5f, px, COL_ACCENT, label);
    }
    push_para(l, cx, ar.y + ar.h + px * 9, r0.w, px, COL_DIM, ui->can_folder ?
              "Choose ROM files or zips, or a folder: all its games are added, and new ones each time the app starts. "
              "Patches (.ips, .bps) are applied." :
              "Choose a game's ROM file (.gbc, .gb, .gba, .md, .sfc or a .zip). A patch (.ips, .bps) is applied to its game.");
}

/* A finger comes down, moves or goes up: the list, the menu or the controls */
void ui_touch(Ui *ui, int action, int id, float x, float y)
{
    if (ui->picker && action != UI_CANCEL) {
        int h = pick_hit(ui, x, y);
        if (action == UI_DOWN) ui->picker_hot = h >= 0 && (h >= UI_PICK_GAMES || ui->picker_installed[PICK[h].game]) ? h : -1;
        else if (action == UI_MOVE) { if (ui->picker_hot >= 0 && h != ui->picker_hot) ui->picker_hot = -1; }
        else if (action == UI_UP) {
            if (ui->picker_hot >= 0 && h == ui->picker_hot) {
                ui->pending_action = h == UI_PICK_GAMES ? UI_ACT_ADD_GAME : h == UI_PICK_GAMES + 1 ? UI_ACT_ADD_FOLDER :
                                     UI_ACT_PICK_GAME + PICK[h].game;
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
    if (ui->menu_open && ui->board_open) {
        if (action == UI_UP) { board_tap(ui, x, y); haptic(ui, UI_HAPTIC_TICK); }
        return;
    }
    if (ui->menu_open && ui->about_open) {
        if (action == UI_UP) {                          /* its next page, then back to the menu */
            about_next(ui);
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
        ui->ptr[slot].swipe = false;
        if (ui->ptr[slot].play) {                       /* what it does there, wherever it slides */
            uint8_t zd;
            ui->ptr[slot].zone = play_zone(ui, x, y, &ui->ptr[slot].zone_key, &zd);
            ui->ptr[slot].swipe = swipes(ui, y);
            ui->ptr[slot].x0 = x;
            ui->ptr[slot].y0 = y;
            if (ui->ptr[slot].swipe) { ui->ptr[slot].zone = 0; ui->ptr[slot].zone_key = -1; }
        }
    }
    if (slot < 0) return;
    if (action == UI_UP) {
        if (ui->ptr[slot].play && ui->ptr[slot].swipe) swipe(ui, slot, x, y);       /* a quick one: its moves may come with its end */
        ui->ptr[slot].swipe = false;
        ui->ptr[slot].active = false;
        ui->ptr[slot].id = -1;
        ui->ptr[slot].buttons = 0;
        ui->ptr[slot].key = -1;
    } else {
        int key = -1;
        uint8_t b;
        if (action == UI_MOVE && ui->ptr[slot].swipe) swipe(ui, slot, x, y);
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

/* A gamepad's or a keyboard's buttons: the game's, or the menu's when it is open */
void ui_set_external_buttons(Ui *ui, uint8_t b)
{
    uint8_t pressed = (uint8_t)(b & ~ui->ext_buttons);
    ui->ext_buttons = b;
    /* a flipper pressed on a gamepad (an 8BitDo FlipPad...) clicks as a flipper key touched does: every game, the phone
     * vibrating (the flippers: LEFT and A, Kirby's DOWN too) */
    uint8_t flip = (uint8_t)(GBC_LEFT | GBC_A | (ui->kirby || ui->gator ? GBC_DOWN : 0) | (ui->gator ? GBC_B | GBC_UP | GBC_RIGHT : 0));
    if (!ui->menu_open && ui->field && (pressed & flip)) haptic(ui, UI_HAPTIC_CLICK);
    if (!ui->menu_open || !pressed) return;
    if (ui->board_open) {
        if (pressed & (GBC_LEFT | GBC_RIGHT)) ui->board_tab = (board_shown(ui) + (pressed & GBC_LEFT ? 3 : 1)) % 4;
        else ui->board_open = false;
        return;
    }
    if (ui->about_open) {                               /* A, START: its next page, then the menu; B: the menu */
        if (pressed & (GBC_A | GBC_START)) about_next(ui);
        else if (pressed & GBC_B) { ui->about_open = false; ui->about_page = 0; }
        return;
    }
    /* the menu with a gamepad or a keyboard */
    int entry[NMENU], n = menu_rows(ui, entry);
    if (pressed & GBC_UP) ui->menu_sel = ui->menu_sel <= 0 ? n - 1 : ui->menu_sel - 1;
    if (pressed & GBC_DOWN) ui->menu_sel = ui->menu_sel < 0 || ui->menu_sel >= n - 1 ? 0 : ui->menu_sel + 1;
    if ((pressed & (GBC_A | GBC_START)) && ui->menu_sel >= 0) ui->pending_action = row_action(ui, ui->menu_sel);
    if (pressed & GBC_B) ui->pending_action = UI_ACT_RESUME;
}

/* What a row of the menu does */
static int row_action(const Ui *ui, int row)
{
    int entry[NMENU], n = menu_rows(ui, entry);
    return row >= 0 && row < n ? menu_action[entry[row]] : UI_ACT_NONE;
}

uint8_t ui_buttons(const Ui *ui) { return ui->menu_open ? 0 : (uint8_t)(ui->touch_buttons | ui->ext_buttons | (ui->nudge_left > 0 ? ui->nudge : 0)); }

void ui_ran(Ui *ui) { if (ui->nudge_left > 0) ui->nudge_left--; }

/* What was chosen in the menu, for app.c; none twice */
int ui_take_action(Ui *ui)
{
    int a = ui->pending_action;
    ui->pending_action = UI_ACT_NONE;
    return a;
}

/* ------------------------------------------------------------------ what the screen shows */

/* How the controls look now: which are held, in which colours */
void ui_nd_state(const Ui *ui, NdState *st)
{
    memset(st, 0, sizeof *st);
    /* the console's buttons in the game's colours, on all its screens (4.4); on the table, its flipper keys and TILT pad only while the flippers are played (the
     * score count at the end of a ball, the pause menu: B, A and the directional pad) */
    st->theme = ui->theme;
    if (ui->filter == UI_FILTER_DMG) st->theme = (PbTheme){ PB_SYS_GB, 0x8CA03Cu, 0x8CA03Cu, 0x4A6A38u, 0xC4D060u };      /* the green screen's */
    st->letters = !ui->field;
    float target[ND_NBTN];
    nd_targets((uint8_t)(ui->touch_buttons | ui->ext_buttons), ui->field, ui->tee, ui->menu_open, target, &st->pad_dirs);
    for (int i = 0; i < ND_NBTN; i++) st->press[i] = ui->press[i];
}

/* ------------------------------------------------------------------ no ROM yet */

#define HOW_TO_IMPORT \
    "Copy it to the phone, then in your file manager, tap it and choose \"Open with\" " \
    "Retro Console Pinball Lounge (or \"Share\" to Retro Console Pinball Lounge).\n\n"

/* the explanation, with the platform's way to open a ROM (Ui.no_rom_how) */
static const char *no_rom_msg(const Ui *ui)
{
    static char buf[4096];
    snprintf(buf, sizeof buf, "%s%s%s",
             "Retro Console Pinball Lounge plays the ROMs of your own cartridges, which are not included. Game Boy: Super "
             "Robot Pinball (English patch), Pokémon Pinball (US) and Generations 1.6, Kirby's Pinball Land, Revenge of the "
             "'Gator and Little Mermaid II. Mega Drive: Psycho Pinball and Devil Crash MD. Super Nintendo: "
             "Battle Pinball. Colour and Generations patches (.ips, .bps) are applied to their games.\n\n",
             ui->no_rom_how ? ui->no_rom_how : HOW_TO_IMPORT,
             "The app keeps its own copy: you only have to do it once.\n\n"
             "From Pinball NS by Reinhard Sharapov 2026. " RIGHTS_GB " " RIGHTS_MD " " RIGHTS_SN);
    return buf;
}

#define NO_ROM_SUB "Console pinball, the whole table"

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

/* The first screen, with no game yet */
static void draw_no_rom(const Ui *ui, UiList *l)
{
    float px = pxsize(ui->W / (30.0f * FONT_CELL_W));
    while (px > 1 && !no_rom_fits(ui, px)) px -= 1;
    no_rom_layout(ui, l, px);
}

/* The list of what is to be drawn, from the back to the front */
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
        draw_toast(ui, l);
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
    it->sx1 = (float)ui->nd.cw;                         /* the controls' pictures are under the canvas in the image */
    it->sy1 = (float)ui->nd.ch;
    it->filter = ui->filter;
    it->colors = ui->colors;
    bool shell = nd_shell(&ui->nd);                     /* a console around the picture: its screen alone has the look */
    it->fx0 = shell ? (float)ui->nd.gx : 0;
    it->fy0 = shell && ui->nd.gy > 0 ? (float)ui->nd.gy : 0;
    it->fx1 = shell ? (float)(ui->nd.gx + ui->nd.gw) : (float)ui->nd.cw;
    it->fy1 = shell && ui->nd.gy + ui->nd.gh < ui->nd.ch ? (float)(ui->nd.gy + ui->nd.gh) : (float)ui->nd.ch;
    /* the controls over it, in their own pixels */
    if (fw > 0 && fh > 0)
        for (int i = 0; i < ND_NBTN && l->n < UI_MAX_ITEMS; i++) {
            NdRect src;
            float x, y, w, h;
            if (!nd_sprite(&ui->nd, i, &src, &x, &y, &w, &h)) continue;
            it = &l->item[l->n++];
            memset(it, 0, sizeof *it);
            it->kind = UI_GAME;
            it->keyed = true;
            it->x = x; it->y = y; it->w = w; it->h = h;
            it->sx0 = (float)src.x; it->sx1 = (float)(src.x + src.w);
            it->sy0 = (float)src.y; it->sy1 = (float)(src.y + src.h);
            it->colors = ui->colors;
            it->fx1 = it->fy1 = 1024;
        }
    if (ui->menu_open && ui->board_open) draw_board(ui, l);
    else if (ui->menu_open && ui->about_open) draw_about(ui, l);
    else if (ui->menu_open) draw_menu(ui, l);
    draw_toast(ui, l);
}
