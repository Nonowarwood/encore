/*
 * journal.c -- Console : le journal des ecoutes (journal.h).
 *
 * Le fichier n'est jamais garde en memoire : on en lit la fin (200 Ko, environ deux mois), une fois, pour
 * noter ou commence chaque seizieme ligne et chaque journee ; ensuite une ligne se retrouve en quelques
 * centaines d'octets. Les numeros de ligne et de journee vont croissant, les tableaux tournent.
 */
#include <stdio.h>
#include <string.h>

#include "audio/audio.h"
#include "player.h"
#include "services/config.h"
#include "services/log.h"
#include "services/ovl.h"
#include "services/queue.h"
#include "services/wallclock.h"
#include "console.h"
#include "ecrans.h"
#include "journal.h"
#include "langue.h"
#include "lib_ui.h"
#include "pochettes.h"

#define J_LU     200000u
#define J_JALONS 128
#define J_JOURS  64
#define J_LIGNE  480

typedef struct { uint32_t date; uint16_t prem, n, lignes; } jour_t;       /* date : AAAAMMJJ, 0 : sans date */
static struct {
    uint32_t lu;                  /* le fichier est connu jusque-la */
    uint16_t n, nj;               /* lignes et journees vues depuis le debut de la lecture */
    uint32_t dernier;             /* le titre de la derniere ligne (son empreinte) */
    uint32_t jalon[J_JALONS];
    jour_t j[J_JOURS];
    int file_a, file_n;           /* la file demandee : lignes [a, a + n) */
    int8_t file_sens;
} J;

typedef struct { uint32_t date, cle; uint16_t hm; const char *art, *tit, *che; } ent_t;
static char s_l[J_LIGNE];
static ent_t s_e;
static int s_ek = -1;             /* la ligne que s_e tient */

/* ---- lire le fichier --------------------------------------------------------------------------- */

typedef struct { fs_file_t *f; uint32_t at; int i, n; char b[512]; } lect_t;
static lect_t R;

OVL_TEXT(jrn) static int ouvre(uint32_t at)
{
    R.f = fs_open_read(JOURNAL_FICHIER);
    R.at = at;
    R.i = R.n = 0;
    if (R.f && at && fs_seek(R.f, (long)at) < 0) {
        fs_close(R.f);
        R.f = NULL;
    }
    return R.f != NULL;
}

/* La ligne suivante dans s_l ; -1 a la fin (une ligne sans fin n'en est pas une). */
OVL_TEXT(jrn) static int ligne(void)
{
    int k = 0;

    for (;;) {
        char ch;

        if (R.i >= R.n) {
            R.n = (int)fs_read(R.f, R.b, sizeof R.b);
            R.i = 0;
            if (R.n <= 0)
                return -1;
        }
        ch = R.b[R.i++];
        R.at++;
        if (ch == '\n') {
            s_l[k] = 0;
            return k;
        }
        if (ch != '\r' && k < J_LIGNE - 1)
            s_l[k++] = ch;
    }
}

OVL_TEXT(jrn) static uint32_t nombre(const char *s, int n)
{
    uint32_t v = 0;

    while (n-- && *s >= '0' && *s <= '9')
        v = v * 10u + (uint32_t)(*s++ - '0');
    return v;
}

/* s_l -> s_e : 0, ou -1 (ce n'est pas une ecoute) */
OVL_TEXT(jrn) static int decoupe(void)
{
    char *p = strchr(s_l, '\t'), *q, *r;

    s_ek = -1;
    if (!p || p - s_l < 16 || !(q = strchr(p + 1, '\t')) || !(r = strchr(q + 1, '\t')))
        return -1;
    *p = *q = *r = 0;
    s_e.art = p + 1;
    s_e.tit = q + 1;
    lisible(p + 1);                     /* (le fichier garde les noms tels quels) */
    lisible(q + 1);
    s_e.che = r + 1;
    s_e.date = nombre(s_l, 4) * 10000u + nombre(s_l + 5, 2) * 100u + nombre(s_l + 8, 2);
    s_e.hm = (uint16_t)(nombre(s_l + 11, 2) * 60u + nombre(s_l + 14, 2));
    s_e.cle = 2166136261u;
    for (const char *c = s_e.che; *c; c++)
        s_e.cle = (s_e.cle ^ (uint8_t)*c) * 16777619u;
    return 0;
}

#define JOUR(d) (&J.j[(d) % J_JOURS])

/* Ce qui s'est ajoute au fichier depuis la derniere fois. */
OVL_TEXT(jrn) static void suit(void)
{
    long taille;

    if (!ouvre(0)) {
        memset(&J, 0, sizeof J);
        return;
    }
    taille = fs_file_size(R.f);
    if ((uint32_t)taille == J.lu) {
        fs_close(R.f);
        return;
    }
    if ((uint32_t)taille < J.lu)
        memset(&J, 0, sizeof J);
    s_ek = -1;
    if (!J.lu && taille > (long)J_LU) {
        fs_seek(R.f, taille - (long)J_LU);
        R.at = (uint32_t)taille - J_LU;
        ligne();                                          /* (la premiere est coupee) */
    } else {
        fs_seek(R.f, (long)J.lu);
        R.at = J.lu;
    }
    for (;;) {
        uint32_t at = R.at;
        jour_t *d;

        J.lu = at;
        if (ligne() < 0)
            break;
        if (decoupe())
            continue;
        if (!(J.n % 16u))
            J.jalon[J.n / 16u % J_JALONS] = at;
        /* (une ligne ignoree entre deux jalons serait comptee : on les saute aussi en relisant) */
        d = JOUR(J.nj - 1);
        if (!J.nj || d->date != s_e.date) {
            d = JOUR(J.nj);
            J.nj++;
            *d = (jour_t){ s_e.date, J.n, 0, 0 };
            J.dernier = 0;
        }
        d->n++;
        if (s_e.cle != J.dernier || d->n == 1)
            d->lignes++;
        J.dernier = s_e.cle;
        J.n++;
    }
    fs_close(R.f);
}

/* la plus ancienne journee encore entiere dans les tableaux */
OVL_TEXT(jrn) static int premier_jour(void)
{
    int d = J.nj > J_JOURS ? J.nj - J_JOURS : 0, min = J.n > (J_JALONS - 1) * 16 ? J.n - (J_JALONS - 1) * 16 : 0;

    while (d < J.nj && JOUR(d)->prem < min)
        d++;
    return d;
}

/* Le lecteur se place sur la ligne k. */
OVL_TEXT(jrn) static int place(int k)
{
    if (k < 0 || k >= J.n || !ouvre(J.jalon[k / 16 % J_JALONS]))
        return 0;
    for (int i = k % 16; i > 0;) {
        if (ligne() < 0)
            return fs_close(R.f), 0;
        if (!decoupe())
            i--;
    }
    return 1;
}

OVL_TEXT(jrn) static int suivante(void)                  /* l'ecoute suivante dans s_e : 0, -1 a la fin */
{
    do {
        if (ligne() < 0)
            return -1;
    } while (decoupe());
    return 0;
}

OVL_TEXT(jrn) static int lit(int k)
{
    if (k == s_ek)
        return 0;
    if (!place(k))
        return -1;
    if (suivante())
        return fs_close(R.f), -1;
    fs_close(R.f);
    s_ek = k;
    return 0;
}

/* ---- les dates --------------------------------------------------------------------------------- */

OVL_TEXT(jrn) static uint32_t rang_jour(uint32_t date)   /* jours depuis le 1er janvier 2000 */
{
    static const uint16_t avant[12] OVL_RODATA(jrn) = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    uint32_t a = date / 10000u - 2000u, m = date / 100u % 100u, j = date % 100u;

    if (!date || m < 1u || m > 12u)
        return 0;
    return a * 365u + (a + 3u) / 4u + avant[m - 1u] + (m > 2u && !(a % 4u)) + j - 1u;
}

OVL_TEXT(jrn) static void nom_jour(uint32_t date, int court, char *o, int cap)
{
    static const char *const js[7] OVL_RODATA(jrn) = { L("Samedi", "Saturday"), L("Dimanche", "Sunday"), L("Lundi", "Monday"), L("Mardi", "Tuesday"),
        L("Mercredi", "Wednesday"), L("Jeudi", "Thursday"), L("Vendredi", "Friday") };
    static const char *const ms[12] OVL_RODATA(jrn) = { L("janvier", "January"), L("f\xC3\xA9vrier", "February"), L("mars", "March"),
        L("avril", "April"), L("mai", "May"), L("juin", "June"), L("juillet", "July"), L("ao\xC3\xBBt", "August"), L("septembre", "September"),
        L("octobre", "October"), L("novembre", "November"), L("d\xC3\xA9" "cembre", "December") };
    static const char *const mc[12] OVL_RODATA(jrn) = { L("janv.", "Jan"), L("f\xC3\xA9vr.", "Feb"), L("mars", "Mar"), L("avr.", "Apr"),
        L("mai", "May"), L("juin", "Jun"), L("juil.", "Jul"), L("ao\xC3\xBBt", "Aug"), L("sept.", "Sep"), L("oct.", "Oct"), L("nov.", "Nov"),
        L("d\xC3\xA9" "c.", "Dec") };
    uint32_t s, r = rang_jour(date), m = date / 100u % 100u - 1u, j = date % 100u;

    if (!r) {
        snprintf(o, (unsigned)cap, L("Sans date", "No date"));
        return;
    }
    if (!wallclock_now(&s) && r + 1u >= s / 86400u && r <= s / 86400u) {
        snprintf(o, (unsigned)cap, r == s / 86400u ? L("Aujourd\xE2\x80\x99hui", "Today") : L("Hier", "Yesterday"));
        return;
    }
    if (court)
        snprintf(o, (unsigned)cap, L("%.3s. %u%s %s", "%.3s %u%s %s"), js[r % 7u], (unsigned)j, L(j == 1u ? "er" : "", ""), mc[m]);
    else
        snprintf(o, (unsigned)cap, "%s %u%s %s", js[r % 7u], (unsigned)j, L(j == 1u ? "er" : "", ""), ms[m]);
}

/* ---- en images --------------------------------------------------------------------------------- */

OVL_TEXT(jrn) static int total(void)
{
    int t = 0;

    for (int d = premier_jour(); d < J.nj; d++)
        t += 1 + JOUR(d)->n;
    return t;
}

/* La rangee i : sa journee, son ecoute (-1 : c'est le nom du jour). */
OVL_TEXT(jrn) static int rangee(int i, int *jour)
{
    for (int d = J.nj - 1, min = premier_jour(); d >= min; d--) {
        *jour = d;
        if (!i)
            return -1;
        if (--i < JOUR(d)->n)
            return JOUR(d)->prem + JOUR(d)->n - 1 - i;
        i -= JOUR(d)->n;
    }
    *jour = J.nj - 1;
    return -1;
}

OVL_TEXT(jrn) static int rang_de(int e, int jour)
{
    int i = 0;

    for (int d = J.nj - 1; d > jour; d--)
        i += 1 + JOUR(d)->n;
    return i + 1 + JOUR(jour)->prem + JOUR(jour)->n - 1 - e;
}

OVL_TEXT(jrn) static int joue(void) { return g_lect.titre[0] && !strcmp(s_e.tit, g_lect.titre) && !strcmp(s_e.art, g_lect.artiste); }

OVL_TEXT(jrn) static void j_row(int i, row_t *r)
{
    int d, e = rangee(i, &d);

    r->id = (uint16_t)(e < 0 ? 0xFFFF : e);
    if (e < 0) {
        r->flags = R_JOUR;
        nom_jour(JOUR(d)->date, 0, r->text, sizeof r->text);
        return;
    }
    r->flags = R_HEURE;
    if (lit(e))
        return;
    snprintf(r->text, sizeof r->text, "%s", s_e.tit);
    snprintf(r->value, sizeof r->value, "%02u:%02u", s_e.hm / 60u, s_e.hm % 60u);
    if (joue())
        r->flags |= R_PLAYING;
}

OVL_TEXT(jrn) static void j_couv(int i, couv_t *c, char *l1)
{
    fs_ref_t f;
    int d, e = rangee(i, &d);

    if (e < 0 || lit(e))
        return;
    snprintf(l1, LEGENDE, "%s", s_e.art);
    if (!ap_lib_home(LH_CHEMIN, 0, (void *)s_e.che, &f, 0))
        pochette(&f, c);
}

OVL_TEXT(jrn) static int j_saut(int i, int sens, char *mot, int cap)
{
    int d, e = rangee(i, &d), min = premier_jour();

    if (sens > 0 ? d > min : e == JOUR(d)->prem + JOUR(d)->n - 1 && d < J.nj - 1)
        d -= sens;
    else if (sens > 0)
        return i;
    nom_jour(JOUR(d)->date, 1, mot, cap);
    return rang_de(JOUR(d)->prem + JOUR(d)->n - 1, d);
}

/* ---- rejouer ----------------------------------------------------------------------------------- */

OVL_TEXT(jrn) static int file_lit(int i, fs_ref_t *r, int *kind)
{
    static uint32_t s_avant;
    int k = J.file_sens > 0 ? J.file_a + i : J.file_a + J.file_n - 1 - i;

    if (!i)
        s_avant = 0;
    if (lit(k) || s_e.cle == s_avant)
        return -1;                                        /* (le meme titre en boucle : une fois) */
    s_avant = s_e.cle;
    return ap_lib_home(LH_CHEMIN, 0, (void *)s_e.che, r, kind) ? -1 : 0;
}

static int file_get(int i, fs_ref_t *r, int *kind) { return ap_journal(-1, i, r, kind, 0); }
static int joue_file(void) { return ap_lib_home(LH_FILE, J.file_n, (void *)file_get, 0, 0); }

OVL_TEXT(jrn) static void rejoue(int a, int n, int sens)
{
    char nom[96];

    J.file_a = a;
    J.file_n = n > Q_MAX ? Q_MAX : n;
    J.file_sens = (int8_t)sens;
    if (lit(sens > 0 ? a : a + n - 1))
        return;
    snprintf(nom, sizeof nom, "%s", s_e.tit);
    np_play_fn(nom, joue_file);
}

/* ---- tout en texte ----------------------------------------------------------------------------- */

OVL_TEXT(jrn) static int pages(const jour_t *d) { return (d->lignes + PAR_PAGE - 1) / PAR_PAGE; }

OVL_TEXT(jrn) static int r_count(void)
{
    int t = 0;

    for (int d = premier_jour(); d < J.nj; d++)
        t += pages(JOUR(d));
    return t;
}

OVL_TEXT(jrn) static int r_jour(int p, int *k)           /* la journee de la page p, *k : sa page dans la journee */
{
    int d = J.nj - 1, min = premier_jour();

    for (; d > min && p >= pages(JOUR(d)); d--)
        p -= pages(JOUR(d));
    *k = p;
    return d;
}

OVL_TEXT(jrn) static int r_page(int jour)                /* sa premiere page */
{
    int p = 0;

    for (int d = J.nj - 1; d > jour; d--)
        p += pages(JOUR(d));
    return p;
}

/* Les lignes d'une journee, regroupees, de la plus recente a la plus ancienne : la page k dans v ; v NULL :
 * a quelle page est l'ecoute e. */
OVL_TEXT(jrn) static int r_remplit(int jour, int k, vue_t *v, int e)
{
    const jour_t *d = JOUR(jour);
    int g = -1, page = 0;
    uint32_t avant = 0;

    if (!place(d->prem))
        return 0;
    for (int i = 0; i < d->n; i++) {
        int x;

        if (suivante())
            break;
        if (g < 0 || s_e.cle != avant)
            g++;
        avant = s_e.cle;
        x = d->lignes - 1 - g;
        if (d->prem + i == e)
            page = x / PAR_PAGE;
        x -= k * PAR_PAGE;
        if (v && x >= 0 && x < PAR_PAGE) {
            ligne_j *l = &v->u.j.l[x];

            l->n = (uint8_t)(l->n < 255 ? l->n + 1 : 255);
            l->hm = s_e.hm;
            l->e = (uint16_t)(d->prem + i);
            l->joue = (uint8_t)joue();
            snprintf(l->t, sizeof l->t, "%s", s_e.tit);
            if (x < 8)
                snprintf(v->u.j.a[x], sizeof v->u.j.a[0], "%s", s_e.art);
            if (x + 1 > v->u.j.nl)
                v->u.j.nl = (uint8_t)(x + 1);
        }
    }
    fs_close(R.f);
    s_ek = -1;
    return page;
}

OVL_TEXT(jrn) static void r_enter(void)
{
    int k, d;

    if (!J.nj)
        return;
    d = r_jour(g_vue->cur, &k);
    memset(&g_vue->u.j, 0, sizeof g_vue->u.j);
    g_vue->u.j.k = (uint8_t)k;
    g_vue->u.j.sur = (uint8_t)pages(JOUR(d));
    r_remplit(d, k, g_vue, -1);
    snprintf(g_vue->plus, sizeof g_vue->plus, L("%u titre%s", "%u song%s"), JOUR(d)->n, JOUR(d)->n L(> 1, != 1) ? "s" : "");
}

OVL_TEXT(jrn) static int r_saut(int p, int sens, char *mot, int cap)
{
    int k, d = r_jour(p, &k), min = premier_jour();

    if (sens > 0 && d == min)
        return p;
    if (sens > 0)
        d--;
    else if (!k && d < J.nj - 1)
        d++;
    nom_jour(JOUR(d)->date, 1, mot, cap);
    return r_page(d);
}

/* ---- noter ------------------------------------------------------------------------------------- */

OVL_TEXT(jrn) static void sans_tab(char *s)
{
    for (; *s; s++)
        if (*s == '\t' || *s == '\n' || *s == '\r')
            *s = ' ';
}

OVL_TEXT(jrn) static void note(void)
{
    char l[J_LIGNE], che[300], tit[96], art[64];
    fs_file_t *f;
    uint32_t s;
    int n;

    if (ap_lib_home(LH_CHEMIN_LU, sizeof che, che, 0, 0))
        che[0] = 0;
    snprintf(tit, sizeof tit, "%s", g_lect.titre);
    snprintf(art, sizeof art, "%s", g_lect.artiste);
    sans_tab(tit);
    sans_tab(art);
    if (wallclock_now(&s)) {
        n = snprintf(l, sizeof l, "0000-00-00 00:00:00\t%s\t%s\t%s\n", art, tit, che);
    } else {
        uint16_t v[6];

        wallclock_split(s, v);
        n = snprintf(l, sizeof l, "%04u-%02u-%02u %02u:%02u:%02u\t%s\t%s\t%s\n", v[0], v[1], v[2], v[3], v[4], v[5], art, tit, che);
    }
    if (n >= (int)sizeof l) {
        n = sizeof l - 1;
        l[n - 1] = '\n';
    }
    if (!(f = fs_open_append(JOURNAL_FICHIER)) && (fs_mkdir(JOURNAL_DOSSIER), !(f = fs_open_append(JOURNAL_FICHIER)))) {
        log_printf("journal: impossible d'ouvrir le fichier");
        return;
    }
    if (fs_write(f, l, (unsigned long)n) != n)
        log_printf("journal: ecriture incomplete");
    if (fs_close(f))
        log_printf("journal: fermeture ratee");
}

/* ---- l'entree ---------------------------------------------------------------------------------- */

OVL_TEXT(jrn) static void j_act(int a, int i)
{
    int d, e = rangee(i, &d);

    if (e < 0)
        return;
    if (a == A_OPEN) {
        if (!lit(e) && joue() && go_np()) {
            if (player_get_state() == PLAYER_PAUSED)
                player_play();
            return;
        }
        rejoue(JOUR(d)->prem, e - JOUR(d)->prem + 1, -1); /* (de ce titre, en remontant la journee) */
    } else if (a == A_OPEN_HOLD) {
        if (!lit(e))
            ap_lib_home(LH_FAVORI, 0, (void *)s_e.che, (void *)s_e.tit, (void *)s_e.art);
    } else if (a == A_VUE) {
        g_cfg.releve = 1;
        config_save_later();
        nav_remplace(&pg_releve, 0, r_page(d) + r_remplit(d, 0, NULL, e), 1);
    }
}

OVL_TEXT(jrn) static void r_act(int a)
{
    int k, d = r_jour(g_vue->cur, &k);

    if (a == A_OPEN) {
        rejoue(JOUR(d)->prem, JOUR(d)->n, 1);
    } else if (a == A_VUE) {
        int e = g_vue->u.j.l[0].e;

        g_cfg.releve = 0;
        config_save_later();
        nav_remplace(&pg_journal, 0, rang_de(e, d), -1);
    }
}

OVL_TEXT(jrn) static void ouvre_journal(void)
{
    suit();
    if (g_cfg.releve && J.nj) {
        nav_push(&pg_releve, 0);
        return;
    }
    nav_push(&pg_journal, 0);
    if (J.nj && g_cfg.astuces < 2) {                      /* (deux fois seulement) */
        g_cfg.astuces++;
        config_save_later();
        console_mot(L("Touche menu : tout en texte", "Menu key: everything as text"), TOAST_TEXT, 2600);
    }
}

OVL_TEXT(jrn) int journal_op(int op, int i, void *a, void *b, void *c)
{
    switch (op) {
    case -1:      return file_lit(i, a, b);
    case J_COUNT: return total();
    case J_ROW:   j_row(i, a); break;
    case J_ACT:   j_act(*(int *)a, i); break;
    case J_ENTER:
        suit();
        break;
    case J_COUV:  j_couv(i, a, b); break;
    case J_SAUT:  return j_saut(i, *(int *)a, b, *(int *)c);
    case J_OUVRE: ouvre_journal(); break;
    case J_NOTE:  note(); break;
    case R_COUNT: return r_count();
    case R_ACT:   r_act(*(int *)a); break;
    case R_ENTER: suit(); r_enter(); break;
    case R_SAUT:  return r_saut(i, *(int *)a, b, *(int *)c);
    case R_TITRE:
        if (J.nj) {
            int k;

            nom_jour(JOUR(r_jour(i, &k))->date, 1, a, *(int *)b);
        } else {
            snprintf(a, (unsigned)*(int *)b, "Journal");
        }
        break;
    }
    return 0;
}

/* ---- les deux ecrans, toujours en memoire ------------------------------------------------------ */

static int jc(void) { return ap_journal(J_COUNT, 0, 0, 0, 0); }
static void jr(int i, row_t *r) { ap_journal(J_ROW, i, r, 0, 0); }
static void ja(int a, int i) { ap_journal(J_ACT, i, &a, 0, 0); }
static void je(int first) { ap_journal(J_ENTER, 0, 0, 0, 0); }
static void jv(int i, couv_t *c, char *l1, char *l2) { ap_journal(J_COUV, i, c, l1, 0); }
static int js(int i, int sens, char *mot, int cap) { return ap_journal(J_SAUT, i, &sens, mot, &cap); }
static int rc(void) { return ap_journal(R_COUNT, 0, 0, 0, 0); }
static void ra(int a, int i) { ap_journal(R_ACT, i, &a, 0, 0); }
static void re(int first) { ap_journal(R_ENTER, 0, 0, 0, 0); }
static int rs(int i, int sens, char *mot, int cap) { return ap_journal(R_SAUT, i, &sens, mot, &cap); }
static void rt(char *o, int cap) { ap_journal(R_TITRE, nav_cursor(), o, &cap, 0); }

static void vide(const char **l1, const char **l2)
{
    *l1 = g_cfg.journal ? L("Rien pour l\xE2\x80\x99instant", "Nothing yet") : L("Journal en pause", "Journal paused");
    *l2 = g_cfg.journal ? L("Tes \xC3\xA9" "coutes s\xE2\x80\x99\xC3\xA9" "criront ici", "What you play will show up here") : L("R\xC3\xA9glages, puis Syst\xC3\xA8me", "Settings, then System");
}

static const keydef_t k_jrn[] = {
    { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_OPEN_HOLD }, { KEY_MENU, IG_TAP, A_VUE },
    { KEY_MENU, IG_HOLD, A_BACK }, { KEY_BACK, IG_TAP, A_BACK }, { KEY_BACK, IG_HOLD, A_HOME }, { 0 }
};

const page_t pg_journal = {
    .name = "journal", .kind = PK_LIST, .icon = TU_JOURNAL, .live = 2, .keys = k_jrn, .title = "Journal",
    .count = jc, .row = jr, .act = ja, .enter = je, .couv = jv, .saut = js, .vide = vide,
};
const page_t pg_releve = {
    .name = "releve", .kind = PK_RELEVE, .icon = TU_JOURNAL, .keys = k_jrn, .title_fn = rt,
    .count = rc, .act = ra, .enter = re, .saut = rs, .vide = vide,
};

void journal_ouvre(void) { ap_journal(J_OUVRE, 0, 0, 0, 0); }
void journal_note(void)
{
    if (g_cfg.journal)
        ap_journal(J_NOTE, 0, 0, 0, 0);
}
