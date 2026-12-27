/*
 * langue.h -- ENcore : les mots, dans la langue choisie (Reglages, Langue).
 *
 * Tous les textes sont dans une table de la fenetre des lettres, MOTS (firmware_ap.ld __mots), et MOT_SETTINGS est
 * l'adresse d'un texte de cette table. Elle est la meme dans toutes les langues : en changer, c'est lire une autre
 * table par-dessus (ui/langues.c). Les textes sont dans ui/langues/, la table vient de tools/langues.py.
 */
#ifndef ENCORE_LANGUE_H
#define ENCORE_LANGUE_H

#include <stdint.h>

#include "drivers/board.h"

#ifdef RECHORD_SIM
extern char g_mots[];
#define MOTS ((const char *)g_mots)
#else
extern const char __mots[];
#define MOTS (__mots)
#endif
#define MOTS_PLACE 9728u                             /* firmware_ap.ld, __mots .. __fond_ram */
#include "mots.h"

extern uint8_t g_langue_la;                          /* la langue de la table, plus un ; 0 : pas de table */
#define SECOURS(mot, simple) (g_langue_la ? (mot) : (simple))   /* des ecrans qui servent aussi quand rien ne va */
int langue_charge(int langue);                       /* LG_* ; -1 : les textes sont illisibles (il n'y en a plus) */
/* "12 titres" : au singulier ou au pluriel, comme on compte dans la langue */
void nombre_dit(char *o, int cap, unsigned n, const char *un, const char *des);
/* Une date. forme : $s le jour de la semaine (0 : samedi), $k en court, $d le jour, $e le jour en francais (1er), $m le mois (0 : janvier),
 * $c en court, $a l'annee ; le reste s'ecrit tel quel. */
void date_dite(char *o, int cap, const char *forme, int semaine, int jour, int mois, int an);


#define ENCORE_PUBLIC 1
#ifndef ENCORE_MONDE
#define ENCORE_MONDE 1                               /* les autres ecritures, lues dans l'image (ui/monde.c) */
#endif

#define ENCORE_VERSION "1.1"
#define ENCORE_DOSSIER "/Internal/ENCORE"            /* le journal, et les fonds d'ecran dans : */
#define ENCORE_FONDS "WALLPAPERS"
#define ENCORE_CACHE "ENCORE"
#define CLES_COULEURS { "retro", "pastel", "lightstick", "stickers" }   /* GILB.TXT, icones= */
#define NOMS_COULEURS { MOT_RETRO, "Pastel", "Lightstick", MOT_STICKERS }

#if BOARD == BOARD_8G                                /* les fichiers de chaque modele : la mise a jour, l'officiel */
#define MISE_A_JOUR "HIFIEC*.IMG"
#define OFFICIELLE "HIFIEC40.IMG"
#else
#define MISE_A_JOUR "MINIV*.IMG"
#define OFFICIELLE "MINIV380.IMG"
#endif

#endif
