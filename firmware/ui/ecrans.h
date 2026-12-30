/* ecrans.h -- Console : la lecture, et ce que les ecrans partagent (ecrans.c, reglages.c, lib_ui.c). */
#ifndef CONSOLE_ECRANS_H
#define CONSOLE_ECRANS_H

#include "nav.h"

/* Le titre en cours, pret a dessiner. */
typedef struct {
    uint32_t seq, pos, dur, ms;   /* pos, dur : secondes ; ms : la place exacte */
    fs_ref_t ref;
    char titre[96], artiste[64], album[64];
    couv_t couv;
    ligne_t l[3];                 /* le titre coupe pour l'ecran de lecture */
    uint8_t nl, police, favori, pause;
} lecture_t;
extern lecture_t g_lect;
void lecture_suit(void);          /* chaque tour : le titre, la place, le journal */
void lecture_oublie(void);        /* le titre en cours n'existe plus */
void lecture_carte_partie(void);

void lisible(char *s);            /* un nom coreen suivi de son nom latin entre parentheses : le second */
void court(char *album, const char *artiste);     /* "NewJeans 2nd EP 'Get Up'" : "Get Up" */

#define VOL_MAX 60                /* le son se lit de 0 a 60 : -60 a 0 dB */
int volume_cran(void);
extern uint32_t g_sommeil;        /* la musique s'arretera (time_ms) ; 0 : non */
void sommeil_tic(void);           /* aussi ecran eteint */

/* La lecture d'un titre demandee par un ecran : l'image d'abord, la musique au tour suivant. */
void np_play_fn(const char *nom, int (*fn)(void));
void ouvre_question(const page_t *p, int tuile, const char *l1, const char *l2);

/* np_extra.c : les paroles, coupees pour l'ecran */
#define PAR_BLOCS 8
typedef struct { int16_t n; uint8_t nl; int16_t y; const char *t; ligne_t l[3]; } bloc_t;   /* t : dans les paroles memes (np_extra.c s_ly) */
extern struct paroles { int16_t rang, de, nb; uint8_t chante; int32_t pos; bloc_t b[PAR_BLOCS]; } g_par;
int paroles_y(void);              /* 1 : ce titre en a (elles sont lues) */
int paroles_suit(int dt);         /* 1 : a redessiner */
int npx_paroles(int op, int dt);  /* les memes, dans leur overlay (np_extra.c) ; op 0 : y en a-t-il, 1 : la suite */

/* ui/journal.c */
void journal_note(void);          /* le titre en cours a ete ecoute */
extern uint8_t g_seul;            /* les titres ecoutes depuis la derniere touche (JOURNAL_SEUL) */
extern const page_t pg_journal, pg_releve;

/* reglages.c */
void ouvre_reglages(int groupe);
#endif
