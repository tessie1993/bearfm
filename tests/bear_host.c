/* SPDX-License-Identifier: GPL-3.0-only */
/* bearfm's engines on this computer: a fixed phrase rendered to a WAV, for tests/bear_check.py.
 * One build, one engine (the image links bear_eng): link it with bear_host.c and the engine you
 * want, exactly as a module does (module.cfg's sources).
 *
 *   bear_host OUT.wav [PACK.bin]      a chord held two seconds, let go, a lower chord, let go
 *
 * No hardware, no panel: the engine's host (bear_host.c) is the whole of what runs on the FM-1's
 * audio path, so a render here is the render there. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "bear_host.h"

#define FS_OUT 44100u
#define FRAMES (6u * FS_OUT)

static void wav16(FILE *f, const int32_t *lr, uint32_t frames)
{
    int16_t s[512];
    uint32_t i, n;

    while (frames) {
        n = frames > 256u ? 256u : frames;
        for (i = 0; i < 2u * n; i++) {
            int32_t v = lr[i];
            s[i] = (int16_t)(v > 32767 ? 32767 : v < -32767 ? -32767 : v);
        }
        fwrite(s, 2, 2u * n, f);
        frames -= n;
    }
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "bear.wav";
    FILE *f;
    int32_t lr[2 * 256];
    uint32_t done = 0, frame, block;
    double sum = 0, sq = 0, hsum = 0;
    int32_t peak = 0;
    uint32_t headn = 0;

    if (argc > 2) {                            /* the sampler's pack, if there is one here */
        FILE *p = fopen(argv[2], "rb");
        uint32_t n;
        if (!p) {
            fprintf(stderr, "bear_host: no %s\n", argv[2]);
            return 2;
        }
        fseek(p, 0, SEEK_END);
        n = (uint32_t)ftell(p);
        fseek(p, 0, SEEK_SET);
        bear_smp = (const uint8_t *)malloc(n);
        if (!bear_smp || fread((void *)bear_smp, 1, n, p) != n) {
            fprintf(stderr, "bear_host: the pack did not read\n");
            return 2;
        }
        fclose(p);
        bear_smp_n = n;
    }
    bear_init();
    if (bear_npresets())
        bear_preset(0);
    f = fopen(out, "wb");
    if (!f) {
        fprintf(stderr, "bear_host: no %s\n", out);
        return 2;
    }
    fwrite("RIFF", 1, 4, f);
    fwrite("\0\0\0\0", 1, 4, f);               /* the sizes, filled in at the end */
    fwrite("WAVEfmt ", 1, 8, f);
    fwrite("\020\0\0\0\0\0", 1, 8, f);         /* fmt 16, 0 */
    fwrite("\001\0\002\0", 1, 4, f);           /* PCM, stereo */
    fwrite("\100\136\001\0\100\136\001\0", 1, 8, f);   /* 44100, 88200 */
    fwrite("\004\0\020\0", 1, 4, f);           /* block 4, 16 bits */
    fwrite("data", 1, 4, f);
    fwrite("\0\0\0\0", 1, 4, f);

    /* the phrase: a chord, a second and a half; let go; a chord lower; let go; the tails */
    {
        static const uint8_t A[4] = { 60, 64, 67, 72 };
        static const uint8_t B[3] = { 48, 55, 60 };
        for (block = 0; block < 4u; block++) {
            if (block == 0u)
                for (frame = 0; frame < 4u; frame++)
                    bear_note(0, A[frame], 100);
            if (block == 1u)
                for (frame = 0; frame < 4u; frame++)
                    bear_note(0, A[frame], 0);
            if (block == 2u)
                for (frame = 0; frame < 3u; frame++)
                    bear_note(0, B[frame], 100);
            if (block == 3u)
                for (frame = 0; frame < 3u; frame++)
                    bear_note(0, B[frame], 0);
            while (done < (block + 1u) * FRAMES / 4u) {
                uint32_t n = FRAMES - done > 256u ? 256u : FRAMES - done, i;
                memset(lr, 0, sizeof lr);
                bear_render(lr, n);
                wav16(f, lr, n);
                for (i = 0; i < 2u * n; i++) {
                    int32_t a = lr[i] < 0 ? -lr[i] : lr[i];
                    sum += lr[i];
                    sq += (double)lr[i] * lr[i];
                    if (a > peak)
                        peak = a;
                    if (done + i / 2u < FS_OUT / 8u) {     /* the first 125 ms: the attack */
                        hsum += (double)lr[i] * lr[i];
                        headn++;
                    }
                }
                done += n;
            }
        }
    }
    {   /* the sizes, and a line the test greps */
        uint32_t bytes = done * 4u, at, ns = done * 2u;
        int32_t pcm = (int32_t)(peak > 32767 ? 32767 : peak);
        double rms = ns ? sqrt(sq / (double)ns) : 0.0;

        fseek(f, 4, SEEK_SET);
        at = bytes + 36u;
        fwrite(&at, 4, 1, f);
        fseek(f, 40, SEEK_SET);
        fwrite(&bytes, 4, 1, f);
        fclose(f);
        printf("PEAK %ld ATK %.1f RMS %.1f DC %.3f FRAMES %lu\n",
               (long)pcm, headn ? sqrt(hsum / (double)headn) : 0.0, rms,
               sum / (double)(done * 2u), (unsigned long)done);
    }
    return 0;
}