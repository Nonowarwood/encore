/*
 * comptes.h -- Console : ce que le journal des ecoutes donne une fois compte : le Bilan (six cartes, chacune se joue)
 * et les listes qui se remplissent toutes seules.
 *
 * Trois morceaux : ui/comptes.c compte (module ov_cal, par tranches, dans la memoire de travail de la bibliotheque),
 * ui/cartes.c dessine (module ov_bil), ui/lib_bilan.c tient les ecrans et dit quand compter. Le resultat est dans deux
 * petits fichiers, jamais en memoire : RECAP.TMP (une carte par bloc) et LISTS.TMP (des rangs de titres, puis quatre
 * pochettes par liste). Aucun mot n'y est ecrit : la langue peut changer, les comptes restent.
 */
#ifndef CONSOLE_COMPTES_H
#define CONSOLE_COMPTES_H

#include <stdint.h>

#include "dessin.h"
#include "langue.h"

#define RECAP_FICHIER  ENCORE_DOSSIER "/RECAP.TMP"
#define LISTES_FICHIER ENCORE_DOSSIER "/LISTS.TMP"

enum { C_MOIS, C_ARTISTE, C_TITRES, C_ALBUMS, C_RAPPEL, C_HEURES, C_N };
enum { PER_MOIS, PER_DERNIER, PER_ANNEE, PER_TOUT, PER_N, PER_AUTO = 255 };
enum { L_PLUS, L_RECENTS, L_PERDUS, L_JAMAIS, L_N };
enum { G_JOURS, G_MOIS, G_ANNEE, G_SANS };        /* le mur : une case par jour, par mois, les douze mois, sans dates */

#define FIN_ANIM 1700                             /* ms : une carte a fini de se poser */
#define MUR_MAX  33
#define JOUE_MAX 100                              /* ce qu'une carte lance au plus */

typedef struct { char t[64], s[40]; couv_t c; uint16_t n, plus; } b_ligne_t;
typedef struct {
    uint32_t minutes;
    uint16_t n, nt, jour;                         /* ecoutes, titres (0 : trop pour les compter), le premier jour (depuis 2000) */
    uint8_t genre, nmur, hp, nl, per;             /* G_*, ses cases ; l'heure de pointe ; les lignes de cette carte ; PER_* */
    union {
        couv_t mur[MUR_MAX];
        b_ligne_t l[5];                           /* n : ecoutes ; plus : l'artiste : ses titres, le rappel : son jour */
        struct { couv_t c[3]; uint16_t h[24]; } heures;
    } u;
} b_carte_t;                                      /* lu dans g_vue->u */
typedef struct { b_carte_t c; uint32_t nj; uint16_t joue[JOUE_MAX][2]; } b_bloc_t;   /* joue : le rang (ALBTRK), une valeur */
#define BLOC 1536u
#define BLOC_DE(carte) (((carte) + 5u) % 6u * BLOC)      /* le mois est ecrit le dernier */

/* L'etat, toujours en memoire (ui/lib_bilan.c). */
typedef struct {
    uint8_t quoi, phase;                          /* 0 : rien, 1 : le Bilan, 2 : les listes ; ou on en est */
    uint8_t per, vol, cartes, bon;                /* la periode ; le volume compte ; les cartes qu'il y a ; bon : 1 le Bilan, 2 les listes */
    uint8_t attend;                               /* l'ecran du Bilan attend ses comptes : 1, et 2 quand il le dit */
    uint16_t np[PER_N], nl[L_N];                  /* les ecoutes de chaque periode, les titres de chaque liste */
    uint16_t jour[2], debut;                      /* le jour des comptes : [Bilan, listes] ; le premier jour note */
    uint32_t taille[2], gen;                      /* la taille du journal alors ; g_lib.changed */
    uint16_t fois[2];                             /* combien de fois chaque fichier a ete refait : ce qu'on en avait lu ne vaut plus */
    struct fs_file *f[3];                         /* le journal, le resultat, les titres : fermes par comptes_ferme */
    char tete[40];                                /* l'artiste du mois */
} cal_t;

typedef struct { int (*pas)(cal_t *c, uint64_t fin); } cal_api_t;            /* 0 : encore, 1 : fini, -1 : rate */
/* Le module des cartes (ui/cartes.c), et l'ecran de Renommer (lib_ui.c), qui y a trouve de la place. bil() le charge. */
enum { BIL_MONTRE, BIL_DESSINE, BIL_ACT,          /* l'ecran du Bilan ; montre, i : avec l'astuce ; act, n : l'action */
       BIL_PERIODE, BIL_CHOISIT,                  /* sa periode : la ligne i (a : row_t), et la prendre */
       BIL_LEGENDE,                               /* ce qu'une liste (i) dit d'un titre dont la valeur est n ; a : LEGENDE octets */
       BIL_TXT_DRAW, BIL_TXT_ACT, BIL_TXT_ENTER };
typedef struct { int (*entre)(int quoi, int i, void *a, int n); } bil_api_t;
int bil(int quoi, int i, void *a, int n);

/* ui/lib_bilan.c, dans l'overlay de la bibliotheque */
int comptes_veut(void);                           /* il y a de quoi compter, et l'index est la (services/lib_job.c) */
int comptes_pas(void);                            /* une tranche ; 1 : fini, ou rate */
void comptes_ferme(void);                         /* le tampon ou un disque s'en va : tout recommencer */
void comptes_demande(int quoi, int per);
int comptes_bons(int quoi);                       /* 1 : rien n'a change depuis */
void bilan_dit(char *o, int cap);                 /* la legende du menu */
extern cal_t g_cal;
void lib_ui_txt(int quoi, int a);                 /* lib_ui.c, pour le module des cartes */

#endif
