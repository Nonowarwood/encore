/*
 * langues.c -- ENcore : la table des textes (langue.h), et ce qui se dit autrement d'une langue a l'autre : les
 * nombres, les dates. Une table par langue dans l'image (modules m_en, m_fr...), une seule en memoire.
 */
#include <stdio.h>
#include <string.h>

#include "langue.h"
#include "services/config.h"
#include "services/log.h"
#include "services/modules.h"

#ifdef RECHORD_SIM
#include <stdlib.h>
#include "dessin.h"
char g_mots[MOTS_PLACE] __attribute__((aligned(4)));

/* LARGEURS=1 : la largeur de chaque texte dans chaque police (outils/largeurs.py verifie que tout tient) */
static void mesure(const char *nom)
{
    static const police_t *const p[] = { &P_f12, &P_f13, &P_f15, &P_s14, &P_s17, &P_s20 };

    for (unsigned i = 4; getenv("LARGEURS") && i < MOTS_N; i++)
        if (!g_mots[i - 1] && g_mots[i]) {
            fprintf(stderr, "LARGEUR %s %u", nom, i);
            for (unsigned k = 0; k < sizeof p / sizeof p[0]; k++)
                fprintf(stderr, " %d", largeur(p[k], MOTS + i, -1));
            fprintf(stderr, "\n");
        }
    for (int m = 0, j = 0; getenv("LARGEURS") && m < 12; j = (j + 1) % 7, m += !j) {      /* les dates du journal */
        char o[64];

        date_dite(o, sizeof o, MOT_DATE_LONG, j, 28, m, 0);
        fprintf(stderr, "DATE %s long %d %s\n", nom, largeur(&P_s14, o, -1), o);
        date_dite(o, sizeof o, MOT_DATE_SHORT, j, 28, m, 0);
        fprintf(stderr, "DATE %s court %d %s\n", nom, largeur(&P_s14, o, -1), o);
    }
}
#endif
uint8_t g_langue_la;

typedef char mots_tiennent[MOTS_N <= MOTS_PLACE ? 1 : -1];

int langue_charge(int l)
{
    static const char k[LG_N][3] = LANGUES_CLES;
    uint32_t signe;
    char nom[8];
    int n;

    if ((unsigned)l >= LG_N)
        l = 0;
    if (g_langue_la == l + 1)
        return 0;
    for (;; l = 0) {
        snprintf(nom, sizeof nom, "m_%s", k[l]);
        n = module_load(nom, (void *)MOTS, MOTS_PLACE);
        memcpy(&signe, MOTS, 4);
        g_langue_la = (uint8_t)(n == (int)MOTS_N && signe == MOTS_SIGNE ? l + 1 : 0);
        if (g_langue_la) {
#ifdef RECHORD_SIM
            mesure(k[l]);
#endif
            return 0;
        }
        log_printf("langue %s: %d", nom, n);
        if (!l)
            break;
    }
    memset((void *)MOTS, 0, MOTS_N);                      /* (rien, plutot que n'importe quoi) */
    return -1;
}

void nombre_dit(char *o, int cap, unsigned n, const char *un, const char *des)
{
    snprintf(o, (unsigned)cap, MOT_COUNT, n, (g_langue_la == LG_FR + 1 ? n > 1u : n != 1u) ? des : un);
}

/* Le nom numero n de "janvier|fevrier|..." */
static int nom_dit(char *o, int cap, const char *l, int n)
{
    int k = 0;

    for (; n > 0 && *l; l++)
        n -= *l == '|';
    while (k < cap - 1 && l[k] && l[k] != '|')
        o[k] = l[k], k++;
    o[k] = 0;
    return k;
}

void date_dite(char *o, int cap, const char *f, int semaine, int jour, int mois, int an)
{
    char *fin = o + cap;

    for (*o = 0; *f && o + 1 < fin; f++) {
        if (*f != '$') {
            *o++ = *f;
            *o = 0;
            continue;
        }
        switch (*++f) {
        case 's': o += nom_dit(o, (int)(fin - o), MOT_DAYS, semaine); break;
        case 'k': o += nom_dit(o, (int)(fin - o), MOT_DAYS_SHORT, semaine); break;
        case 'm': o += nom_dit(o, (int)(fin - o), MOT_MONTHS, mois); break;
        case 'c': o += nom_dit(o, (int)(fin - o), MOT_MONTHS_SHORT, mois); break;
        case 0: return;
        default:
            snprintf(o, (unsigned)(fin - o), *f == 'e' && jour == 1 ? "%uer" : "%u", (unsigned)(*f == 'a' ? an : jour));
            o += strlen(o);
        }
    }
}
