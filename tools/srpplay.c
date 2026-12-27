#define _POSIX_C_SOURCE 200809L   /* clock_gettime and the like with -std=c11 */
/* srpplay: Super Robot Pinball through the pb_* API (what the front-ends use).
 * usage: srpplay rom "frame:mask,..." "frames to save" outdir   (masks in hex: 01 A, 02 B, 04 select, 08 start, 10 right, 20 left, 40 up, 80 down) */
#include "../src/game/pinball.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A picture in a file */
static void save_ppm(const char *path, const uint32_t *px, int w, int h, int stride)
{
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t c = px[(size_t)y * stride + x];
            fputc((c >> 16) & 255, f); fputc((c >> 8) & 255, f); fputc(c & 255, f);
        }
    fclose(f);
}

/* Super Robot Pinball played by a script, pictures at the frames asked for */
int main(int argc, char **argv)
{
    if (argc < 5) { fprintf(stderr, "usage: srpplay rom script frames outdir\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) return 2;
    static uint8_t rom[8 << 20];
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    static Pinball pb;
    if (pb_init(&pb, rom, n, 48000)) { fprintf(stderr, "init: %s\n", pb.error); return 1; }
    static int ef[65536], em[65536], ne = 0;
    char *s = strdup(argv[2]);
    for (char *t = strtok(s, ","); t; t = strtok(NULL, ",")) { unsigned m; sscanf(t, "%d:%x", &ef[ne], &m); em[ne++] = (int)m; }
    int save[256], ns = 0;
    char *q = strdup(argv[3]);
    for (char *t = strtok(q, ","); t; t = strtok(NULL, ",")) save[ns++] = atoi(t);
    int last = 0;
    for (int i = 0; i < ns; i++) if (save[i] > last) last = save[i];
    int cur = 0;
    static int16_t au[8192];
    for (int fr = 0; fr <= last; fr++) {
        for (int e = 0; e < ne; e++) if (ef[e] == fr) cur = em[e];
        pb_run_frame(&pb, (uint8_t)cur);
        while (pb_audio(&pb, au, 4096) > 0) {}
        for (int i = 0; i < ns; i++) if (save[i] == fr) {
            int w, h, st;
            const uint32_t *px = pb_frame(&pb, &w, &h, &st);
            char p[512];
            snprintf(p, sizeof p, "%s/f%05d.ppm", argv[4], fr);
            save_ppm(p, px, w, h, st);
            printf("frame %d: %dx%d srp=%d screen=%d playing=%d\n", fr, w, h, pb_is_srp(&pb), pb_screen(&pb), pb_playing(&pb));
            if (getenv("DETECT")) {
                const uint8_t *wr = pb.g.s.wram;
                int camx = wr[0xC50F - 0xC000] | wr[0xC510 - 0xC000] << 8, camy = wr[0xC511 - 0xC000] | wr[0xC512 - 0xC000] << 8, tx, ty, nz = 0;
                srp_viewport(&pb.g, &tx, &ty);
                for (int r = 0; r < 50; r++) for (int c = 0; c < 26; c++) nz += wr[(2 << 12) + r * 32 + c] != 0;
                if (getenv("DETECT")[0] == '2') {
                    const uint8_t *v = &pb.g.s.page[0].vram[0][0x1800];
                    int r0 = (ty + 10) >> 3, r1 = (ty + 143) >> 3, c0 = tx >> 3, c1 = (tx + 159) >> 3;
                    for (int k = 0; k < 32; k++) {
                        int same = 0, all = 0;
                        for (int r = r0; r <= r1 && r < 50; r++) for (int c = c0; c <= c1 && c < 26; c++, all++) same += v[((r - k) & 31) * 32 + c] == wr[(2 << 12) + r * 32 + c];
                        if (same * 10 >= all * 7) printf("   rowshift %d: %d/%d\n", k, same, all);
                    }
                }
                printf("   cam=(%d,%d) view=(%d,%d) nonzero=%d on=%d table=%d miss=%d lcdc=%02x scy=%02x scx=%02x wy=%02x\n", camx, camy, tx, ty, nz, srp_on_table(&pb.g), pb.srp->table, pb.srp->miss, pb.g.s.io[0x40], pb.g.s.io[0x42], pb.g.s.io[0x43], pb.g.s.io[0x4A]);
            }
        }
    }
    /* snapshot round trip */
    size_t sz = pb_snapshot_size(&pb);
    void *snap = malloc(sz);
    pb_snapshot_save(&pb, snap);
    int r = pb_snapshot_load(&pb, snap, sz);
    pb_run_frame(&pb, 0);
    printf("snapshot size %zu load %d\n", sz, r);
    pb_free(&pb);
    return 0;
}
