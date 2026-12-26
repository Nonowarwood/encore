/*
 * langue.h -- ENcore : les mots, en francais ou en anglais (make LANGUE=fr|en : l'image n'en contient qu'un).
 */
#ifndef ENCORE_LANGUE_H
#define ENCORE_LANGUE_H

#include "drivers/board.h"

#ifdef LANGUE_EN
#define L(fr, en) en
#else
#define L(fr, en) fr
#endif


#define ENCORE_PUBLIC 1
#ifndef ENCORE_MONDE
#define ENCORE_MONDE 1                               /* les autres ecritures, lues dans l'image (ui/monde.c) */
#endif

#define ENCORE_VERSION "1.0"
#define ENCORE_DOSSIER "/Internal/ENCORE"            /* le journal, et les fonds d'ecran dans : */
#define ENCORE_FONDS "WALLPAPERS"
#define ENCORE_CACHE "ENCORE"
#define CLES_COULEURS { "retro", "pastel", "lightstick", "stickers" }   /* GILB.TXT, icones= */
#define NOMS_COULEURS { L("Rétro", "Retro"), "Pastel", "Lightstick", L("Autocollants", "Stickers") }

#if BOARD == BOARD_8G                                /* les fichiers de chaque modele : la mise a jour, l'officiel */
#define MISE_A_JOUR "HIFIEC*.IMG"
#define OFFICIELLE "HIFIEC40.IMG"
#else
#define MISE_A_JOUR "MINIV*.IMG"
#define OFFICIELLE "MINIV380.IMG"
#endif

#endif
