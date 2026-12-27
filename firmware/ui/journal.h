/*
 * journal.h -- Console : le journal des ecoutes. Une ligne de texte par titre ecoute, la plus ancienne en
 * premier : "AAAA-MM-JJ HH:MM:SS<tab>Artiste<tab>Titre<tab>/SD/Musique/...". Il se lit sur un ordinateur,
 * et se copie tel quel. Deux facons de le voir : en images (pg_journal), tout en texte (pg_releve).
 */
#ifndef CONSOLE_JOURNAL_H
#define CONSOLE_JOURNAL_H

#include "nav.h"
#include "langue.h"

#define JOURNAL_DOSSIER ENCORE_DOSSIER
#define JOURNAL_FICHIER JOURNAL_DOSSIER "/JOURNAL.TXT"
#define JOURNAL_SEUL 40           /* autant de titres sans une touche : plus personne n'ecoute, on ne note plus */

/* Tout passe par une entree : le code est dans un overlay (startup/ap_ovl.c ap_journal). */
enum { J_COUNT, J_ROW, J_ACT, J_ENTER, J_COUV, J_SAUT, J_TICK, J_OUVRE, J_NOTE, R_COUNT, R_ACT, R_ENTER, R_SAUT, R_TITRE };
int journal_op(int op, int i, void *a, void *b, void *c);
int ap_journal(int op, int i, void *a, void *b, void *c);

#endif
