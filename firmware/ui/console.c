/*
 * console.c -- Console : l'image et ses mouvements (console.h). Porte depuis la maquette
 * (maquette/peaux/console.js) : le fond aux barres qui suivent le son, l'en-tete, l'etagere, les tuiles,
 * les listes, les passages ou la pochette voyage, les bulles.
 *
 * console_tic() fait avancer tout ce qui bouge et dit quoi redessiner ; console_dessine() ne fait que
 * lire cet etat : rejouee bande par bande (drivers/display.h), elle donne toujours la meme image.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "drivers/bt_jieli.h"
#include "drivers/clock.h"
#include "drivers/display.h"
#include "player.h"
#include "services/config.h"
#include "services/power.h"
#include "services/wallclock.h"
#include "console.h"
#include "ecrans.h"
#include "langue.h"
#include "pochettes.h"
#include "reglages.h"
#include "ui.h"

static vue_t s_vues[2];
vue_t *g_vue = &s_vues[0], *g_trace = &s_vues[0];
static vue_t *s_anc = &s_vues[1];
uint8_t g_sans, g_niveaux[24];

static struct {
    uint32_t t;                   /* le dernier tour */
    int16_t k;                    /* le passage : 0 .. 1024, fini */
    int8_t sens;
    uint8_t sale, repos;          /* repos : tout est arrive, l'image est posee */
    uint8_t frais;                /* le passage n'a pas encore paru : un autre ecran prend sa place */
    char mot[96], lettre[28];
    uint8_t ton;
    uint32_t mot_de, mot_fin, vol_fin;
    uint16_t niv[24];             /* les bandes adoucies, 1/256 */
    uint8_t oreille[24];
    int16_t lueur[3];             /* la couleur du fond, 1/64 */
    int32_t etagere;              /* sa place : elle pousse les barres du fond */
    uint32_t bat, mesure, defile, minute;
    uint16_t cout;                /* ms de la derniere image de rythme */
} E;

#define VIF 32
#define UN 65536

/* ---- de l'exterieur ---- */

void console_change(void) { E.sale = 1; }
int console_bouge(void) { return E.k < 1024 || !E.repos; }
void vue_vide(vue_t *v)
{
    for (int i = 0; i < 8; i++)
        v->u.c[i].i = -1;
    v->couv_i = -1;
}

void console_init(void)
{
    memset(&E, 0, sizeof E);
    E.lueur[0] = E.lueur[1] = E.lueur[2] = 14 << 6;       /* (les barres du fond naissent de sa couleur) */
    E.k = 1024;
    E.sale = 1;
    vue_vide(g_vue);
}

void console_passe(int sens)
{
    vue_t *a = E.frais ? g_vue : s_anc;

    if (!E.frais)
        s_anc = g_vue;
    g_vue = g_trace = a;
    memset(a, 0, sizeof *a);
    vue_vide(a);
    E.frais = 1;
    E.k = 0;
    E.sens = (int8_t)sens;
    E.lettre[0] = 0;
    E.sale = 1;
}

void console_entree(void)
{
    s_anc->p = 0;
    E.k = 0;
    E.sens = E.frais = E.sale = 1;
}

void console_nouveau(void)
{
    E.k = 1024;
    E.frais = 0;
    E.sale = 1;
    E.t = time_ms();
}

void console_mot(const char *s, int tone, uint32_t ms)
{
    snprintf(E.mot, sizeof E.mot, "%s", s);
    E.ton = (uint8_t)tone;
    E.mot_de = time_ms();
    E.mot_fin = E.mot_de + ms;
    E.vol_fin = 0;
    E.sale = 1;
}

void console_volume(void)
{
    E.vol_fin = time_ms() + 1100u;
    E.sale = 1;
}

void console_lettre(const char *s)
{
    if (strcmp(s, E.lettre)) {
        snprintf(E.lettre, sizeof E.lettre, "%s", s);
        E.sale = 1;
    }
}

void fmt_temps(char *o, int cap, uint32_t s)
{
    if (s >= 3600u)
        snprintf(o, (unsigned)cap, "%u:%02u:%02u", (unsigned)(s / 3600u), (unsigned)(s / 60u % 60u), (unsigned)(s % 60u));
    else
        snprintf(o, (unsigned)cap, "%u:%02u", (unsigned)(s / 60u), (unsigned)(s % 60u));
}

/* ---- les lignes a l'avance ---- */

static void copie(char *d, int cap, const char *s)       /* (jamais au milieu d'un caractere) */
{
    int n = (int)strlen(s);

    if (n > cap - 1) {
        n = cap - 1;
        while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80)
            n--;
    }
    memcpy(d, s, (size_t)n);
    d[n] = 0;
}

static void ligne_lit(vue_t *v, int i)
{
    static row_t r;
    rc_t *c = &v->u.c[i & 7];
    char l1[LEGENDE], l2[LEGENDE];

    memset(&r, 0, sizeof r);
    r.icon = NO_ICON;
    v->p->row(i, &r);
    c->i = (int16_t)i;
    c->id = r.id;
    c->num = r.num;
    c->flags = r.flags;
    c->icon = r.icon;
    copie(c->t, sizeof c->t, r.text);
    copie(c->v, sizeof c->v, r.value);
    if (v->p->kind == PK_ETAGERE)
        v->p->couv(i, &c->c, l1, l2);
}

#define HAUT_LISTE(v) ((v)->p->kind == PK_QUESTION ? 84 : 25)
#define LIGNE 28

/* Le decalage de la liste (pixels) pour sa place pos ; y : celui de la pastille. */
static int liste_place(const vue_t *v, int *y)
{
    int vue = HAUT - HAUT_LISTE(v), p = (int)((int64_t)v->pos * LIGNE >> 16), d = p + LIGNE / 2 - vue * 45 / 100, m = v->n * LIGNE - vue;

    d = d > m ? m : d;
    d = d < 0 ? 0 : d;
    *y = p - d;
    return d;
}

static void prepare(vue_t *v)
{
    int a, b, y;

    if (!v->p || !v->p->row || !v->n)
        return;
    if (v->p->kind == PK_ETAGERE)
        a = (v->pos >> 16) - 2, b = (v->pos >> 16) + 3;
    else if (v->p->kind == PK_TUILES)
        a = b = v->cur;
    else if (v->p->kind == PK_LIST || v->p->kind == PK_QUESTION)
        a = liste_place(v, &y) / LIGNE, b = (liste_place(v, &y) + HAUT - HAUT_LISTE(v) - 1) / LIGNE;
    else
        return;
    for (int i = a < 0 ? 0 : a; i <= b && i < v->n; i++)
        if (v->u.c[i & 7].i != i)
            ligne_lit(v, i);
    if (v->p->couv && v->p->kind == PK_LIST && v->couv_i != v->cur &&
        (v->couv_i < 0 || E.t - v->choisi >= 70u || (!input_held_ms(KEY_UP) && !input_held_ms(KEY_DOWN)))) {
        v->l1[0] = v->l2[0] = 0;
        v->p->couv(v->cur, &v->couv, v->l1, v->l2);
        v->couv_i = v->cur;
        E.sale = 1;
    }
}

/* ---- la grande pochette de l'ecran, et sa place ---- */

typedef struct { couv_t c; int x, y, t, r, anneau; } place_t;

static int vedette(const vue_t *v, place_t *p)
{
    const page_t *g = v->p;

    if (!g)
        return 0;
    if (g->kind == PK_ETAGERE) {
        const rc_t *c = &v->u.c[v->cur & 7];

        if (!v->n || c->i != v->cur)
            return 0;
        *p = (place_t){ c->c, 108, 26, 104, 13, 1 };
    } else if (g == &pg_np) {
        *p = (place_t){ g_lect.couv, 12, 12, 146, 15, 0 };
        return np_loaded();
    } else if (g == &pg_paroles) {
        *p = (place_t){ g_lect.couv, 10, 6, 28, 6, 0 };
    } else if (g->kind == PK_CUSTOM && v->couv.f.size) {  /* une carte du Bilan : sa place est dans l1 (ui/lib_bilan.c) */
        const uint8_t *k = (const uint8_t *)v->l1;

        *p = (place_t){ v->couv, k[0], k[1], k[2], k[3], 0 };
    } else if (g->kind == PK_LIST && g->couv && !g->draw && v->n) {
        *p = (place_t){ v->couv, 208, 28, 104, 13, 0 };
    } else {
        return 0;
    }
    return 1;
}

/* ---- les morceaux ---- */

void c_tuile(const couv_t *p, int x, int y, int t, int r, int sur, unsigned a)
{
    if (!d_visible(y - 6, t + 12) || !d_large(x - 6, t + 12))
        return;
    if (a < 32)
        d_rond(x, y, t, t, r, HEX(0x0b0b0b), 32);
    d_image(p, x, y, t, r, a);
    d_anneau(x, y, t, t, r, 1, 0xFFFF, 5 * a >> 5);
    if (sur > 0)
        d_anneau(x - 5, y - 5, t + 10, t + 10, r + 5, 3, -1, (unsigned)sur);
}

static int niv(int i) { return E.niv[i] >> 8; }           /* 0 .. 255 */

void c_barres(int x, int y)
{
    for (int i = 0; i < 3; i++) {
        int g = 3 + niv(i * 5 + 2) * 9 / 256;

        d_rond(x + i * 4, y - g, 3, g, 1, arc(i * 32), 32);
    }
}

static void logo(int x, int y, int k)                     /* k : sur 32 */
{
    static const uint8_t h[4] = { 7, 12, 15, 9 };
    int pause = player_get_state() != PLAYER_PLAYING;

    for (int i = 0; i < 4; i++) {
        int g = k * (h[i] * 256 + (pause ? 0 : niv(i * 4 + 2) * 5 - 256)) / 32;

        g = ((g < 1024 ? 1024 : g) + 128) >> 8;
        d_rond2(x + i * 5, y + 8 - g / 2, 3, g, 3, arc(i * 20), 32);
    }
}

void c_jauge(int x, int y, int w, int h, int plein, uint16_t fond)
{
    plume_t p;

    d_rond(x, y, w, h, h / 2, fond, 32);
    p = d_coupe(x, y, plein < h ? h : plein, h);
    d_rond_arc(x, y, w, h, h / 2);
    d_remet(p);
}

void c_pastille(int x, int y, int w, int h)
{
    d_rond(x, y, w, h, 10, HEX(0x2d2d2d), 32);
    d_anneau(x, y, w, h, 10, 2, -1, 32);
}

#define VERRE 166                         /* a droite de la pochette de l'ecran de lecture */

static void fond(void)
{
    static const int8_t k_onde[12] = { 0, 25, -16, -14, 25, -2, -24, 17, 13, -26, 4, 23 };
    uint16_t c = RGB(E.lueur[0] >> 6, E.lueur[1] >> 6, E.lueur[2] >> 6);
    int d = (int)(((int64_t)E.etagere * 9 >> 16) % 27), img;

    img = d_fond_image();
    if (!img)
        d_fond(0x191919, 0x040404);
    d = d < 0 ? d + 27 : d;
    for (int i = -1; i < 13; i++) {
        int r = (i + 24) % 12, h = 58 + k_onde[r] + (g_cfg.rythme ? niv(r * 2) * 66 / 256 : 20);

        if (img) {                                        /* (sur une image : des barres de verre, a droite de la pochette) */
            h = g_cfg.rythme && g_vue->p == &pg_np ? niv(r * 2) * 120 / 256 : 0;
            if (h < 15 || i * 27 - d + 5 < VERRE)
                continue;
        }
        d_rond2(i * 27 - d + 5, 84 - h / 2, 15, h, 15, img ? 0xFFFF : c, img ? 5 : 32);
    }
}

/* ---- les genres d'ecran ---- */

static void etagere(const vue_t *v)
{
    int32_t p = g_sans ? v->cur * UN : v->pos;
    int f = p >> 16, k;
    const rc_t *c = &v->u.c[v->cur & 7];

    for (int i = f + 3; i >= f - 2; i--) {
        const rc_t *q = &v->u.c[i & 7];
        int d, ad, x, t, sur;

        if (i < 0 || i >= v->n || q->i != i || (g_sans && i == v->cur))
            continue;
        d = (i * UN - p) >> 6;                            /* sur 1024 */
        ad = d < 0 ? -d : d;
        x = ad > 1024 ? 105 + (ad - 1024) * 88 / 1024 : ad * 105 / 1024;
        x = 160 + (d < 0 ? -x : x);
        ad = ad > 1024 ? 1024 : ad;
        t = entre(104, 78, ad);
        sur = 32 - ad * 70 / 1024;
        if (x - t / 2 < LARG && x + t / 2 > 0) {
            g_esquisse = x - t / 2 > LARG - 18 || x + t / 2 < 18;
            c_tuile(&q->c, x - t / 2, 78 - t / 2, t, entre(13, 10, ad), sur, (unsigned)entre(32, 20, ad));
            g_esquisse = 0;
        }
    }
    k = (v->cur * UN - p) >> 11;
    k = 32 - (k < 0 ? -k : k) * 16 / 10;
    if (k > 0 && c->i == v->cur) {
        int bas = (32 - k) * 5 / 32;

        d_defile(&P_s17, 20, 151 + ENCORE_PUBLIC + bas, c->t, BLANC, 280, E.t - v->choisi, 1, (unsigned)k);
        d_texte(&P_f13, 160, 166 + bas, c->v, GRIS, 280, 1, (unsigned)k);
    }
}

/* Une rangee de tuiles : chacune a sa place, la choisie grandit et prend le contour. Plus large que
 * l'ecran, elle glisse. En demi-pixels. */
static void tuiles(const vue_t *v)
{
    int n = v->n, total = n * 72 + 48 + (n + 1) * 11, f, k, x, off;
    int32_t p = v->pos % (n * UN);
    const rc_t *c = &v->u.c[v->cur & 7];

    p = p < 0 ? p + n * UN : p;
    f = p >> 16;
    k = (p & 0xFFFF) >> 6;
    if (total <= 640) {
        off = -(640 - total) / 2;
    } else {
        int a = 11 + f * 83 + 60 - 320, b = 11 + (f + 1) % n * 83 + 60 - 320, m = total - 640;

        a = a < 0 ? 0 : a > m ? m : a;
        b = b < 0 ? 0 : b > m ? m : b;
        off = entre(a, b, k);
    }
    x = 11 - off;
    for (int i = 0; i < n; i++) {
        int e = (int)(i * UN - p) >> 6, s, l, t, m;

        e = e < 0 ? -e : e;
        e = e > n * 512 ? n * 1024 - e : e;
        s = e < 1024 ? 1024 - e : 0;
        l = entre(72, 120, s);
        t = entre(36, 50, s);
        m = (x + l / 2 + 1) >> 1;
        if (m > -30 && m < LARG + 30) {
            int id = v->p->tuile(i);

            d_tuile(id & 0xFF, m, 77, t, id & 0x100 ? 11 : 32);
            if (s > 20)
                d_anneau(m - t / 2 - 5, 77 - t / 2 - 5, t + 10, t + 10, 16, 3, -1, (unsigned)s >> 5);
        }
        x += l + 11;
    }
    if (c->i == v->cur) {
        d_texte(&P_s20, 160, 138, c->t, BLANC, 300, 1, 32);
        d_texte(&P_f13, 160, 157, c->v, GRIS, 296, 1, 32);
    }
}

static void vide(const vue_t *v)
{
    const char *l1 = MOT_NOTHING_YET, *l2 = "";

    if (v->p->vide)
        v->p->vide(&l1, &l2);
    d_tuile(v->tuile, 160, 68, 50, 32);
    d_texte(&P_s17, 160, 126, l1, BLANC, 300, 1, 32);
    d_texte(&P_f13, 160, 146, l2, GRIS, 304, 1, 32);
}

static void liste(const vue_t *v)
{
    int haut = HAUT_LISTE(v), y, d = liste_place(v, &y), large = v->p->couv == NULL, w = large ? 308 : 192;
    plume_t q = d_coupe(0, haut, LARG, HAUT - haut);

    if (d_visible(haut + y + 1, LIGNE - 2))
        c_pastille(6, haut + y + 1, w, LIGNE - 2);
    for (int i = d / LIGNE; i < v->n && i * LIGNE - d < HAUT - haut; i++) {
        const rc_t *c = &v->u.c[i & 7];
        int e = (int)(i * UN - v->pos) >> 11, sur = 32 - (e < 0 ? -e : e), ly = haut + i * LIGNE - d, x = 16, fin = 6 + w - 10;
        uint16_t encre;

        if (c->i != i || !d_visible(ly, LIGNE))
            continue;
        sur = sur < 0 ? 0 : sur;
        if (c->flags & R_JOUR) {
            d_texte(&P_s14, 14, ly + 19, c->t, BLANC, w - 8, 0, 32);
            continue;
        }
        encre = c->flags & R_PLAYING ? BLEU : c->flags & R_OFF ? HEX(0x6a6a6a) : mele(HEX(0xcfcfcf), BLANC, (unsigned)sur);
        if (c->flags & R_RADIO) {
            d_anneau(16, ly + 7, 14, 14, 7, 2, c->flags & R_ON ? -1 : HEX(0x6a6a6a), 32);
            if (c->flags & R_ON)
                d_rond(20, ly + 11, 6, 6, 3, BLANC, 32);
            x = 40;
        } else if (c->flags & (R_NUM | R_PLAYING) && c->num) {
            char b[8];

            snprintf(b, sizeof b, "%u", c->num);
            if (c->flags & R_PLAYING && player_get_state() == PLAYER_PLAYING)
                c_barres(17, ly + 19);
            else
                d_texte(&P_f13, 23, ly + 19, b, SOMBRE, 0, 1, 32);
            x = 36;
        } else if (c->flags & R_HEURE) {
            d_texte(&P_f12, 49, ly + 19, c->v, SOMBRE, 0, 2, 32);
            x = 56;
        } else if (c->icon != NO_ICON) {
            d_tuile(c->icon, 25, ly + 14, 20, c->flags & R_OFF ? 14 : 32);
            x = 42;
        }
        if (c->flags & R_CHEV && large) {
            d_petit(PT_CHEVRON, fin - 11, ly + 8, SOMBRE, 32);
            fin -= 15;
        }
        if (c->v[0] && !(c->flags & R_HEURE) && large) {
            int l = largeur(&P_f13, c->v, -1), m = fin - x - largeur(&P_f15, c->t, -1) - 10;

            m = m < 90 ? 90 : m;
            d_texte(&P_f13, fin, ly + 19, c->v, sur > 24 ? HEX(0xd8d8d8) : GRIS, m, 2, 32);
            fin -= (l < m ? l : m) + 8;
        }
        if (i == v->cur && sur > 28)
            d_defile(&P_f15, x, ly + 20, c->t, encre, fin - x, E.t - v->choisi, 0, 32);
        else
            d_texte(&P_f15, x, ly + 20, c->t, encre, fin - x, 0, 32);
    }
    d_remet(q);
    if (!large) {
        if (v->p->draw)                                   /* (les listes automatiques : quatre pochettes) */
            v->p->draw();
        else if (!g_sans)
            c_tuile(&v->couv, 208, 28, 104, 13, 0, 32);
        d_texte(&P_f13, 260, 149, v->l1, BLANC, 108, 1, 32);
        d_texte(&P_f12, 260, 164, v->l2, GRIS, 108, 1, 32);
    }
}

static void question(const vue_t *v)
{
    d_tuile(g_question.tuile, 34, 54, 36, 32);
    d_texte(&P_s17, 62, 51, g_question.l1, BLANC, 250, 0, 32);
    d_texte(&P_f13, 62, 69, g_question.l2, GRIS, 250, 0, 32);
    liste(v);
}

static void releve(const vue_t *v)
{
    int seul = v->u.j.sur == 1 && v->u.j.nl <= 8;

    for (int k = 0; k < v->u.j.nl; k++) {
        const ligne_j *l = &v->u.j.l[k];
        int x = k < 8 ? 10 : 166, y = 40 + (k & 7) * 16, max = seul ? 170 : 112, w = 0, fin;
        char b[8];

        if (!d_visible(y - 14, 20))
            continue;
        snprintf(b, sizeof b, "%02u:%02u", l->hm / 60u, l->hm % 60u);
        d_texte(&P_f12, x + 28, y, b, HEX(0x7d7d7d), 0, 2, 32);
        if (l->n > 1) {
            snprintf(b, sizeof b, "\xC3\x97%u", l->n);
            w = largeur(&P_f12, b, -1) + 4;
        }
        fin = d_texte(&P_f13, x + 34, y, l->t, l->joue ? BLEU : HEX(0xf0f0f0), max - w, 0, 32);
        fin = x + 38 + (largeur(&P_f13, l->t, -1) < max - w ? largeur(&P_f13, l->t, -1) : max - w);
        if (l->n > 1)
            d_texte(&P_f12, fin, y, b, HEX(0x9a9a9a), 0, 0, 32);
        if (seul)
            d_texte(&P_f12, 310, y, v->u.j.a[k], HEX(0x7d7d7d), 296 - fin - w < 130 ? 296 - fin - w : 130, 2, 32);
    }
    for (int i = 0; v->u.j.sur > 1 && i < v->u.j.sur; i++)
        d_rond(160 - v->u.j.sur * 4 + i * 8, 163, 4, 4, 2, i == v->u.j.k ? BLANC : HEX(0x4a4a4a), 32);
}

static void ecran(vue_t *v, int dx, int dy)
{
    plume_t p = d_decale(dx, dy);

    g_trace = v;
    if (v->p)
        switch (v->p->kind) {
        case PK_CUSTOM:
            v->p->draw();
            break;
        case PK_QUESTION:
            question(v);
            break;
        default:
            if (!v->n)
                vide(v);
            else
                (v->p->kind == PK_ETAGERE ? etagere : v->p->kind == PK_TUILES ? tuiles : v->p->kind == PK_RELEVE ? releve : liste)(v);
        }
    g_trace = g_vue;
    d_remet(p);
}

/* D'un ecran a l'autre, la meme pochette voyage et le reste glisse. */
static int vole(int k)
{
    place_t a, b;

    if (!s_anc->p || !vedette(s_anc, &a) || !vedette(g_vue, &b) || !a.c.f.size || a.c.f.clus != b.c.f.clus ||
        a.c.f.vol != b.c.f.vol)
        return 0;
    g_sans = 1;
    if (s_anc->p->kind == PK_ETAGERE)
        ecran(s_anc, 0, k * 160 / 1024);
    else
        ecran(s_anc, -E.sens * k * LARG / 1024, 0);
    if (g_vue->p->kind == PK_ETAGERE)
        ecran(g_vue, 0, (1024 - k) * 160 / 1024);
    else
        ecran(g_vue, E.sens * (1024 - k) * LARG / 1024, 0);
    g_sans = 0;
    c_tuile(&a.c, entre(a.x, b.x, k), entre(a.y, b.y, k), entre(a.t, b.t, k), entre(a.r, b.r, k),
            entre(a.anneau * 64, b.anneau * 64, k) - 32, 32);
    return 1;
}

/* ---- par-dessus : l'en-tete, l'heure, les bulles ---- */

static void batterie(int x, int y)
{
    const power_battery_t *b = power_battery();
    int pct = (int)(b->pct10 / 10u), w = 15 * pct / 100;

    d_rond(x, y, 19, 10, 3, BLANC, 14);
    d_rond(x + 1, y + 1, 17, 8, 2, HEX(0x1a1a1a), 32);
    d_rect(x + 20, y + 3, 1, 4, BLANC, 14);
    d_rond(x + 2, y + 2, w < 2 ? 2 : w > 15 ? 15 : w, 6, 1, b->vbus ? HEX(0x9bd05a) : pct <= 15 ? ROSE : BLANC, 30);
    if (b->vbus)
        d_petit(PT_ECLAIR, x + 4, y - 1, BLANC, 32);
}

static void en_tete(const vue_t *v)
{
    char h[12];
    int x = 286, w;

    batterie(292, 6);
    wallclock_text(h, sizeof h);
    d_texte(&P_f13, x, 16, h, GRIS, 0, 2, 32);
    x -= largeur(&P_f13, h, -1) + (h[0] ? 5 : 0);
    if (bt_state() == BT_CONNECTED)
        d_petit(PT_BLUETOOTH, x -= 13, 5, BLEU, 32), x -= 1;
    if (g_locked)
        d_petit(PT_CADENAS, x -= 13, 5, GRIS, 32), x -= 1;
    if (g_sommeil)
        d_petit(PT_LUNE, x -= 13, 5, GRIS, 32), x -= 1;
    if (!v->p || v->p == &pg_np || v->p == &pg_paroles)
        return;
    w = x - 6;
    if (v->p != &pg_home && v->p != &pg_menu) {
        int l;

        d_tuile(v->tuile, 18, 12, 20, 32);
        d_texte(&P_s14, 34, 17, v->titre, BLANC, w - 34 < 204 ? w - 34 : 204, 0, 32);
        l = v->plus[0] ? largeur(&P_s14, v->titre, -1) : 0;
        if (v->plus[0] && 42 + l + largeur(&P_f13, v->plus, -1) < w)
            d_texte(&P_f13, 42 + l, 17, v->plus, GRIS, 0, 0, 32);
        return;
    }
    if (!np_loaded()) {
        logo(10, 3, 32);
        return;
    }
    w = w - 43 < 200 ? w - 43 : 200;                      /* le logo et le titre en cours : une seule tuile */
    {
        int l = largeur(&P_s14, g_lect.titre, -1);

        d_rond(4, 2, 39 + (l < w ? l : w), 18, 9, HEX(0x2b2b2b), 32);
    }
    logo(11, 3, 24);
    d_texte(&P_s14, 34, 16, g_lect.titre, player_get_state() == PLAYER_PLAYING ? BLANC : GRIS, w, 0, 32);
}

static void bulles(void)
{
    int vol = (int32_t)(E.vol_fin - E.t) > 0 && E.vol_fin, droite = g_vue->p == &pg_np, x = droite ? 240 : 160;
    int h = droite ? 42 : 28, y = droite ? 114 : 137, my = y + h / 2;

    if (vol || E.mot[0]) {
        if (!droite)
            d_rect(0, 134, LARG, 36, HEX(0x050505), 29);
        if (vol) {
            int w = droite ? 148 : 200, bx = x - w / 2 + 33, bw = w - 71, s = volume_cran();
            char b[8];

            d_rond(x - w / 2, y, w, h, 13, HEX(0x303030), 32);
            d_petit(PT_SON, x - w / 2 + 11, my - 7, BLANC, 32);
            c_jauge(bx, my - 3, bw, 6, bw * s / VOL_MAX, HEX(0x5a5a5a));
            snprintf(b, sizeof b, "%d", s);
            d_texte(&P_f13, x + w / 2 - 10, my + 5, b, BLANC, 0, 2, 32);
        } else {
            int max = droite ? 134 : 290, l = largeur(&P_f13, E.mot, -1), q = sort1024((int)(E.t - E.mot_de) * 1024 / 180), w;

            if (droite && l > max) {                      /* trop long pour la place du temps : le bas de l'ecran */
                droite = 0;
                x = 160, h = 28, y = 137, my = 151, max = 290;
                d_rect(0, 134, LARG, 36, HEX(0x050505), 29);
            }
            w = (droite ? 148 : (l < max ? l : max) + 26) * q / 1024;   /* (a droite : toute la place du temps) */
            d_rond(x - w / 2, y, w, h, 13, E.ton ? HEX(0xffe3b0) : BLANC, 32);
            if (q > 716)
                d_texte(&P_f13, x, my + 5, E.mot, HEX(0x111111), max, 1, 32);
        }
    }
    if (E.lettre[0]) {
        const char *s = E.lettre;
        int court, w, lh;

        utf8(&s);
        court = !*s;
        w = court ? 62 : largeur(&P_s17, E.lettre, -1) + 30;
        lh = court ? 62 : 40;
        x = g_vue->p->kind == PK_LIST && g_vue->p->couv ? 102 : 160;
        x = x - w / 2 < 4 ? 4 + w / 2 : x;
        d_rond(x - w / 2, 54, w, lh, 14, 0, 27);
        d_anneau(x - w / 2, 54, w, lh, 14, 2, -1, 32);
        d_texte(court ? &P_s28 : &P_s17, x, court ? 95 : 80, E.lettre, BLANC, 0, 1, 32);
    }
}

/* ---- l'image ---- */

static void bande(const display_band_t *b)
{
    int k = sort1024(E.k);

    d_bande(b);
    fond();
    if (E.k >= 1024) {
        ecran(g_vue, 0, 0);
    } else if (!vole(k)) {
        ecran(s_anc, -E.sens * k * LARG / 1024, 0);
        ecran(g_vue, E.sens * (1024 - k) * LARG / 1024, 0);
    }
    en_tete(k < 512 && s_anc->p ? s_anc : g_vue);
    bulles();
}

void console_dessine(void)
{
    display_custom(0, 0, LARG - 1, HAUT - 1, bande, 0, 1);
}

/* ---- l'extinction : le logo, et un mot ---- */

static const char *s_adieu;

static void bande_adieu(const display_band_t *b)
{
    static const uint8_t h[4] = { 28, 48, 60, 36 };

    d_bande(b);
    d_fond(0x191919, 0x040404);
    for (int i = 0; i < 4; i++)
        d_rond(122 + i * 21, 68 - h[i] / 2, 13, h[i], 6, arc(i * 20), 32);
    d_texte(&P_s17, 160, 132, s_adieu, BLANC, 300, 1, 32);
}

int console_adieu(const char *mot)
{
    if (!P_s17.n)                                         /* (les lettres ne sont pas la : l'ancien ecran) */
        return 0;
    s_adieu = mot;
    display_clear(0);
    display_custom(0, 0, LARG - 1, HAUT - 1, bande_adieu, 0, 1);
    display_flush_rows(0, HAUT - 1);
    display_clear(0);
    return 1;
}

/* ---- le temps qui passe ---- */

/* Le ressort : part des l'image suivante, sans trainer a l'arrivee. 1 : il bouge encore. */
static int ressort(vue_t *v, int dt)
{
    int32_t but = v->cur * UN, loin;

    if (v->p->kind == PK_TUILES && v->n) {                /* (la rangee fait le tour) */
        while (but - v->pos > v->n * (UN / 2))
            v->pos += v->n * UN;
        while (v->pos - but > v->n * (UN / 2))
            v->pos -= v->n * UN;
    }
    loin = but - v->pos;
    if (!loin && !v->v)
        return 0;
    if (loin > 7 * UN)
        v->pos = but - 7 * UN;
    else if (loin < -7 * UN)
        v->pos = but + 7 * UN;
    for (; dt > 0; dt -= 4) {
        int d = dt < 4 ? dt : 4;

        v->v += (int32_t)((((int64_t)(but - v->pos)) * 420 - (int64_t)v->v * 38) * d / 1000);
        v->pos += (int32_t)((int64_t)v->v * d / 1000);
    }
    loin = but - v->pos;
    if ((loin < 0 ? -loin : loin) < UN / 200 && (v->v < 0 ? -v->v : v->v) < UN / 20) {
        v->pos = but;
        v->v = 0;
    }
    return 1;
}

static void oreille(int dt)
{
    int joue = 0;

    if (E.t - E.mesure >= 40u) {
        E.mesure = E.t;
        if (!g_cfg.rythme || player_get_state() != PLAYER_PLAYING || !rythme_mesure(E.oreille))
            memset(E.oreille, 0, sizeof E.oreille);
    }
    for (int i = 0; i < 24; i++) {
        int v = E.oreille[i] << 8, d = v - E.niv[i], a = dt * (d > 0 ? 26 : 9);

        E.niv[i] = (uint16_t)(E.niv[i] + (a >= 1000 ? d : d * a / 1000));
        joue |= E.niv[i] > 256;
    }
    (void)joue;
}

/* Une carte du Bilan : le fond s'eteint et rien n'y bat (un mur de pochettes ne se relit pas a chaque temps). */
static int carte(void) { return g_vue->p && g_vue->p->kind == PK_CUSTOM && g_vue->n; }

static int lueur(int dt)
{
    place_t p;
    uint16_t c = vedette(g_vue, &p) && p.c.f.size ? p.c.vif : np_loaded() ? g_lect.couv.vif : HEX(0x808080);
    int texte = g_vue->p && g_vue->p->kind == PK_RELEVE, but[3], bouge = 0;

    if (g_fond.f.size) {                                  /* une image : claire derriere les pochettes, sombre sous un texte */
        const page_t *q = g_vue->p;
        int k = q == &pg_fonds ? 32 : q && q->kind == PK_ETAGERE ? 28 : q == &pg_np ? 22 : carte() ? 9 : 12;

        if (g_fond.clair != k) {
            int d = dt / 12 + 1, v = g_fond.clair;

            d_fond_clair(v < 0 ? k : v < k ? (v + d > k ? k : v + d) : v - d < k ? k : v - d);
            E.sale = 1;
        }
    }
    but[0] = (c >> 11) * 255 / 31;
    but[1] = (c >> 5 & 63) * 255 / 63;
    but[2] = (c & 31) * 255 / 31;
    for (int i = 0; i < 3; i++) {
        int b = carte() ? 14 * 64 : texte ? 18 * 64 + but[i] * 64 / 20 : 25 * 64 + but[i] * 64 * 17 / 100, d = b - E.lueur[i], a = d * dt * 7 / 1000;

        if (!a && d)
            a = d > 0 ? 1 : -1;
        E.lueur[i] = (int16_t)(E.lueur[i] + a);
        bouge |= (d < 0 ? -d : d) > 48;
    }
    return bouge;
}

/* Ce que le rythme change : le fond, autour des pochettes posees (elles ne se relisent pas sur la carte a chaque temps). */
static void bat(void)
{
    struct { int16_t x0, y0, x1, y1; } o[5];              /* les pochettes, bornes comprises */
    int n = 0, y = 0;
    place_t p;

    if (g_fond.f.size) {                                  /* une image se relit : seulement ce qui bouge vraiment */
        if (g_vue->p == &pg_np)
            ui_invalidate(VERRE, 0, LARG - 1, 143);   /* (neuf bandes entieres : neuf lectures) */
        else
            ui_invalidate(0, 0, LARG - 1, 23);
        return;
    }
#define POSE(x, y, t) (o[n].x0 = (int16_t)(x), o[n].y0 = (int16_t)(y), o[n].x1 = (int16_t)((x) + (t) - 1), o[n].y1 = (int16_t)((y) + (t) - 1), n++)
    if (vedette(g_vue, &p) && p.t > 60)
        POSE(p.x, p.y, p.t);
    if (g_vue->p && g_vue->p->kind == PK_ETAGERE && n)
        for (int d = -2; d <= 2; d++)
            if (d && g_vue->cur + d >= 0 && g_vue->cur + d < g_vue->n)
                POSE(160 + (d < 0 ? -1 : 1) * (d == 1 || d == -1 ? 105 : 193) - 39, 39, 78);
    while (y < HAUT) {                                    /* de haut en bas : des rangees ou les memes pochettes passent */
        int bas = HAUT, x = 0;

        for (int i = 0; i < n; i++) {
            if (o[i].y0 > y && o[i].y0 < bas)
                bas = o[i].y0;
            if (o[i].y1 >= y && o[i].y1 + 1 < bas)
                bas = o[i].y1 + 1;
        }
        while (x < LARG) {
            int fin = LARG, apres = LARG;

            for (int i = 0; i < n; i++)
                if (o[i].y0 <= y && o[i].y1 >= y && o[i].x1 >= x && o[i].x0 < fin)
                    fin = o[i].x0, apres = o[i].x1 + 1;
            if (fin > x)
                ui_invalidate(x, y, fin - 1, bas - 1);
            x = apres;
        }
        y = bas;
    }
}

void console_tic(uint32_t now)
{
    int dt = (int)(now - E.t), vit, bouge;
    uint32_t cout = display_stats()->last_us / 1000u;

    if (dt <= 0)
        return;
    if (E.frais)                                          /* (l'ecran vient de se remplir : le passage part d'ici) */
        E.frais = 0, dt = 1;
    E.t = now;
    dt = dt > 60 ? 60 : dt;
    bouge = E.k < 1024;
    if (bouge) {
        E.k = (int16_t)(E.k + dt * 1024 / 340);
        if (E.k >= 1024)
            E.k = 1024, s_anc->p = NULL;
    }
    if (g_vue->p && g_vue->p->kind != PK_CUSTOM) {
        bouge |= ressort(g_vue, dt);
        if (g_vue->p->kind == PK_ETAGERE)
            E.etagere = g_vue->pos;
        prepare(g_vue);
    } else if (carte() && g_vue->v < 1700) {              /* (elle se pose : ui/comptes.h FIN_ANIM) */
        g_vue->v += dt;
        bouge = 1;
    }
    oreille(dt);
    vit = lueur(dt);
    if (E.mot[0]) {
        bouge |= now - E.mot_de < 200u;
        if ((int32_t)(now - E.mot_fin) >= 0)
            E.mot[0] = 0, bouge = 1;
    }
    if (E.vol_fin && (int32_t)(now - E.vol_fin) >= 0)
        E.vol_fin = 0, bouge = 1;
    {
        uint32_t s = 0;

        (void)wallclock_now(&s);                          /* la minute, la batterie, les liens */
        s = s / 60u * 1000u + power_battery()->pct10 / 10u + (power_battery()->vbus ? 200u : 0u) +
            (bt_state() == BT_CONNECTED ? 400u : 0u) + (g_locked ? 800u : 0u);
        if (s != E.minute)
            E.minute = s, bouge = 1;
    }
    E.repos = !bouge;
    if (bouge || E.sale) {
        E.sale = 0;
        g_defile.on = 0;
        E.bat = now;
        ui_invalidate_all();
        return;
    }
    if (!carte() && (vit || (g_cfg.rythme && player_get_state() == PLAYER_PLAYING))) {
        uint32_t pas = cout * 3u < 50u ? 50u : cout * 3u > 200u ? 200u : cout * 3u;

        if (now - E.bat >= pas) {
            E.bat = now;
            bat();
        }
    }
    if (g_defile.on && now - E.defile >= 33u) {
        E.defile = now;
        ui_invalidate(g_defile.x, g_defile.y, g_defile.x + g_defile.w - 1, g_defile.y + 33);
    }
}

void nav_toast(int icon, int tone, const char *fmt, ...)
{
    char b[96];                                           /* (une lettre coreenne prend trois octets) */
    va_list ap;

    (void)icon;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    console_mot(b, tone, tone ? 2200u : 1500u);
}
