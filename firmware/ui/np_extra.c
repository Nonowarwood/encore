/*
 * np_extra.c -- Console : les paroles, dans l'overlay npx (charge seulement quand il faut). Les paroles viennent des tags du titre (services/lyrics.c), sinon du .lrc de meme nom a cote. Elles
 * sont lues une fois par titre, coupees pour l'ecran ici, et dessinees par ui/ecrans.c.
 */
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "audio/audio.h"
#include "drivers/display.h"
#include "services/fs.h"
#include "services/lyrics.h"
#include "player.h"
#include "ui/ecrans.h"
#include "ui/np_extra.h"

static lyrics_t s_ly;
static struct { uint32_t clus; } X;    /* the track s_ly is for (its first cluster; 0: none yet) */
struct paroles g_par;

/* ---- reading ---------------------------------------------------------------------------- */

static uint32_t rd_at(void *u, uint32_t off, void *buf, uint32_t n)
{
    long r;

    if (fs_seek((fs_file_t *)u, (long)off) < 0)
        return 0;
    r = fs_read((fs_file_t *)u, buf, n);
    return r > 0 ? (uint32_t)r : 0;
}

static int kind_of(const char *name)
{
    const char *d = strrchr(name, '.');

    if (!d)
        return -1;
    if (!strcasecmp(d, ".flac"))
        return TAGS_FLAC;
    if (!strcasecmp(d, ".mp3"))
        return TAGS_MP3;
    if (!strcasecmp(d, ".wav"))
        return TAGS_WAV;
    return -1;
}

typedef struct { const char *stem; uint32_t len; fs_ref_t ref; } lrc_find_t;

static int lrc_find(void *u, const char *name, const fs_ref_t *r)
{
    lrc_find_t *f = u;

    if ((r->flags & FS_REF_DIR) || strncasecmp(name, f->stem, f->len) || strcasecmp(name + f->len, ".lrc"))
        return 0;
    f->ref = *r;
    return 1;
}

/* The .lrc beside the track (same name, .lrc): its text into s_ly.text, its length (0: none). */
static uint32_t lrc_file(const fs_ref_t *t, const char *name)
{
    fs_ref_t d = { .clus = t->pclus, .size = t->psize, .vol = t->vol,
                   .flags = (uint8_t)(FS_REF_DIR | ((t->flags & FS_REF_PCONTIG) ? FS_REF_CONTIG : 0)) };
    const char *dot = strrchr(name, '.');
    lrc_find_t f = { name, dot ? (uint32_t)(dot - name) : (uint32_t)strlen(name), { 0 } };
    fs_file_t *h;
    long n;

    if (fs_scan_ref(&d, lrc_find, &f) < 0 || !f.ref.size || !(h = fs_open_ref(&f.ref)))
        return 0;
    n = fs_read(h, s_ly.text, LYR_TEXT - 1u);
    fs_close(h);
    if (n <= 0)
        return 0;
    if (n >= 3 && !memcmp(s_ly.text, "\xEF\xBB\xBF", 3)) {
        memmove(s_ly.text, s_ly.text + 3, (size_t)n - 3u);
        n -= 3;
    }
    s_ly.text[n] = 0;
    return (uint32_t)strlen(s_ly.text);
}

/* The playing track's lyrics into s_ly, once per track. */
static void lyrics_load(void)
{
    audio_status_t st;
    char name[FS_NAME_MAX];
    uint32_t n = 0;
    fs_file_t *f;
    int kind;

    audio_status(&st);
    if (!st.seq || st.track.ref.clus == X.clus)
        return;
    X.clus = st.track.ref.clus;
    g_par.nb = 0;                      /* (ses lignes montrent le texte qui va changer) */
    s_ly.n = 0;
    s_ly.synced = 0;
    if (fs_ref_name(&st.track.ref, name, sizeof name) != 0)
        return;
    kind = kind_of(name);
    if (kind >= 0 && (f = fs_open_ref(&st.track.ref)) != NULL) {
        long size = fs_file_size(f);

        if (size > 0)
            n = lyrics_tag(rd_at, f, (uint32_t)size, kind, s_ly.text, LYR_TEXT);
        fs_close(f);
    }
    if (!n)
        n = lrc_file(&st.track.ref, name);
    lyrics_parse(&s_ly, n);
}

static int line_at(uint32_t pos_ms, uint32_t dur_ms)
{
    if (!s_ly.n)
        return -1;
    if (s_ly.synced)
        return lyrics_line(&s_ly, pos_ms);
    /* plain lyrics: spread over the song */
    return dur_ms ? (int)((uint64_t)(pos_ms < dur_ms ? pos_ms : dur_ms - 1u) * s_ly.n / dur_ms) : 0;
}

#define PAS 27                         /* d'une ligne a l'autre, et l'ecart entre deux paroles */
#define ECART 6
#define BASE 74                        /* la ligne chantee */

static void blocs(int de)
{
    int coupe;

    g_par.de = (int16_t)de;
    g_par.nb = 0;
    for (int n = de < 0 ? 0 : de; n < (int)s_ly.n && g_par.nb < PAR_BLOCS; n++) {
        bloc_t *b = &g_par.b[g_par.nb++];

        b->n = (int16_t)n;
        b->t = s_ly.text + s_ly.at[n];
        b->nl = b->t[0] ? (uint8_t)lignes(&P_s20, b->t, 298, 3, b->l, &coupe) : 1;
    }
}

/* op 0 : ce titre a-t-il des paroles (lues ici) ; 1 : dt ms plus tard, 1 s'il faut redessiner. */
int npx_paroles(int op, int dt)
{
    int32_t cible, avant = g_par.pos;
    int rang, f, y, frac, avant_rang = g_par.rang;

    if (!op) {
        uint32_t c = X.clus;

        lyrics_load();
        if (c != X.clus)
            g_par.pos = -1;
        return s_ly.n > 0;
    }
    if (!s_ly.n)
        return 0;
    rang = line_at((uint32_t)player_get_position_ms(), g_lect.dur * 1000u);
    g_par.rang = (int16_t)rang;
    g_par.chante = s_ly.synced != 0;
    cible = (rang < 0 ? 0 : rang) * 65536;
    if (g_par.pos < 0) {
        g_par.pos = cible;
        g_par.de = -99;
    } else {                           /* (un ressort, comme la maquette) */
        int k = dt * 11;

        g_par.pos += (int32_t)((int64_t)(cible - g_par.pos) * (k > 1000 ? 1000 : k) / 1000);
        if (g_par.pos - cible < 700 && cible - g_par.pos < 700)
            g_par.pos = cible;
    }
    f = g_par.pos >> 16;
    if (g_par.de != f - 1)
        blocs(f - 1);
    frac = g_par.pos & 0xFFFF;
    y = BASE;
    for (int i = 0; i < g_par.nb; i++)  /* (la hauteur deja passee) */
        if (g_par.b[i].n < f)
            y -= g_par.b[i].nl * PAS + ECART;
        else if (g_par.b[i].n == f)
            y -= (int)((int64_t)(g_par.b[i].nl * PAS + ECART) * frac >> 16);
    for (int i = 0; i < g_par.nb; i++) {
        g_par.b[i].y = (int16_t)y;
        y += g_par.b[i].nl * PAS + ECART;
    }
    return g_par.pos != avant || rang != avant_rang;
}
