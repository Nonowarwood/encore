/*
 * monde.c -- les lettres du reste du monde : coreen, japonais, chinois, cyrillique, grec, vietnamien, thai, telougou.
 *
 * Trente-huit mille dessins ne tiennent pas en memoire : ils restent dans l'image (module "monde", fabrique par
 * outils/monde.py, qui en decrit le fichier). dessin.c demande une lettre quand ses polices ne l'ont pas ; elle est
 * lue sur la memoire interne, et les dernieres restent au bout de la fenetre des lettres. Deux tailles : une petite
 * (13 pixels) pour les lignes d'artistes, une grande (15) pour les titres ; une lettre rare n'existe qu'en grand.
 */
#include "langue.h"

#if ENCORE_MONDE
#include <string.h>

#include "dessin.h"
#include "drivers/emmc.h"

typedef struct { lettre_t l; uint8_t px[62]; } case_t;    /* le dessin suit sa fiche : dessin.c ecrit() */

static uint32_t s_ou;                                     /* le premier secteur du module (0 : il n'y est pas) */
static uint8_t *s_dossier;                                /* son secteur 0, puis de quoi en lire un autre */
static case_t *s_cases;
static uint16_t s_n, s_ici, s_tour;

void d_monde(uint32_t ou, uint8_t *ram, uint32_t n)
{
    s_dossier = ram;
    s_cases = (case_t *)(void *)(ram + 1024);
    s_n = (uint16_t)(n > 1024u ? (n - 1024u) / sizeof(case_t) : 0u);
    memset(ram, 0, n);
    s_ou = ou && s_n && !emmc_read(ou, 1, ram) ? ou : 0;
}

const lettre_t *monde(int c, int grand)
{
    static const struct { uint8_t w, h, octets, par; } k[2] = { { 13, 13, 46, 11 }, { 16, 15, 64, 8 } };
    uint8_t *s = s_dossier + 512;
    const uint8_t *px;
    uint32_t page, v, i = s_ici, n;
    lettre_t *l;

    if (!s_ou || c < 0xA0 || c > 0xFFFF)
        return NULL;
    for (n = s_n; n; n--, i = i + 1u < s_n ? i + 1u : 0u) {    /* (un texte redessine les retrouve dans l'ordre) */
        l = &s_cases[i].l;
        if (l->code == c && (l->w & 1) != grand) {        /* (13 et 19 : les petites ; 16 et 24 : les grandes) */
            s_ici = (uint16_t)i;
            return l->h ? l : grand ? NULL : monde(c, 1);
        }
    }
    page = s_dossier[(grand ? 256 : 0) + (c >> 8)];
    if (!page && !grand)
        return monde(c, 1);
    if (!page || emmc_read(s_ou + ((const uint16_t *)(const void *)(s_dossier + 0xD8))[2 * grand] + page - 1u, 1, s))
        return NULL;
    v = ((const uint16_t *)(const void *)s)[c & 255];
    if (v && emmc_read(s_ou + ((const uint16_t *)(const void *)(s_dossier + 0xD8))[2 * grand + 1] + (v - 1u) / k[grand].par, 1, s))
        return NULL;
    l = &s_cases[s_tour].l;
    s_ici = s_tour;
    s_tour = (uint16_t)(s_tour + 1u < s_n ? s_tour + 1u : 0u);
    n = ((uint32_t)k[grand].w * k[grand].h + 3u) / 4u;
    px = s + (v ? (v - 1u) % k[grand].par * k[grand].octets : 0u);
    memcpy(l + 1, px, n);
    l->code = (uint16_t)c;
    l->off = 0xFFFFu;                                     /* (dessin.c : le dessin est juste derriere) */
    l->av = px[n];
    l->gx = (int8_t)px[n + 1u];
    l->gy = (int8_t)px[n + 2u];
    l->w = k[grand].w;
    l->h = v ? k[grand].h : 0u;                           /* (0 : elle n'existe pas, inutile de la rechercher) */
    if (v && l->av & 0x80) {                              /* (une syllabe large et basse, dans autant d'octets : outils/telougou.py) */
        l->av &= 0x7F;
        l->w = grand ? 24 : 19;
        l->h = grand ? 10 : 9;
    }
    return v ? l : grand ? NULL : monde(c, 1);
}
#endif
