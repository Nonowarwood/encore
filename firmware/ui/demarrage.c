/*
 * demarrage.c -- Console : l'ecran de demarrage, dans l'overlay viz (startup/ap_ovl.c ap_demarre : charge au
 * demarrage, jamais apres). Quatre points tout de suite, qui bondissent en barres : le logo, le nom ENcore
 * lettre par lettre (« core » garde ses couleurs), puis il file se ranger en haut a gauche et le premier ecran glisse a sa place.
 * GILB/SPLASH.RGB, s'il y est, prend toute la place et ne bouge pas. Une touche passe ; demarrage=off l'enleve.
 *
 * Le logo est un autocollant : un contour en degrade autour de quatre barres blanches, une tranche violette
 * dessous (public/favicon.svg du site). Il est calcule point par point : la distance au trait de chaque barre,
 * au carre (pas de racine), en 1/16 de pixel.
 */
#include <string.h>

#include "drivers/clock.h"
#include "drivers/display.h"
#include "drivers/panel_io.h"
#include "services/config.h"
#include "services/fs.h"
#include "services/input.h"
#include "services/log.h"
#include "services/watchdog.h"
#include "ui/console.h"
#include "ui/dessin.h"
#include "ui/np_extra.h"

#define NOM      "ENcore"
#define N_NOM    6
#define T_BARRE  50              /* la premiere barre part, puis les autres, une par une */
#define P_BARRE  70
#define D_BARRE  340
#define T_NOM    330             /* pareil pour les lettres */
#define P_NOM    55
#define D_NOM    200
#define T_VOL    1120            /* le logo part, le nom s'efface */
#define T_FIN    1420

static fs_file_t *s_image;

/* p sur 1024 : arrive, depasse un peu, revient. */
static int bond(int p)
{
    int u = p - 1024, u2, u3;

    if (p <= 0)
        return 0;
    if (p >= 1024)
        return 1024;
    u2 = u * u >> 10;
    u3 = u2 * u / 1024;
    return 1024 + (2766 * u3 + 1742 * u2) / 1024;
}

/* L'opacite (0 .. 32) d'un point a d2 (distance au carre) d'un trait de rayon r. */
static inline unsigned couvre(int d2, int r)
{
    int e = r * r - d2;

    return e >= 16 * r ? 32u : e <= -16 * r ? 0u : (unsigned)(16 + e / r);
}

static void image_bande(const display_band_t *b)
{
    for (int y = b->ya; y <= b->yb; y++) {
        uint16_t *l = b->band + (y - b->band_y) * DISPLAY_W;

        if (fs_seek(s_image, (long)y * DISPLAY_W * 2) < 0 || fs_read(s_image, l, DISPLAY_W * 2u) != (long)(DISPLAY_W * 2u))
            memset(l, 0, DISPLAY_W * 2u);
    }
}

static void le_logo(const display_band_t *b, int t)
{
    static const uint8_t k_long[4] = { 116, 255, 255, 206 };       /* demi-longueurs, 1/16 px (celles du milieu : plus bas) */
    static const uint8_t k_petit[4] = { 32, 72, 96, 48 };          /* rangees en haut a gauche : console.c logo() */
    int q = t <= T_VOL ? 0 : t >= T_FIN ? 1024 : (t - T_VOL) * 1024 / (T_FIN - T_VOL);
    int r, bord, tr, cy, den, x0, x1, bx[4], bl[4];
    uint16_t deg[65], plein[4];

    q = q < 512 ? q * q / 512 : 1024 - (1024 - q) * (1024 - q) / 512;     /* part et se pose en douceur */
    r = entre(108, 24, q);                                 /* le trait blanc */
    bord = entre(134, 0, q);                               /* son contour */
    tr = entre(98, 0, q);                                  /* la tranche */
    cy = entre(62 * 16, 11 * 16 - 8, q);
    den = entre(100, 26, q);
    for (int i = 0; i < 4; i++) {
        int l = i == 1 ? 307 : i == 2 ? 452 : k_long[i];

        bx[i] = entre(160 * 16 + (i * 14 - 21) * 22 + (i * 14 - 21) * 2 / 5, (10 + i * 5) * 16 + 16, q);
        bl[i] = entre(l * bond((t - T_BARRE - i * P_BARRE) * 1024 / D_BARRE) / 1024, k_petit[i], q);
        plein[i] = mele(HEX(0xffffff), arc(i * 20), (unsigned)(q / 32));
    }
    for (int i = 0; i <= 64; i++)
        deg[i] = arc(i);
    x0 = (bx[0] - r - bord) / 16 - 1;
    x1 = (bx[3] + r + bord) / 16 + 1;
    x0 = x0 < b->x0 ? b->x0 : x0;
    x1 = x1 > b->x1 ? b->x1 : x1;
    for (int y = b->ya; y <= b->yb; y++) {
        uint16_t *l = b->band + (y - b->band_y) * DISPLAY_W;
        int dy[4], dt[4], py = y * 16 - cy, loin = 1;

        for (int i = 0; i < 4; i++) {
            int a = (py < 0 ? -py : py) - bl[i], c = py - tr;

            c = (c < 0 ? -c : c) - bl[i];
            a = a < 0 ? 0 : a;
            c = c < 0 ? 0 : c;
            loin &= a > r + bord + 16 && c > r + bord + 16;
            dy[i] = a * a;
            dt[i] = c * c;
        }
        if (loin)
            continue;
        for (int x = x0; x <= x1; x++) {
            int d = 1 << 28, dd = 1 << 28, qui = 0, k;
            unsigned a, in;

            for (int i = 0; i < 4; i++) {
                int dx = x * 16 - bx[i];

                dx *= dx;
                if (dx + dy[i] < d)
                    d = dx + dy[i], qui = i;
                if (dx + dt[i] < dd)
                    dd = dx + dt[i];
            }
            in = couvre(d, r);
            if (bord && in < 32u) {
                a = couvre(d, r + bord);
                if (a < 32u && tr) {
                    unsigned s = couvre(dd, r + bord);

                    if (s)
                        l[x] = mele(l[x], HEX(0x5a35c8), s);
                }
                if (a) {
                    k = 32 + ((x - 160) * 22 + (y - 62) * 64) / den;
                    if (q)
                        k = 32 + (((x * 16 - (bx[1] + bx[2]) / 2) * 22 + py * 64) / 16) / den;
                    l[x] = mele(l[x], deg[k < 0 ? 0 : k > 64 ? 64 : k], a);
                }
            }
            if (in)
                l[x] = mele(l[x], plein[qui], in);
        }
    }
}

static void bande(const display_band_t *b)
{
    int t = (int)b->arg, x = 160 - (largeur(&P_s28, NOM, -1) + N_NOM - 1) / 2;

    d_bande(b);
    d_fond(0x191919, 0x040404);
    for (int i = 0; i < N_NOM; i++) {                      /* (sous le logo, qui part au-dessus) */
        int p = (t - T_NOM - i * P_NOM) * 1024 / D_NOM, a = p >= 512 ? 32 : p / 16;
        int c = i < 2 ? (t - T_NOM - i * P_NOM - 160) / 8 : 0;

        if (t > T_VOL)
            a = a * (120 - (t - T_VOL)) / 120;
        if (a > 0)
            d_texte_n(&P_s28, x, 146 + 12 - 12 * bond(p) / 1024, &NOM[i], 1, 0,
                      mele(arc(i < 2 ? i * 64 : (i - 2) * 64 / 3), BLANC, (unsigned)(c < 0 ? 0 : c > 32 ? 32 : c)), 0, (unsigned)a);
        x += largeur(&P_s28, &NOM[i], 1) + 1;
    }
    le_logo(b, t);
}

static void montre(int t, int y0, int y1)
{
    display_clear(0x0000);
    display_custom(0, 0, DISPLAY_W - 1, DISPLAY_H - 1, s_image ? image_bande : bande, (uint32_t)t, 1);
    display_flush_rows(y0, y1);
    display_clear(0x0000);             /* (l'ecran garde l'image ; rien ne rappellera cet overlay) */
}

/* Une touche, sauf la rouge (elle est encore tenue : c'est elle qui allume). */
static int appuie(void) { return input_map_adc(keys_adc()) != KEY_NONE; }

/* La ligne que la dalle balaie, lue 16 fois toutes les 2 ms : elle doit avancer de 41 a chaque fois, en tournant sur 344.
 * Sinon on ne s'en sert pas : les images partent des qu'elles sont pretes. */
static void balayage(void)
{
    int l = 0, avant = 0, premiere = 0, faux = 0;

    for (int i = 0; i < 16; i++, avant = l) {
        uint32_t t = panel_io_now_us();

        l = panel_io_line();
        if (!i)
            premiere = l;
        else if (l < 0 || avant < 0 || (l - avant + PANEL_LINES - 30) % PANEL_LINES > 22)
            faux++;
        while (panel_io_now_us() - t < 2000u)
            ;
    }
    panel_io_line_use(faux < 3);
    log_printf("display: scan line %d..%d, %d wrong of 15", premiere, l, faux);
}

/* etape 0 : des que les lettres et la memoire sont la. 1 : tout est pret, le premier ecran attend. 2 : la dalle, plus tard. */
void npx_demarre(int etape)
{
    uint32_t t0;
    int t = 0, touche = 0;

    if (etape == 2) {
        balayage();
        return;
    }
    s_image = fs_open_read(SPLASH_PATH);
    if (s_image && fs_file_size(s_image) != (long)SPLASH_BYTES) {
        fs_close(s_image);
        s_image = 0;
    }
    if (!etape) {
        montre(0, 0, DISPLAY_H - 1);
    } else if (!s_image && g_cfg.demarrage) {
        t0 = time_ms();
        while (t < T_FIN && !touche) {
            int t_nom = T_NOM + (N_NOM - 1) * P_NOM + D_NOM + 260;

            t = (int)(time_ms() - t0);
            t = t > T_FIN ? T_FIN : t;
            if (t > T_VOL)
                montre(t, 0, 160);
            else if (t < t_nom)
                montre(t, t < T_BARRE + 3 * P_BARRE + D_BARRE + 60 ? 10 : 118, t < T_NOM ? 124 : 160);
            else
                cpu_wait_tick();
            watchdog_feed();
            touche = appuie();
        }
        if (touche) {                                      /* (elle ne fait que passer : l'ecran d'apres ne la voit pas) */
            input_event_t ev;

            for (t0 = time_ms(); time_ms() - t0 < 900u && appuie(); watchdog_feed())
                cpu_wait_tick();
            for (t0 = time_ms(); time_ms() - t0 < 60u;)
                cpu_wait_tick();
            while (input_next(&ev) == 1)
                ;
        }
        console_entree();
    }
    if (s_image)
        fs_close(s_image);
    s_image = 0;
}
