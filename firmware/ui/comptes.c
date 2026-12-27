/*
 * comptes.c -- Console : compter les ecoutes (comptes.h). Le module ov_cal, charge le temps d'un calcul.
 *
 * Le journal est lu ligne a ligne et jamais garde. Un titre ecoute tient en seize octets, ranges par empreinte
 * (l'artiste, le titre) dans la memoire de travail de la bibliotheque (services/lib_int.h : lib_scratch, 28 Ko, a
 * l'indexation le reste du temps). L'index est parcouru ensuite d'un bout a l'autre, une fois : chaque titre y retrouve
 * son rang, sa duree, puis son album et son artiste. Un titre qui n'est plus sur la carte compte dans les ecoutes, pas
 * dans les cartes : une carte n'a que des titres qui se jouent.
 *
 * Tout avance par petites unites (une ligne, une rangee, une pochette) : services/lib_job.c donne quelques millisecondes
 * par tour, la musique et l'ecran passent avant.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "services/lib_int.h"
#include "services/wallclock.h"
#include "comptes.h"
#include "ecrans.h"
#include "journal.h"
#include "lib_ui.h"
#include "pochettes.h"

#define RIEN 0xFFFFu
#define LU   2048u                                /* le tampon de lecture : une rangee de l'index fait 541 octets au plus */
#define NQ   48                                   /* albums differents gardes pour une case du mur */

typedef struct { uint32_t cle, h; uint16_t n, rang, jour; uint8_t dj, x; } ent_t;
/* h : les heures ou on l'a ecoute (24 bits) ou ses ecoutes de 30 jours, et l'empreinte de son dossier (8) */
typedef struct { uint32_t score; uint16_t rang, val; } top_t;
typedef struct { uint16_t alb, n, rang; } case_t;

typedef struct {
    lr_t r;
    uint8_t *jb;                                  /* le tampon du journal, sa place dans le fichier, ou on y est */
    uint32_t jp, jn, ji, jl, saut, ici[PER_N];    /* jl : le debut de la ligne lue ; ici : la premiere ligne de chaque periode */
    char *xa, *xt, *xp;                           /* la ligne lue : l'artiste, le titre, le chemin */
    uint32_t n, max, nf, i, k;                    /* titres, place, ceux de l'index ; l'avancee d'une passe */
    uint32_t ajd, debut, de[PER_N], a[PER_N];     /* aujourd'hui, le premier jour note, les bornes des periodes */
    uint32_t parts, part;                         /* les listes : les titres comptes en plusieurs fois */
    uint32_t sn, ss;                              /* ecoutes retrouvees, leurs secondes */
    uint32_t cle, xh, xj;                         /* la ligne lue : son titre, son heure, son jour */
    uint32_t pclus, plein;                        /* (listes) le dernier dossier vu ; octets dans b.o */
    uint16_t h[24], rap, rapj, base;              /* les heures ; le rappel : son titre, son jour ; le mois de la 1re case */
    uint8_t automatique, elague, carte, nq, rapn;
    int16_t cel;
    uint16_t na, nb;                              /* artistes, albums en tete */
    b_carte_t tete;                               /* ce que toutes les cartes disent */
    case_t q[NQ], mur[MUR_MAX];
    top_t art[3], alb[3], top[3][50];
    uint16_t nt[3], cand[16];
    char l[480];
    union { b_bloc_t c; uint8_t o[BLOC]; } b __attribute__((aligned(4)));
    uint8_t lu[LU] __attribute__((aligned(4)));
    ent_t e[];
} w_t;
#define W ((w_t *)lib_scratch)
_Static_assert(sizeof(b_bloc_t) <= BLOC, "une carte tient dans son bloc");
_Static_assert(sizeof(w_t) < LIB_JOB_SCRATCH / 3u, "il reste de quoi compter plus de mille titres");
#define ORDRE ((uint16_t *)(W->e + W->max))       /* le Bilan : l'ordre des titres ; les listes : un bit par titre ecoute */
#define BITS ((uint8_t *)(W->e + W->max))

enum { P_DEBUT, P_JOURNAL, P_INDEX, P_ALBUMS, P_ARTISTES, P_JOURS, P_CARTES, P_MUR, P_AJOUTS, P_JAMAIS, P_MOSAIQUE };

/* ---- le journal ---- */

static int ouvre(cal_t *c, uint32_t de)           /* de : le debut d'une ligne */
{
    W->ji = W->jn = 0;
    W->saut = de % 512u;                          /* (des secteurs entiers : le fichier va droit dans le tampon) */
    W->jp = de - W->saut;
    if (!c->f[0])
        c->f[0] = fs_open_read(JOURNAL_FICHIER);
    return c->f[0] && fs_seek(c->f[0], (long)W->jp) < 0 ? -1 : 0;
}

/* Une lecture coute presque autant courte que longue : le bout de la table sert de tampon tant qu'elle en est loin (une
 * ligne fait vingt octets au moins, et n'ajoute qu'un titre de seize). */
static unsigned tampon(void)
{
    uint32_t libre = W->max - W->n, s = libre > 1u ? (libre - 1u) * (uint32_t)sizeof(ent_t) * 5u / 9u / 512u : 0u;

    if (s > 16u)
        s = 16u;
    W->jb = s * 512u > LU ? (uint8_t *)(W->e + W->max) - s * 512u : W->lu;
    return s * 512u > LU ? s * 512u : LU;
}

static uint32_t hache(uint32_t h, const char *s, unsigned n)
{
    for (unsigned i = 0; i < n && s[i]; i++)
        h = (h ^ (uint8_t)(s[i] == '\t' || s[i] == '\n' || s[i] == '\r' ? ' ' : s[i])) * 16777619u;
    return (h ^ 255u) * 16777619u;
}
/* (56 octets de chacun : l'ecran de lecture, qui note, n'en garde guere plus) */
static uint32_t titre_cle(const char *art, unsigned na, const char *tit, unsigned nt)
{
    return hache(hache(LIB_FNV0, art, na < 56u ? na : 56u), tit, nt < 56u ? nt : 56u);
}

static uint32_t nombre(const char *s, int n)
{
    uint32_t v = 0;

    while (n-- && *s >= '0' && *s <= '9')
        v = v * 10u + (uint32_t)(*s++ - '0');
    return v;
}

static uint32_t rang_jour(uint32_t an, uint32_t m, uint32_t j)      /* jours depuis le 1er janvier 2000 (m : 1 .. 12) ; 0 : pas une date */
{
    static const uint16_t avant[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    uint32_t a = an - 2000u;

    if (an < 2000u || an > 2099u || m < 1u || m > 12u)
        return 0;
    return a * 365u + (a + 3u) / 4u + avant[m - 1u] + (m > 2u && !(a % 4u)) + j - 1u;
}

static uint32_t mois_de(uint32_t jour)            /* des mois depuis janvier 2000 */
{
    uint16_t v[6];

    wallclock_split(jour * 86400u, v);
    return (v[0] - 2000u) * 12u + v[1] - 1u;
}

/* La ligne suivante : 0 a la fin du fichier, 2 si c'est une ecoute (son jour, son heure, ou sont ses noms), 1 sinon. */
static int ligne(cal_t *c)
{
    uint32_t k = 0, tab[3];
    unsigned nt = 0;
    char *l = W->l, *d, *p, *f;

    W->jl = W->jp + W->ji;
    for (;;) {
        unsigned m;

        if (W->ji >= W->jn) {
            unsigned t = tampon();
            long n;

            W->jp += W->jn;
            n = c->f[0] ? fs_read(c->f[0], W->jb, t) : 0;
            W->ji = W->saut;
            W->saut = 0;
            W->jn = n > 0 ? (uint32_t)n : 0;
            if (n <= 0)
                return 0;                         /* (une ligne sans fin n'en est pas une) */
            continue;
        }
        d = p = (char *)W->jb + W->ji;
        f = (char *)W->jb + W->jn;
        for (; p < f; p++) {
            unsigned ch = (uint8_t)*p;

            if (ch >= 32u)
                continue;
            if (ch == '\n')
                break;
            if (ch == '\t' && nt < 3u)
                tab[nt++] = k + (uint32_t)(p - d);
        }
        m = (unsigned)(p - d);
        W->ji = (uint32_t)(p - (char *)W->jb) + 1u;
        if (p < f && !k) {                        /* toute entiere dans le tampon : elle se lit sur place */
            l = d;
            k = m;
            break;
        }
        if (m > sizeof W->l - 1u - k)
            m = (unsigned)sizeof W->l - 1u - k;
        memcpy(W->l + k, d, m);
        k += m;
        if (p < f)
            break;
    }
    if (k && l[k - 1u] == '\r')
        k--;
    l[k] = 0;
    if (nt < 3u || tab[0] < 16u || tab[2] >= k)
        return 1;
    for (int i = 0; i < 3; i++)
        l[tab[i]] = 0;
    W->xa = l + tab[0] + 1;
    W->xt = l + tab[1] + 1;
    W->xp = l + tab[2] + 1;
    W->xj = rang_jour(nombre(l, 4), nombre(l + 5, 2), nombre(l + 8, 2));
    W->xh = nombre(l + 11, 2) % 24u;
    return 2;
}
static uint32_t cle(void)
{
    lisible(W->xa);
    lisible(W->xt);
    return W->cle = titre_cle(W->xa, 56, W->xt, 56);
}
static uint32_t avec_dossier(uint32_t h)          /* h, et l'empreinte du dossier dans ses huit bits du haut */
{
    char *p = W->xp, *q = strrchr(p, '/');

    if (q)
        *q = 0;
    if (*p == '/' && (q = strchr(p + 1, '/')) != NULL)
        p = q + 1;
    return (h & 0xFFFFFFu) | (hache(LIB_FNV0, p, 480) & 0xFF000000u);
}

static int dans(int per) { return per == PER_TOUT || (W->xj && W->xj >= W->de[per] && W->xj < W->a[per]); }

/* ---- la table ---- */

static unsigned place(uint32_t cle)               /* la ou il est, ou serait */
{
    unsigned a = 0, b = W->n;

    while (a < b) {
        unsigned m = (a + b) / 2u;

        if (W->e[m].cle < cle)
            a = m + 1;
        else
            b = m;
    }
    return a;
}
static ent_t *trouve(uint32_t cle)
{
    unsigned i = place(cle);

    return i < W->n && W->e[i].cle == cle ? &W->e[i] : NULL;
}

/* Trop de titres : ceux qu'on a le moins ecoutes s'en vont (ils ne seraient en tete de rien). */
static void elague(void)
{
    for (unsigned seuil = 1; W->n >= W->max; seuil++) {
        unsigned k = 0;

        for (unsigned i = 0; i < W->n; i++)
            if (W->e[i].n > seuil)
                W->e[k++] = W->e[i];
        W->n = k;
    }
    W->elague = 1;
}

static ent_t *ajoute(uint32_t cle)
{
    unsigned i = place(cle);

    if (i < W->n && W->e[i].cle == cle)
        return &W->e[i];
    for (unsigned k = W->n++; k > i; k--)
        W->e[k] = W->e[k - 1u];
    W->e[i] = (ent_t){ .cle = cle, .rang = RIEN };
    return &W->e[i];
}

static uint32_t poids(const ent_t *e, int ecoutes)
{
    uint32_t p = e->rang == RIEN ? 0xFFFFu : !ecoutes ? 0u : e->n < 0xFFFEu ? 0xFFFEu - e->n : 0u;

    return p << 16 | e->rang;
}
static void trie(int ecoutes)                     /* ORDRE : par rang, ou les plus ecoutes d'abord ; a la fin, ceux que l'index n'a pas */
{
    static const uint16_t pas[] = { 701, 301, 132, 57, 23, 10, 4, 1 };
    uint16_t *o = ORDRE;

    for (unsigned i = 0; i < W->n; i++)
        o[i] = (uint16_t)i;
    for (unsigned g = 0; g < sizeof pas / sizeof *pas; g++)
        for (unsigned i = pas[g]; i < W->n; i++) {
            uint16_t x = o[i];
            uint32_t p = poids(&W->e[x], ecoutes);
            unsigned j = i;

            for (; j >= pas[g] && poids(&W->e[o[j - pas[g]]], ecoutes) > p; j -= pas[g])
                o[j] = o[j - pas[g]];
            o[j] = x;
        }
}

static void haut(top_t *t, uint16_t *n, unsigned max, uint32_t score, uint32_t rv)        /* rv : le rang, la valeur (ou un numero de grappe) */
{
    unsigned i = *n;

    while (i && t[i - 1].score < score)
        i--;
    if (!score || i >= max)
        return;
    if (*n < max)
        ++*n;
    memmove(t + i + 1, t + i, (*n - 1u - i) * sizeof *t);
    t[i].score = score;
    memcpy(&t[i].rang, &rv, 4);
}

/* ---- l'index ---- */

static int section(cal_t *c, int sec)             /* elle se lit du debut */
{
    const lib_sec_t *s = &g_lib_view[c->vol].tr.sec[sec];
    fs_file_t *f = g_lib_view[c->vol].ok ? idx_file(c->vol) : NULL;

    if (!f)
        return -1;
    lr_attach(&W->r, f, s->off, s->off + s->len, W->lu, LU);
    W->i = W->k = 0;
    return 0;
}

static int rangee(cal_t *c, int sec, uint32_t i, lib_row_t *r) { return idx_row(c->vol, sec, i, r, W->lu, LU); }

static uint8_t dossier_de(cal_t *c, uint32_t pclus)
{
    char p[300];

    return idx_folder_path(c->vol, pclus, p, sizeof p) ? 0 : (uint8_t)(hache(LIB_FNV0, p, 480) >> 24);
}

/* ---- les phases ---- */

static int ecrit(cal_t *c, const void *p, uint32_t n) { return fs_write(c->f[1], p, n) == (long)n ? 0 : -1; }

static int debut(cal_t *c)
{
    uint32_t s, bits = c->quoi == 2 ? idx_rows(c->vol, LS_ALBTRK) / 8u + 4u : 0u, reste;

    if (!g_lib_view[c->vol].ok)
        return -1;
    memset(W, 0, offsetof(w_t, e));
    reste = LIB_JOB_SCRATCH - offsetof(w_t, e) - bits;
    W->max = reste / (sizeof(ent_t) + (bits ? 0u : 2u));
    W->parts = 1;
    memset(BITS, 0, bits);
    if (!wallclock_now(&s)) {
        uint16_t v[6];

        wallclock_split(s, v);
        W->ajd = s / 86400u;
        W->de[PER_MOIS] = W->a[PER_DERNIER] = rang_jour(v[0], v[1], 1);
        W->a[PER_MOIS] = v[1] < 12u ? rang_jour(v[0], v[1] + 1u, 1) : rang_jour(v[0] + 1u, 1, 1);
        W->de[PER_DERNIER] = v[1] > 1u ? rang_jour(v[0], v[1] - 1u, 1) : rang_jour(v[0] - 1u, 12, 1);
        W->de[PER_ANNEE] = rang_jour(v[0], 1, 1);
        W->a[PER_ANNEE] = rang_jour(v[0] + 1u, 1, 1);
    }
    if (ouvre(c, 0))
        return -1;
    c->taille[c->quoi - 1] = c->f[0] ? (uint32_t)fs_file_size(c->f[0]) : 0u;
    c->jour[c->quoi - 1] = (uint16_t)W->ajd;
    c->gen = g_lib.changed;
    if (c->quoi == 1) {
        memset(c->np, 0, sizeof c->np);
        c->cartes = 0;
        if (c->per == PER_AUTO)
            W->automatique = 1, c->per = PER_MOIS;
    }
    c->phase = P_JOURNAL;
    return 0;
}

static int journal_fini(cal_t *c)
{
    int per = c->per;

    if (c->quoi == 1) {
        if (W->automatique == 1) {                /* ce mois-ci s'il dit deja quelque chose, sinon le dernier, sinon tout */
            W->automatique = 2;
            per = c->np[PER_MOIS] >= 10 ? PER_MOIS : c->np[PER_DERNIER] >= 10 ? PER_DERNIER : PER_TOUT;
        }
        if (per != c->per) {
            c->per = (uint8_t)per;
            W->n = 0;
            W->elague = 0;
            memset(W->h, 0, sizeof W->h);
            return ouvre(c, W->ici[per]);
        }
        if (!c->np[per])
            return 1;                             /* (rien : pas une carte) */
        for (unsigned i = 0; i < W->n; i++) {     /* son meilleur jour prend la place du jour courant */
            W->e[i].jour = W->e[i].rang == RIEN ? 0 : W->e[i].rang;
            W->e[i].rang = RIEN;
            W->e[i].x = 0;
        }
    }
    c->phase = P_INDEX;
    return section(c, LS_ALBTRK);
}

static int u_journal(cal_t *c)
{
    ent_t *e;
    int r = ligne(c);

    if (r < 2)
        return r ? 0 : journal_fini(c);
    if (c->quoi == 1) {
        if (W->automatique < 2)
            for (int p = 0; p < PER_N; p++)
                if (dans(p) && c->np[p] < 0xFFFFu && !c->np[p]++)
                    W->ici[p] = W->jl;
        if (W->xj && (!W->debut || W->xj < W->debut))
            W->debut = W->xj;
        if (!dans(c->per))
            return 0;
        if (W->n >= W->max)
            elague();
        cle();
    } else {
        if (cle() % W->parts != W->part)
            return 0;
        if (W->n >= W->max) {                     /* trop de titres differents : en plus de fois */
            W->parts += 1u + W->parts / 3u;
            W->part = W->n = 0;
            memset(W->nt, 0, sizeof W->nt);
            memset(BITS, 0, idx_rows(c->vol, LS_ALBTRK) / 8u + 4u);
            return ouvre(c, 0);
        }
    }
    e = ajoute(W->cle);
    if (e->n < 0xFFFFu)
        e->n++;
    if (c->quoi == 2) {
        if (W->xj > e->jour)
            e->jour = (uint16_t)W->xj;
        if (!W->ajd || (W->xj && W->ajd - W->xj < 30u))
            e->h++;
        e->h = avec_dossier(e->h);
        return 0;
    }
    e->h = avec_dossier(e->h);
    if (!W->xj)
        return 0;
    e->h |= 1u << W->xh;
    W->h[W->xh]++;
    if (e->jour != W->xj)
        e->jour = (uint16_t)W->xj, e->x = 0;
    if (e->x < 255u)
        e->x++;
    if (e->x >= e->dj)
        e->dj = e->x, e->rang = (uint16_t)W->xj;
    return 0;
}

/* La rangee suivante des titres (ALBTRK) : [n][genre][disque][piste][duree][annee][ref 19][titre][artiste]. */
static ent_t *titre_suivant(cal_t *c, const uint8_t **p)
{
    const char *t, *a;
    unsigned nt, na;
    char b[260], o[100];

    if (!(*p = lr_rec16(&W->r)))
        return NULL;
    t = (const char *)*p + 30;
    nt = (*p)[29];
    a = t + nt + 1;
    na = (uint8_t)a[-1];
    if (!na) {                                    /* (sans artiste : son nom de fichier, comme l'ecran de lecture le montre) */
        snprintf(b, sizeof b, "%.*s.x", (int)nt, t);
        if (sans_numero(b, 1, o, sizeof o) >= 0)
            t = o, nt = (unsigned)strlen(o);
    }
    return trouve(titre_cle(a, na, t, nt));
}

static void index_fini(cal_t *c)                  /* le Bilan : ce que les cartes ont en commun, puis par album */
{
    b_carte_t *b = &W->tete;
    int per = c->per;
    uint32_t j0 = W->de[per], j1 = W->a[per];

    b->n = c->np[per];
    b->per = (uint8_t)per;
    c->debut = (uint16_t)W->debut;
    b->nt = W->elague ? 0 : (uint16_t)W->n;
    b->minutes = W->sn ? (uint32_t)((uint64_t)W->ss * b->n / W->sn / 60u) : 0u;
    for (unsigned i = 0; i < W->n; i++) {
        const ent_t *e = &W->e[i];

        if (e->rang == RIEN)
            continue;
        W->nf++;
        if (e->dj >= 2 && (e->dj > W->rapn || (e->dj == W->rapn && e->jour > W->rapj)))
            W->rapn = e->dj, W->rapj = e->jour, W->rap = e->rang;
    }
    if (!W->debut || !W->ajd) {                   /* pas une date : les titres les plus ecoutes */
        b->genre = G_SANS;
        b->nmur = (uint8_t)(W->nf < 7u ? W->nf : 7u);
    } else if (per == PER_ANNEE) {
        b->genre = G_ANNEE;
        b->nmur = 12;
        W->base = (uint16_t)mois_de(j0);
    } else if (per == PER_TOUT && W->ajd - W->debut >= MUR_MAX) {        /* (une horloge qui a recule : tres grand aussi) */
        uint32_t m1 = mois_de(W->ajd), m0 = mois_de(W->debut), n = m1 >= m0 ? m1 - m0 + 1u : 1u;

        b->genre = G_MOIS;
        b->nmur = (uint8_t)(n > MUR_MAX ? MUR_MAX : n);
        W->base = (uint16_t)(m0 + n - b->nmur);
        j0 = W->debut;
    } else {                                      /* un mois entier ; celui ou le journal commence, depuis son premier jour */
        if (per == PER_TOUT)
            j1 = W->ajd + 1u;
        if (W->debut > j0 && W->debut < j1)
            j0 = W->debut;
        b->genre = G_JOURS;
        b->nmur = (uint8_t)(j1 - j0);
    }
    b->jour = (uint16_t)j0;
    trie(0);
}

static int u_index(cal_t *c)
{
    const uint8_t *p;
    ent_t *e;
    uint32_t i = W->i++;

    if (i >= idx_rows(c->vol, LS_ALBTRK)) {
        if (c->quoi == 1) {
            index_fini(c);
            c->phase = P_ALBUMS;
            return section(c, LS_ARTALB);
        }
        for (unsigned k = 0; k < W->n; k++) {     /* les listes : ce que cette part a de meilleur */
            e = &W->e[k];
            if (e->rang == RIEN)
                continue;
            haut(W->top[L_PLUS], &W->nt[L_PLUS], 25, (e->h & 0xFFFFu) ? (e->h & 0xFFFFu) << 16 | e->jour : 0u, e->rang | (e->h & 0xFFFFu) << 16);
            if (e->n >= 3u && W->ajd && e->jour && W->ajd - e->jour >= 60u && W->ajd > e->jour)
                haut(W->top[L_PERDUS], &W->nt[L_PERDUS], 25, (uint32_t)e->n << 16 | e->jour, e->rang | (uint32_t)e->jour << 16);
        }
        W->n = 0;
        if (++W->part < W->parts) {
            c->phase = P_JOURNAL;
            return ouvre(c, 0);
        }
        {                                         /* puis ce que la bibliotheque a vu arriver */
            const lib_view_t *v = &g_lib_view[c->vol];
            char f[48];

            snprintf(f, sizeof f, "%s/%s.RT%c", v->dir, v->base, 'A' + v->slot);
            if (lr_open(&W->r, f, W->lu, LU))
                W->r.f = NULL;
            c->f[2] = W->r.f;
        }
        c->phase = P_AJOUTS;
        return 0;
    }
    if (!(e = titre_suivant(c, &p)))
        return p ? 0 : -1;
    if (c->quoi == 2)
        BITS[i / 8u] |= (uint8_t)(1u << i % 8u);
    if (e->rang == RIEN) {
        e->rang = (uint16_t)i;
        W->sn += e->n;
        W->ss += (uint32_t)e->n * lib_le16(p + 6);
    } else if (!e->x) {                           /* le meme sur deux albums : celui dont le dossier est dans le journal */
        fs_ref_t f;

        ref_get(p + 10, &f, c->vol);
        if (dossier_de(c, f.pclus) == e->h >> 24)
            e->rang = (uint16_t)i, e->x = 1;
    }
    return 0;
}

/* Une rangee des albums, puis des artistes : la somme de ses titres (ORDRE est par rang, elles aussi). */
static int u_groupes(cal_t *c)
{
    int art = c->phase == P_ARTISTES;
    uint32_t i = W->i++, a, b, n = 0, k0 = W->k;
    const uint8_t *p;

    if (i >= idx_rows(c->vol, art ? LS_ARTISTS : LS_ARTALB) || W->k >= W->nf) {
        c->phase = art ? P_JOURS : P_ARTISTES;
        if (!art)
            return section(c, LS_ARTISTS);
        trie(1);
        W->cel = -1;
        for (int m = 0; m < MUR_MAX; m++)
            W->mur[m].rang = RIEN;
        return ouvre(c, W->ici[c->per]);
    }
    if (!(p = lr_rec16(&W->r)))
        return -1;
    a = lib_le32(p + 2);
    b = a + (art ? lib_le32(p + 6) : lib_le16(p + 6));
    for (; W->k < W->nf; W->k++) {
        ent_t *e = &W->e[ORDRE[W->k]];

        if (e->rang >= b)
            break;
        if (e->rang < a)
            continue;
        n += e->n;
        if (!art)
            e->jour = (uint16_t)i;                /* (son meilleur jour a servi : maintenant, son album) */
    }
    if (n > 0xFFFFu)
        n = 0xFFFFu;
    if (art && p[16] == 15 && !memcmp(p + 17, "Various Artists", 15))
        return 0;                                 /* (personne) */
    haut(art ? W->art : W->alb, art ? &W->na : &W->nb, 3, n ? n << 16 | (W->k - k0) : 0u, i);
    return 0;
}

/* ---- le mur : la pochette la plus ecoutee de chaque jour ---- */

static void conclut(int genre)
{
    unsigned m = 0, vu = 99, n = 0;
    const case_t *mieux = NULL;

    for (int i = 0; i < W->nq; i++)
        if (W->q[i].n > m)
            m = W->q[i].n;
    if (genre == G_JOURS && m > 1u && m <= 3u)
        m--;                                      /* (a une ecoute pres, plutot celle qu'on a moins vue) */
    for (int i = 0; i < W->nq; i++) {
        unsigned v = 0;

        if (W->q[i].n < m)
            continue;
        for (int k = 0; k < MUR_MAX; k++)
            v += W->mur[k].rang != RIEN && W->mur[k].alb == W->q[i].alb;
        if (v < vu || (v == vu && W->q[i].n > n))
            vu = v, n = W->q[i].n, mieux = &W->q[i];
    }
    if (mieux && W->mur[W->cel].rang == RIEN)
        W->mur[W->cel] = *mieux;
    W->nq = 0;
}

static int u_jours(cal_t *c)
{
    const b_carte_t *b = &W->tete;
    ent_t *e;
    int k, i = 0, r = b->genre == G_SANS ? 0 : ligne(c);

    if (!r) {
        if (b->genre != G_SANS && W->cel >= 0)
            conclut(b->genre);
        for (int m = 0; m < b->nmur && b->genre == G_SANS; m++)
            W->mur[m].rang = W->e[ORDRE[m]].rang;
        c->phase = P_CARTES;
        W->carte = C_ARTISTE;
        W->k = 0;
        W->b.c.c = W->tete;
        if (!(c->f[1] = fs_open_write(RECAP_FICHIER))) {
            fs_mkdir(ENCORE_DOSSIER);
            c->f[1] = fs_open_write(RECAP_FICHIER);
        }
        return c->f[1] ? 0 : -1;
    }
    if (r < 2 || !W->xj || !dans(c->per) || !(e = trouve(cle())) || e->rang == RIEN)
        return 0;
    k = b->genre == G_JOURS ? (int)(W->xj - b->jour) : (int)mois_de(W->xj) - W->base;
    if (k < 0 || k >= b->nmur)
        return 0;
    if (k != W->cel) {
        if (W->cel >= 0)
            conclut(b->genre);
        W->cel = (int16_t)k;
    }
    while (i < W->nq && W->q[i].alb != e->jour)
        i++;
    if (i == NQ)
        return 0;
    if (i == W->nq)
        W->q[W->nq++] = (case_t){ e->jour, 0, e->rang };
    W->q[i].n++;
    return 0;
}

/* ---- les cartes : une ligne a la fois ---- */

static void joue(uint32_t rang)
{
    b_bloc_t *b = &W->b.c;

    if (b->nj < JOUE_MAX)
        b->joue[b->nj++][0] = (uint16_t)rang;
}

static int titre(cal_t *c, uint32_t rang, b_ligne_t *l, couv_t *q)
{
    lib_row_t r;

    if (rangee(c, LS_ALBTRK, rang, &r))
        return -1;
    if (l) {
        snprintf(l->t, sizeof l->t, "%.63s", r.s1);
        snprintf(l->s, sizeof l->s, "%.39s", r.s2);
    }
    pochette(&r.ref, q);
    return 0;
}

static int carte_finie(cal_t *c)
{
    if (W->b.c.c.nl && W->b.c.nj)                 /* (chaque carte se joue) */
        c->cartes |= (uint8_t)(1u << W->carte);
    if (ecrit(c, &W->b, BLOC))
        return -1;
    memset(&W->b, 0, sizeof W->b);
    W->b.c.c = W->tete;
    W->k = 0;
    W->carte = (uint8_t)((W->carte + 1) % C_N);
    if (W->carte == C_MOIS)
        c->phase = P_MUR;
    return 0;
}

static int u_cartes(cal_t *c)
{
    b_carte_t *b = &W->b.c.c;
    b_ligne_t *l = &b->u.l[W->k % 5u];
    uint32_t k = W->k++;
    lib_row_t r;

    switch (W->carte) {
    case C_ARTISTE:
        if (k >= W->na)
            break;
        if (rangee(c, LS_ARTISTS, W->art[k].rang | (uint32_t)W->art[k].val << 16, &r))
            return -1;
        snprintf(l->t, sizeof l->t, "%.63s", r.s1);
        l->n = (uint16_t)(W->art[k].score >> 16);
        l->plus = (uint16_t)W->art[k].score;
        b->nl++;
        for (unsigned i = 0, un = 0; i < W->nf && (!un || !k); i++) {
            uint32_t g = W->e[ORDRE[i]].rang;

            if (g < r.a || g >= r.a + r.b)
                continue;
            if (!k)
                joue(g);
            if (!un++ && titre(c, g, NULL, &l->c))
                return -1;
        }
        if (!k && c->per == PER_MOIS)
            snprintf(c->tete, sizeof c->tete, "%.30s", l->t);   /* (la legende du menu tient en 56 octets) */
        return 0;
    case C_TITRES:
        if (k >= 5u || k >= W->nf)
            break;
        joue(W->e[ORDRE[k]].rang);
        l->n = W->e[ORDRE[k]].n;
        b->nl++;
        return titre(c, W->e[ORDRE[k]].rang, l, &l->c);
    case C_ALBUMS:
        if (k >= W->nb)
            break;
        if (rangee(c, LS_ARTALB, W->alb[k].rang | (uint32_t)W->alb[k].val << 16, &r))
            return -1;
        snprintf(l->t, sizeof l->t, "%.63s", r.s1);
        snprintf(l->s, sizeof l->s, "%.39s", r.s2);
        l->n = (uint16_t)(W->alb[k].score >> 16);
        b->nl++;
        for (uint32_t i = 0; !k && i < r.b; i++)
            joue(r.a + i);
        {
            uint32_t un = r.a;

            if (rangee(c, LS_ALBTRK, un, &r))
                return -1;
            pochette_album(&r.ref, &l->c);
        }
        return 0;
    case C_RAPPEL:
        if (k || !W->rapn)
            break;
        joue(W->rap);
        l->n = W->rapn;
        l->plus = W->rapj;
        b->nl = 1;
        return titre(c, W->rap, l, &l->c);
    case C_HEURES: {
        unsigned i = k;                           /* une tranche par titre de cette heure-la */

        if (!k) {
            memcpy(b->u.heures.h, W->h, sizeof W->h);
            for (int h = 1; h < 24; h++)
                if (W->h[h] > W->h[b->hp])
                    b->hp = (uint8_t)h;
            b->nl = W->h[b->hp] > 0;
        }
        while (i < W->nf && !(W->e[ORDRE[i]].h >> b->hp & 1u))
            i++;
        if (!b->nl || i >= W->nf || W->b.c.nj >= 60u)
            break;
        W->k = i + 1u;
        joue(W->e[ORDRE[i]].rang);
        if (!b->u.heures.c[2].f.size && W->b.c.nj <= 12u) {
            couv_t q;

            if (titre(c, W->e[ORDRE[i]].rang, NULL, &q))
                return -1;
            for (int m = 0; m < 3 && q.f.size; m++) {
                if (b->u.heures.c[m].f.clus == q.f.clus && b->u.heures.c[m].f.size)
                    break;
                if (!b->u.heures.c[m].f.size) {
                    b->u.heures.c[m] = q;
                    break;
                }
            }
        }
        return 0;
    }
    }
    return carte_finie(c);
}

static int u_mur(cal_t *c)
{
    b_carte_t *b = &W->b.c.c;
    uint32_t k = W->k++;

    if (k < b->nmur)
        return W->mur[k].rang == RIEN ? 0 : titre(c, W->mur[k].rang, NULL, &b->u.mur[k]);
    for (unsigned i = 0; i < W->nf && i < JOUE_MAX; i++)
        joue(W->e[ORDRE[i]].rang);
    b->nl = 1;
    return carte_finie(c) ? -1 : 1;
}

/* ---- les listes ---- */

static int u_ajouts(cal_t *c)                     /* les derniers fichiers arrives : la date de chacun est dans le releve du rangement */
{
    const uint8_t *p = c->f[2] ? lr_rec_raw(&W->r) : NULL;

    if (p && p[0] == LIB_RAW_T) {
        haut(W->top[L_RECENTS], &W->nt[L_RECENTS], 50, lib_le32(p + 16) & 0x7FFFFFFFu, lib_le32(p + 8));
        return 0;
    }
    if (c->f[2])
        lr_close(&W->r);
    c->f[2] = NULL;
    if (!(c->f[1] = fs_open_write(LISTES_FICHIER))) {
        fs_mkdir(ENCORE_DOSSIER);
        if (!(c->f[1] = fs_open_write(LISTES_FICHIER)))
            return -1;
    }
    W->nf = 0;
    memset(W->cand, 0xFF, sizeof W->cand);
    c->phase = P_JAMAIS;
    return section(c, LS_ALBTRK);
}

static int met(cal_t *c, uint32_t rv)             /* un titre de plus dans le fichier */
{
    memcpy(W->b.o + W->plein, &rv, 4);
    W->plein += 4u;
    if (W->plein < BLOC)
        return 0;
    W->plein = 0;
    return ecrit(c, W->b.o, BLOC);
}

static int u_jamais(cal_t *c)
{
    uint32_t i = W->i++;
    top_t *t = W->top[L_RECENTS];
    const uint8_t *p;
    fs_ref_t f;

    if (i >= idx_rows(c->vol, LS_ALBTRK)) {
        unsigned n = 0;

        c->nl[L_JAMAIS] = (uint16_t)W->nf;
        for (unsigned k = 0; k < W->nt[L_RECENTS]; k++)
            if (t[k].score & 1u << 31)            /* (retrouve ; les autres ne sont plus la) */
                t[n++] = t[k];
        W->nt[L_RECENTS] = (uint16_t)n;
        for (unsigned a = 1; a < n; a++)          /* arrives dans la meme heure : dans l'ordre de l'album */
            for (unsigned b = a; b && ((t[b].score ^ t[b - 1].score) & 0x7FFFF800u) == 0 && t[b].rang < t[b - 1].rang; b--) {
                top_t x = t[b];

                t[b] = t[b - 1];
                t[b - 1] = x;
            }
        for (unsigned l = 0; l < 3; l++)
            for (unsigned k = 0; k < (c->nl[l] = W->nt[l]); k++) {
                uint32_t rv;

                if (l == L_RECENTS)
                    W->top[l][k].val = (uint16_t)(W->top[l][k].score >> 16 & 0x7FFFu);
                memcpy(&rv, &W->top[l][k].rang, 4);
                if (met(c, rv))
                    return -1;
            }
        if (W->plein && ecrit(c, W->b.o, W->plein))
            return -1;
        memset(&W->b, 0, sizeof W->b);
        W->k = W->i = 0;
        W->cel = 0;
        c->phase = P_MOSAIQUE;
        return 0;
    }
    if (!(p = lr_rec16(&W->r)))
        return -1;
    ref_get(p + 10, &f, c->vol);
    for (unsigned k = 0; k < W->nt[L_RECENTS]; k++) {
        uint32_t clus;

        memcpy(&clus, &t[k].rang, 4);
        if (!(t[k].score & 1u << 31) && clus == f.clus) {     /* (les dates FAT s'arretent en 2107 : le bit haut est libre jusqu'en 2044) */
            t[k].score |= 1u << 31;
            t[k].rang = (uint16_t)i;
            break;
        }
    }
    if (BITS[i / 8u] >> i % 8u & 1u)
        return 0;
    if (f.pclus != W->pclus && W->nf < 0xFFFFu) {
        for (int k = 0; k < 16; k++)
            if (W->cand[k] == RIEN) {
                W->cand[k] = (uint16_t)i;
                break;
            }
        W->pclus = f.pclus;
    }
    W->nf++;
    return met(c, i);
}

static int u_mosaique(cal_t *c)                   /* quatre pochettes differentes par liste ; W->cel : la liste, W->k : son titre, W->i : ses pochettes */
{
    couv_t *q = (couv_t *)(void *)W->b.o + W->cel * 4, x;
    unsigned l = (unsigned)W->cel, k = W->k++, g;

    g = l == L_JAMAIS ? k < 16u ? W->cand[k] : RIEN : k < W->nt[l] ? W->top[l][k].rang : RIEN;
    if (g == RIEN || W->i >= 4u) {
        W->k = W->i = 0;
        if (++W->cel < L_N)
            return 0;
        return ecrit(c, W->b.o, 16u * sizeof(couv_t)) ? -1 : 1;
    }
    if (titre(c, g, NULL, &x))
        return -1;
    for (unsigned m = 0; m < W->i; m++)
        if (q[m].f.clus == x.f.clus)
            return 0;
    if (x.f.size)
        q[W->i++] = x;
    return 0;
}

/* ---- une tranche ---- */

int cal_pas(cal_t *c, uint64_t fin)                /* (startup/ap_ovl.c en fait l entree du module) */
{
    static int (*const k[])(cal_t *) = { debut, u_journal, u_index, u_groupes, u_groupes, u_jours, u_cartes, u_mur, u_ajouts, u_jamais, u_mosaique };

    do {
        int r = 0, p = c->phase, n = p == P_DEBUT || p == P_CARTES || p == P_MUR || p == P_MOSAIQUE ? 1 : 16;

        while (n-- && !r && c->phase == p)
            r = k[p](c);
        if (r)
            return r;
    } while (lib_now_us() < fin && !lib_io_dirty());
    return 0;
}

