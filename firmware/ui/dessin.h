/*
 * dessin.h -- Console : le dessin. Un seul morceau de code rejoue l'ecran, bande par bande (16 rangees),
 * a partir de l'etat de l'interface : rien n'est garde en memoire d'image (drivers/display.h, op "custom").
 * Tout est en nombres entiers. Les opacites vont de 0 a 32, les places sont en pixels.
 */
#ifndef CONSOLE_DESSIN_H
#define CONSOLE_DESSIN_H

#include <stdint.h>
#include "services/fs.h"
#include "tuiles.h"

#define LARG 320
#define HAUT 170
#define RGB(r, g, b) ((uint16_t)((((r) * 31 + 127) / 255) << 11 | (((g) * 63 + 127) / 255) << 5 | (((b) * 31 + 127) / 255)))
#define HEX(n) RGB((n) >> 16 & 255, (n) >> 8 & 255, (n) & 255)

#define BLANC  HEX(0xf7f7f7)
#define GRIS   HEX(0xa8a8a8)
#define SOMBRE HEX(0x757575)
#define BLEU   HEX(0x6fd3ff)
#define ROSE   HEX(0xff6a8b)

/* ---- les lettres (ui/donnees.bin, fabrique par outils/donnees.py) ---- */
typedef struct { uint16_t code, off; int8_t gx, gy; uint8_t av, w, h; } lettre_t;   /* dix octets : donnees.py */
typedef struct { uint8_t haut; uint16_t n; const lettre_t *k; const uint8_t *b; } police_t;
extern police_t P_s28, P_s20, P_s17, P_s14, P_f15, P_f13, P_f12;
int d_donnees(const uint8_t *bloc, uint32_t n);                /* au demarrage : 0, ou -1 (rien a dessiner) */
void d_monde(uint32_t ou, uint8_t *ram, uint32_t n);          /* les autres ecritures : le module (son secteur), et de la memoire */
const lettre_t *monde(int c, int grand);                       /* NULL : pas de telle lettre */

/* ---- les pochettes : un fichier .565 (ui/pochettes.h) ---- */
typedef struct { fs_ref_t f; uint16_t vif; } couv_t;       /* f.size 0 : pas de pochette */

/* ---- le crayon ---- */
typedef struct { int16_t x0, y0, x1, y1, ox, oy; } plume_t;    /* la coupe (x1, y1 exclus) et le decalage */
void d_bande(const void *band);                                /* (display_band_t : la bande a remplir) */
plume_t d_decale(int x, int y);                                /* rend l'etat d'avant, pour d_remet */
plume_t d_coupe(int x, int y, int w, int h);
void d_remet(plume_t p);
int d_visible(int y, int h);                                   /* une rangee de y .. y + h - 1 est dans la bande */

int d_large(int x, int w);                                     /* pareil, en colonnes */

uint16_t mele(uint16_t d, uint16_t s, unsigned a);             /* d vers s, a sur 32 */
int entre(int a, int b, int k);                                /* a .. b, k sur 1024 */
int sort1024(int k);                                           /* 1 - (1 - k)^4, sur 1024 */
int isin1024(int a);                                           /* sinus, a en 1/1024 de tour, sur 1024 */
uint32_t racine(uint32_t n);

void d_rect(int x, int y, int w, int h, uint16_t c, unsigned a);
void d_fond(uint32_t haut, uint32_t bas);                      /* tout l'ecran, degrade trame (0xRRGGBB) */
/* Le fond d'ecran : une image de CONSOLE/FONDS (outils/fonds.py). Rien n'en reste en memoire que seize rangees et ses
 * couleurs, au bout de la fenetre des lettres. Fichier : 512 octets ("FND1", puis 128 couleurs a l'octet 256), puis
 * 176 rangees de 320 numeros de couleur (les six dernieres se repetent : tout se lit par huit rangees, cinq secteurs). */
#define FOND_RAM 5632u                    /* deux fois huit rangees, les couleurs, les memes assombries (donnees.py FENETRE) */
#define FOND_COULEURS 128
#ifdef RECHORD_SIM
extern uint32_t g_fond_ram[FOND_RAM / 4u];
#define FOND_T ((uint8_t *)g_fond_ram)
#else
extern uint8_t __fond_ram[];                                   /* firmware_ap.ld */
#define FOND_T __fond_ram
#endif
extern struct fond { fs_ref_t f; int16_t la[2], clair; } g_fond;   /* f.size 0 : aucun ; la : les rangees en memoire, par huit */
int d_fond_image(void);                                        /* 0 : pas d'image, ou illisible (un disque USB) */
void d_fond_clair(int k);                                      /* ses couleurs, k sur 32 */
void d_rond2(int x, int y, int w, int h, int r2, uint16_t c, unsigned a);   /* r2 : le rayon en demi-pixels */
#define d_rond(x, y, w, h, r, c, a) d_rond2(x, y, w, h, 2 * (r), c, a)
void d_rond_arc(int x, int y, int w, int h, int r);            /* rempli des couleurs du logo, de gauche a droite */
void d_anneau(int x, int y, int w, int h, int r, int e, int c, unsigned a);  /* c < 0 : les couleurs du logo */
uint16_t arc(int k);                                           /* 0 .. 64 : cyan, bleu, violet, rose */
void d_image(const couv_t *p, int x, int y, int t, int r, unsigned a);
extern uint8_t g_esquisse;
void d_oublie(void);                                           /* les morceaux gardes ne valent plus rien */
void d_tuile(int id, int x, int y, int t, unsigned a);         /* centree en (x, y) */
void d_glyphe(int id, int x, int y, int t, uint16_t c, unsigned a);   /* le dessin seul, centre */

void d_petit(int id, int x, int y, uint16_t c, unsigned a);   /* PT_* : un pictogramme, son coin en (x, y) */

int largeur(const police_t *p, const char *s, int n);          /* n octets, -1 : tout */
/* pose 0 : part de x, 1 : au milieu, 2 : finit en x. max 0 : pas de limite, sinon coupe avec trois points. */
int d_texte(const police_t *p, int x, int y, const char *s, uint16_t c, int max, int pose, unsigned a);
int d_texte_n(const police_t *p, int x, int y, const char *s, int n, const char *fin, uint16_t c, int pose, unsigned a);
/* Un titre trop long defile tout seul (t : ms depuis qu'il est la) ; sinon il se pose. */
void d_defile(const police_t *p, int x, int y, const char *s, uint16_t c, int max, uint32_t t, int pose, unsigned a);
extern struct defile { int16_t x, y, w, on; } g_defile;        /* le dernier titre qui defile */

typedef struct { uint16_t o; uint8_t n, fin; } ligne_t;        /* fin : 0, '-', ou 1 pour trois points */
int lignes(const police_t *p, const char *s, int max, int nmax, ligne_t *l, int *coupee);
void d_ligne(const police_t *p, int x, int y, const char *s, const ligne_t *l, uint16_t c, int pose, unsigned a);

/* la premiere lettre, sans accent, en capitale ; '#' pour le reste */
int initiale(const char *s);
int utf8(const char **s);

#endif
