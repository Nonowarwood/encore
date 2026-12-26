/*
 * np_extra.h -- Console : l'overlay npx (ui/np_extra.c) : les paroles, ReplayGain et la
 * file d'attente gardee. startup/ap_ovl.c en tient les portes.
 */
#ifndef RECHORD_NP_EXTRA_H
#define RECHORD_NP_EXTRA_H

#include <stdint.h>

#include "services/fs.h"

typedef struct {
    int (*paroles)(int op, int dt);    /* ui/ecrans.h npx_paroles */
    void (*rg)(const fs_ref_t *ref, int kind, int32_t g[2]);   /* ReplayGain (audio/rg_read.c) */
    long (*queue)(int op);             /* the saved queue (services/queue.c npx_queue) */
} npx_api_t;
long npx_queue(int op);
void npx_demarre(int etape);           /* ui/demarrage.c (l'overlay viz) */
/* startup/ap_ovl.c: QUEUE.BIN. op 0 save, 1 load (the time to resume at; < 0: none), 2 check after a
 * USB session that wrote; < 0 also when the overlay cannot be had (USB-C earphones streaming). */
long ap_npx_queue(int op);
void npx_clock(void);
void ap_npx_clock(void);               /* startup/ap_ovl.c: at boot and after a USB disk session */
void rg_read(const fs_ref_t *ref, int kind, int32_t g[2]);

/* The boot splash's picture: SPLASH_PATH on Internal, DISPLAY_W x DISPLAY_H RGB565 little-endian,
 * rows top down, exactly SPLASH_BYTES, no header. Without it: the animated logo (ui/demarrage.c). */
#define SPLASH_PATH  "/Internal/GILB/SPLASH.RGB"
#define SPLASH_BYTES (320u * 170u * 2u)

void ap_demarre(int etape);            /* 0 : tout de suite, 1 : l'animation, avant le premier ecran */
int ap_gilb_move(int vol);             /* RECHORD/ -> GILB/ on volume vol (services/gilb_move.c, the viz overlay) */

#endif
