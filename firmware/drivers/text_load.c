/*
 * text_load.c -- les lettres et les dessins de Console, dans leur fenetre de memoire au demarrage (l'appareil seul).
 *
 * outils/donnees.py fabrique firmware/ui/donnees.bin ; tools/make_fw1.py le range dans l'image, module "fonts". Il
 * est lu ici dans la fenetre des lettres [__fonts_ram_start, __fonts_ram_end) de firmware_ap.ld. Les ecrans de
 * secours s'en passent : leur police (drivers/fonts/fonts_s8.c) est dans le code.
 */
#include "text.h"
#include "services/modules.h"
#include "services/log.h"
#include "ui/dessin.h"
#include "ui/langue.h"

extern uint8_t __fonts_ram_start[], __fonts_ram_end[];

int text_fonts_load(void)
{
    int n = module_load("fonts", __fonts_ram_start, (uint32_t)(__fonts_ram_end - __fonts_ram_start) & ~511u);
    int r = n > 0 ? d_donnees(__fonts_ram_start, (uint32_t)n) : n;

#if ENCORE_MONDE
    if (n > 0)                                            /* (la fenetre : les lettres, celles du monde, les textes, le fond d'ecran) */
        d_monde(module_ou("monde"), __fonts_ram_start + ((uint32_t)n + 3u & ~3u), (uint32_t)((const uint8_t *)MOTS - __fonts_ram_start) - ((uint32_t)n + 3u & ~3u));
#endif
    log_printf("lettres: %d octets (%d)", n, r);
    return r;
}
