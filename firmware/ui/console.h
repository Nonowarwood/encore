/*
 * console.h -- Console : ce que l'ecran montre et comment il bouge (voir nav.h pour la navigation).
 */
#ifndef CONSOLE_CONSOLE_H
#define CONSOLE_CONSOLE_H

#include "nav.h"

/* Une ligne prete a dessiner. */
typedef struct {
    int16_t i;                    /* son rang, -1 : vide */
    uint16_t num, flags, id;
    uint8_t icon;
    char t[96], v[56];                    /* (nav.h row_t value ; une lettre coreenne prend trois octets) */
    couv_t c;                     /* l'etagere : sa pochette */
} rc_t;

/* Le journal en texte : seize lignes par page. */
typedef struct { uint16_t hm, e; uint8_t n, joue; char t[52]; } ligne_j;
#define PAR_PAGE 16

/* Un ecran tel qu'il est montre : de quoi le redessiner pendant qu'il s'en va. */
typedef struct {
    const page_t *p;
    int16_t arg, cur, n;
    int32_t pos, v;               /* la place du defilement, 1/65536 de ligne, et sa vitesse */
    uint32_t choisi;              /* depuis quand cette ligne est choisie */
    uint8_t tuile;                /* l'en-tete */
    char titre[72], plus[32];
    couv_t couv;                  /* la pochette de la ligne choisie, ses legendes */
    char l1[LEGENDE], l2[LEGENDE];
    int16_t couv_i;               /* a quelle ligne elle est, -1 : a chercher */
    union { rc_t c[8]; struct { ligne_j l[PAR_PAGE]; char a[8][32]; uint8_t nl, k, sur; } j; } u;
} vue_t;
extern vue_t *g_vue;              /* l'ecran ouvert */
extern vue_t *g_trace;            /* celui qu'on dessine (l'ancien, pendant un passage) */
extern uint8_t g_sans;            /* pas sa grande pochette : elle voyage */

void console_init(void);
void console_passe(int sens);     /* l'ecran ouvert devient l'ancien ; g_vue est a remplir */
void console_entree(void);        /* le premier ecran glisse a sa place, sans ancien (ui/demarrage.c) */
void console_nouveau(void);       /* rien a montrer d'avant (reveil, demarrage) */
void console_tic(uint32_t now);   /* les animations, chaque tour ecran allume */
void console_dessine(void);
int console_adieu(const char *mot);  /* le logo et un mot, tout de suite (extinction) ; 0 : pas de lettres */
void console_mot(const char *s, int tone, uint32_t ms);
void console_volume(void);        /* la bulle du volume */
void console_lettre(const char *s);           /* "" : rien */
void console_change(void);        /* a redessiner */
int console_bouge(void);          /* une animation est en cours */
void vue_vide(vue_t *v);          /* ses lignes sont a relire */

void c_tuile(const couv_t *p, int x, int y, int t, int r, int sur, unsigned a);   /* une pochette, son contour */
void c_barres(int x, int y);      /* les petites barres : ca joue */
void c_jauge(int x, int y, int w, int h, int plein, uint16_t fond);
void c_pastille(int x, int y, int w, int h);  /* la ligne choisie */
void fmt_temps(char *o, int cap, uint32_t s);
extern uint8_t g_niveaux[24];     /* 0 .. 255, l'oreille */

/* ui/rythme.c : le son que l'on entend, en 24 bandes */
int rythme_mesure(uint8_t *n24);  /* 0 : rien ne joue */

#endif
