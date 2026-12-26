/*
 * rythme.c -- Console : l'oreille du fond. Les 256 echantillons que l'on entend en ce moment
 * (audio_pcm_window), une fenetre de Hann, une FFT entiere, 24 bandes de plus en plus larges. Repris de
 * la vue Spectrum de GILB (ui/spectrum.c).
 */
#include <stdint.h>
#include <string.h>

#include "audio/audio.h"
#include "console.h"

#define NFFT 256
#define NBAR 24

/* sin(2 pi i / 256), i = 0..64, Q15 */
static const int16_t k_sin[65] = {
    0, 804, 1608, 2410, 3212, 4011, 4808, 5602, 6393, 7179, 7962, 8739, 9512, 10278, 11039, 11793, 12539,
    13279, 14010, 14732, 15446, 16151, 16846, 17530, 18204, 18868, 19519, 20159, 20787, 21403, 22005,
    22594, 23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790, 27245, 27683, 28105, 28510, 28898,
    29268, 29621, 29956, 30273, 30571, 30852, 31113, 31356, 31580, 31785, 31971, 32137, 32285, 32412,
    32521, 32609, 32678, 32728, 32757, 32767,
};
/* les bandes : la i va de k_edge[i] a k_edge[i + 1] - 1 (172 Hz chacune a 44,1 kHz) */
static const uint8_t k_edge[NBAR + 1] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 13, 15, 18, 21, 24, 28, 32, 37, 43, 49, 56, 64, 73, 83, 94,
};

static int16_t s_re[NFFT], s_im[NFFT];

static int isin(unsigned k)            /* sin(2 pi k / 256), Q15 */
{
    k &= 255u;
    return k < 64u ? k_sin[k] : k < 128u ? k_sin[128u - k] : k < 192u ? -k_sin[k - 128u] : -k_sin[256u - k];
}

static void fft(void)
{
    for (unsigned i = 1, j = 0; i < NFFT; i++) {   /* bit reversal */
        unsigned b = NFFT >> 1;

        for (; j & b; b >>= 1)
            j ^= b;
        j |= b;
        if (i < j) {
            int16_t t = s_re[i];

            s_re[i] = s_re[j];
            s_re[j] = t;
        }
    }
    memset(s_im, 0, sizeof s_im);
    for (unsigned size = 2; size <= NFFT; size <<= 1) {   /* halved each stage: no overflow */
        unsigned half = size >> 1, step = NFFT / size;

        for (unsigned i = 0; i < NFFT; i += size)
            for (unsigned j = 0; j < half; j++) {
                int wr = isin(j * step + 64u), wi = -isin(j * step);
                unsigned a = i + j, b = a + half;
                int tr = (s_re[b] * wr - s_im[b] * wi) >> 15, ti = (s_re[b] * wi + s_im[b] * wr) >> 15;

                s_re[b] = (int16_t)((s_re[a] - tr) >> 1);
                s_im[b] = (int16_t)((s_im[a] - ti) >> 1);
                s_re[a] = (int16_t)((s_re[a] + tr) >> 1);
                s_im[a] = (int16_t)((s_im[a] + ti) >> 1);
            }
    }
}

/* En quarts d'octave (1,5 dB), quarante pas : 0 .. 255. Les aigus, plus faibles, sont releves. */
static int hauteur(unsigned m, int b)
{
    int msb = 31 - __builtin_clz(m | 1u), v = 4 * msb + (int)(msb >= 2 ? (m >> (msb - 2)) & 3u : 0u) + b / 3 - 10;

    return v <= 0 ? 0 : v >= 40 ? 255 : v * 255 / 40;
}

int rythme_mesure(uint8_t *n24)
{
    if (audio_pcm_window(s_re, NFFT) <= 0)
        return 0;
    for (unsigned i = 0; i < NFFT; i++)
        s_re[i] = (int16_t)(s_re[i] * ((32767 - isin(i + 64u)) >> 1) >> 15);
    fft();
    for (int b = 0; b < NBAR; b++) {
        int h = 0;

        for (unsigned k = k_edge[b]; k < k_edge[b + 1]; k++) {
            int re = s_re[k], im = s_im[k], v = hauteur((unsigned)((re < 0 ? -re : re) + (im < 0 ? -im : im)), b);

            h = v > h ? v : h;
        }
        n24[b] = (uint8_t)h;
    }
    return 1;
}
