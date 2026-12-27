/* Fabrique par outils/glyphes.mjs : les dessins des tuiles (50, 36 et 20 pixels, serres : ui/dessin.c glyphe). */
#ifndef CONSOLE_TUILES_H
#define CONSOLE_TUILES_H

#include <stdint.h>

enum {
    TU_ENCOURS,
    TU_ALBUMS,
    TU_ARTISTES,
    TU_TITRES,
    TU_FAVORIS,
    TU_JOURNAL,
    TU_HASARD,
    TU_REGLAGES,
    TU_EXPLORER,
    TU_LISTES,
    TU_GENRES,
    TU_ANNEES,
    TU_DOSSIERS,
    TU_SON,
    TU_AFFICHAGE,
    TU_BLUETOOTH,
    TU_USB,
    TU_BATTERIE,
    TU_TOUCHES,
    TU_HORLOGE,
    TU_SYSTEME,
    TU_FILE,
    TU_ALERTE,
    TU_MARCHE,
    TU_CADENAS,
    TU_LUNE,
    TU_AJOUTER,
    TU_LETTRE,
    TU_COCHE,
    TU_REPETE,
    TU_CASQUE,
    TU_CARTE,
    TU_MAJ,
    TU_SUIVANT,
    TU_RETIRER,
    TU_CRAYON,
    TU_AVANCE,
    TU_PAROLES,
    TU_PUCE,
    TU_VOLUME,
    TU_LANGUE,
    TU_BILAN,
    TU_ETOILE,
    TU_N,
    TU_AUCUNE = 255
};
enum { PT_COEUR, PT_NOTE, PT_SON, PT_BLUETOOTH, PT_CADENAS, PT_LUNE, PT_ECLAIR, PT_CHEVRON, PT_PAUSE, PT_CASQUE, PT_N };   /* sans tuile, a leur taille */
typedef struct { uint8_t x, y, w, h; uint32_t off; } glyphe_tuile_t;
extern const glyphe_tuile_t *g_tuiles, *g_petits;   /* ui/dessin.c d_donnees : trois tailles par tuile */
extern const uint8_t *g_tuiles_px;

#endif
