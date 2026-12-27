#define _POSIX_C_SOURCE 200809L   /* clock_gettime and the like with -std=c11 */
/* srptall.c - Super Robot Pinball: draw the whole table at some frames of a scripted run and check it
 * against the real screen.
 *
 *   srptall rom.gbc "frame:buttons,..." "frame,frame,..." outdir
 *
 * buttons are hex joypad masks (01 A, 02 B, 04 Select, 08 Start, 10 Right, 20 Left, 40 Up, 80 Down).
 * At each listed frame: writes outdir/tallNNNNN.png (the table, 208 x 400) and prints how many pixels of
 * the real screen (lines 16-143, under the status bar) differ from the same part of the table. */
#define _GNU_SOURCE
#include "../src/core/gbc.h"
#include "../src/game/srp.h"
#include "engine.h"
#include "png_write.h"
#include <stdio.h>

/* The whole table of Super Robot Pinball at the frames asked for */
int main(int argc, char **argv)
{
    engine_from_env();
    if (argc < 5) { fprintf(stderr, "usage: srptall rom \"frame:mask,...\" \"frames\" outdir\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    static uint8_t rom[8 << 20];
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    static GBC g;
    static Srp srp;
    if (gbc_init(&g, rom, n, 48000)) { fprintf(stderr, "init failed\n"); return 2; }
    srp_init(&srp, &g);
    srp.observe = getenv("SRP_OBSERVE") != NULL;
    int ev_f[512], ev_m[512], ne = 0;
    char *s = strdup(argv[2]);
    for (char *t = strtok(s, ","); t && ne < 512; t = strtok(NULL, ",")) { sscanf(t, "%d:%x", &ev_f[ne], &ev_m[ne]); ne++; }
    int dm[256], nd = 0;
    char *s2 = strdup(argv[3]);
    for (char *t = strtok(s2, ","); t && nd < 256; t = strtok(NULL, ",")) dm[nd++] = atoi(t);
    static uint32_t tall[SRP_TABLE_W * SRP_TABLE_H];
    static SrpSprite hist[4][SRP_MAX_SPR]; static int nhist[4];
    int cur = 0;
    for (int i = 0; i <= dm[nd - 1]; i++) {
        for (int e = 0; e < ne; e++) if (ev_f[e] == i) cur = ev_m[e];
        gbc_set_buttons(&g, cur);
        srp_run_frame(&srp);
        int16_t tmp[4096];
        while (gbc_audio_read(&g, tmp, 2048) > 0) {}
        for (int k = 3; k > 0; k--) { memcpy(hist[k], hist[k-1], sizeof hist[0]); nhist[k] = nhist[k-1]; }
        memcpy(hist[0], srp.last, sizeof hist[0]); nhist[0] = srp.nlast;
        for (int d = 0; d < nd; d++) if (dm[d] == i) {
            if (!(g.s.io[0x40] & 0x80)) { printf("frame %d: screen off\n", i); continue; }
            int lag = getenv("SRP_LAG") ? atoi(getenv("SRP_LAG")) : 0;
            int ns = nhist[lag];
            memset(tall, 0, sizeof tall);
            srp_render_table(&g, tall, SRP_TABLE_W, hist[lag], ns);
            int tx, ty;
            srp_viewport(&g, &tx, &ty);
            long diff = 0, total = 0;
            for (int y = 16; y < 144; y++)
                for (int x = 0; x < 160; x++) {
                    int X = tx + x, Y = ty + y;
                    if (X >= SRP_TABLE_W || Y >= SRP_TABLE_H) continue;
                    total++;
                    if (g.fb[y][x] != tall[Y * SRP_TABLE_W + X]) diff++;
                }
            if (getenv("SRP_DIFF")) {
                int x0=999,y0=999,x1=-1,y1=-1;
                for (int y = 16; y < 144; y++) for (int x = 0; x < 160; x++) { int X=tx+x,Y=ty+y; if (X>=SRP_TABLE_W||Y>=SRP_TABLE_H) continue;
                    if (g.fb[y][x] != tall[Y*SRP_TABLE_W+X]) { if(x<x0)x0=x; if(x>x1)x1=x; if(y<y0)y0=y; if(y>y1)y1=y; } }
                printf("  diff bbox screen x %d-%d y %d-%d; sprites:", x0,x1,y0,y1);
                for (int k=0;k<ns;k++) printf(" (%d,%d t%02x)", hist[lag][k].x-tx, hist[lag][k].y-ty, hist[lag][k].tile);
                printf("\n  real oam:");
                for (int k=0;k<40;k++){uint8_t*o=&g.s.page[0].oam[k*4]; if(o[0]&&o[0]<160) printf(" (%d,%d t%02x)",o[1]-8,o[0]-16,o[2]);}
                printf("\n");
            }
            printf("frame %d: table=%d view tx=%d ty=%d sprites=%d (game: real list)  differs %ld of %ld\n", i, srp.table, tx, ty, ns, diff, total);
            char p[512];
            snprintf(p, sizeof p, "%s/tall%05d.png", argv[4], i);
            png_write_rgb(p, tall, SRP_TABLE_W, SRP_TABLE_H, SRP_TABLE_W, 1);
        }
    }
    return 0;
}
