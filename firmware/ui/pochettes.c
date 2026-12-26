/* pochettes.c -- Console : retrouver la pochette d'un titre (voir pochettes.h). */
#include <string.h>
#include <strings.h>

#include "services/fs.h"
#include "pochettes.h"

#define NGARDE 10
static struct garde { uint32_t clus, vu; uint8_t vol; couv_t c; } s_g[NGARDE];
static uint32_t s_vu;

typedef struct { char nom[FS_NAME_MAX]; int n, tout; fs_ref_t du_titre, de_l_album; } cherche_t;

static int trouve(void *u, const char *nom, const fs_ref_t *r)
{
    cherche_t *k = u;

    if ((r->flags & FS_REF_DIR) || r->size != POC_OCTETS)
        return 0;
    if (!strcasecmp(nom, "cover.565"))
        k->de_l_album = *r;
    else if (k->n && !strncasecmp(nom, k->nom, (size_t)k->n) && !strcasecmp(nom + k->n, ".565")) {
        k->du_titre = *r;
        return !k->tout;
    }
    return 0;
}

static void cherche(const fs_ref_t *t, couv_t *out, int album)
{
    static cherche_t k;                   /* (un nom long : pas sur la pile) */
    fs_ref_t d = { .clus = t->pclus, .size = t->psize, .vol = t->vol,
                   .flags = (uint8_t)(FS_REF_DIR | ((t->flags & FS_REF_PCONTIG) ? FS_REF_CONTIG : 0)) };
    struct garde *g = &s_g[0];
    const char *p;
    fs_file_t *f;
    uint8_t q[16], vol = (uint8_t)(t->vol | (album ? 0x80 : 0));   /* (la cle : les deux images se gardent) */

    for (int i = 0; i < NGARDE; i++) {
        if (s_g[i].vu && s_g[i].clus == t->clus && s_g[i].vol == vol) {
            s_g[i].vu = ++s_vu;
            *out = s_g[i].c;
            return;
        }
        if (s_g[i].vu < g->vu)
            g = &s_g[i];
    }
    memset(&k, 0, sizeof k);
    memset(g, 0, sizeof *g);
    k.tout = album;                       /* (lire tout le dossier : celle de l'album peut suivre) */
    if (fs_ref_name(t, k.nom, sizeof k.nom) == 0 && (p = strrchr(k.nom, '.')) != NULL)
        k.n = (int)(p - k.nom);
    if (fs_scan_ref(&d, trouve, &k) >= 0)
        g->c.f = k.du_titre.size && !(album && k.de_l_album.size) ? k.du_titre : k.de_l_album;
    if (g->c.f.size)
        fs_ref_tenant(&g->c.f);
    g->c.vif = HEX(0x808080);
    if (g->c.f.size && (f = fs_open_ref(&g->c.f)) != NULL) {
        if (fs_seek(f, (long)POC_PIXELS) >= 0 && fs_read(f, q, 16) == 16 && !memcmp(q, "CO01", 4))
            g->c.vif = RGB(q[4], q[5], q[6]);
        fs_close(f);
    }
    g->clus = t->clus;
    g->vol = vol;
    g->vu = ++s_vu;
    *out = g->c;
}

void pochette(const fs_ref_t *t, couv_t *out) { cherche(t, out, 0); }
void pochette_album(const fs_ref_t *t, couv_t *out) { cherche(t, out, 1); }

void pochettes_oublie(void) { memset(s_g, 0, sizeof s_g); d_oublie(); }
