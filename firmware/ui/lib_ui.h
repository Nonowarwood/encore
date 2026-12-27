/* lib_ui.h -- Console : ce que la bibliotheque (lib_ui.c, son overlay) donne aux autres ecrans. */
#ifndef CONSOLE_LIB_UI_H
#define CONSOLE_LIB_UI_H

#include "nav.h"

enum { LIBV_ALBUMS, LIBV_ARTISTES, LIBV_TITRES, LIBV_FAVORIS, LIBV_LISTES, LIBV_GENRES, LIBV_ANNEES, LIBV_HASARD, LIBV_BILAN, LIBV_JOURNAL };
void lib_ouvre(int quoi);
void lib_compte(int quoi, char *o, int cap);      /* "129 albums" */
void lib_etagere_suit(void);                      /* l'etagere se met sur l'album en cours */
int sans_numero(const char *nom, int fichier, char *out, int cap);

/* Une seule entree dans l'overlay (startup/ap_ovl.c ap_lib_home). LH_COUNT .. LH_VIDE : l'etagere. */
enum { LH_COUNT, LH_ROW, LH_ACT, LH_ENTER, LH_TICK, LH_COUV, LH_SAUT, LH_VIDE,
       LH_OUVRE, LH_COMPTE, LH_SUIT,
       LH_CHEMIN,                                 /* a : un chemin ; b : son fs_ref_t ; c : son genre (int *) : 0, -1 */
       LH_CHEMIN_LU,                              /* a : le chemin du titre en cours, i octets : 0, -1 */
       LH_FAVORI,                                 /* a, b, c : chemin, titre, artiste ; ajoute ou retire */
       LH_FILE,                                   /* i titres, donnes par a (get) : le code de player_open_list */
       LH_RELIRE, LH_SOURCE };                    /* tout relire ; la musique de la carte ou de la memoire (i < 0 : dire) */
int lib_ui_home(int op, int i, void *a, void *b, void *c);
int ap_lib_home(int op, int i, void *a, void *b, void *c);

/* entre les fichiers de l'overlay (lib_ui.c, lib_bilan.c) */
int lib_ui_vol(void);                             /* la musique qu'on montre : 1 la carte, 0 la memoire */
void play_auto(int f, uint32_t first, uint32_t n, uint32_t at, const char *name);   /* comptes.h : 1 RECAP, 2 LISTS */
extern const page_t pg_bilan;

extern const page_t pg_explorer;
extern const keydef_t k_tuiles_t[];
extern const char *const k_modes[4];

#endif
