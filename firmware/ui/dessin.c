/*
 * dessin.c -- Console : le dessin (voir dessin.h). Porte depuis maquette/dessin.js, sans virgule flottante.
 */
#include <string.h>
#ifdef RECHORD_SIM
#include <stdio.h>
#include <stdlib.h>
#endif

#include "audio/audio.h"
#include "drivers/display.h"
#include "services/config.h"
#include "services/fs.h"
#include "services/lib.h"
#include "services/scratch.h"
#include "dessin.h"
#include "langue.h"
#include "pochettes.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("O2")            /* les boucles de pixels : la vitesse avant la place */
#endif

static uint16_t *s_b;                 /* la bande : rangee r, colonne x = s_b[r * LARG + x] */
static int s_by;                      /* sa premiere rangee */
static plume_t P;
struct defile g_defile;

void d_bande(const void *band)
{
    const display_band_t *b = band;

    s_b = b->band;
    s_by = b->band_y;
    P.x0 = (int16_t)b->cx0;
    P.x1 = (int16_t)(b->cx1 + 1);
    P.y0 = (int16_t)b->ya;
    P.y1 = (int16_t)(b->yb + 1);
    P.ox = P.oy = 0;
}

plume_t d_decale(int x, int y)
{
    plume_t p = P;

    P.ox = (int16_t)(P.ox + x);
    P.oy = (int16_t)(P.oy + y);
    return p;
}

plume_t d_coupe(int x, int y, int w, int h)
{
    plume_t p = P;

    x += P.ox;
    y += P.oy;
    if (x > P.x0) P.x0 = (int16_t)x;
    if (y > P.y0) P.y0 = (int16_t)y;
    if (x + w < P.x1) P.x1 = (int16_t)(x + w);
    if (y + h < P.y1) P.y1 = (int16_t)(y + h);
    return p;
}

void d_remet(plume_t p) { P = p; }
int d_visible(int y, int h) { return y + P.oy < P.y1 && y + P.oy + h > P.y0; }

int d_large(int x, int w) { return x + P.ox < P.x1 && x + P.ox + w > P.x0; }

uint16_t mele(uint16_t d, uint16_t s, unsigned a)
{
    uint32_t f = (d | (uint32_t)d << 16) & 0x07E0F81Fu, g = (s | (uint32_t)s << 16) & 0x07E0F81Fu;
    uint32_t r = ((((g - f) * a) >> 5) + f) & 0x07E0F81Fu;

    return (uint16_t)(r | r >> 16);
}

/* La meme couleur sur n pixels ; et la meme, a sur 32, par-dessus ce qu'il y a. */
static void remplit(uint16_t *d, int n, uint16_t c)
{
    uint32_t v = c | (uint32_t)c << 16;

    if (n > 0 && (uintptr_t)d & 2u)
        *d++ = c, n--;
    for (; n >= 8; n -= 8, d += 8) {
        uint32_t *w = (uint32_t *)(void *)d;

        w[0] = v; w[1] = v; w[2] = v; w[3] = v;
    }
    while (n-- > 0)
        *d++ = c;
}

#define ECARTE(x) (((x) | (uint32_t)(x) << 16) & 0x07E0F81Fu)
static inline uint16_t mele_vite(uint16_t d, uint32_t g, unsigned a)    /* g : ECARTE(la couleur) */
{
    uint32_t f = ECARTE(d);

    f = ((((g - f) * a) >> 5) + f) & 0x07E0F81Fu;
    return (uint16_t)(f | f >> 16);
}

static void couvre(uint16_t *d, int n, uint16_t c, unsigned a)
{
    uint32_t g = ECARTE(c);

    if (a >= 32)
        remplit(d, n, c);
    else
        for (; n > 0; n--, d++)
            *d = mele_vite(*d, g, a);
}

int entre(int a, int b, int k) { return a + (b - a) * k / 1024; }

int sort1024(int k)
{
    int q = 1024 - (k < 0 ? 0 : k > 1024 ? 1024 : k);

    q = q * q >> 10;
    return 1024 - (q * q >> 10);
}

int isin1024(int a)                    /* une parabole corrigee : assez juste pour des barres */
{
    int x = a & 511, y = x * (512 - x) >> 6;             /* 0 .. 1024 */

    y = (y * 795 + (y * y >> 10) * 229) >> 10;
    return a & 512 ? -y : y;
}

uint32_t racine(uint32_t n)
{
    uint32_t r = 0;

    for (uint32_t b = n ? 1u << ((31 - __builtin_clz(n)) & ~1) : 0; b; b >>= 2)
        if (n >= r + b) {
            n -= r + b;
            r = (r >> 1) + b;
        } else {
            r >>= 1;
        }
    return r;
}

void d_rect(int x, int y, int w, int h, uint16_t c, unsigned a)
{
    int x1, y1;

    x += P.ox;
    y += P.oy;
    x1 = x + w < P.x1 ? x + w : P.x1;
    y1 = y + h < P.y1 ? y + h : P.y1;
    if (x < P.x0) x = P.x0;
    if (y < P.y0) y = P.y0;
    if (!a || x >= x1)
        return;
    for (; y < y1; y++)
        couvre(s_b + (y - s_by) * LARG + x, x1 - x, c, a);
}

static const uint8_t k_trame[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };

void d_fond(uint32_t haut, uint32_t bas)
{
    for (int y = P.y0; y < P.y1; y++) {
        uint16_t *d = s_b + (y - s_by) * LARG, m[4];
        int v[3];

        for (int i = 0; i < 3; i++) {                    /* la couleur de la rangee, en 1/256 de niveau */
            int a = (int)(haut >> (16 - 8 * i) & 255u), b = (int)(bas >> (16 - 8 * i) & 255u);

            v[i] = (a * 256 + (b - a) * 256 * y / (HAUT - 1)) * (i == 1 ? 63 : 31) / 255;
        }
        for (int i = 0; i < 4; i++) {
            int t = k_trame[(y & 3) * 4 + i] * 16 + 8, r = (v[0] + t) >> 8, g = (v[1] + t) >> 8, b = (v[2] + t) >> 8;

            m[i] = (uint16_t)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
        }
        {
            uint32_t w0 = m[0] | (uint32_t)m[1] << 16, w1 = m[2] | (uint32_t)m[3] << 16;
            int x = P.x0;

            for (; x < P.x1 && x & 3; x++)
                d[x] = m[x & 3];
            for (; x + 8 <= P.x1; x += 8) {
                uint32_t *w = (uint32_t *)(void *)(d + x);

                w[0] = w0; w[1] = w1; w[2] = w0; w[3] = w1;
            }
            for (; x < P.x1; x++)
                d[x] = m[x & 3];
        }
    }
}

/* La part du pixel (i, j) couverte par un rectangle w x h a coins ronds, sur 32. r2 : demi-pixels. */
static unsigned dedans(int i, int j, int w, int h, int r2)
{
    int dx = 0, dy = 0, c;

    if (2 * i + 1 < r2)
        dx = r2 - 2 * i - 1;
    else if (2 * i + 1 > 2 * w - r2)
        dx = 2 * i + 1 - (2 * w - r2);
    if (2 * j + 1 < r2)
        dy = r2 - 2 * j - 1;
    else if (2 * j + 1 > 2 * h - r2)
        dy = 2 * j + 1 - (2 * h - r2);
    if (!dx || !dy)
        return 32;
    c = dx * dx + dy * dy;                                /* (pres du bord, une tangente vaut la racine : 1/32 au plus) */
    c = 16 * r2 + 16 - (r2 > 8 ? 8 * (c + r2 * r2) / r2 : (int)racine((uint32_t)c << 8));
    return c <= 0 ? 0 : c >= 32 ? 32 : (unsigned)c;
}

/* La rangee j : ses pixels 0 .. *vide - 1 sont dehors, ceux de *plein a w - 1 - *plein dedans, et pareil en miroir ;
 * entre les deux, dedans() dit la part. (Une racine ou deux par rangee, au lieu d'une par pixel.) */
static void rangee_ronde(int j, int w, int h, int r2, int *vide, int *plein)
{
    int dy = 0, b;

    (void)w;
    if (2 * j + 1 < r2)
        dy = r2 - 2 * j - 1;
    else if (2 * j + 1 > 2 * h - r2)
        dy = 2 * j + 1 - (2 * h - r2);
    *vide = *plein = 0;
    if (!dy)
        return;
    *vide = (r2 - (int)racine((uint32_t)((r2 + 1) * (r2 + 1) - dy * dy - 1))) / 2;
    b = (r2 - 1) * (r2 - 1) - dy * dy;
    *plein = b >= 0 ? (r2 - (int)racine((uint32_t)b)) / 2 : (r2 + 1) / 2;
    if (*vide < 0)
        *vide = 0;
    if (*plein < *vide)
        *plein = *vide;
}

static int rayon(int w, int h, int r2)
{
    int m = w < h ? w : h;

    return r2 > m ? m : r2;
}

void d_rond2(int x, int y, int w, int h, int r2, uint16_t c, unsigned a)
{
    int j0, j1, i0, i1;

    x += P.ox;
    y += P.oy;
    if (!a || w <= 0 || h <= 0)
        return;
    r2 = rayon(w, h, r2);
    j0 = P.y0 > y ? P.y0 - y : 0;
    j1 = P.y1 - y < h ? P.y1 - y : h;
    i0 = P.x0 > x ? P.x0 - x : 0;
    i1 = P.x1 - x < w ? P.x1 - x : w;
    if (i0 >= i1)
        return;
    for (int j = j0; j < j1; j++) {
        uint16_t *d = s_b + (y + j - s_by) * LARG + x;
        int vide, plein, a0, a1;

        rangee_ronde(j, w, h, r2, &vide, &plein);
        a0 = plein > i0 ? plein : i0;
        a1 = w - plein < i1 ? w - plein : i1;
        for (int i = vide > i0 ? vide : i0; i < plein && i < i1; i++)
            d[i] = mele(d[i], c, dedans(i, j, w, h, r2) * a >> 5);
        if (a1 > a0)
            couvre(d + a0, a1 - a0, c, a);
        for (int i = w - plein > a0 ? w - plein : a0; i < w - vide && i < i1; i++)
            d[i] = mele(d[i], c, dedans(i, j, w, h, r2) * a >> 5);
    }
}

/* cyan, bleu, violet, rose */
uint16_t arc(int k)
{
    static const uint8_t c[4][3] = { { 0x2f, 0xe3, 0xff }, { 0x3f, 0x8b, 0xff }, { 0xa3, 0x68, 0xff }, { 0xff, 0x7a, 0xd1 } };
    static uint16_t t[65];

    if (!t[64])
        for (int i = 0; i < 65; i++) {
            int x = i * 3, n = x / 64 > 2 ? 2 : x / 64, f = x - n * 64, v[3];

            for (int q = 0; q < 3; q++)
                v[q] = c[n][q] + (c[n + 1][q] - c[n][q]) * f / 64;
            t[i] = RGB(v[0], v[1], v[2]);
        }
    return t[k < 0 ? 0 : k > 64 ? 64 : k];
}

void d_rond_arc(int x, int y, int w, int h, int r)
{
    int r2 = rayon(w, h, 2 * r);

    x += P.ox;
    y += P.oy;
    for (int j = P.y0 > y ? P.y0 - y : 0; j < h && y + j < P.y1; j++) {
        uint16_t *d = s_b + (y + j - s_by) * LARG + x;

        for (int i = P.x0 > x ? P.x0 - x : 0; i < w && x + i < P.x1; i++) {
            unsigned p = dedans(i, j, w, h, r2);

            if (p)
                d[i] = mele(d[i], arc(i * 64 / w), p);
        }
    }
}

void d_anneau(int x, int y, int w, int h, int r, int e, int c, unsigned a)
{
    int r2 = rayon(w, h, 2 * r), ri = r2 - 2 * e > 0 ? r2 - 2 * e : 0;

    x += P.ox;
    y += P.oy;
    if (!a || x >= P.x1 || x + w <= P.x0 || y >= P.y1 || y + h <= P.y0)
        return;
    {
        int m = (r2 + 1) / 2 > e ? (r2 + 1) / 2 : e;      /* toute la coupe est dans le creux */

        if (P.y0 >= y + m && P.y1 <= y + h - m && P.x0 >= x + e && P.x1 <= x + w - e)
            return;
    }
    for (int j = P.y0 > y ? P.y0 - y : 0; j < h && y + j < P.y1; j++) {
        uint16_t *d = s_b + (y + j - s_by) * LARG + x;
        int plein = j < e || j >= h - e, vide, dv, dp = 0;

        rangee_ronde(j, w, h, r2, &vide, &dv);
        if (!plein)
            rangee_ronde(j - e, w - 2 * e, h - 2 * e, ri, &dv, &dp);
        for (int i = P.x0 > x ? P.x0 - x : 0; i < w && x + i < P.x1; i++) {
            unsigned p, q;

            if (i < vide)
                i = vide;
            else if (i >= w - vide)
                break;
            if (!plein && i >= e + dp && i < w - e - dp)      /* le creux */
                i = w - e - dp;
            if (x + i >= P.x1 || i >= w)
                break;
            q = i >= e && j >= e && i < w - e && j < h - e ? dedans(i - e, j - e, w - 2 * e, h - 2 * e, ri) : 0;
            p = dedans(i, j, w, h, r2);
            p = (p < 32 - q ? p : 32 - q) * a >> 5;
            if (p)
                d[i] = mele(d[i], c < 0 ? arc((i * 29 / w) + (j * 35 / h)) : (uint16_t)c, p);
        }
    }
}

/* ---- le fond d'ecran --------------------------------------------------------------------------------- */

struct fond g_fond;
#ifdef RECHORD_SIM
uint32_t g_fond_ram[FOND_RAM / 4u];
#endif

void d_fond_clair(int k)
{
    uint16_t *c = (uint16_t *)(void *)(FOND_T + 5120);

    g_fond.clair = (int16_t)k;
    for (int i = 0; i < FOND_COULEURS; i++)
        c[FOND_COULEURS + i] = mele(0, c[i], (unsigned)k);
}

int d_fond_image(void)
{
    const uint16_t *c = (const uint16_t *)(const void *)(FOND_T + 5120 + 2 * FOND_COULEURS);
    fs_file_t *f;
    int ok = 1;

    if (!g_fond.f.size || !(f = fs_open_ref(&g_fond.f)))
        return 0;
    for (int y = P.y0; y < P.y1; y++) {
        int b = y >> 3, k = b & 1;
        const uint8_t *s = FOND_T + k * 2560 + (y & 7) * LARG, *fin = s + P.x1;
        uint16_t *d = s_b + (y - s_by) * LARG + P.x0;

        if (g_fond.la[k] != b) {
            int deux = !k && P.y1 > (b + 1) * 8;          /* (les deux moities d'une bande en une fois) */

            g_fond.la[k] = (int16_t)b;
            if (deux)
                g_fond.la[1] = (int16_t)(b + 1);
            if (fs_seek(f, 512 + b * 2560) < 0 || fs_read(f, FOND_T + k * 2560, deux ? 5120u : 2560u) < 2560) {
                g_fond.la[0] = g_fond.la[1] = -1;
                ok = 0;
                break;
            }
        }
        for (s += P.x0; s + 4 <= fin; s += 4, d += 4) {
            uint32_t q;

            memcpy(&q, s, 4);
            d[0] = c[q & 127u];
            d[1] = c[q >> 8 & 127u];
            d[2] = c[q >> 16 & 127u];
            d[3] = c[q >> 24 & 127u];
        }
        while (s < fin)
            *d++ = c[*s++ & 127];
    }
    fs_close(f);
    return ok;
}

/* ---- les images : lues dans leur fichier, quelques rangees a la fois ------------------------------- */

/* Leurs morceaux de 4 Kio restent en memoire tant qu'ils servent : un ici, sept dans la part du grand tampon que le
 * rangement de la bibliotheque n'utilise que pendant son travail (services/lib_int.h : LIB_JOB_SCRATCH). Le
 * disque USB, les mises a jour et les essais le prennent aussi, sans prevenir : pendant un rangement on n'y touche pas, et un temoin dit si un morceau a ete ecrase.
 * Les suivants dans ce que le second coeur laisse de sa memoire (audio_place), oublies des que tour change. */
#define MORCEAU 4096u
#define N_MORCEAUX 8u                 /* 1 + 28 Kio / 4 : les 4 derniers Kio sont aux listes, toujours */
#define N_PRETES 31u
static uint32_t s_img[MORCEAU / 4u];
static struct { uint32_t clus, vu, temoin; uint16_t n; uint8_t bloc, vol; } s_mor[N_MORCEAUX + N_PRETES];
static uint32_t s_mor_vu, s_mor_tour;

void d_oublie(void) { memset(s_mor, 0, sizeof s_mor); }

static uint32_t temoin(const uint32_t *m) { return m[0] ^ m[200] * 3u ^ m[511] * 5u ^ m[777] * 7u ^ m[1023] * 11u; }

static uint32_t *place(unsigned i, uint8_t *pret)
{
    return !i ? s_img : i < N_MORCEAUX ? g_scratch + (i - 1u) * MORCEAU / 4u :
           (uint32_t *)(void *)(pret - (i - N_MORCEAUX + 1u) * MORCEAU);
}

/* Le morceau numero bloc du fichier p ; *n : ses octets. NULL : illisible. */
static const uint8_t *morceau(const couv_t *p, unsigned bloc, int *n)
{
    unsigned np = 0, v = 0;
    uint32_t *m, tour = s_mor_tour;
    uint8_t *pret = audio_place(&np, &tour);
    fs_file_t *f;
    long lu = -1;

    np = !pret ? 0 : np > N_PRETES ? N_PRETES : np;
    if (tour != s_mor_tour)
        memset(s_mor + N_MORCEAUX, 0, sizeof s_mor[0] * N_PRETES), s_mor_tour = tour;
    for (unsigned i = 0; i < N_MORCEAUX + np; i++) {
        if (i && i < N_MORCEAUX && g_lib.busy)
            continue;
        if (s_mor[i].vu && s_mor[i].clus == p->f.clus && s_mor[i].bloc == bloc && s_mor[i].vol == p->f.vol) {
            m = place(i, pret);
            if (temoin(m) == s_mor[i].temoin) {
                s_mor[i].vu = ++s_mor_vu;
                *n = s_mor[i].n;
                return (const uint8_t *)m;
            }
            s_mor[i].vu = 0;
        }
        if (s_mor[i].vu < s_mor[v].vu)
            v = i;
    }
    m = place(v, pret);
    s_mor[v].vu = 0;
    if ((f = fs_open_ref(&p->f)) != NULL) {
        if (fs_seek(f, (long)(bloc * MORCEAU)) >= 0)
            lu = fs_read(f, m, MORCEAU);
        fs_close(f);
    }
    if (lu <= 0)
        return NULL;
    *n = (int)lu;
    if (v >= N_MORCEAUX && (audio_place(&np, &tour) != pret || tour != s_mor_tour))
        return (const uint8_t *)m;                        /* (repris pendant la lecture : l'image sera refaite) */
    s_mor[v].clus = p->f.clus;
    s_mor[v].vol = p->f.vol;
    s_mor[v].bloc = (uint8_t)bloc;
    s_mor[v].n = (uint16_t)lu;
    s_mor[v].temoin = temoin(m);
    s_mor[v].vu = ++s_mor_vu;
    return (const uint8_t *)m;
}

uint8_t g_esquisse;                    /* presque hors de l'ecran : une petite version suffit */

void d_image(const couv_t *p, int x, int y, int t, int r, unsigned a)
{
    static const uint8_t k_t[POC_TAILLES] = POC_COTES;
    uint32_t debut = 0, d0 = 0;
    int c = 170, r2 = rayon(t, t, 2 * r), j0, j1, bloc = -1, dispo = 0;
    const uint8_t *m = NULL;
    uint16_t ligne[170];

    if (t <= 0 || !a || !d_visible(y, t) || x + P.ox >= P.x1 || x + P.ox + t <= P.x0)
        return;
    if (!p || !p->f.size) {                               /* pas de pochette : un disque sur du gris */
        d_rond(x, y, t, t, r, HEX(0x333333), a);
        d_glyphe(TU_ALBUMS, x + t / 2, y + t / 2, t > 60 ? 50 : t > 30 ? 36 : 20, HEX(0x6a6a6a), a);
        return;
    }
    for (int i = 0; i < POC_TAILLES; i++) {               /* la version de cette taille ; en chemin, une plus petite */
        if (g_esquisse ? k_t[i] >= t / 2 : k_t[i] >= t)           /* suffit : moins a lire sur la carte */
            c = k_t[i], d0 = debut;
        if (k_t[i] == t && !g_esquisse)
            break;                                        /* (la bonne taille : pas une plus petite) */
        debut += 2u * k_t[i] * k_t[i];
    }
    x += P.ox;
    y += P.oy;
    j0 = P.y0 > y ? P.y0 - y : 0;
    j1 = P.y1 - y < t ? P.y1 - y : t;
    for (int j = j0; j < j1; j++) {
        int v = c == t ? j : (2 * j + 1) * c / (2 * t), n = 2 * c, vide, plein, pas = (c << 16) / t, u;
        uint32_t off = d0 + (uint32_t)(v * n), o = off % MORCEAU;
        const uint16_t *s = ligne;
        uint16_t *d = s_b + (y + j - s_by) * LARG + x;
        int i = P.x0 > x ? P.x0 - x : 0, fin = P.x1 - x < t ? P.x1 - x : t;

        if (bloc != (int)(off / MORCEAU))
            bloc = (int)(off / MORCEAU), m = morceau(p, (unsigned)bloc, &dispo);
        if (m && (int)o + n <= dispo) {
            s = (const uint16_t *)(const void *)(m + o);
        } else {                                          /* a cheval sur deux morceaux, ou illisible : du gris */
            int k = m && dispo > (int)o ? dispo - (int)o : 0;

            k = k > n ? n : k;
            for (int q = 0; q < c; q++)
                ligne[q] = HEX(0x333333);
            if (k)
                memcpy(ligne, m + o, (size_t)k);
            if (k && k < n && dispo == (int)MORCEAU && (m = morceau(p, (unsigned)++bloc, &dispo)) != NULL && dispo >= n - k)
                memcpy((uint8_t *)ligne + k, m, (size_t)(n - k));
        }
        rangee_ronde(j, t, t, r2, &vide, &plein);
        i = i < vide ? vide : i;
        fin = fin > t - vide ? t - vide : fin;
        u = i * pas + pas / 2;
        for (; i < fin; i++, u += pas) {
            uint16_t px = s[c == t ? i : u >> 16];

            if (i < plein || i >= t - plein) {
                d[i] = mele(d[i], px, dedans(i, j, t, t, r2) * a >> 5);
            } else {
                int k = (fin < t - plein ? fin : t - plein) - i;
                uint16_t *e = d + i, *stop = e + k;
                int w = c == t ? i << 16 : u, saut = c == t ? 1 << 16 : pas;

                if (a >= 32 && c == t)
                    memcpy(e, s + i, (size_t)k * 2u);
                else if (a >= 32)
                    for (; e < stop; e++, w += saut)
                        *e = s[w >> 16];
                else
                    for (; e < stop; e++, w += saut)
                        *e = mele_vite(*e, ECARTE(s[w >> 16]), a);
                i += k - 1;
                u += (k - 1) * pas;
            }
        }
    }
}

/* ---- les tuiles ------------------------------------------------------------------------------------ */

/* Les couleurs viennent avec les dessins (outils/donnees.py) : une palette par valeur de tuiles=, haut et bas de chaque
 * teinte ; teinte[1] pour celle du site, teinte[0] pour les autres. */
typedef struct { uint16_t pal[4][9][2], dessin[4]; uint8_t teinte[2][TU_N]; } couleurs_t;
static const couleurs_t *s_couleurs;
#define T_PASTEL 1
#define T_SITE 3                                          /* « Stickers » : des tuiles sombres, la choisie s'allume */

/* Le dessin id a la taille t, centre en (x, y). c2 >= 0 : l'autocollant, son contour de c a c2 et son blanc ;
 * PLAT : son blanc seul, couleur c ; OMBRE : toute sa silhouette, couleur c. */
enum { PLAT = -1, OMBRE = -2 };
static __attribute__((noinline)) unsigned quatre(const uint8_t *px, uint32_t o) { return px[o >> 1] >> (o & 1 ? 4 : 0) & 15; }
static void glyphe(int id, int x, int y, int t, uint16_t c, int c2, unsigned a)
{
    int v = t > 36 ? 0 : t > 20 ? 1 : 2, n, suite = 0, rang = -1;
    const glyphe_tuile_t *g = g_tuiles + id * 3;
    const uint8_t *px;
    uint32_t nc[16], o = 0;
    uint8_t na[16], li[50], val = 0;                      /* li : la rangee du dessin en cours */

    if (!g_tuiles)
        return;
    while (!g[v].h && v < 2)                              /* (pas dessinee si grand : outils/glyphes.mjs EN) */
        v++;
    g += v;
    n = v == 0 ? 50 : v == 1 ? 36 : 20;
    px = g_tuiles_px + g->off;
    x += P.ox - t / 2;
    y += P.oy - t / 2;
    if (x >= P.x1 || x + t <= P.x0)
        return;
    for (int q = 1; q < 16; q++)                          /* ce que vaut chaque niveau : son opacite, puis sa couleur */
        na[q] = (uint8_t)((unsigned)(c2 == PLAT ? (q < 8 ? 0 : (q - 8) * 32 / 7) : q < 8 ? q * 32 / 7 : 32) * a >> 5);
    for (int j = P.y0 > y ? P.y0 - y : 0; j < t && y + j < P.y1; j++) {
        int sj = (n == t ? j : (2 * j + 1) * n / (2 * t)) - g->y, i = P.x0 > x ? P.x0 - x : 0, num = (2 * i + 1) * n, si, reste;
        uint16_t *d = s_b + (y + j - s_by) * LARG + x;

        if (sj < 0)
            continue;
        if (sj >= g->h)
            break;
        for (; rang < sj; rang++)                         /* les rangees se deplient dans l'ordre */
            for (int k = 0; k < g->w; k++, suite--) {
                if (!suite) {
                    val = (uint8_t)quatre(px, o++);
                    suite = 1;
                    if (!val || (val & 7) == 7)
                        suite += (int)quatre(px, o++);
                }
                li[k] = val;
            }
        for (int q = 1; q < 16; q++) {
            uint16_t m = c2 < 0 ? c : mele(c, (uint16_t)c2, (unsigned)(sj * 32 / g->h));

            nc[q] = ECARTE(q < 8 || c2 < 0 ? m : mele(m, 0xffff, (unsigned)(q - 8) * 32 / 7));
        }
        si = num / (2 * t);                               /* (2 i + 1) n / 2 t, sans une division par pixel */
        reste = num - si * 2 * t;
        for (; i < t && x + i < P.x1; i++) {
            int k = si - g->x, q;

            for (reste += 2 * n; reste >= 2 * t; reste -= 2 * t)
                si++;
            if (k < 0)
                continue;
            if (k >= g->w)
                break;
            q = li[k];
            if (q)
                d[i] = mele_vite(d[i], nc[q], na[q]);
        }
    }
}

void d_petit(int id, int x, int y, uint16_t c, unsigned a)
{
    const glyphe_tuile_t *g = &g_petits[id];
    const uint8_t *px = g_tuiles_px + g->off;

    x += P.ox + g->x;
    y += P.oy + g->y;
    for (int j = P.y0 > y ? P.y0 - y : 0; j < g->h && y + j < P.y1; j++) {
        uint16_t *d = s_b + (y + j - s_by) * LARG + x;

        for (int i = P.x0 > x ? P.x0 - x : 0; i < g->w && x + i < P.x1; i++) {
            int o = j * g->w + i;

            d[i] = mele(d[i], c, (unsigned)((px[o >> 1] >> (o & 1 ? 4 : 0) & 15) * 32 / 7) * a >> 5);
        }
    }
}

void d_glyphe(int id, int x, int y, int t, uint16_t c, unsigned a) { glyphe(id, x, y, t, c, PLAT, a); }

void d_tuile(int id, int x, int y, int t, unsigned a)
{
    int pied = t > 40 ? 3 : t > 30 ? 2 : 1, h = t - pied, r2 = 2 * ((t * 235 + 500) / 1000), x0 = x - t / 2, y0 = y - t / 2;
    int site = g_cfg.tuiles == T_SITE, b = r2 / 2;
    unsigned feu = !site || t <= 36 ? 0 : (unsigned)(t - 36) * 32 / 14;   /* la tuile du site s'allume en grandissant */
    const uint16_t *k;
    uint16_t c1, c2, haut, bas, socle;

    if (id >= TU_N || !g_tuiles || !d_visible(y0, t))
        return;
    k = s_couleurs->pal[g_cfg.tuiles & 3][s_couleurs->teinte[site][id]];
    haut = c1 = k[0];
    bas = c2 = k[1];
    socle = mele(bas, 0, 12);
    if (site) {
        haut = mele(HEX(0x505050), mele(c1, c2, 10), feu);
        bas = mele(HEX(0x383838), c2, feu);
        socle = mele(HEX(0x0e0e0e), mele(c2, 0, 20), feu);
    }
    d_rond2(x0, y0 + pied, t, h, r2, socle, a);
    {
        int px = x0 + P.ox, py = y0 + P.oy;

        int i0 = P.x0 > px ? P.x0 - px : 0, i1 = P.x1 - px < t ? P.x1 - px : t;

        for (int j = P.y0 > py ? P.y0 - py : 0; j < h && py + j < P.y1 && i0 < i1; j++) {
            uint16_t *d = s_b + (py + j - s_by) * LARG + px, c = mele(haut, bas, (unsigned)(j * 32 / h));
            int vide, plein, a0, a1;

            rangee_ronde(j, t, h, r2, &vide, &plein);
            a0 = plein > i0 ? plein : i0;
            a1 = t - plein < i1 ? t - plein : i1;
            for (int i = vide > i0 ? vide : i0; i < t - vide && i < i1; i++)
                if (i == a0 && a1 > a0) {
                    couvre(d + a0, a1 - a0, c, a);
                    i = a1 - 1;
                } else
                    d[i] = mele(d[i], c, dedans(i, j, t, h, r2) * a >> 5);
            if (feu && (j & 3) == 3)                      /* la trame de points des tuiles du site */
                for (int i = a0 | 3; i < a1; i += 4)
                    d[i] = mele(d[i], 0xffff, 6 * feu * a >> 10);
        }
    }
    if (site) {
        int un = t > 40 ? 2 : 1;

        if (t > 30)
            d_anneau(x0, y0, t, h, b, un, mele(HEX(0x646464), HEX(0x5a5a5a), feu), a);
        glyphe(id, x, y + un, t, mele(c2, 0, 9 + feu / 4), OMBRE, a);
        glyphe(id, x, y, t, mele(c1, c2, feu * 13 / 16), mele(c2, 0, feu / 4), a);
        return;
    }
    if (t > 30) {                                         /* le lisere clair du haut */
        plume_t p = d_coupe(x0, y0, t, b * 3 / 4);

        d_anneau(x0, y0, t, h + b, b, 1, HEX(0xffffff), 11 * a >> 5);
        d_remet(p);
        if (g_cfg.tuiles != T_PASTEL)
            glyphe(id, x, y + (t > 40 ? 2 : 1), t, mele(bas, 0, 10), PLAT, a);
    }
    glyphe(id, x, y, t, s_couleurs->dessin[g_cfg.tuiles & 3], PLAT, a);
}

/* ---- les lettres et les dessins : un bloc de donnees (outils/donnees.py) ---------------------------- */

police_t P_s28, P_s20, P_s17, P_s14, P_f15, P_f13, P_f12;
const glyphe_tuile_t *g_tuiles, *g_petits;
const uint8_t *g_tuiles_px;

int d_donnees(const uint8_t *b, uint32_t n)
{
    static police_t *const p[7] = { &P_s28, &P_s20, &P_s17, &P_s14, &P_f15, &P_f13, &P_f12 };
    const uint32_t *t;

    if (n < 108u || memcmp(b, "CNS1", 4) || b[4] != TU_N || b[5] != PT_N || b[6] != 7)
        return -1;
    for (int i = 0; i < 7; i++) {
        const uint8_t *f = b + 8 + i * 12;

        t = (const uint32_t *)(const void *)(f + 4);
        if (t[0] >= n || t[1] >= n)
            return -1;
        p[i]->haut = f[0];
        p[i]->n = (uint16_t)(f[2] | f[3] << 8);
        p[i]->k = (const lettre_t *)(const void *)(b + t[0]);
        p[i]->b = b + t[1];
    }
    t = (const uint32_t *)(const void *)(b + 92);
    g_tuiles = (const glyphe_tuile_t *)(const void *)(b + t[0]);
    g_petits = (const glyphe_tuile_t *)(const void *)(b + t[1]);
    g_tuiles_px = b + t[2];
    s_couleurs = (const couleurs_t *)(const void *)(b + t[3]);
    return 0;
}

#if ENCORE_MONDE
/* Le telougou s'ecrit par syllabes : une consonne, puis « 0x4D et une consonne » autant de fois qu'il en faut, puis une voyelle.
 * La voyelle se fond dans la premiere consonne, les autres se posent dessous : utf8() rend des dessins tout faits, 0xE000 + consonne
 * * 16 + voyelle, puis 0xE300 + consonne (outils/telougou.py). Rien n'est retenu d'un appel a l'autre. */
static __attribute__((noinline)) int telougou(const uint8_t *p)                   /* U+0C00 + ce nombre ; 0 : autre chose */
{
    return p[0] == 0xE0 && (p[1] & 0xFE) == 0xB0 ? (p[1] & 1) << 6 | (p[2] & 0x3F) : 0;
}

static __attribute__((noinline)) int consonne(const uint8_t *p)                   /* 1 .. 37, 0 : ce n'en est pas une */
{
    int k = telougou(p) - 0x14;

    return k > 0 && k <= 37 ? k : 0;
}

static __attribute__((noinline)) int syllabe(int c, const uint8_t **s)
{
    const uint8_t *p = *s, *q;
    int dessous = c == 0xC4D, k = consonne(dessous ? p : p - 3), v;

    if (!k)
        return c;
    if (dessous)
        p += 3;
    else if (k == 1 && telougou(p) == 0x4D && consonne(p + 3) == 0x23) {   /* (« kssa » est une lettre a part) */
        k = 38;
        p += 6;
    }
    for (q = p; telougou(q) == 0x4D && consonne(q + 3); )
        q += 6;
    v = telougou(q);
    if (v < 0x3E || v > 0x4D)
        v = 0x45;
    else if (q == p)                                      /* (sinon la derniere consonne la passera) */
        p += 3;
    *s = p;
    return dessous ? 0xE300 + k : 0xE000 + k * 16 + (v & 15);
}
#endif

int utf8(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    int c = *p++, n = c < 0x80 ? 0 : (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;

    if (n)
        c &= 0x3F >> n;
    for (; n && (*p & 0xC0) == 0x80; n--)
        c = c << 6 | (*p++ & 0x3F);
#if ENCORE_MONDE
    if (n && !*p)                                         /* (une lettre coupee en deux a la fin d'un texte trop long) */
        c = 0x200B;
    if (c >> 7 == 0xC00 >> 7)
        c = syllabe(c, &p);
#endif
    *s = (const char *)p;
    return c;
}

/* Une lettre qu'on n'a pas : sans son accent, ou un point au milieu. */
static int repli(int c)
{
    static const char k[] = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL"
                            "lLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";

    return c >= 0x100 && c < 0x180 ? k[c - 0x100] : c == 0x435 ? 'e' : c >= 'a' && c <= 'z' ? c - 32 : c != 0xB7 && c != '-' ? 0xB7 : c == '-' ? 0 : '-';
}

#if ENCORE_MONDE
/* Le vietnamien pose un ton sur une lettre parfois deja accentuee : 90 dessins, qui se font avec sept lettres et cinq
 * tons (outils/viet.py). Rend le ton (0 : pas de ton), et met dans c la lettre qui le porte. */
static int ton(int *c)
{
    static const uint8_t k[45] = {
        0x05, 0x04, 0x0A, 0x09, 0x0C, 0x0B, 0x0D, 0x12, 0x11, 0x14, 0x13, 0x15, 0x1D, 0x1C, 0x1B,
        0x22, 0x21, 0x24, 0x23, 0x25, 0x2C, 0x2D, 0x35, 0x34, 0x3A, 0x39, 0x3C, 0x3B, 0x3D, 0x42,
        0x41, 0x44, 0x43, 0x45, 0x4D, 0x4C, 0x52, 0x51, 0x54, 0x53, 0x55, 0x59, 0x5D, 0x5C, 0x5B,
    };
    static const uint16_t porte[12] = { 'a', 0xE2, 0x103, 'e', 0xEA, 'i', 'o', 0xF4, 0x1A1, 'u', 0x1B0, 'y' },
                          tons[6] = { 0, 0x300, 0x301, 0x303, 0x309, 0x323 };
    int v, b;

    if (*c < 0x1EA0 || *c > 0x1EF9)
        return 0;
    v = k[(*c - 0x1EA0) >> 1];
    b = porte[v >> 3];
    *c = *c & 1 ? (v == (5 << 3 | 4) ? 0x131 : b) : b - (b < 0x100 ? 32 : 1);   /* (i et crochet : le point s'en va) */
    return tons[v & 7];
}
#else
#define ton(c) 0
#endif

static const lettre_t *lettre(const police_t *p, int c)
{
    static const lettre_t rien;
    int a = 0, b = p->n - 1;

    (void)ton(&c);
    if (c == 0xA0 || c == 0x202F)
        c = ' ';
    while (a <= b) {
        int m = (a + b) / 2, k = p->k[m].code;

        if (k == c)
            return &p->k[m];
        if (k < c)
            a = m + 1;
        else
            b = m - 1;
    }
#if ENCORE_MONDE
    if (c == 0x110)                                       /* (le D barre vietnamien est celui des Islandais) */
        return lettre(p, 0xD0);
    if (p->n) {
        const lettre_t *l = monde(c, p->haut > 13);         /* (la grande pour les titres et les listes) */

        if (l)
            return l;
    }
#endif
    return p->n && (c = repli(c)) ? lettre(p, c) : &rien;
}

int largeur(const police_t *p, const char *s, int n)
{
    const char *fin = n < 0 ? NULL : s + n;
    int w = 0;

    while (*s && (!fin || s < fin))
        w += lettre(p, utf8(&s))->av;
    return w;
}

/* Une lettre a sa place, l'encre commencant en (gx, gy). */
static inline void encre(const police_t *p, const lettre_t *g, int gx, int gy, uint16_t c, unsigned a)
{
#if ENCORE_MONDE
    const uint8_t *b = g->off == 0xFFFFu ? (const uint8_t *)(g + 1) : p->b + g->off;
#else
    const uint8_t *b = p->b + g->off;
#endif

    if (gx >= P.x1 || gx + g->w <= P.x0)
        return;
    for (int j = P.y0 > gy ? P.y0 - gy : 0; j < g->h && gy + j < P.y1; j++) {
        uint16_t *d = s_b + (gy + j - s_by) * LARG + gx;

        for (int i = P.x0 > gx ? P.x0 - gx : 0; i < g->w && gx + i < P.x1; i++) {
            static const uint8_t parts[4] = { 0, 11, 21, 32 };
            int o = j * g->w + i;
            unsigned q = parts[b[o >> 2] >> (o & 3) * 2 & 3] * a >> 5;

            if (q)
                d[i] = q >= 32 ? c : mele(d[i], c, q);
        }
    }
}

static int ecrit(const police_t *p, int x, int y, const char *s, const char *fin, uint16_t c, unsigned a)
{
#if ENCORE_MONDE
    int px = 0, pw = 0, ph = 0;                           /* la derniere lettre posee : un ton se met dessus, ou dessous */
#endif

    x += P.ox;
    y += P.oy;
    while (*s && (!fin || s < fin)) {
        int k = utf8(&s);
#if ENCORE_MONDE
        int t = ton(&k);
#endif
        const lettre_t *g = lettre(p, k);

#if ENCORE_MONDE
        if (t || k < 0x300 || k > 0x323 || g->off == 0xFFFFu) {
            px = x + g->gx;
            pw = g->w;
            ph = g->gy;
            encre(p, g, px, y + ph, c, a);
            x += g->av;
        } else {                                          /* (un accent ecrit a part, comme le font les Mac) */
            t = k;
        }
        if (t) {
            g = lettre(p, t);
            encre(p, g, px + (pw - g->w + 1) / 2, t == 0x323 ? y + 2 : y + ph - g->h, c, a);
        }
#else
        int gx = x + g->gx, gy = y + g->gy;

        x += g->av;
        encre(p, g, gx, gy, c, a);
#endif
    }
    return x - P.ox;
}

int d_texte_n(const police_t *p, int x, int y, const char *s, int n, const char *fin, uint16_t c, int pose, unsigned a)
{
    int w;

    if (!a || !d_visible(y - 30, 42))
        return 0;
    w = pose || fin ? largeur(p, s, n) + (fin ? largeur(p, fin, -1) : 0) : 0;
    x -= pose == 1 ? w / 2 : pose == 2 ? w : 0;
    x = ecrit(p, x, y, s, n < 0 ? NULL : s + n, c, a);
    if (fin)
        ecrit(p, x, y, fin, NULL, c, a);
    return w;
}

#define POINTS "\xE2\x80\xA6"

/* combien d'octets de s tiennent dans max, avec la place des trois points ; -1 : tout tient */
static int tient(const police_t *p, const char *s, int max)
{
    int w = 0, e = lettre(p, 0x2026)->av, n = 0;
    const char *q = s;

    while (*q) {
        w += lettre(p, utf8(&q))->av;
        if (w + e <= max)
            n = (int)(q - s);
        if (w > max) {
            while (n > 0 && s[n - 1] == ' ')
                n--;
            return n;
        }
    }
    return -1;
}

int d_texte(const police_t *p, int x, int y, const char *s, uint16_t c, int max, int pose, unsigned a)
{
    int n = -1;

    if (!a || !d_visible(y - 30, 42))
        return 0;
    if (max > 0)
        n = tient(p, s, max);
#ifdef RECHORD_SIM
    {                                                     /* COUPES=1 : dit les textes coupes, ou qui sortent de l'ecran */
        static int dit = -1;
        int w = largeur(p, s, -1), x0 = x - (pose == 1 ? w / 2 : pose == 2 ? w : 0);

        if (dit < 0)
            dit = getenv("COUPES") != NULL;
        if (dit && (n >= 0 || (max <= 0 && *s && x > 0 && x < LARG && (x0 < 0 || x0 + w > LARG))))
            fprintf(stderr, "COUPE %s de %d px sur %d : %s\n", n >= 0 ? "..." : "bord", w, max, s);
    }
#endif
    return d_texte_n(p, x, y, s, n, n < 0 ? NULL : POINTS, c, pose, a);
}

void d_defile(const police_t *p, int x, int y, const char *s, uint16_t c, int max, uint32_t t, int pose, unsigned a)
{
    int w, tour, d;
    plume_t q;

    if (!d_visible(y - 30, 42))
        return;
    w = largeur(p, s, -1);
    if (w <= max) {
        d_texte_n(p, pose == 1 ? x + max / 2 : x, y, s, -1, NULL, c, pose, a);
        return;
    }
    tour = w + 34;                                        /* 34 pixels par seconde, apres 1,6 s d'arret */
    d = (int)(t % (uint32_t)(tour * 1000 / 34 + 1600)) - 1600;
    d = d < 0 ? 0 : d * 34 / 1000;
    q = d_coupe(x, y - 24, max, 34);
    ecrit(p, x - d, y, s, NULL, c, a);
    ecrit(p, x - d + tour, y, s, NULL, c, a);
    d_remet(q);
    g_defile.x = (int16_t)x;
    g_defile.y = (int16_t)(y - 24);
    g_defile.w = (int16_t)max;
    g_defile.on = 1;
}

/* Coupe en lignes ; un mot trop long est coupe avec un trait d'union (coupee le dit). */
int lignes(const police_t *p, const char *s, int max, int nmax, ligne_t *l, int *coupee)
{
    int n = 0, trait = lettre(p, '-')->av;
    const char *q = s;

    if (coupee)
        *coupee = 0;
    while (*q == ' ')
        q++;
    while (*q && n < nmax) {
        const char *deb = q, *mot = NULL, *k = q;         /* mot : la fin du dernier mot qui tient */
        int w = 0, fin = 0;

        for (;;) {
            const char *av = k;
            int c = *k ? utf8(&k) : 0;

            if (!c || c == ' ' || (ENCORE_MONDE && c >= 0x2E80 && (c < 0xAC00 || c > 0xF8FF) && av > q)) {   /* (chinois, japonais : pas d'espaces) */
                mot = av;
                if (!c)
                    break;
            }
            w += lettre(p, c)->av;
            if (w > max && c != ' ')
                break;
        }
        if (!mot) {                                       /* un seul mot, trop long */
            w = 0;
            k = mot = q;
            while (*k) {
                w += lettre(p, utf8(&k))->av;
                if (w + trait > max && mot > q)
                    break;
                mot = k;
            }
            fin = '-';
            if (coupee)
                *coupee = 1;
        }
        l[n].o = (uint16_t)(deb - s);
        l[n].n = (uint8_t)(mot - deb);
        l[n].fin = (uint8_t)fin;
        q = mot;
        while (*q == ' ')
            q++;
        n++;
    }
    if (*q && n) {                                        /* il en reste : trois points a la derniere */
        ligne_t *d = &l[n - 1];
        int e = lettre(p, 0x2026)->av;

        while (d->n && largeur(p, s + d->o, d->n) + e > max) {
            do
                d->n--;
            while (d->n && ((uint8_t)s[d->o + d->n] & 0xC0) == 0x80);
        }
        while (d->n && s[d->o + d->n - 1] == ' ')
            d->n--;
        d->fin = 1;
    }
    return n;
}

void d_ligne(const police_t *p, int x, int y, const char *s, const ligne_t *l, uint16_t c, int pose, unsigned a)
{
    d_texte_n(p, x, y, s + l->o, l->n, l->fin == '-' ? "-" : l->fin ? POINTS : NULL, c, pose, a);
}

int initiale(const char *s)
{
    static const char k_sans[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUY*SAAAAAAACEEEEIIIIDNOOOOO*OUUUUY*Y";   /* U+00C0 .. U+00FF */

    while (*s) {
        int c = utf8(&s);

        if (c >= 0xC0 && c <= 0xFF)
            c = k_sans[c - 0xC0];
        if (c >= 'a' && c <= 'z')
            c -= 32;
        if (c >= 'A' && c <= 'Z')
            return c;
        if ((c >= '0' && c <= '9') || c > 0xFF)
            return '#';
    }
    return '#';
}
