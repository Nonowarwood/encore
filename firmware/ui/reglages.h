/*
 * reglages.h -- Console : les reglages. Leur code est dans un overlay (startup/ap_ovl.c ap_reg) : tout passe
 * par une entree, et les ecrans (page_t), toujours en memoire, l'appellent.
 */
#ifndef CONSOLE_REGLAGES_H
#define CONSOLE_REGLAGES_H

#include "nav.h"

enum { G_SON, G_AFFICHAGE, G_BT, G_USB, G_BATTERIE, G_TOUCHES, G_HORLOGE, G_SYSTEME, G_LANGUE, G_N };
void ouvre_reglages(int groupe);

enum { RG_SET_ROW, RG_SET_ACT, RG_G_COUNT, RG_G_ROW, RG_G_ACT, RG_G_TITRE, RG_C_COUNT, RG_C_ROW, RG_C_ACT, RG_C_TITRE,
       RG_C_ENTER, RG_L_ACT, RG_L_DRAW, RG_L_ENTER, RG_L_TITRE, RG_T_ACT, RG_T_DRAW, RG_T_ENTER, RG_E_ACT, RG_E_DRAW,
       RG_D_ACT, RG_D_DRAW, RG_D_ENTER, RG_A_COUNT, RG_A_ROW, RG_P_ROW, RG_R_ACT, RG_H_ROW, RG_H_ACT,
       RG_F_ACT, RG_F_DRAW, RG_F_ENTER, RG_FOND };
int reg_op(int op, int i, void *a, void *b);
int ap_reg(int op, int i, void *a, void *b);

/* Les fichiers d'egaliseur pour casque (ui/eq_page.c les liste, GILB/EQ/) */
#define HP_MAX 12
extern char g_hp_noms[HP_MAX][24];
extern uint8_t g_hp_n, g_hp_ici;

extern const page_t pg_bt, pg_fonds;
#endif
