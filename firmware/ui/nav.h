/*
 * nav.h -- Console : la pile des ecrans, les listes et les touches.
 *
 * Un ecran (page_t) est une donnee constante : son nom, son genre, sa table de touches et ses fonctions.
 * nav.c tient la pile, le curseur et les gestes ; console.c dessine et anime. Les listes adressent leurs
 * lignes par rang ; row() les remplit, une a la fois, juste avant qu'elles paraissent.
 */
#ifndef CONSOLE_NAV_H
#define CONSOLE_NAV_H

#include <stdint.h>

#include "services/input.h"
#include "dessin.h"

/* Les touches de la bascule, avant le reglage (Reglages > Touches) : KEY_LIST_UP recule dans une liste,
 * KEY_VOL_UP monte le son ou une valeur, avance dans la musique. nav_kmap() en fait VOL+ ou VOL-. */
#define KEY_LIST_UP 0x40
#define KEY_LIST_DN 0x41
#define KEY_VOL_UP  0x42
#define KEY_VOL_DN  0x43
int nav_kmap(int k);

/* ---- les actions ---- */
enum {
    A_NONE = 0,
    A_UP, A_DOWN,                 /* le curseur d'une liste */
    A_OPEN, A_OPEN_HOLD,          /* lecture sur la ligne choisie : appui, appui tenu */
    A_BACK, A_HOME,               /* un ecran en arriere, l'etagere */
    A_NP,                         /* l'ecran de lecture, si un titre est charge */
    A_MENU, A_OPTIONS,            /* le menu, les options de l'ecran */
    A_VOL_UP, A_VOL_DN,           /* une valeur (egaliseur, reglage), le volume du DAC USB */
    A_PLAY, A_FAV, A_PREV, A_NEXT, A_PAROLES,       /* l'ecran de lecture */
    A_CANCEL, A_DONE, A_DEFAULT,  /* les reglages */
    A_SAFE,                       /* une question quittee : la reponse sans risque */
    A_PLAY_HOLD, A_PLAY_END, A_END, A_NOP,          /* la session DAC USB */
    A_VUE                         /* le journal : images ou texte */
};
typedef struct { uint8_t key, gest, act; } keydef_t;

/* ---- les lignes ---- */
enum { R_CHEV = 1, R_OFF = 2, R_RADIO = 4, R_ON = 8, R_PLAYING = 16, R_NUM = 32, R_JOUR = 64, R_HEURE = 128 };
#define NO_ICON 0xFF
typedef struct {
    uint16_t id, num, flags;      /* id : la ligne pour la page ; num : le numero montre (R_NUM) */
    uint8_t icon;                 /* une mini-tuile (TU_*), NO_ICON */
    char text[160];
    char value[56];               /* a droite ; R_HEURE : l'heure, a gauche ; etagere : l'artiste */
} row_t;

/* ---- les ecrans ---- */
enum { PK_LIST, PK_QUESTION, PK_CUSTOM, PK_ETAGERE, PK_TUILES, PK_RELEVE };
typedef struct page page_t;
struct page {
    const char *name;
    uint8_t kind, icon, live;     /* live : les lignes relues toutes les 250 ms ; icon : la tuile de l'en-tete */
    const keydef_t *keys;
    const char *title;            /* ou title_fn (qui peut poser g_tuile) */
    void (*title_fn)(char *out, int cap);
    int (*count)(void);
    void (*row)(int i, row_t *r);
    void (*act)(int act, int i);
    void (*enter)(int first);     /* pose (1) ou retrouve (0) */
    void (*leave)(void);
    void (*draw)(void);           /* PK_CUSTOM : tout ; PK_LIST avec couv : a la place de la pochette */
    void (*tick)(void);
    const page_t *options;        /* menu tenu */
    /* la pochette de la ligne i et ses deux legendes ; une liste sans elle prend toute la largeur */
    void (*couv)(int i, couv_t *c, char *l1, char *l2);
    int (*tuile)(int i);          /* PK_TUILES */
    /* bascule tenue : la lettre (ou le jour) d'apres ; rend la ligne, son nom dans mot */
    int (*saut)(int i, int sens, char *mot, int cap);
    void (*vide)(const char **l1, const char **l2);   /* une liste sans ligne : ce qu'on dit */
};
#define LEGENDE 48                /* octets de l1 et l2 */
extern uint8_t g_tuile;

/* ---- la pile ---- */
void nav_reset(const page_t *root);
void nav_push(const page_t *p, int arg);
void nav_pop(void);
void nav_home(void);
const page_t *nav_top(void);
const page_t *nav_below(void);
int nav_depth(void);
int nav_arg(void);
int nav_cursor(void);
void nav_set_cursor(int i);
int nav_find(const page_t *p);
void nav_pop_to(int depth);
void nav_remplace(const page_t *p, int arg, int cur, int sens);   /* a la place du dernier */
void nav_root_cursor(int i);              /* l'etagere, sous les autres ecrans */

/* ---- les listes ---- */
void list_reload(void);
void list_row_changed(int i);
void list_move(int d, int wrap);
int list_count(void);

/* ---- les gestes, chaque tour ---- */
void nav_draw(void);
void nav_key(const input_event_t *ev);
void nav_tick(void);
void nav_live_now(void);
void nav_after(void);                     /* apres l'image : la lecture demandee (ecrans.c) */
int nav_volume_keys(void);
extern const input_event_t *g_ev;

/* ---- partage ---- */
extern int g_locked;
void nav_wake(void);                      /* l'ecran se rallume */
enum { TOAST_TEXT, TOAST_WARN, TOAST_DANGER };
void nav_toast(int icon, int tone, const char *fmt, ...);
int go_np(void);
extern const page_t pg_np, pg_home, pg_menu, pg_paroles, pg_dac, pg_np_opts, pg_opts, pg_queue, pg_vols, pg_set;
extern const page_t *g_dac_page;          /* &pg_dac pendant une session DAC USB, sinon NULL */
extern const keydef_t k_list[], k_opts[], k_question[];
void np_act(int act, int i);
int np_loaded(void);
void np_power_menu(void);
void volume_regle(int d);                 /* le son, d crans, avec sa bulle */

/* ---- une question ---- */
extern struct question { const char *l1, *l2; uint8_t tuile; } g_question;

#endif
