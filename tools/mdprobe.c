/*
 * mdprobe.c - looks inside a Mega Drive game as it is played, to find what a new table needs (docs/ADDING-A-GAME.md).
 *
 *   mdprobe ROM regs    [FRAMES]        each new set of video registers, with the frame, the scroll and a picture of the
 *                                       screen (OUT_regs_FRAME.png): which registers name the table's screen
 *   mdprobe ROM scroll  [FRAMES]        how long the camera (vertical scroll of planes A and B) stays where: its range
 *   mdprobe ROM sprites [FRAMES [MIN]]  the sprites at a fixed place of the table, by the flipper keys held (0 none, 1 left,
 *                                       2 right, 3 both), seen at least MIN times: the flippers are the ones whose tile
 *                                       goes with a key; x and y in table pixels (the screen's plus the camera)
 *   mdprobe ROM cells X0 Y0 X1 Y1 [FRAMES]  the window plane's cells (8 x 8) of that box that change, and when: the numbers of
 *                                       a panel
 *
 * The game is started with START pressed again and again (START_UNTIL frames), then played by a bot: the flippers at
 * random, the plunger pulled now and then. Options before the command, by the environment:
 *   MDP_LEFT, MDP_RIGHT, MDP_PLUNGER   the keys, as bits of md.h (default 0x04 LEFT, 0x10 B, 0x12 B + DOWN)
 *   MDP_REGS=16:30,17:90               count only the frames with these video registers (hexadecimal values)
 *   MDP_PLANE=b                        the camera is plane B's scroll (default: plane A's)
 *   MDP_SEED=N, MDP_OUT=PREFIX
 * Devil Crash's flippers were found with:  MDP_REGS=16:30,17:90,18:03 mdprobe ROM sprites 100000 500
 */
#include "../src/md/md.h"
#include "png_write.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define START_UNTIL 1500
#define MAX_SEEN 200000
typedef struct { int x, y, size, attr, keys, n; } Seen;
static Seen seen[MAX_SEEN];
static int nseen;

static int by_count(const void *a, const void *b) { return ((const Seen *)b)->n - ((const Seen *)a)->n; }
static int env_num(const char *name, int def) { const char *e = getenv(name); return e ? (int)strtol(e, NULL, 0) : def; }
static int signed11(uint16_t v) { return (int16_t)(v << 5) >> 5; }

/* the registers asked for (MDP_REGS) hold: the frame is one of the table's */
static bool wanted(void)
{
    for (const char *e = getenv("MDP_REGS"); e && *e;) {
        int r, v;
        if (sscanf(e, "%d:%x", &r, (unsigned *)&v) == 2 && md_vdp_reg(r) != v) return false;
        e = strchr(e, ',');
        if (e) e++;
    }
    return true;
}

/* The sprites seen, with where the camera was and which keys were held: a flipper is the one that goes with a key */
static void note_sprites(int cam, int keys)
{
    bool h40 = md_vdp_reg(12) & 1;
    uint32_t sat = (uint32_t)(md_vdp_reg(5) & (h40 ? 0x7E : 0x7F)) << 9;
    for (int k = 0, n = 0; k < 80; k++) {                    /* the list, link by link */
        uint32_t a = sat + (uint32_t)n * 8;
        Seen s = { (md_vram16(a + 6) & 0x1FF) - 128, (md_vram16(a) & 0x1FF) - 128, md_vram8(a + 2) & 15, md_vram16(a + 4), keys, 1 };
        if (s.y > -32 && s.y < 224 && s.x > -32 && s.x < 320) {
            s.y += cam;
            int i = 0;
            while (i < nseen && !(seen[i].x == s.x && seen[i].y == s.y && seen[i].size == s.size && seen[i].attr == s.attr && seen[i].keys == keys)) i++;
            if (i < nseen) seen[i].n++;
            else if (nseen < MAX_SEEN) seen[nseen++] = s;
        }
        n = md_vram8(a + 3) & 0x7F;
        if (!n) break;
    }
}

/* What to look at, for how long, from which saved moment */
int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: mdprobe ROM regs|scroll|sprites|cells ... (see the top of tools/mdprobe.c)\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    size_t size = (size_t)ftell(f);
    rewind(f);
    uint8_t *rom = (uint8_t *)malloc(size);
    if (!rom || fread(rom, 1, size, f) != size || md_open(rom, size, 44100) != 0) { fprintf(stderr, "not a Mega Drive ROM?\n"); return 1; }
    fclose(f);
    const char *cmd = argv[2], *out = getenv("MDP_OUT") ? getenv("MDP_OUT") : "mdprobe", *pl = getenv("MDP_PLANE");
    bool cells = !strcmp(cmd, "cells");
    int box[4] = { 0, 0, 0, 0 };
    if (cells) { if (argc < 7) return 2; for (int i = 0; i < 4; i++) box[i] = atoi(argv[3 + i]); }
    int arg = cells ? 7 : 3, frames = argc > arg ? atoi(argv[arg]) : 40000, min = argc > arg + 1 ? atoi(argv[arg + 1]) : 200;
    int left = env_num("MDP_LEFT", MD_LEFT), right = env_num("MDP_RIGHT", MD_B), plunger = env_num("MDP_PLUNGER", MD_B | MD_DOWN);
    int plane = pl && (*pl == 'b' || *pl == 'B');
    srand((unsigned)env_num("MDP_SEED", 1));
    static int cams[2][512];
    static uint16_t was[32 * 64];
    uint8_t regs[24] = { 0 };
    int held[2] = { 0, 0 }, since[2] = { 0, 0 };
    bool primed = false;
    for (int n = 0; n < frames; n++) {
        uint16_t pad = 0;
        if (n < START_UNTIL || !wanted()) { if (n > 300 && n % 150 < 6) pad = MD_START; }
        else {
            for (int s = 0; s < 2; s++) {
                if (n % 14 == 0) { int h = rand() % 2; if (h != held[s]) since[s] = 0; held[s] = h; }
                since[s]++;
                if (held[s]) pad |= (uint16_t)(s ? right : left);
            }
            if (n % 900 < 90) pad |= (uint16_t)plunger;
        }
        md_set_pad(pad);
        md_run_frame();
        int16_t snd[4096];
        while (md_audio_read(snd, 1024) > 0) {}
        int cam[2] = { signed11(md_vsram16(0)), signed11(md_vsram16(1)) };
        if (!strcmp(cmd, "regs")) {
            static const int R[] = { 2, 3, 4, 5, 7, 12, 13, 16, 17, 18 };
            bool same = true;
            for (size_t i = 0; i < sizeof R / sizeof *R; i++) if (md_vdp_reg(R[i]) != regs[R[i]]) same = false;
            if (same) continue;
            printf("frame %d:", n);
            for (size_t i = 0; i < sizeof R / sizeof *R; i++) printf(" r%d=%02X", R[i], regs[R[i]] = md_vdp_reg(R[i]));
            printf("  scroll A %d B %d\n", cam[0], cam[1]);
            int w, h, st;
            const uint32_t *px = md_screen(&w, &h, &st);
            char fn[600];
            snprintf(fn, sizeof fn, "%s_regs_%06d.png", out, n);
            if (px) png_write_rgb(fn, px, w, h, st, 1);
            continue;
        }
        if (n < START_UNTIL || !wanted()) continue;
        for (int p = 0; p < 2; p++) if (cam[p] >= -1024 && cam[p] < 1024) cams[p][(cam[p] + 1024) / 8 % 512]++;
        if (!strcmp(cmd, "sprites") && since[0] >= 8 && since[1] >= 8) note_sprites(cam[plane], held[0] | held[1] << 1);
        if (cells) {
            uint32_t base = (uint32_t)(md_vdp_reg(3) & 0x3C) << 10;
            for (int y = box[1]; y <= box[3] && y < 32; y++)
                for (int x = box[0]; x <= box[2] && x < 64; x++) {
                    uint16_t t = md_vram16(base + (uint32_t)(y * 64 + x) * 2);
                    if (primed && t != was[y * 64 + x]) printf("frame %d cell %d,%d %04X -> %04X\n", n, x, y, was[y * 64 + x], t);
                    was[y * 64 + x] = t;
                }
            primed = true;
        }
    }
    if (!strcmp(cmd, "scroll"))
        for (int p = 0; p < 2; p++) {
            printf("plane %c:", "AB"[p]);
            for (int i = 0; i < 512; i++) if (cams[p][i]) printf(" %d:%d", i * 8 - 1024, cams[p][i]);
            puts("");
        }
    if (!strcmp(cmd, "sprites")) {
        qsort(seen, (size_t)nseen, sizeof *seen, by_count);
        for (int i = 0; i < nseen && seen[i].n >= min; i++)
            printf("keys %d  x %d y %d  %dx%d cells  attr %04X (tile %03X palette %d%s%s%s)  seen %d\n", seen[i].keys, seen[i].x, seen[i].y,
                   (seen[i].size >> 2) + 1, (seen[i].size & 3) + 1, seen[i].attr, seen[i].attr & 0x7FF, seen[i].attr >> 13 & 3,
                   seen[i].attr & 0x800 ? " h-flip" : "", seen[i].attr & 0x1000 ? " v-flip" : "", seen[i].attr & 0x8000 ? " high" : "", seen[i].n);
    }
    md_close();
    free(rom);
    return 0;
}
