/* srpscan: long random-input run; on every table frame, the table drawn without sprites is compared with the
 * real screen (lines of the table, below the status bar) and a frame that differs a lot is reported.
 * usage: srpscan rom seed frames */
#include "../src/game/srp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A long random game: does the table drawn agree with the console's screen? */
int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    static uint8_t rom[8 << 20];
    size_t n = fread(rom, 1, sizeof rom, f);
    fclose(f);
    srand((unsigned)atoi(argv[2]));
    int frames = atoi(argv[3]);
    static GBC g;
    static Srp srp;
    if (gbc_init(&g, rom, n, 48000)) return 1;
    srp_init(&srp, &g);
    static uint32_t tall[SRP_TABLE_W * SRP_TABLE_H];
    static int16_t au[8192];
    int cur = 0, hold = 0, ntable = 0, nbad = 0, nsw = 0;
    bool prev = false;
    for (int fr = 0; fr < frames; fr++) {
        if (fr == 300) cur = 0x08;
        else if (fr == 310) cur = 0;
        else if (fr > 600 && --hold <= 0) {
            static const int m[] = { 0x01, 0x20, 0x21, 0, 0x01, 0x20, 0x40, 0x08, 0x02, 0x10, 0x80, 0x04 };
            int k = rand() % 100;
            cur = k < 94 ? m[rand() % 6] : m[rand() % 12];
            hold = 6 + rand() % 30;
        }
        gbc_set_buttons(&g, (uint8_t)cur);
        srp_run_frame(&srp);
        while (gbc_audio_read(&g, au, 4096) > 0) {}
        if (srp.table != prev) {
            nsw++; prev = srp.table;
            if (getenv("SW") && nsw < 40) printf("  frame %d -> table=%d cbad=%02x scy=%02x lcdc=%02x on=%d miss=%d cam=(%d,%d)\n", fr, srp.table, g.s.wram[0xCBAD-0xC000], g.s.io[0x42], g.s.io[0x40], srp_on_table(&g), srp.miss,
                   g.s.wram[0xC50F-0xC000] | g.s.wram[0xC510-0xC000]<<8, g.s.wram[0xC511-0xC000] | g.s.wram[0xC512-0xC000]<<8);
        }
        if (getenv("SAVE") && fr == atoi(getenv("SAVE"))) {
            static uint32_t t2[SRP_TABLE_W * SRP_TABLE_H];
            static uint32_t pic[SRP_PIC_W * SRP_PIC_H]; int pw, ph;
            srp_compose(&srp, pic, SRP_PIC_W, &pw, &ph);
            memcpy(t2, pic, sizeof t2); printf("pic %dx%d\n", pw, ph);
            FILE *o = fopen("/home/claude/scan_tall.ppm", "wb");
            fprintf(o, "P6\n%d %d\n255\n", SRP_TABLE_W, SRP_TABLE_H);
            for (int i = 0; i < SRP_TABLE_W * SRP_TABLE_H; i++) { fputc(t2[i] >> 16, o); fputc(t2[i] >> 8, o); fputc(t2[i], o); }
            fclose(o);
            o = fopen("/home/claude/scan_real.ppm", "wb");
            fprintf(o, "P6\n160 144\n255\n");
            for (int y = 0; y < 144; y++) for (int x = 0; x < 160; x++) { uint32_t c = g.fb[y][x]; fputc(c >> 16, o); fputc(c >> 8, o); fputc(c, o); }
            fclose(o);
            printf("saved frame %d table=%d LCDC=%02x WY=%02x WX=%02x SCX=%02x SCY=%02x\n", fr, srp.table, g.s.io[0x40], g.s.io[0x4A], g.s.io[0x4B], g.s.io[0x43], g.s.io[0x42]);
        }
        if (!srp.table || (fr & 3)) continue;
        ntable++;
        srp_render_table(&g, tall, SRP_TABLE_W, NULL, 0);
        int tx, ty;
        srp_viewport(&g, &tx, &ty);
        int diff = 0;
        for (int y = 10; y < 144; y++) {
            int ty2 = ty + y;
            if (ty2 < 0 || ty2 >= SRP_TABLE_H) continue;
            for (int x = 0; x < 160; x++) {
                int tx2 = tx + x;
                if (tx2 >= SRP_TABLE_W) continue;
                if ((g.fb[y][x] & 0xFFFFFF) != (tall[ty2 * SRP_TABLE_W + tx2] & 0xFFFFFF)) diff++;
            }
        }
        if (diff > 2500) { nbad++; if (nbad <= 15) printf("frame %d: %d px differ (view %d,%d)\n", fr, diff, tx, ty); }
    }
    printf("table frames checked %d, suspicious %d, mode switches %d\n", ntable, nbad, nsw);
    return 0;
}
