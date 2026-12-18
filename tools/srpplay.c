/* srpplay: Super Robot Pinball through the pb_* API (what the front-ends use).
 * usage: srpplay rom "frame:mask,..." "frames to save" outdir   (masks in hex: 01 A, 02 B, 04 select, 08 start, 10 right, 20 left, 40 up, 80 down) */
#include "../src/game/pinball.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    static int ef[16384], em[16384], ne = 0;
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
        }
    }
    /* snapshot round trip */
    size_t sz = pb_snapshot_size();
    void *snap = malloc(sz);
    pb_snapshot_save(&pb, snap);
    int r = pb_snapshot_load(&pb, snap, sz);
    pb_run_frame(&pb, 0);
    printf("snapshot size %zu load %d\n", sz, r);
    pb_free(&pb);
    return 0;
}
