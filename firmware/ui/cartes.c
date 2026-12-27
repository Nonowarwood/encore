/*
 * cartes.c -- Console : les six cartes du Bilan (comptes.h) et leur ecran. Le module ov_bil.
 *
 * Une periode, un artiste, cinq titres, trois albums, un rappel, une heure. Une carte n'est la que si elle se joue. Les
 * chiffres sont dans g_trace->u, calcules par comptes.c ; les mots sont choisis ici, dans la langue du moment.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "services/config.h"
#include "services/lib_int.h"
#include "services/wallclock.h"
#include "comptes.h"
#include "console.h"
#include "ecrans.h"
#include "lib_ui.h"

#define T (g_trace->v)                            /* ms depuis que la carte est la */
#define CLAIR HEX(0xd8d8d8)
/* Le gris d'une plaque : plus clair sur une image, sinon sa longueur s'y perd. */
#define PLAQUE (g_fond.f.size ? HEX(0x404040) : HEX(0x2d2d2d))

/* ---- les mots ---- */

static void jour_dit(uint32_t jour, const char *forme, char *o, int cap)
{
    uint16_t v[6];

    wallclock_split(jour * 86400u, v);
    date_dite(o, cap, forme, (int)(jour % 7u), v[2], v[1] - 1, v[0]);
}

/* "decembre", "depuis janvier 2027" (PER_N : sans "depuis") */
static void quand(int per, uint32_t jour, char *o, int cap)
{
    char b[40], f[24];

    *o = 0;
    if (!jour)
        return;
    snprintf(f, sizeof f, "%s", per >= PER_TOUT ? MOT_MONTH_AND_YEAR : per == PER_ANNEE ? "$a" : "$m");
    for (char *m = f; *m && per == PER_TOUT; m++)
        if (m[0] == '$' && m[1] == 'm')
            m[1] = 'c';                           /* (l'en-tete est etroit : le mois en court) */
    jour_dit(jour, f, b, sizeof b);
    snprintf(o, (unsigned)cap, per == PER_TOUT ? MOT_SINCE : "%s", b);
}

static void legende(int liste, int val, char *o, int cap)
{
    uint32_t s;

    if (liste == L_PLUS && val)
        nombre_dit(o, cap, (unsigned)val, MOT_N_PLAY, MOT_N_PLAYS);
    else if (liste == L_RECENTS && val)            /* (une date FAT) */
        date_dite(o, cap, MOT_ADDED_ON, 0, val & 31, ((val >> 5 & 15) + 11) % 12, 1980 + (val >> 9));
    else if (liste == L_PERDUS && !wallclock_now(&s))
        snprintf(o, (unsigned)cap, MOT_MONTHS_AGO, (unsigned)(s / 86400u - (uint32_t)val) / 30u);
}

static void ecoutes(char *o, int cap, unsigned n, unsigned titres)       /* "46 ecoutes, 15 titres" */
{
    int k;

    nombre_dit(o, cap, n, MOT_N_PLAY, MOT_N_PLAYS);
    k = (int)strlen(o);
    if (titres && k + 8 < cap) {
        o[k++] = ',', o[k++] = ' ';
        nombre_dit(o + k, cap - k, titres, MOT_N_SONG, MOT_N_SONGS);
    }
}

/* ---- le mouvement ---- */

static int va(int de, int duree)
{
    int k = (T - de) * 1024 / duree;

    return k <= 0 ? 0 : k >= 1024 ? 1024 : sort1024(k);
}
static unsigned op(int de, int duree) { return (unsigned)(va(de, duree) >> 5); }

/* ---- les morceaux ---- */

/* Un nom en tres grand : en capitales s'il s'ecrit avec les grandes lettres et s'il tient, sinon comme il s'ecrit. */
static int gros(int x, int y, const char *s, int max, unsigned a, int ou_rien)      /* 0 : il n'y tient pas en grand */
{
    char b[44];
    int i, n = 0;

    for (i = 0; s[i] && n < 40; i++) {
        char k = s[i] >= 'a' && s[i] <= 'z' ? (char)(s[i] - 32) : s[i];

        if (k == '\xC3' && ((s[i + 1] | 0x20) == '\xA9' || (s[i + 1] | 0x20) == '\xBB'))       /* E aigu, U circonflexe : fevrier, aout, decembre */
            b[n++] = k, k = (char)(s[++i] & ~0x20);
        else if (!((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9') || k == ' ' || k == '#' || k == ':' || k == '?' || k == '.' || k == '-'))
            break;
        b[n++] = k;
    }
    b[n] = 0;
    if (!s[i] && largeur(&P_s28, b, -1) <= max)
        d_texte(&P_s28, x, y, b, BLANC, 0, 0, a);
    else if (ou_rien)
        return 0;
    else
        d_texte(largeur(&P_s20, s, -1) <= max ? &P_s20 : &P_s17, x, y - 2, s, BLANC, max, 0, a);
    return 1;
}

/* Une barre debout, du bas vers le haut, dans les couleurs du logo. */
static void barre_arc(int x, int y, int w, int h, int r)
{
    for (int j = 0; j < h; j += 4) {
        plume_t p = d_coupe(x, y + j, w, 4);

        d_rond(x, y, w, h, r, arc(64 - j * 64 / h), 32);
        d_remet(p);
    }
}

static void nombre(int x, int y, unsigned n, uint16_t c, unsigned a)
{
    char b[8];

    snprintf(b, sizeof b, "%u", n);
    d_texte(&P_f13, x, y, b, c, 0, 2, a);
}

/* ---- 1. la periode : une pochette par jour ---- */

static void case_vide(const b_carte_t *p, int i, char *o, int cap)       /* le numero du jour, l'initiale du mois */
{
    int k = 0;

    if (p->genre == G_JOURS) {
        jour_dit(p->jour + (uint32_t)i, "$d", o, cap);
        return;
    }
    jour_dit(p->jour + (uint32_t)(p->genre == G_ANNEE ? i * 61 / 2 + 5 : i * 61 / 2), "$m", o, cap);
    while (o[k] >= '0' && o[k] <= '9')
        k++;
    o[k ? k : 1] = 0;
    if (*o >= 'a')
        *o = (char)(*o - 32);
}

static void carte_mois(const b_carte_t *p)
{
    /* au plus, colonnes, cote, pas, rangs : tout tient sous le titre, quel que soit le nombre de jours */
    static const uint8_t k_mur[9][5] = { { 3, 3, 88, 100, 0 }, { 4, 4, 67, 73, 0 }, { 5, 5, 52, 59, 0 }, { 6, 6, 43, 49, 0 }, { 14, 7, 38, 41, 44 },
                                        { 18, 9, 28, 32, 32 }, { 30, 10, 28, 29, 29 }, { 255, 11, 26, 27, 27 }, { 12, 6, 40, 48, 45 } };
    const uint8_t *k = k_mur[0];
    int n = p->nmur, t, x0, y0, h, l;
    char b[48], c[48];

    while (k[0] < n)
        k += 5;
    if (p->genre == G_ANNEE)
        k = k_mur[8];
    t = k[2];
    h = (n + k[1] - 1) / k[1] * k[4] - k[4] + t;
    x0 = (LARG - (k[1] - 1) * k[3] - t) / 2;
    y0 = h > 80 ? 163 - h : 119 - h / 2;

    snprintf(b, sizeof b, p->minutes < 90u ? MOT_MINUTES_OF_MUSIC : MOT_HOURS_OF_MUSIC, (unsigned)(p->minutes < 90u ? p->minutes : (p->minutes + 30u) / 60u));
    d_texte(&P_f15, LARG - x0, 44, b, BLANC, 0, 2, op(160, 260));
    h = largeur(&P_f15, b, -1);
    if (p->per == PER_TOUT)
        snprintf(b, sizeof b, "%s", MOT_ALL_TIME);
    else
        quand(p->per, p->jour, b, sizeof b);
    for (int i = 0; i < 3; i++) {                 /* le mois en grand d'abord, quitte a taire le nombre de titres */
        ecoutes(c, sizeof c, p->n, i == 1 ? 0 : p->nt);
        l = largeur(&P_f13, c, -1);
        if (gros(x0, 57, b, LARG - 2 * x0 - (l > h ? l : h) - 8, op(60, 260), i < 2))
            break;
    }
    d_texte(&P_f13, LARG - x0, 60, c, GRIS, 0, 2, op(160, 260));
    for (int i = 0; i < n; i++) {
        int x = x0 + i % k[1] * k[3], y = y0 + i / k[1] * k[4];
        unsigned a = op(180 + i * 480 / n, 220);

        if (!a)
            continue;
        if (p->u.mur[i].f.size || p->u.mur[i].vif) {      /* (un album sans pochette a son disque) */
            d_image(&p->u.mur[i], x, y, t, t / 5, a);
            d_anneau(x, y, t, t, t / 5, 1, 0xFFFF, 4 * a >> 5);
            continue;
        }
        d_rond(x, y, t, t, t / 5, HEX(0x222222), a);
        case_vide(p, i, b, sizeof b);
        d_texte(&P_f12, x + t / 2, y + t / 2 + 4, b, HEX(0x5c5c5c), 0, 1, a);
    }
}

/* ---- 2. l'artiste ---- */

static void carte_artiste(const b_carte_t *p)
{
    const b_ligne_t *l = p->u.l;
    char b[48];

    if (!g_sans)
        c_tuile(&l->c, 202, 43, 104, 13, 0, 32);
    d_texte(&P_f13, 16, 46, MOT_HEADLINER, GRIS, 0, 0, op(120, 240));
    gros(16, 75, l->t, 176, op(160, 260), 0);
    ecoutes(b, sizeof b, l->n, l->plus);
    d_texte(&P_f13, 16, 93, b, CLAIR, 180, 0, op(200, 260));
    for (int i = 1; i < p->nl; i++) {
        int y = 72 + i * 32;
        unsigned a = op(260 + i * 80, 260);

        d_image(&l[i].c, 16, y, 28, 6, a);
        snprintf(b, sizeof b, "%u", l[i].n);
        d_texte(&P_f15, 52, y + 19, l[i].t, BLANC, 124 - largeur(&P_f13, b, -1), 0, a);
        nombre(184, y + 19, l[i].n, GRIS, a);
    }
}

/* ---- 3. les cinq titres : la liste est le graphique ---- */

static void carte_titres(const b_carte_t *p)
{
    const b_ligne_t *l = p->u.l;

    for (int i = 0; i < p->nl; i++) {
        int y = 27 + i * 28, plein = 34 + 268 * l[i].n / l->n, w = 26 + (plein - 26) * va(140 + i * 60, 520) / 1024, x;
        unsigned a = op(80 + i * 60, 220);

        if (i && w > 262)
            w = 262;                              /* (sinon son bord traverse le nombre) */
        d_rond(9, y, w, 26, 8, i ? PLAQUE : HEX(0x323232), a);
        if (!i)
            d_anneau(9, y, w, 26, 8, 2, -1, a);
        if (i || !g_sans)
            d_image(&l[i].c, 12, y + 3, 20, 5, a);
        x = 47 + largeur(&P_f15, l[i].t, -1);
        d_texte(&P_f15, 40, y + 18, l[i].t, BLANC, 222, 0, a);
        if (x < 237)
            d_texte(&P_f12, x, y + 18, l[i].s, HEX(0x9a9a9a), 268 - x, 0, a);
        nombre(303, y + 18, l[i].n, i ? GRIS : BLANC, a);
    }
}

/* ---- 4. les albums, sur un podium fait des barres ---- */

static void carte_albums(const b_carte_t *p)
{
    static const uint8_t kx[3] = { 110, 9, 211 }, kh[3] = { 58, 45, 35 };
    char b[24];

    for (int i = p->nl - 1; i >= 0; i--) {
        const b_ligne_t *l = &p->u.l[i];
        int h = 6 + (kh[i] - 6) * va(30 + i * 120, 420) / 1024, x = kx[i], y = HAUT - h;
        unsigned a = op(180 + i * 120, 240);

        d_rond(x, y, 98, h + 14, 11, i ? PLAQUE : HEX(0x3a3a3a), 32);
        if (!i)
            d_anneau(x, y, 98, h + 14, 11, 2, -1, 32);
        if (i || !g_sans)
            c_tuile(&l->c, x + 10, i ? y - 81 : 31, 78, 10, 0, 32);      /* (la premiere arrive en volant : sa barre la rejoint) */
        d_texte(&P_f13, x + 49, y + 17, l->t, BLANC, 92, 1, a);
        ecoutes(b, sizeof b, l->n, 0);
        d_texte(&P_f12, x + 49, y + 31, b, i ? GRIS : CLAIR, 92, 1, a);
    }
}

/* ---- 5. le rappel : le titre qu'on a remis, un « encore » par fois ---- */

static void carte_rappel(const b_carte_t *p)
{
    const b_ligne_t *l = p->u.l;
    int n = l->n > 32 ? 32 : l->n, cols = n <= 3 ? 1 : n <= 8 ? 2 : n <= 15 ? 3 : 4, rangs = (n + cols - 1) / cols;
    const police_t *q = cols == 1 ? &P_s28 : cols == 2 ? &P_s20 : cols == 3 ? &P_s14 : &P_f12;
    int pas = cols > 1 ? (168 - largeur(q, "encore", -1)) / (cols - 1) : 0, haut = rangs > 1 ? 92 / (rangs - 1) : 0, w;
    char b[64], c[64];

    haut = haut > 26 ? 26 : haut;
    if (!g_sans)
        c_tuile(&l->c, 16, 32, 104, 13, 0, 32);
    for (int i = 0; i < n; i++) {
        int x = i % cols * pas, y = 90 - (rangs - 1) * haut / 2 + i / cols * haut;
        unsigned a = op(260 + i * (n > 16 ? 34 : 70), 160);

        d_texte(q, 138 + x, y, "encore", mele(HEX(0x2a2a2a), arc((x * 34 + (y - 32) * 30) / 89), a), 0, 0, 32);
    }
    snprintf(b, sizeof b, MOT_TIMES_THAT_DAY, (unsigned)l->n);
    jour_dit(l->plus, b, c, sizeof c);
    w = largeur(&P_f13, c, -1);
    d_texte(&P_f13, 304, 156, c, CLAIR, 0, 2, op(220, 240));
    d_texte(&P_s17, 16, 156, l->t, BLANC, 276 - w, 0, op(160, 240));
}

/* ---- 6. l'heure ---- */

static int heure(int h, char *o, int cap)         /* "23" ; rend ce qui la suit : 0 l'unite de la langue, 1 AM, 2 PM */
{
    int douze = g_cfg.clock == CFG_CLOCK_12;

    snprintf(o, (unsigned)cap, "%d", !douze ? h : h % 12 ? h % 12 : 12);
    return !douze ? 0 : h < 12 ? 1 : 2;
}

static void carte_heures(const b_carte_t *p)
{
    const char *const suite[3] = { MOT_HOUR_SIGN, "AM", "PM" };
    const couv_t *c = p->u.heures.c;
    const uint16_t *k = p->u.heures.h;
    char b[24];
    int s = heure(p->hp, b, sizeof b), l = largeur(&P_s28, b, -1), colle = *suite[s] == ':';

    d_texte(&P_s28, 16, 57, b, BLANC, 0, 0, op(100, 240));
    d_texte(colle ? &P_s28 : &P_s20, 16 + l + (colle ? 0 : 6), 57, suite[s], BLANC, 0, 0, op(100, 240));
    d_texte(&P_f13, 16, 75, MOT_YOUR_PEAK_HOUR, GRIS, 0, 0, op(160, 240));
    for (int i = 0; i < 3; i++)
        if (c[i].f.size && (i || !g_sans))
            c_tuile(&c[i], 176 + i * 44, 32, 40, 8, 0, i ? op(160 + i * 60, 240) : 32);
    for (int i = 0; i < 24; i++) {
        int h = 5 + 63 * k[i] / (k[p->hp] ? k[p->hp] : 1) * va(140 + i * 14, 480) / 1024, x = 17 + i * 12;

        if (i == p->hp)
            barre_arc(x, 153 - h, 9, h, 4);
        else
            d_rond(x, 153 - h, 9, h, 4, g_fond.f.size ? HEX(0x6e6e6e) : HEX(0x4a4a4a), 32);
        if (i % 6 == 0) {
            s = heure(i, b, sizeof b);
            snprintf(b + strlen(b), sizeof b - strlen(b), *suite[s] >= 'A' && *suite[s] <= 'z' ? " %s" : "%s", suite[s]);
            d_texte(&P_f12, x, 166, b, SOMBRE, 0, 0, 32);
        }
    }
}

/* ---- la carte, et ou l'on en est dans l'en-tete ---- */

static void points(void)
{
    plume_t p = d_decale(0, 0);
    int n = g_trace->n, x = 54 + largeur(&P_s14, g_trace->titre, -1) + largeur(&P_f13, g_trace->plus, -1);

    if (p.ox > -160 && p.ox < 160) {              /* (l'en-tete ne glisse pas avec la carte : il change au milieu) */
        d_decale(-p.ox, -p.oy);
        for (int i = 0; i < n && n > 1; i++) {
            int h = i == g_trace->cur ? 12 : 5;

            d_rond2(x + i * 6, 12 - h / 2, 3, h, 3, i == g_trace->cur ? arc(i * 64 / (n - 1)) : HEX(0x5a5a5a), 32);
        }
    }
    d_remet(p);
}

static void carte(void)
{
    static void (*const k[C_N])(const b_carte_t *) = { carte_mois, carte_artiste, carte_titres, carte_albums, carte_rappel, carte_heures };

    k[(unsigned)g_trace->arg % C_N]((const b_carte_t *)(const void *)&g_trace->u);
    points();
}

/* ---- l'ecran (ses pages sont dans ui/lib_bilan.c) ---- */

_Static_assert(sizeof(b_carte_t) <= sizeof ((vue_t *)0)->u, "une carte tient dans un ecran");
#define CARTE ((b_carte_t *)(void *)&g_vue->u)

static int lit(uint32_t ou, void *p, uint32_t n)
{
    fs_file_t *f = fs_open_read(RECAP_FICHIER);
    int r = f && fs_seek(f, (long)ou) >= 0 && fs_read(f, p, n) == (long)n;

    if (f)
        fs_close(f);
    return r;
}

/* La carte du curseur, dans l'ecran ouvert. */
static void montre(int astuce)
{
    /* sa pochette principale voyage vers la carte d'apres, ou vers l'ecran de lecture (ui/console.c vedette) : x, y, cote, arrondi */
    static const uint8_t k_place[C_N][4] = { { 0 }, { 202, 43, 104, 13 }, { 12, 30, 20, 5 }, { 120, 31, 78, 10 }, { 16, 32, 104, 13 }, { 176, 32, 40, 8 } };
    int n = 0, type = -1, i = nav_cursor();

    for (int k = 0; k < C_N; k++)
        n += g_cal.cartes >> k & 1;
    i = i < n ? i : n - 1;
    for (int k = 0, j = 0; k < C_N; k++)
        if (g_cal.cartes >> k & 1 && j++ == i)
            type = k;
    g_vue->n = 0;
    g_vue->couv.f.size = 0;
    if (type < 0)
        return;
    if (!lit(BLOC_DE(type), CARTE, sizeof *CARTE)) {
        g_cal.bon &= (uint8_t)~1u;                /* (efface par un ordinateur : on recomptera en revenant) */
        return;
    }
    nav_set_cursor(i);
    g_vue->n = (int16_t)n;
    g_vue->arg = (int16_t)type;
    g_vue->v = 0;
    if (type != C_MOIS)
        g_vue->couv = type == C_HEURES ? CARTE->u.heures.c[0] : CARTE->u.l[0].c;
    g_vue->couv_i = (int16_t)i;
    memcpy(g_vue->l1, k_place[type], 4);
    quand(CARTE->per, CARTE->jour, g_vue->plus, sizeof g_vue->plus);
    if (astuce && (g_cfg.astuces & 12u) < 8u) {   /* (deux fois seulement) */
        g_cfg.astuces += 4u;
        config_save_later();
        console_mot(MOT_PLAY_PLAYS_THE_CARD, TOAST_TEXT, 3200);
    }
}

static void dessine(void)
{
    if (g_trace->n) {
        carte();
        return;
    }
    if (g_cal.attend == 1)
        return;
    d_tuile(TU_BILAN, 160, 68, 50, 32);
    d_texte(&P_s17, 160, 126, !g_cal.attend ? MOT_NOTHING_YET : comptes_veut() ? MOT_COUNTING_YOUR_PLAYS : MOT_SORTING_YOUR_MUSIC,
            BLANC, 300, 1, 32);
    if (!g_cal.attend)
        d_texte(&P_f13, 160, 146, g_cfg.journal ? MOT_WHAT_YOU_PLAY_WILL_SHOW_UP : MOT_JOURNAL_PAUSED, GRIS, 304, 1, 32);
}

extern const page_t pg_periode;

static void agit(int a, int i)
{
    int n = g_vue->n;

    if (a == A_VUE) {
        if (g_cal.quoi != 1 && g_cal.np[PER_TOUT])
            nav_push(&pg_periode, 0);
    } else if (n && (a == A_NEXT || a == A_PREV)) {
        if (n > 1)
            nav_remplace(&pg_bilan, 1, (i + (a == A_NEXT ? 1 : n - 1)) % n, a == A_NEXT ? 1 : -1);
    } else if (n && a == A_OPEN && g_cal.gen == g_lib.changed) {
        uint32_t ou = BLOC_DE((uint32_t)g_vue->arg), nj;

        if (lit(ou + (uint32_t)offsetof(b_bloc_t, nj), &nj, 4) && nj <= JOUE_MAX)
            play_auto(1, (ou + (uint32_t)offsetof(b_bloc_t, joue)) / 4u, nj, 0,
                      g_vue->arg == C_MOIS || g_vue->arg == C_HEURES ? "" : CARTE->u.l[0].t);
    }
}

static void periode(int i, row_t *r)
{
    static const char *const nom[PER_N] = { MOT_THIS_MONTH, MOT_LAST_MONTH, MOT_THIS_YEAR, MOT_SINCE_THE_START };
    uint32_t s;
    uint16_t v[6];

    r->id = (uint16_t)i;
    r->flags = (uint16_t)(R_RADIO | (i == g_cal.per ? R_ON : 0) | (g_cal.np[i] ? 0 : R_OFF));
    snprintf(r->text, sizeof r->text, "%s", nom[i]);
    if (wallclock_now(&s))
        return;
    wallclock_split(s, v);
    s /= 86400u;
    quand(i == PER_TOUT ? PER_N : i, i == PER_TOUT ? g_cal.debut : i == PER_DERNIER ? s - v[2] : s, r->value, sizeof r->value);
}

static void choisit(int i)
{
    if (!g_cal.np[i]) {
        nav_toast(0, TOAST_TEXT, MOT_NOTHING_YET);
        return;
    }
    if (i != g_cal.per)
        comptes_demande(1, i);
    nav_pop();
    nav_set_cursor(0);
}

int cartes_entre(int quoi, int i, void *a, int n)  /* (startup/ap_ovl.c en fait l'entree du module) */
{
    switch (quoi) {
    case BIL_MONTRE:   montre(i); break;
    case BIL_DESSINE:  dessine(); break;
    case BIL_ACT:      agit(n, i); break;
    case BIL_PERIODE:  periode(i, a); break;
    case BIL_CHOISIT:  choisit(i); break;
    case BIL_LEGENDE:  legende(i, n, a, LEGENDE); break;
    default:           lib_ui_txt(quoi, n);
    }
    return 0;
}
