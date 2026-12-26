/*
 * pochettes.h -- Console : les pochettes. Un fichier .565 par album ("cover.565"), ou par titre quand il a la
 * sienne ("<nom du fichier>.565") : les sept tailles a la suite, en RGB565, puis 16 octets dont la couleur
 * vive (outils/carte.py les fabrique sur le Mac). L'ecran les lit dans leur fichier, sans memoire.
 */
#ifndef CONSOLE_POCHETTES_H
#define CONSOLE_POCHETTES_H

#include "dessin.h"

#define POC_TAILLES 7
#define POC_COTES { 170, 146, 112, 104, 78, 40, 28 }
#define POC_PIXELS 164088u
#define POC_OCTETS (POC_PIXELS + 16u)

/* La pochette du titre t (son dossier est parcouru, le resultat garde) ; vide : size 0. */
void pochette(const fs_ref_t *t, couv_t *out);
/* Celle de l'album de t : l'image du dossier, meme si t a la sienne. */
void pochette_album(const fs_ref_t *t, couv_t *out);
void pochettes_oublie(void);          /* la carte a change */

#endif
