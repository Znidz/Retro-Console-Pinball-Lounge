/*
 * screen.c - the whole screen of the touch interface as one picture (see screen.h).
 */
#include "screen.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* The pictures of the whole screen */
bool screen_init(NdScreen *s)
{
    memset(s, 0, sizeof *s);
    s->canvas = (uint32_t *)calloc((size_t)ND_MAX_W * ND_MAX_H, sizeof(uint32_t));
    s->bg = (uint32_t *)calloc((size_t)ND_MAX_W * ND_MAX_H, sizeof(uint32_t));
    return s->canvas && s->bg;
}

/* They are freed */
void screen_free(NdScreen *s)
{
    free(s->canvas);
    free(s->bg);
    s->bg = NULL;
    s->canvas = NULL;
    crew_close(&s->crew);
    deflicker_free(&s->defl);
    s->shown = NULL;
}

/* Another game: nothing of the last one is shown */
void screen_reset(NdScreen *s, int table)
{
    s->pic_seq = 0;
    s->bg_ok = false;
    s->shown = NULL;                            /* the old game's picture: not this one's size */
    s->disp_table = table;
}

/* FULL WIDTH: the rows of a picture w wide shown at the screen's width. FLIPPAD (3.0): in the part above the pad, always */
static int fw_rows(const Ui *ui, int w)
{
    if (ui->view_rows > 0) return ui->view_rows;
    if (ui->flippad) return nd_full_width_rows(ui->W, ui_pad_top(ui), ui->inset_t, 0, w, true);
    return nd_full_width_rows(ui->W, ui->H, ui->inset_t, ui->inset_b, w, ui->hide_controls && ui->tee);
}

/* what continues the picture; above an 8BitDo FlipPad there is no room for the panel under a Pokemon table */
static int scene_of(const Pinball *pb, const Ui *ui, int h)
{
    int sc = nd_scene(pb, h);
    return ui->flippad && (sc == ND_SCENE_RED || sc == ND_SCENE_BLUE) ? ND_SCENE_SCREEN : sc;
}

/* what the game shows: the field controls, the table played */
void screen_context(NdScreen *s, const Pinball *pb, Ui *ui)
{
    (void)s;
    if (!pb) return;
    ui->in_game = pb_in_game(pb);
    ui->field = pb_playing(pb);
    ui->srp = pb->srp != NULL && !pb->srp->plain;
    ui->kirby = pb_is_kirby(pb);
    ui->gator = pb_is_gator(pb);
    pb_layout_size(pb, &ui->lay_w, &ui->lay_h);
    ui->focus_y = pb_focus_y((Pinball *)pb);
    if ((ui->full_width || ui->flippad) && ui->lay_w > 0) {    /* FULL WIDTH (always with FLIPPAD): laid out for the part shown */
        int rows = fw_rows(ui, ui->lay_w);
        if (rows >= 64 && rows < ui->lay_h) ui->lay_h = rows;
    }
    int t = pb_table(pb);
    if (t >= 0 && t != ui->table) ui->table = t;     /* kept for its bonus stages */
    ui->theme = pb_theme(pb, ui->table);
    int ch;
    pb_console_size(pb, &ui->con_w, &ch);
}

/* FULL WIDTH: of a tall table, the part shown at the screen's width: its fixed rows (the score above, the status bar under)
 * and between them the rows around the ball, the camera following it smoothly */
static const uint32_t *full_width_view(Pinball *pb, Ui *ui, const uint32_t *px, int *w, int *h, int *stride)
{
    static uint32_t *view;
    static size_t cap;
    int y0, y1;
    bool l, r;
    if (!(ui->full_width || ui->flippad || ui->view_rows > 0) || !pb_table_edges(pb, &y0, &y1, &l, &r)) { ui->wcam = -1; return px; }
    int rows = fw_rows(ui, *w);
    int bottom = *h - y1, mid = rows - y0 - bottom, span = y1 - y0;
    if (rows >= *h || mid < 48 || span <= mid) { ui->wcam = -1; return px; }
    int maxc = span - mid;
    /* the ball's row followed (3.0): a jump of more than 32 rows for one frame only (a picture between two screens) is
     * not; one that lasts is, a frame later */
    int f = ui->focus_y;
    if (ui->wcam < 0) { ui->wfocus = f; ui->wcand_n = 0; ui->wvel = 0; }
    else if (f >= 0) {
        if (ui->wfocus < 0 || abs(f - ui->wfocus) <= 32) { ui->wfocus = f; ui->wcand_n = 0; }
        else if (ui->wcand_n > 0 && abs(f - ui->wcand) <= 32) { ui->wfocus = f; ui->wcand_n = 0; }
        else { ui->wcand = f; ui->wcand_n = 1; }
    }
    float target = ui->wfocus >= 0 ? (float)(ui->wfocus - y0) - mid * 0.45f : ui->wcam;
    if (target < 0) target = 0;
    if (target > maxc) target = (float)maxc;
    if (ui->wcam < 0) { ui->wcam = target; ui->wcam_row = (int)lroundf(target); }
    else {
        /* small moves: the view stays; else it glides there, setting off gently (3.4: a camera that goes from stop to stop
         * leapt a dozen rows on the first frame) */
        float step = fabsf(target - ui->wcam) > 4.0f ? (target - ui->wcam) * 0.18f : 0;
        if (step > 0 && step > ui->wvel + 1.0f) step = (ui->wvel > 0 ? ui->wvel : 0) + 1.0f;
        if (step < 0 && step < ui->wvel - 1.0f) step = (ui->wvel < 0 ? ui->wvel : 0) - 1.0f;
        ui->wvel = step;
        ui->wcam += step;
    }
    /* the row shown moves once the camera is a whole row away from it: never one row down and back */
    if (fabsf(ui->wcam - (float)ui->wcam_row) >= 1.0f) ui->wcam_row = (int)lroundf(ui->wcam);
    int cam = ui->wcam_row;
    if (cam < 0) cam = 0;
    if (cam > maxc) cam = maxc;
    int d0, d1;
    if (pb_rows(pb, &d0, &d1)) {
        if (ui->unseen && view && cap >= (size_t)*w * rows) { *h = rows; *stride = *w; return view; }     /* 4.1: the camera alone went on */
        if (y0 + cam < d0 || y0 + cam + mid > d1) {                 /* a view that jumped: its rows are drawn now, as they are */
            int pw, ph;
            pb_more_rows(pb, y0 + cam, y0 + cam + mid);
            px = pb_frame(pb, &pw, &ph, stride);
        }
    }
    size_t need = (size_t)*w * rows;
    if (need > cap) {
        uint32_t *n = (uint32_t *)realloc(view, need * sizeof(uint32_t));
        if (!n) return px;
        view = n;
        cap = need;
    }
    for (int y = 0; y < rows; y++) {
        int sy = y < y0 ? y : y < y0 + mid ? y + cam : y1 + (y - y0 - mid);
        memcpy(view + (size_t)y * *w, px + (size_t)sy * *stride, (size_t)*w * sizeof(uint32_t));
    }
    *h = rows;
    *stride = *w;
    return view;
}

/* the game's picture as shown: the held one (pb_set_hold), its 30 Hz flicker mixed */
static const uint32_t *game_picture(NdScreen *s, Pinball *pb, int *w, int *h, int *stride)
{
    const uint32_t *px = pb_frame(pb, w, h, stride);
    if (s->shown && !s->no_deflicker && *w == s->shown_w && *h == s->shown_h) { px = s->shown; *stride = *w; }
    return px;
}

/* Nothing has moved: the surround drawn before still holds */
static bool same_layout(const NdLayout *x, const NdLayout *y)
{
    return x->sw == y->sw && x->sh == y->sh && x->cw == y->cw && x->ch == y->ch && x->gx == y->gx && x->gy == y->gy &&
           x->gw == y->gw && x->gh == y->gh && x->scene == y->scene && x->corner == y->corner && x->bottom == y->bottom &&
           x->sys == y->sys && x->block == y->block && x->tee == y->tee && x->hidden == y->hidden && x->sides == y->sides && x->old == y->old;
}

/* what comes with the picture: its layout, what continues it, the colours of its controls */
static void compose_game(NdScreen *s, Pinball *pb, Ui *ui)
{
    int w, h, stride;
    const uint32_t *px = game_picture(s, pb, &w, &h, &stride);
    int scene = scene_of(pb, ui, h);
    s->src_w = w;
    s->src_h = h;
    s->src_px = px;
    s->src_stride = stride;
    px = full_width_view(pb, ui, px, &w, &h, &stride);
    s->view_w = w;
    s->view_h = h;
    s->view_px = px;
    s->view_stride = stride;
    const PbView *v = pb_view(pb);
    s->disp_in_game = v->in_game;
    s->disp_field = v->playing;
    if (v->table >= 0) s->disp_table = v->table;          /* kept for its bonus stages */
    if (!s->canvas || !s->bg || ui->no_rom) return;
    ui_nd_prepare(ui, w, h, scene, v->in_game);
    nd_render_game(&ui->nd, pb, px, stride, s->bg, s->bg_fade);
    s->bg_layout = ui->nd;
    s->bg_ok = true;
}

/* 4.3: the flicker filter of a tall table, on a handheld: its rows shared by three threads (each has its own) */
typedef struct { Deflicker *d; const uint32_t *px; int stride, y0, y1, top, end, a, b; } FilterPart;
/* A part of the picture's rows, on one of the threads */
static void filter_part(void *job)
{
    const FilterPart *p = (const FilterPart *)job;
    deflicker_part(p->d, p->px, p->stride, p->y0, p->y1, p->top, p->end, p->a, p->b);
}

/* The picture without its flicker: what a game shows in every second frame is half there in all of them (deflicker.h) */
static const uint32_t *filtered(NdScreen *s, const uint32_t *px, int w, int h, int stride, int y0, int y1, int top, int end)
{
    if (s->canvas || h < 300) return deflicker_rows(&s->defl, px, w, h, stride, y0, y1, top, end);
    if (!deflicker_ready(&s->defl, w, h)) return NULL;
    static FilterPart part[3];
    if (!s->crew.open) crew_open(&s->crew, filter_part);
    int a = y0 < 0 ? 0 : y0, b = y1 > h ? h : y1;           /* the rows shown in equal parts; what is above and under them with the first and the last */
    for (int i = 0; i < 3; i++) {
        part[i] = (FilterPart){ &s->defl, px, stride, y0, y1, top, end, i ? a + (b - a) * i / 3 : 0, i < 2 ? a + (b - a) * (i + 1) / 3 : h };
        if (i) crew_job(&s->crew, &part[i]);
    }
    crew_start(&s->crew);
    filter_part(&part[0]);
    crew_finish(&s->crew);
    return deflicker_done(&s->defl);
}

/* after each frame of the game: a new picture comes with what continues it, made now (the state
 * of the game is the one of the picture: its video memory for the stages); the screen off, the
 * last picture and its parts stay as they were */
void screen_new_picture(NdScreen *s, Pinball *pb, Ui *ui)
{
    uint32_t seq = pb_picture_seq(pb);
    if (seq == s->pic_seq && s->shown) return;
    s->pic_seq = seq;
    int w, h, stride;
    const uint32_t *px = pb_frame(pb, &w, &h, &stride);
    int d0, d1, y0, y1;
    bool l, r;
    if (!pb_rows(pb, &d0, &d1) || !pb_table_edges(pb, &y0, &y1, &l, &r)) s->shown = filtered(s, px, w, h, stride, 0, h, 0, h);
    else if (!ui->unseen) s->shown = filtered(s, px, w, h, stride, d0, d1, y0, y1);     /* 4.1 */
    s->shown_w = w;
    s->shown_h = h;
    compose_game(s, pb, ui);
}

/* the camera of the view (full_width_view) goes at most a row faster than in the frame before */
void screen_rows(NdScreen *s, Pinball *pb, Ui *ui)
{
    int y0, y1, w, h, stride;
    bool l, r;
    if (!pb_may_skip(pb)) ui->unseen = false;
    if (s->canvas || ui->view_rows <= 0) return;            /* the phone's surroundings are made from the whole picture */
    pb_frame(pb, &w, &h, &stride);
    int from = 0, to = 0;
    if (ui->wcam >= 0 && pb_table_edges(pb, &y0, &y1, &l, &r)) {
        int mid = fw_rows(ui, w) - y0 - (h - y1), more = (int)fabsf(ui->wvel) + 4;
        from = y0 + ui->wcam_row - more;
        to = y0 + ui->wcam_row + mid + more;
        if (ui->unseen) { from = 0; to = -1; }
    }
    pb_set_rows(pb, from, to);
}

/* the layout of the picture shown (FULL WIDTH: of the part of it shown), and what comes with it made again for a new one
 * (another screen size, another VIEW). *w x *h: the size of that picture */
static void lay_out(NdScreen *s, Pinball *pb, Ui *ui, int *w, int *h)
{
    int stride;
    game_picture(s, pb, w, h, &stride);
    int scene = scene_of(pb, ui, *h);
    if (*w == s->src_w && *h == s->src_h) { *w = s->view_w; *h = s->view_h; }
    ui_nd_prepare(ui, *w, *h, scene, pb_view(pb)->in_game);
    if (!s->bg_ok || !same_layout(&s->bg_layout, &ui->nd)) {
        compose_game(s, pb, ui);
        *w = s->view_w;
        *h = s->view_h;
    }
}

/* What is on the screen, as a list of shapes, texts and pieces of picture for the device to draw */
void screen_build(NdScreen *s, Pinball *pb, Ui *ui, UiList *l)
{
    int w = 0, h = 0, stride;
    if (pb) {
        pb_frame(pb, &w, &h, &stride);
        screen_context(s, pb, ui);
        ui->scene = scene_of(pb, ui, h);
        ui->tee = pb_view(pb)->in_game;
        /* 3.1: the layout of the very picture screen_frame gives next: the places in the list are those of its parts */
        if (s->canvas && s->bg && !ui->no_rom && !ui->picker) {
            if (!s->shown) screen_new_picture(s, pb, ui);
            lay_out(s, pb, ui, &w, &h);
        }
    }
    ui_build(ui, l, w, h);
}

/* The picture those pieces are taken from: the game, what surrounds it, the controls */
const uint32_t *screen_frame(NdScreen *s, Pinball *pb, Ui *ui, int *w, int *h, int *stride)
{
    if (!pb) { *w = *h = 0; *stride = 0; return NULL; }
    if (!s->shown) screen_new_picture(s, pb, ui);
    const uint32_t *px = game_picture(s, pb, w, h, stride);
    if (!s->canvas || !s->bg || ui->no_rom) return px;
    /* the whole screen, one picture in the pixels of the game (FULL WIDTH: the part of it shown) */
    lay_out(s, pb, ui, w, h);
    NdState st;
    ui_nd_state(ui, &st);
    /* the controls of the picture shown (a loading behind it: those of the next screen later) */
    if (ui->filter != UI_FILTER_DMG) st.theme = pb_theme(pb, s->disp_table);
    st.letters = !s->disp_field;
    nd_render_controls(&ui->nd, &st, s->bg, s->canvas);
    *w = ui->nd.cw;
    *h = ui->nd.ch + ND_STRIP_H;                         /* the controls' pictures under it (nd_sprite) */
    *stride = ui->nd.cw;
    return s->canvas;
}
