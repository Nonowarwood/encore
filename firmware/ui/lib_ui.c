/*
 * lib_ui.c -- Console : la musique, dans l'overlay de la bibliotheque : l'etagere d'albums, les titres, les
 * artistes, les genres, les annees, un album, les favoris, les listes de lecture, les options d'une ligne
 * (lire ensuite, melanger, ajouter, retirer, deplacer, renommer, supprimer). Parti de l'ecran Library de
 * GILB ; la lecture, les listes et leurs fichiers sont les siens.
 *
 * Les listes sont lues dans l'index ligne par ligne (services/lib_idx.c). Ce qu'une page montre (quelle
 * liste, quelles lignes) est garde par niveau de la pile, a cote de celle de nav.c.
 */
#include <stdio.h>
#include <string.h>

#include "nav.h"
#include "comptes.h"
#include "console.h"
#include "ecrans.h"
#include "journal.h"
#include "lib_ui.h"
#include "langue.h"
#include "pochettes.h"
#include "ui.h"
#include "audio/audio.h"
#include "drivers/clock.h"
#include "player.h"
#include "services/dirlist.h"
#include "services/lib_int.h"
#include "services/lib_m3u.h"
#include "services/ovl.h"
#include "services/queue.h"
#include "services/config.h"

#define DOT " \xC2\xB7 "
#define AP "\xE2\x80\x99"

int player_open_list(int n, int start, int (*get)(int i, fs_ref_t *r, int *kind), const char *src);

/* ---- le contexte, par niveau ---- */

enum { V_ETAGERE, V_SONGS, V_ARTISTS, V_GENRES, V_ALBUM, V_ARTIST, V_GENRE, V_ASONGS, V_LISTS, V_LIST,
       V_OPTS, V_PICK, V_TEXT, V_ASK, V_AUTO };

typedef struct {
    uint8_t kind, vol, sec, list;    /* V_*, the index's volume, its section, the list (V_LIST) */
    uint32_t first, n;               /* the range of sec this page shows */
    uint32_t a_first, d;             /* an artist's tracks (its "All songs"), for V_ARTIST; an album's seconds;
                                      * V_AUTO: g_cal.fois when first and n were read */
    int32_t cur;                     /* its cursor (kept by tick: its options read it) */
    char name[32];                   /* its title */
    uint16_t gen;                    /* g_lib.changed when it opened: its rows are that index's */
} ctx_t;

#define NCTX 16                      /* nav.c NAV_MAX */
static ctx_t s_ctx[NCTX];
static uint8_t s_rbuf[600];          /* one row being read */
static int s_vol;                    /* the volume the library shows */
static uint32_t s_changed;           /* g_lib.changed when the shelf was last read */
static int16_t s_nfav = -1;          /* combien de favoris ; -1 : a recompter */

int lib_ui_vol(void) { return s_vol; }

static ctx_t *C(void) { int d = nav_depth(); return &s_ctx[d > 0 && d <= NCTX ? d - 1 : 0]; }
static ctx_t *below(void) { int d = nav_depth(); return &s_ctx[d > 1 && d <= NCTX ? d - 2 : 0]; }

extern const page_t pg_lview, pg_llists, pg_lopts, pg_lpick, pg_ltext, pg_lask;

/* The context of the page about to be pushed (its rows are read as it is pushed). */
static ctx_t *ctx_new(int kind, int vol, int sec, uint32_t first, uint32_t n, const char *name)
{
    int d = nav_depth();
    ctx_t *c = &s_ctx[d < NCTX ? d : NCTX - 1];

    if (d >= NCTX) {                 /* (nav.c glisse d'un niveau) */
        memmove(s_ctx + 1, s_ctx + 2, (NCTX - 2) * sizeof *s_ctx);
    }
    memset(c, 0, sizeof *c);
    c->kind = (uint8_t)kind;
    c->vol = (uint8_t)vol;
    c->sec = (uint8_t)sec;
    c->first = first;
    c->n = n;
    c->gen = (uint16_t)g_lib.changed;
    snprintf(c->name, sizeof c->name, "%s", name ? name : "");
    return c;
}

static void push(const page_t *p, int kind, int vol, int sec, uint32_t first, uint32_t n, const char *name)
{
    ctx_new(kind, vol, sec, first, n, name);
    nav_push(p, kind);
}

static const keydef_t k_txt[] = {
    { KEY_UP, IG_DOWN, A_UP }, { KEY_UP, IG_REPEAT, A_UP }, { KEY_DOWN, IG_DOWN, A_DOWN }, { KEY_DOWN, IG_REPEAT, A_DOWN },
    { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_OPEN_HOLD }, { KEY_MENU, IG_TAP, A_DONE },
    { KEY_BACK, IG_TAP, A_SAFE }, { KEY_BACK, IG_HOLD, A_CANCEL }, { 0 }
};

/* ---- helpers ---- */

static void put(char *o, int cap, const char *s, const char *dflt)
{
    snprintf(o, (unsigned)cap, "%s", s && s[0] ? s : dflt);
}

static int rd(int vol, int sec, uint32_t i, lib_row_t *r)
{
    return idx_row(vol, sec, i, r, s_rbuf, sizeof s_rbuf);
}

/* The volume the library shows: the card's when it has music (on a 512 MB player the music is on
 * the card), else Internal's. */
static int default_vol(void)
{
    if (g_lib_view[1].ok && g_lib_view[1].tr.ntracks)
        return 1;
    if (g_lib_view[0].ok && g_lib_view[0].tr.ntracks)
        return 0;
    return g_lib.mounted[1] ? 1 : 0;
}

static int playing(const fs_ref_t *r)
{
    audio_status_t st;

    audio_status(&st);
    return st.seq && st.track.ref.clus == r->clus && st.track.ref.pclus == r->pclus && st.track.ref.vol == r->vol;
}

/* ---- paths ---- */

static struct { const char *name; fs_ref_t *r; int found; } s_find;

static int find_cb(void *u, const char *name, const fs_ref_t *r)
{
    const char *a = name, *b = s_find.name;

    while (*a && ((*a | 0x20) == (*b | 0x20) || *a == *b))
        a++, b++;
    if (*a || *b || (r->flags & FS_REF_DIR))
        return 0;
    *s_find.r = *r;
    s_find.found = 1;
    return 1;
}

/* A device path ("/SD/Music/x.flac") to its file's ref: its folder scanned for the name. */
int lib_path_ref(const char *path, fs_ref_t *r)
{
    char dir[M3U_PATH];
    const char *slash = strrchr(path, '/');

    if (!slash || slash == path || (size_t)(slash - path) >= sizeof dir)
        return -1;
    memcpy(dir, path, (size_t)(slash - path));
    dir[slash - path] = 0;
    s_find.name = slash + 1;
    s_find.r = r;
    s_find.found = 0;
    fs_scan(dir, find_cb, 0);
    return s_find.found ? 0 : -1;
}

/* A track's device path from its ref: its folder's path from the index, its name from the FS. */
static uint32_t s_pclus = 0xFFFFFFFFu;
static char s_pdir[M3U_PATH];

int lib_ref_path(const fs_ref_t *r, char *out, int n)
{
    char name[FS_NAME_MAX];

    if (r->pclus != s_pclus || r->vol != (s_pdir[1] == 'S')) {
        char p[M3U_PATH - 12];

        if (!g_lib_view[r->vol].ok || idx_folder_path(r->vol, r->pclus, p, sizeof p))
            return -1;
        snprintf(s_pdir, sizeof s_pdir, "/%s%s%s", r->vol ? "SD" : "Internal", p[0] ? "/" : "", p);
        s_pclus = r->pclus;
    }
    if (fs_ref_name(r, name, sizeof name))
        return -1;
    if (snprintf(out, (unsigned)n, "%s/%s", s_pdir, name) >= n)
        return -1;
    return 0;
}

/* ---- playing ---- */

static struct {
    uint8_t vol, sec, list, from_list, mode;  /* mode: P_RANGE, P_SHUFFLE, P_GENRE, P_AUTO (list: auto_lit's file) */
    uint32_t first, n, start;        /* rows [first, first + n) of sec, from row `start` */
    uint32_t lim;                    /* i below it (get_row, get_entry) is the list's: the queue goes
                                      * on past its first n (lib_ui_more) */
    uint32_t off, stride, total;     /* P_SHUFFLE: row i = (off + i x stride) mod total */
    uint32_t ga, gn, gk, gj, gfirst, gcount;  /* P_GENRE: albums [ga, ga + gn) of sec (GENALB, YEARALB);
                                      * P_AUTO, gn: g_cal.fois then */
} P;
enum { P_RANGE, P_AUTO, P_SHUFFLE, P_GENRE };
static m3u_ent_t s_e;                /* one entry being read (never two at once) */
static char s_src[160];              /* the start track's folder (the resume record) */
static int s_missing;

/* Le titre k d'un des fichiers de comptes.h (1 : RECAP, 2 : LISTS), quatre octets : son rang (ALBTRK), une valeur. -1 : illisible. */
static int auto_lit(int f, uint32_t k, uint16_t *val)
{
    static uint16_t b[32][2];
    static uint32_t quoi;            /* ce qu'il y a dedans ; 0 : rien */
    uint32_t veut = (uint32_t)f << 30 | (g_cal.fois[f - 1] & 0x3FFFu) << 16 | k >> 5;

    if (veut != quoi) {
        fs_file_t *h = fs_open_read(f == 1 ? RECAP_FICHIER : LISTES_FICHIER);

        quoi = 0;
        if (!h)
            return -1;
        if (fs_seek(h, (long)(k >> 5 << 7)) >= 0 && fs_read(h, b, sizeof b) > 0)
            quoi = veut;
        fs_close(h);
        if (!quoi)
            return -1;
    }
    if (val)
        *val = b[k & 31u][1];
    return b[k & 31u][0];
}

static int get_row(int i, fs_ref_t *r, int *kind)
{
    lib_row_t x;
    uint32_t k = P.first + (uint32_t)i;
    int sec = P.sec;

    if (P.mode == P_AUTO) {
        int g = P.gn == g_cal.fois[P.list - 1] ? auto_lit(P.list, k, 0) : -1;

        if (g < 0)                       /* (refaite entre-temps : la suite n'est plus celle-la) */
            return -1;
        k = (uint32_t)g;
    } else if (P.mode == P_SHUFFLE) {
        k = (uint32_t)((P.off + (uint64_t)i * P.stride) % P.total);
        sec = LS_ALBTRK;
    } else if (P.mode == P_GENRE) {      /* (asked for in order: 0, 1, 2 ...) */
        while (P.gj >= P.gcount) {
            if (P.gk >= P.gn || rd(P.vol, sec, P.ga + P.gk++, &x))
                return -1;
            P.gfirst = x.a;
            P.gcount = x.b;
            P.gj = 0;
        }
        k = P.gfirst + P.gj++;
        sec = LS_ALBTRK;
    }
    if (rd(P.vol, sec, k, &x))
        return -1;
    *r = x.ref;
    *kind = x.kind;
    return 0;
}

static int get_entry(int i, fs_ref_t *r, int *kind)
{
    m3u_ent_t *e = &s_e;

    if (m3u_entry((int)P.first + i, e) || !(*kind = dirlist_kind(e->path)) || lib_path_ref(e->path, r)) {
        s_missing++;
        return -1;
    }
    return 0;
}

static int start_play(void)
{
    fs_ref_t r;
    int kind, rc;
    char *s;

    s_missing = 0;
    s_src[0] = 0;
    if (P.from_list) {
        if (m3u_open(P.list) < 0)
            return PLAYER_ERR_EMPTY;
        if (m3u_entry((int)(P.first + P.start), &s_e) == 0 && (s = strrchr(s_e.path, '/')) != 0) {
            *s = 0;
            snprintf(s_src, sizeof s_src, "%s", s_e.path);
        }
        rc = player_open_list((int)P.n, (int)P.start, get_entry, s_src);
        if (s_missing)
            nav_toast(0, TOAST_WARN, s_missing > 1 ? MOT_SONGS_NOT_FOUND : MOT_ONE_SONG_NOT_FOUND, s_missing);
        return rc;
    }
    if (P.mode <= P_AUTO && get_row((int)P.start, &r, &kind) == 0 && lib_ref_path(&r, s_src, sizeof s_src) == 0 &&
        (s = strrchr(s_src, '/')) != 0)
        *s = 0;
    P.gk = P.gj = P.gcount = 0;
    rc = player_open_list((int)P.n, (int)P.start, get_row, s_src);
    if (rc == PLAYER_OK && P.lim > P.n)
        queue_go_on();                   /* (a playlist doesn't: its file is the Playlists page's too) */
    return rc;
}

/* Options > Play next / Add to queue: the rows P names into the queue playing (or paused), else
 * played as Play does. */
static uint8_t s_qadd;               /* 1 play next, 2 add to queue, for the next play_go */

static void play_go(const char *name)
{
    int ps = player_get_state(), next = s_qadd == 1, m = 0;

    if (!s_qadd || (ps != PLAYER_PLAYING && ps != PLAYER_PAUSED)) {
        s_qadd = 0;
        np_play_fn(name, start_play);
        return;
    }
    s_qadd = 0;
    s_missing = 0;
    P.gk = P.gj = P.gcount = 0;
    if (!P.from_list || m3u_open(P.list) >= 0)
        m = queue_insert(next, (int)P.lim, P.from_list ? get_entry : get_row);
    if (!m)
        nav_toast(0, TOAST_WARN, s_missing ? MOT_SONG_NOT_FOUND : MOT_THE_QUEUE_IS_FULL);
    else if ((uint32_t)m < P.lim)
        nav_toast(0, TOAST_WARN, MOT_QUEUE_FULL_AFTER, m, (unsigned)P.lim);
    else
        nav_toast(0, TOAST_TEXT, next ? MOT_UP_NEXT : MOT_IN_THE_QUEUE, name);
}

/* The queue reached its last track: the list's next ones (services/queue.c queue_more). */
int lib_ui_more(void)
{
    P.n = (uint32_t)queue_add_list((int)P.n, (int)P.lim, get_row);
    return 1;
}

/* P: n rows from `first`, starting at the at-th: Q_MAX of them around it; all: with those that follow (P.lim). */
static void autour(uint32_t first, uint32_t n, uint32_t at, uint32_t all)
{
    uint32_t lo = 0;

    if (n > Q_MAX) {
        lo = at > 50u ? at - 50u : 0u;
        if (lo + Q_MAX > n)
            lo = n - Q_MAX;
        n = Q_MAX;
    }
    memset(&P, 0, sizeof P);
    P.first = first + lo;
    P.n = n;
    P.lim = all - lo;
    P.start = at - lo;
}

void play_auto(int f, uint32_t first, uint32_t n, uint32_t at, const char *name)
{
    if (!n)
        return;
    autour(first, n, at, n);
    P.mode = P_AUTO;
    P.vol = (uint8_t)s_vol;
    P.sec = LS_ALBTRK;
    P.list = (uint8_t)f;
    P.gn = g_cal.fois[f - 1];
    play_go(name);
}

/* Play rows [first, first + n) of sec from row `at` (Q_MAX of them around it). */
static uint8_t s_suite;              /* un album : ensuite, celui d'apres sur l'etagere (pour le prochain play_range) */

static void play_range(int vol, int sec, uint32_t first, uint32_t n, uint32_t at, const char *name)
{
    uint32_t all = n;

    if (s_suite && !s_qadd && g_cfg.suite && idx_rows(vol, sec) > first + n)
        all = idx_rows(vol, sec) - first;
    s_suite = 0;

    if (!n)
        return;
    autour(first, n, at - first, all);
    P.vol = (uint8_t)vol;
    P.sec = (uint8_t)sec;
    play_go(name);
}

static void play_list(int k, int at, const char *name)
{
    int n = m3u_open(k);

    if (n <= 0) {
        nav_toast(0, TOAST_TEXT, MOT_THIS_PLAYLIST_IS_EMPTY);
        return;
    }
    autour(0, (uint32_t)n, (uint32_t)at, (uint32_t)n);
    P.from_list = 1;
    P.list = (uint8_t)k;
    play_go(name);
}

static uint32_t s_rng = 0x2545F491u;

static uint32_t rnd(void)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

static uint32_t gcd(uint32_t a, uint32_t b)
{
    while (b) {
        uint32_t t = a % b;

        a = b;
        b = t;
    }
    return a;
}

/* Q_MAX rows of ALBTRK at most: a genre's or a year's albums' tracks (rows of gsec: GENALB, YEARALB),
 * or (genre_n < 0) any, shuffled. */
static void play_rows(int vol, int gsec, uint32_t genre_first, int genre_n, const char *name)
{
    uint32_t n = 0, total = idx_rows(vol, LS_ALBTRK);
    lib_row_t r;

    memset(&P, 0, sizeof P);
    P.vol = (uint8_t)vol;
    P.sec = (uint8_t)gsec;
    if (genre_n < 0) {                   /* shuffle all: distinct rows, a random stride */
        if (!total)
            return;
        s_rng ^= time_ms() * 2654435761u;
        P.mode = P_SHUFFLE;
        P.total = total;
        P.off = rnd() % total;
        P.stride = 1u + rnd() % total;
        while (total > 1u && (P.stride % total == 0u || gcd(P.stride % total, total) != 1u))
            P.stride = P.stride % total + 1u;
        n = total;
    } else {
        P.mode = P_GENRE;
        P.ga = genre_first;
        P.gn = (uint32_t)genre_n;
        for (int a = 0; a < genre_n; a++) {
            if (rd(vol, gsec, genre_first + (uint32_t)a, &r))
                break;
            n += r.b;
        }
    }
    P.lim = n;                           /* (every track of them: the queue goes on past Q_MAX) */
    P.n = n < Q_MAX ? n : Q_MAX;
    if (n)
        play_go(name);
}

/* ---- adding to lists (a few rows now; an album's or artist's as a task, a slice a pass) ---- */

static struct {
    uint8_t on, vol, list;
    uint32_t first, n, done, added, skipped;
} A;

static const char *nom_liste(int k) { return g_lists[k].fav ? MOT_FAVORITES : g_lists[k].name; }

static int add_track(int k, const lib_row_t *r)
{
    m3u_ent_t *e = &s_e;

    memset(e, 0, sizeof *e);
    if (lib_ref_path(&r->ref, e->path, sizeof e->path))
        return -1;
    if (g_lists[k].fav && m3u_has(k, e->path))
        return 1;
    snprintf(e->title, sizeof e->title, "%s", r->s1);
    snprintf(e->artist, sizeof e->artist, "%s", r->s2);
    e->dur = r->dur ? r->dur : -1;
    return m3u_append(k, e, 1);
}

/* Rows [first, first + n) of ALBTRK to list k: at once when few, else a slice each pass. */
static void add_rows(int k, int vol, uint32_t first, uint32_t n)
{
    if (!g_lib.writable[lib_lists_vol()]) {
        nav_toast(0, TOAST_WARN, MOT_CANT_SAVE_PLAYLISTS_HERE);
        return;
    }
    if (A.on) {
        nav_toast(0, TOAST_TEXT, MOT_STILL_ADDING_THE_LAST_ONES);
        return;
    }
    memset(&A, 0, sizeof A);
    A.on = 1;
    A.vol = (uint8_t)vol;
    A.list = (uint8_t)k;
    A.first = first;
    A.n = n > M3U_MAX ? M3U_MAX : n;
    lib_add_step(n <= 12u ? 1000000u : 3000u);
}

/* The adding task's slice (lib_job.c calls it every pass while it runs): 1 when it is done. */
int lib_add_step(uint32_t us)
{
    uint64_t t_end = lib_now_us() + us;
    lib_row_t r;

    if (!A.on)
        return 1;
    while (A.done < A.n && lib_now_us() < t_end) {
        int rc;

        if (rd(A.vol, LS_ALBTRK, A.first + A.done++, &r))
            continue;
        rc = add_track(A.list, &r);
        if (rc == 0)
            A.added++;
        else if (rc == 1)
            A.skipped++;
        else
            break;
    }
    if (A.done < A.n && A.added + A.skipped == A.done)
        return 0;
    A.on = 0;
    s_nfav = -1;
    if (A.added + A.skipped < A.n)
        nav_toast(0, TOAST_WARN, MOT_SOME_NOT_ADDED, (unsigned)A.added, (unsigned)(A.n - A.added - A.skipped));
    else if (A.added)
        nav_toast(0, TOAST_TEXT, A.added > 1 ? MOT_SONGS_ADDED_TO : MOT_SONG_ADDED_TO, (unsigned)A.added, nom_liste(A.list));
    else
        nav_toast(0, TOAST_TEXT, MOT_ALREADY_IN, nom_liste(A.list));
    return 1;
}

int lib_adding(void) { return A.on; }

/* ---- les vues : des lignes d'une section de l'index, ou d'une liste ---- */

static int view_count(void)
{
    ctx_t *c = C();

    if (c->kind == V_LIST)
        return m3u_count();
    if (c->kind == V_ARTIST)
        return (int)c->n + 1;            /* "All songs", then the albums */
    return (int)c->n;
}

/* row i of the page as an index row (its section and number), -1 for V_ARTIST's first row */
static int view_rd(ctx_t *c, int i, lib_row_t *r, int *sec)
{
    uint32_t k = c->first + (uint32_t)i;

    *sec = c->sec;
    if (c->kind == V_ARTIST) {
        if (i == 0)
            return -1;
        k--;
    }
    if (c->kind == V_AUTO && (i = auto_lit(2, k, 0)) < 0)
        return -2;
    return rd(c->vol, *sec, c->kind == V_AUTO ? (uint32_t)i : k, r) ? -2 : 0;
}

static int est_album(int sec) { return sec == LS_ALBUMS || sec == LS_ARTALB || sec == LS_GENALB || sec == LS_YEARALB; }

static void view_row(int i, row_t *r)
{
    ctx_t *c = C();
    lib_row_t x;
    int sec, rc;

    r->id = (uint16_t)i;
    if (c->kind == V_LIST) {
        if (m3u_entry(i, &s_e))
            return;
        put(r->text, sizeof r->text, s_e.title, "?");
        if (g_lect.titre[0] && !strcmp(s_e.title, g_lect.titre) && !strcmp(s_e.artist, g_lect.artiste))
            r->flags = R_PLAYING;
        return;
    }
    rc = view_rd(c, i, &x, &sec);
    if (rc == -1) {
        snprintf(r->text, sizeof r->text, MOT_ALL_SONGS);
        return;
    }
    if (rc)
        return;
    if (sec == LS_ALBTRK || sec == LS_SONGS) {
        put(r->text, sizeof r->text, x.s1, "?");
        if (c->kind == V_ALBUM || (c->kind == V_AUTO && i < 999)) {
            r->flags = R_NUM;
            r->num = c->kind == V_ALBUM && x.trk ? x.trk : (uint16_t)(i + 1);
        }
        if (playing(&x.ref))
            r->flags |= R_PLAYING;
    } else {
        put(r->text, sizeof r->text, x.s1, est_album(sec) ? MOT_UNKNOWN_ALBUM : sec == LS_ARTISTS ? MOT_UNKNOWN_ARTIST :
            sec == LS_YEARS ? MOT_NO_YEAR : MOT_NO_GENRE);
    }
}

/* La pochette de la premiere piste k de l'index. */
static void couv_piste(int vol, uint32_t k, couv_t *o)
{
    lib_row_t t;

    if (!rd(vol, LS_ALBTRK, k, &t))
        pochette_album(&t.ref, o);
}

static void view_couv(int i, couv_t *o, char *l1, char *l2)
{
    ctx_t *c = C();
    lib_row_t x, y;
    int sec, rc;
    char d[12];

    if (c->kind == V_LIST) {
        fs_ref_t f;

        if (m3u_entry(i, &s_e))
            return;
        snprintf(l1, LEGENDE, "%s", s_e.artist);
        if (s_e.dur > 0)
            fmt_temps(l2, LEGENDE, (uint32_t)s_e.dur);
        if (!lib_path_ref(s_e.path, &f))
            pochette(&f, o);
        return;
    }
    rc = view_rd(c, i, &x, &sec);
    if (rc == -1) {
        couv_piste(c->vol, c->a_first, o);
        nombre_dit(l1, LEGENDE, c->d, MOT_N_SONG, MOT_N_SONGS);
        return;
    }
    if (rc)
        return;
    d[0] = 0;
    switch (sec) {
    case LS_ALBTRK:
    case LS_SONGS:
        pochette(&x.ref, o);
        put(l1, LEGENDE, x.s2, MOT_UNKNOWN_ARTIST);
        if (c->kind == V_ALBUM)
            fmt_temps(d, sizeof d, c->d);
        else if (x.dur)
            fmt_temps(d, sizeof d, x.dur);
        if (c->kind == V_ALBUM && x.year)
            snprintf(l2, LEGENDE, "%u" DOT "%s", x.year, d);
        else
            snprintf(l2, LEGENDE, "%s", d);
        if (c->kind == V_AUTO) {         /* "12 ecoutes", "ajoute le 24 dec.", "il y a 3 mois" */
            uint16_t val;

            if (auto_lit(2, c->first + (uint32_t)i, &val) >= 0)
                bil(BIL_LEGENDE, c->list, l2, val);
        }
        break;
    case LS_ARTISTS:
        couv_piste(c->vol, x.a, o);
        nombre_dit(l1, LEGENDE, x.d, MOT_N_ALBUM, MOT_N_ALBUMS);
        nombre_dit(l2, LEGENDE, x.b, MOT_N_SONG, MOT_N_SONGS);
        break;
    case LS_GENRES:
    case LS_YEARS:
        if (!rd(c->vol, sec - 1, x.c, &y))
            couv_piste(c->vol, y.a, o);
        nombre_dit(l1, LEGENDE, x.d, MOT_N_ALBUM, MOT_N_ALBUMS);
        break;
    default:                             /* (les mots d'abord : couv_piste relit une ligne a leur place) */
        put(l1, LEGENDE, x.s2, MOT_UNKNOWN_ARTIST);
        if (x.year)
            nombre_dit(l2 + snprintf(l2, LEGENDE, "%u" DOT, x.year), LEGENDE - 12, x.b, MOT_N_SONG, MOT_N_SONGS);
        else
            nombre_dit(l2, LEGENDE, x.b, MOT_N_SONG, MOT_N_SONGS);
        couv_piste(c->vol, x.a, o);
        break;
    }
}

/* Les listes automatiques, dans l'ordre de L_* (comptes.h). */
static const uint8_t k_auto_t[L_N] = { TU_ETOILE, TU_MAJ, TU_HORLOGE, TU_CASQUE };
static const char *const k_auto[L_N] = { MOT_MOST_PLAYED, MOT_RECENTLY_ADDED, MOT_MISSED, MOT_NEVER_PLAYED };

static void view_title(char *o, int cap)
{
    static const uint8_t t[] = { [V_SONGS] = TU_TITRES, [V_ARTISTS] = TU_ARTISTES, [V_GENRES] = TU_GENRES, [V_ALBUM] = TU_ALBUMS,
                                 [V_ARTIST] = TU_ARTISTES, [V_GENRE] = TU_GENRES, [V_ASONGS] = TU_ARTISTES, [V_LIST] = TU_LISTES };
    const ctx_t *c = C();

    g_tuile = c->kind == V_AUTO ? k_auto_t[c->list] : c->kind == V_LIST && !c->list ? TU_FAVORIS : (c->kind == V_GENRES && c->sec == LS_YEARS) ||
              (c->kind == V_GENRE && c->sec == LS_YEARALB) ? TU_ANNEES : c->kind < sizeof t ? t[c->kind] : TU_ALBUMS;
    snprintf(o, (unsigned)cap, "%s", c->name);
}

/* Le titre x joue deja : on y retourne sans le reprendre au debut. */
static int deja(const fs_ref_t *r)
{
    if (!playing(r) || !go_np())
        return 0;
    if (player_get_state() == PLAYER_PAUSED)
        player_play();
    return 1;
}

static void ouvre_album(int vol, const lib_row_t *x, int joue)
{
    char nm[48];
    ctx_t *n;
    lib_row_t t;

    put(nm, sizeof nm, x->s1, MOT_UNKNOWN_ALBUM);
    if (joue || x->b == 1) {
        if (!joue && !rd(vol, LS_ALBTRK, x->a, &t)) {
            if (deja(&t.ref))
                return;
            put(nm, sizeof nm, t.s1, "?");
        }
        s_suite = 1;
        play_range(vol, LS_ALBTRK, x->a, x->b, x->a, nm);
        return;
    }
    n = ctx_new(V_ALBUM, vol, LS_ALBTRK, x->a, x->b, nm);
    for (uint32_t i = 0; i < x->b && i < 200u; i++)
        if (!rd(vol, LS_ALBTRK, x->a + i, &t))
            n->d += t.dur;
    nav_push(&pg_lview, V_ALBUM);
}

/* Favoris : ce chemin y entre ou en sort. */
static int fav_index(const char *path);

static void fav_bascule(const char *path, const char *title, const char *artist, int dur)
{
    m3u_ent_t *e = &s_e;
    int k;

    if (!g_lib.writable[lib_lists_vol()]) {
        nav_toast(0, TOAST_WARN, MOT_CANT_SAVE_FAVORITES_HERE);
        return;
    }
    if (!g_nlists)
        m3u_lists();
    if (m3u_has(0, path) && (k = fav_index(path)) >= 0) {
        nav_toast(0, TOAST_TEXT, m3u_remove(0, k) ? MOT_CANT_REMOVE_IT : MOT_REMOVED_FROM_FAVORITES);
    } else {
        static m3u_ent_t n;

        snprintf(n.path, sizeof n.path, "%s", path);
        snprintf(n.title, sizeof n.title, "%s", title);
        snprintf(n.artist, sizeof n.artist, "%s", artist);
        n.dur = dur;
        nav_toast(0, TOAST_TEXT, m3u_append(0, &n, 1) ? MOT_CANT_ADD_IT : MOT_ADDED_TO_FAVORITES);
    }
    (void)e;
    s_nfav = -1;
    if (C()->kind == V_LIST) {                           /* (la liste ouverte est celle qu'on lit) */
        m3u_open(C()->list);
        list_reload();
    }
}

static void open_row(ctx_t *c, int i, int hold)
{
    lib_row_t x;
    int sec, rc;
    char nm[48];

    if (c->kind == V_LIST) {
        if (m3u_entry(i, &s_e))
            return;
        if (hold) {
            char p[M3U_PATH], t[96], a[64];
            int d = s_e.dur;

            snprintf(p, sizeof p, "%s", s_e.path);
            snprintf(t, sizeof t, "%s", s_e.title);
            snprintf(a, sizeof a, "%s", s_e.artist);
            fav_bascule(p, t, a, d);
            return;
        }
        if (g_lect.titre[0] && !strcmp(s_e.title, g_lect.titre) && !strcmp(s_e.artist, g_lect.artiste) && go_np()) {
            if (player_get_state() == PLAYER_PAUSED)
                player_play();
            return;
        }
        snprintf(nm, sizeof nm, "%s", s_e.title);
        play_list(c->list, i, nm);
        return;
    }
    rc = view_rd(c, i, &x, &sec);
    if (rc == -1) {                      /* tous les titres d'un artiste */
        if (hold)
            play_range(c->vol, LS_ALBTRK, c->a_first, c->d, c->a_first, c->name);
        else
            push(&pg_lview, V_ASONGS, c->vol, LS_ALBTRK, c->a_first, c->d, c->name);
        return;
    }
    if (rc)
        return;
    put(nm, sizeof nm, x.s1, sec == LS_ARTISTS ? MOT_UNKNOWN_ARTIST : sec == LS_GENRES ? MOT_NO_GENRE : "?");
    switch (sec) {
    case LS_ALBTRK:
    case LS_SONGS:
        if (hold) {
            char p[M3U_PATH];

            if (!lib_ref_path(&x.ref, p, sizeof p))
                fav_bascule(p, x.s1, x.s2, x.dur ? x.dur : -1);
        } else if (deja(&x.ref)) {
            break;
        } else if (c->kind == V_AUTO) {
            play_auto(2, c->first, c->n, (uint32_t)i, nm);
        } else {
            s_suite = c->kind == V_ALBUM;
            play_range(c->vol, sec, c->first, c->n, c->first + (uint32_t)i, nm);
        }
        break;
    case LS_ALBUMS:
    case LS_ARTALB:
    case LS_GENALB:
    case LS_YEARALB:
        ouvre_album(c->vol, &x, hold);
        break;
    case LS_ARTISTS:
        if (hold) {
            play_range(c->vol, LS_ALBTRK, x.a, x.b, x.a, nm);
        } else if (x.d == 1) {           /* un seul album : on y va */
            lib_row_t y;

            if (!rd(c->vol, LS_ARTALB, x.c, &y))
                ouvre_album(c->vol, &y, 0);
        } else {
            ctx_t *n = ctx_new(V_ARTIST, c->vol, LS_ARTALB, x.c, x.d, nm);

            n->a_first = x.a;
            n->d = x.b;
            nav_push(&pg_lview, V_ARTIST);
        }
        break;
    case LS_GENRES:
    case LS_YEARS:
        if (hold)
            play_rows(c->vol, sec - 1, x.c, (int)x.d, nm);
        else
            push(&pg_lview, V_GENRE, c->vol, sec - 1, x.c, x.d, nm);   /* (GENALB, YEARALB) */
        break;
    }
}

static void view_act(int a, int i)
{
    if ((a == A_OPEN || a == A_OPEN_HOLD) && i < view_count())
        open_row(C(), i, a == A_OPEN_HOLD);
}

/* La place d'une liste automatique dans le fichier : les jamais ecoutes d'abord, puis les autres dans l'ordre. */
static void auto_ctx(ctx_t *c)
{
    c->first = 0;
    for (int l = c->list == L_JAMAIS ? L_N : -1; l < (int)c->list; l++)
        c->first += g_cal.nl[l < 0 ? L_JAMAIS : l];
    c->n = g_cal.nl[c->list];
    c->d = g_cal.fois[1];
}

static void view_tick(void)
{
    ctx_t *c = C();

    c->cur = nav_cursor();
    if (c->gen != (uint16_t)g_lib.changed && c->kind != V_LIST)
        nav_home();                      /* (un nouvel index sous la page) */
    else if (c->kind == V_AUTO && c->d != g_cal.fois[1])
        auto_ctx(c), list_reload();      /* (refaite, d'un autre niveau) */
}

static void view_enter(int first)
{
    ctx_t *c = C();

    if (c->kind == V_LIST && !first)
        m3u_open(c->list);
    if (first && c->kind == V_ALBUM) {   /* the playing track's row */
        lib_row_t x;
        int sec;

        for (int i = 0; i < (int)c->n && i < 400; i++)
            if (view_rd(c, i, &x, &sec) == 0 && playing(&x.ref)) {
                nav_set_cursor(i);
                break;
            }
    }
}

/* La lettre d'apres (ou d'avant : d'abord le debut de la sienne). */
static int saut_index(int vol, int sec, int i, int n, int sens, char *mot, int cap)
{
    int k = 0;

    while (k + 1 < LIB_LETTERS && (int)idx_letter(vol, sec, k + 1) <= i)
        k++;
    while (k > 0 && (int)idx_letter(vol, sec, k) >= n)
        k--;
    if (sens > 0) {
        int j = k + 1;

        while (j < LIB_LETTERS && ((int)idx_letter(vol, sec, j) <= i || (int)idx_letter(vol, sec, j) >= n))
            j++;
        if (j >= LIB_LETTERS)
            return i;
        k = j;
        while (k + 1 < LIB_LETTERS && idx_letter(vol, sec, k + 1) == idx_letter(vol, sec, k))
            k++;                         /* (les lettres sans titre montrent la meme ligne : la derniere est la bonne) */
    } else if ((int)idx_letter(vol, sec, k) == i && k > 0) {
        while (k > 0 && (int)idx_letter(vol, sec, k) >= i)
            k--;
    }
    snprintf(mot, (unsigned)cap, "%c", k == 0 ? '#' : k == LIB_LETTERS - 1 ? '#' : 'A' + k - 1);
    return (int)idx_letter(vol, sec, k);
}

/* La meme chose de ligne en ligne, pour les sections sans table (le nom compare : x.s2 ou x.s1). */
static int nom_initial(ctx_t *c, int i, int deux)
{
    lib_row_t x;
    const char *s;
    int sec;

    if (view_rd(c, i, &x, &sec))
        return 0;
    s = deux ? x.s2 : x.s1;
    if (deux && (s[0] | 32) == 't' && (s[1] | 32) == 'h' && (s[2] | 32) == 'e' && s[3] == ' ' && s[4])
        s += 4;                          /* (les artistes sont ranges sans leur « The » : lib_coll.c) */
    return initiale(s);
}

static int saut_lignes(ctx_t *c, int i, int n, int sens, int deux, char *mot, int cap)
{
    int l = nom_initial(c, i, deux);

    if (sens > 0) {
        int j = i;

        while (j < n && nom_initial(c, j, deux) == l)
            j++;
        if (j >= n)
            j = i;
        i = j;
    } else {
        if (i > 0 && nom_initial(c, i - 1, deux) != l)
            i--;
        l = nom_initial(c, i, deux);
        while (i > 0 && nom_initial(c, i - 1, deux) == l)
            i--;
    }
    snprintf(mot, (unsigned)cap, "%c", nom_initial(c, i, deux));
    return i;
}

static int view_saut(int i, int sens, char *mot, int cap)
{
    ctx_t *c = C();

    if (c->kind == V_SONGS || c->kind == V_ARTISTS || (c->kind == V_GENRES && c->sec == LS_GENRES))
        return saut_index(c->vol, c->sec, i, (int)c->n, sens, mot, cap);
    i += sens * 10;                      /* (un album, une liste : dix lignes) */
    return i < 0 ? 0 : i >= view_count() ? view_count() - 1 : i;
}

static void view_vide(const char **l1, const char **l2)
{
    if (C()->kind == V_LIST && !C()->list) {
        *l1 = MOT_NO_FAVORITES_YET;
        *l2 = MOT_HOLD_THE_PLAY_KEY_ON_A;
    } else if (C()->kind == V_LIST) {
        *l1 = MOT_EMPTY_PLAYLIST;
        *l2 = MOT_HOLD_THE_MENU_KEY_ON_A;
    }
}

const page_t pg_lview = {
    .name = "vue", .kind = PK_LIST, .icon = TU_ALBUMS, .keys = k_list, .title_fn = view_title,
    .count = view_count, .row = view_row, .act = view_act, .enter = view_enter, .tick = view_tick,
    .options = &pg_lopts, .couv = view_couv, .saut = view_saut, .vide = view_vide,
};

/* ---- les listes de lecture ---- */

#define AUTOS (L_N + 2)              /* "Automatiques", elles, "Les tiennes" ; puis "Nouvelle liste", puis g_lists[1..] */

static struct { int8_t l; uint16_t fois; couv_t c[4]; } M = { .l = -1 };   /* les quatre pochettes de la liste choisie */

static int lists_count(void) { return AUTOS + g_nlists - !g_nlists; }

static void lists_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    if (i == 0 || i == AUTOS - 1) {
        r->flags = R_JOUR;
        snprintf(r->text, sizeof r->text, "%s", i ? MOT_YOURS : MOT_AUTOMATIC);
        return;
    }
    if (i < AUTOS) {
        r->icon = k_auto_t[i - 1];
        r->flags = g_cal.bon & 2 && !g_cal.nl[i - 1] ? R_OFF : R_CHEV;
        snprintf(r->text, sizeof r->text, "%s", k_auto[i - 1]);
        return;
    }
    i -= AUTOS;
    if (i == 0) {
        r->icon = TU_AJOUTER;
        snprintf(r->text, sizeof r->text, MOT_NEW_PLAYLIST);
        if (!g_lib.writable[lib_lists_vol()])
            r->flags = R_OFF;
        return;
    }
    r->icon = TU_LISTES;
    r->flags = R_CHEV;
    snprintf(r->text, sizeof r->text, "%s", g_lists[i].name);
}

static void list_open(int k)
{
    m3u_open(k);
    ctx_new(V_LIST, s_vol, 0, 0, 0, nom_liste(k))->list = (uint8_t)k;
    nav_push(&pg_lview, V_LIST);
}

static int cree(const char *nom)
{
    int k = m3u_create(nom);

    if (k < 0)
        nav_toast(0, TOAST_WARN, MOT_CANT_MAKE_A_PLAYLIST_HERE);
    return k;
}

/* Combien de titres dans une liste automatique, une fois comptee sur la musique d'aujourd'hui. */
static uint32_t auto_n(int l) { return g_cal.bon & 2 && g_cal.gen == g_lib.changed ? g_cal.nl[l] : 0u; }

/* Une liste automatique : l'ouvrir, ou la jouer. */
static void auto_ouvre(int l, int joue)
{
    ctx_t *c;

    if (!auto_n(l)) {
        s_qadd = 0;
        nav_toast(0, TOAST_TEXT, g_cal.quoi != 2 ? MOT_NOTHING_YET : comptes_veut() ? MOT_COUNTING_YOUR_PLAYS :
                  lib_busy(0, 0) ? MOT_STILL_SORTING_YOUR_MUSIC : MOT_NO_MUSIC);
        return;
    }
    c = ctx_new(V_AUTO, s_vol, LS_ALBTRK, 0, 0, k_auto[l]);
    c->list = (uint8_t)l;
    auto_ctx(c);
    if (joue)
        play_auto(2, c->first, c->n, 0, k_auto[l]);
    else
        nav_push(&pg_lview, V_AUTO);
}

static void lists_act(int a, int i)
{
    if (i > 0 && i <= L_N) {
        auto_ouvre(i - 1, a == A_OPEN_HOLD);
        return;
    }
    i -= AUTOS;
    if (i < 0 || i >= g_nlists)
        return;
    if (i == 0) {                        /* une nouvelle : elle a un nom tout de suite, Renommer le change */
        int k;

        if (a != A_OPEN || (k = cree(0)) < 0)
            return;
        list_reload();
        nav_set_cursor(AUTOS + k);
        nav_toast(0, TOAST_TEXT, MOT_CREATED, g_lists[k].name);
        return;
    }
    if (a == A_OPEN_HOLD)
        play_list(i, 0, g_lists[i].name);
    else if (a == A_OPEN)
        list_open(i);
}

/* A droite : quatre pochettes d'une liste automatique ; d'une des siennes, celle du premier titre. */
static void lists_couv(int i, couv_t *o, char *l1, char *l2)
{
    static const char *const dit[L_N] = { MOT_IN_THIRTY_DAYS, MOT_THE_NEWEST, MOT_YOU_LOVED_THEM, MOT_TO_DISCOVER };
    int l = i - 1;

    M.l = -1;
    if (l >= 0 && l < L_N) {
        fs_file_t *f;
        uint32_t ou = 0;

        if (!(g_cal.bon & 2))
            return;
        nombre_dit(l1, LEGENDE, g_cal.nl[l], MOT_N_SONG, MOT_N_SONGS);
        snprintf(l2, LEGENDE, "%s", dit[l]);
        if (!g_cal.nl[l] || !(f = fs_open_read(LISTES_FICHIER)))
            return;
        for (int k = 0; k < L_N; k++)
            ou += g_cal.nl[k] * 4u;
        if (fs_seek(f, (long)(ou + (uint32_t)l * sizeof M.c)) >= 0 && fs_read(f, M.c, sizeof M.c) == (long)sizeof M.c)
            M.l = (int8_t)l;
        fs_close(f);
    } else if (i > AUTOS && i - AUTOS < g_nlists) {
        fs_ref_t f;
        int n = m3u_open(i - AUTOS);

        nombre_dit(l1, LEGENDE, n > 0 ? (unsigned)n : 0u, MOT_N_SONG, MOT_N_SONGS);
        if (n > 0 && !m3u_entry(0, &s_e) && !lib_path_ref(s_e.path, &f))
            pochette(&f, o);
    }
}

static void lists_draw(void)
{
    if (M.l < 0) {
        if (g_trace->couv.f.size)
            d_image(&g_trace->couv, 208, 28, 104, 13, 32);
        return;
    }
    d_rond(208, 28, 104, 104, 13, HEX(0x0b0b0b), 32);
    for (int k = 0; k < 4; k++)
        d_image(&M.c[k], 208 + (k & 1) * 53, 28 + (k >> 1) * 53, 51, 9, 32);
}

static void lists_tick(void)
{
    C()->cur = nav_cursor() - AUTOS;
    if (g_cal.quoi != 2 && g_cal.gen != g_lib.changed)
        comptes_demande(2, 0);           /* (un nouvel index sous la page : leurs rangs etaient ceux de l'ancien) */
    if (M.fois != g_cal.fois[1]) {       /* (les comptes sont faits) */
        M.fois = g_cal.fois[1];
        g_vue->couv_i = -1;
        console_change();
    }
}

static void lists_enter(int first)
{
    if (!first)
        m3u_lists();
    if (first ? !comptes_bons(2) : !(g_cal.bon & 2))
        comptes_demande(2, 0);
}

const page_t pg_llists = {
    .name = "listes", .kind = PK_LIST, .icon = TU_LISTES, .keys = k_list, .title = MOT_PLAYLISTS,
    .count = lists_count, .row = lists_row, .act = lists_act, .enter = lists_enter, .tick = lists_tick,
    .options = &pg_lopts, .live = 2, .couv = lists_couv, .draw = lists_draw,
};

/* ---- what an add or an option is about ---- */

static struct {
    uint8_t what, vol;               /* AB_*: the rows of ALBTRK [first, first + n), or one track by path */
    uint32_t first, n;
    m3u_ent_t one;                   /* AB_PATH: Now Playing's track, a list's entry */
    char name[48];                   /* a new playlist's name when made from it */
} B;
enum { AB_NONE, AB_ROWS, AB_PATH };

static void add_to(int k)
{
    if (B.what == AB_ROWS) {
        add_rows(k, B.vol, B.first, B.n);
    } else if (B.what == AB_PATH) {
        int rc = g_lists[k].fav && m3u_has(k, B.one.path) ? 1 : m3u_append(k, &B.one, 1);

        s_nfav = -1;
        nav_toast(0, rc ? TOAST_WARN : TOAST_TEXT, rc == 1 ? MOT_ALREADY_IN :
                  rc ? MOT_CANT_ADD_IT_TO : MOT_ADDED_TO, nom_liste(k));
    }
}

/* The options' subject: the row under the cursor of the page below. 0 when there is none. */
enum { O_PLAY, O_SHUF, O_FAV, O_UNFAV, O_ADDPL, O_REMOVE, O_UP, O_DOWN, O_RENAME, O_DELETE, O_NEXT, O_QADD, O_N };
static uint8_t s_oids[O_N], s_on;
static lib_row_t s_orow;
static int s_osec;

static int subject(void)
{
    ctx_t *b = below();
    int i = b->cur, rc;

    memset(&B, 0, sizeof B);
    s_osec = -1;
    if (b->kind == V_LISTS) {
        rc = i + AUTOS - 1;              /* (une automatique) */
        if (rc >= 0 && rc < L_N ? !auto_n(rc) : i <= 0 || i >= g_nlists)
            return 0;
        snprintf(B.name, sizeof B.name, "%s", i < 0 ? k_auto[rc] : g_lists[i].name);
        return 1;
    }
    if (b->kind == V_LIST) {
        if (m3u_entry(i, &B.one))
            return 0;
        B.what = AB_PATH;
        return 1;
    }
    rc = view_rd(b, i, &s_orow, &s_osec);
    if (rc == -1) {                      /* an artist's All songs */
        B.what = AB_ROWS;
        B.vol = b->vol;
        B.first = b->a_first;
        B.n = b->d;
        snprintf(B.name, sizeof B.name, "%s", b->name);
        s_osec = LS_ARTISTS;
        return 1;
    }
    if (rc)
        return 0;
    B.vol = b->vol;
    B.what = AB_ROWS;
    switch (s_osec) {
    case LS_ALBTRK:
    case LS_SONGS:
        B.first = s_orow.a;
        B.n = 1;
        snprintf(B.name, sizeof B.name, "%s", s_orow.s1);
        break;
    case LS_ALBUMS:
    case LS_ARTALB:
    case LS_GENALB:
    case LS_YEARALB:
    case LS_ARTISTS:
        B.first = s_orow.a;
        B.n = s_orow.b;
        snprintf(B.name, sizeof B.name, "%s", s_orow.s1);
        break;
    default:
        B.what = AB_NONE;
    }
    return 1;
}

static void opt_build(void)
{
    ctx_t *b = below();
    int ok = subject(), lists = g_lib.writable[lib_lists_vol()];

    s_on = 0;
    if (!ok)
        return;
    if (b->kind == V_LISTS) {
        s_oids[s_on++] = O_PLAY;
        s_oids[s_on++] = O_SHUF;
        s_oids[s_on++] = O_NEXT;
        s_oids[s_on++] = O_QADD;
        if (lists && b->cur > 0) {
            s_oids[s_on++] = O_RENAME;
            s_oids[s_on++] = O_DELETE;
        }
        return;
    }
    if (b->kind == V_LIST) {
        s_oids[s_on++] = O_NEXT;
        s_oids[s_on++] = O_QADD;
        if (lists) {
            if (b->list != 0)
                s_oids[s_on++] = O_FAV;
            s_oids[s_on++] = O_ADDPL;
            s_oids[s_on++] = O_REMOVE;
            if (b->cur > 0)
                s_oids[s_on++] = O_UP;
            if (b->cur + 1 < m3u_count())
                s_oids[s_on++] = O_DOWN;
        }
        return;
    }
    if (s_osec != LS_ALBTRK && s_osec != LS_SONGS) {
        s_oids[s_on++] = O_PLAY;
        s_oids[s_on++] = O_SHUF;
    }
    if (B.what == AB_ROWS) {
        s_oids[s_on++] = O_NEXT;
        s_oids[s_on++] = O_QADD;
    }
    if (lists && B.what == AB_ROWS) {
        int fav = 0;

        if (B.n == 1)                    /* a track: in the favourites already? */
            fav = lib_ref_path(&s_orow.ref, s_e.path, sizeof s_e.path) == 0 && m3u_has(0, s_e.path);
        s_oids[s_on++] = fav ? O_UNFAV : O_FAV;
        s_oids[s_on++] = O_ADDPL;
    }
}

static int opt_count(void) { return s_on; }

static void opt_row(int i, row_t *r)
{
    static const char *const names[O_N] = { MOT_PLAY, MOT_PLAY_SHUFFLED, MOT_ADD_TO_FAVORITES, MOT_REMOVE_FROM_FAVORITES,
                                            MOT_ADD_TO_A_PLAYLIST, MOT_REMOVE_FROM_THE_PLAYLIST, MOT_MOVE_UP, MOT_MOVE_DOWN,
                                            MOT_RENAME, MOT_DELETE_THE_PLAYLIST, MOT_PLAY_NEXT, MOT_ADD_TO_THE_QUEUE };
    static const uint8_t icons[O_N] = { TU_ENCOURS, TU_HASARD, TU_FAVORIS, TU_FAVORIS, TU_LISTES, TU_RETIRER,
                                        TU_AVANCE, TU_AVANCE, TU_CRAYON, TU_RETIRER, TU_SUIVANT, TU_FILE };
    int id = s_oids[i < s_on ? i : 0];

    r->id = (uint16_t)id;
    r->icon = icons[id];
    snprintf(r->text, sizeof r->text, "%s", names[id]);
    if (id == O_ADDPL || id == O_RENAME)
        r->flags = R_CHEV;
    if (id == O_FAV && B.what == AB_ROWS && B.n > 1)
        nombre_dit(r->value, sizeof r->value, B.n, MOT_N_SONG, MOT_N_SONGS);
}

static void opt_title(char *o, int cap)
{
    snprintf(o, (unsigned)cap, "%s", B.name[0] ? B.name : B.one.title[0] ? B.one.title : MOT_OPTIONS);
}

static int fav_index(const char *path)   /* its entry in the favourites, -1 */
{
    char want[M3U_PATH];
    int n = m3u_open(0);

    snprintf(want, sizeof want, "%s", path);
    for (int i = 0; i < n; i++)
        if (m3u_entry(i, &s_e) == 0 && !strcmp(s_e.path, want))
            return i;
    return -1;
}

static void opt_act(int a, int i)
{
    ctx_t *b = below();
    int id;

    if (a != A_OPEN || i >= s_on)
        return;
    id = s_oids[i];
    switch (id) {
    case O_NEXT:
    case O_QADD:
        s_qadd = id == O_NEXT ? 1 : 2;
        if (b->kind == V_LIST) {         /* (one entry of the playlist) */
            nav_pop();
            memset(&P, 0, sizeof P);
            P.from_list = 1;
            P.list = (uint8_t)b->list;
            P.first = (uint32_t)b->cur;
            P.n = P.lim = 1;
            play_go(b->name);
            break;
        }
        /* fall through */
    case O_PLAY:
    case O_SHUF:
        if (id == O_SHUF && queue_mode() != Q_SHUFFLE) {
            queue_set_mode(Q_SHUFFLE);   /* (as the browser's Shuffle folder: the play mode) */
            g_cfg.play = Q_SHUFFLE;
            config_save_later();
        }
        nav_pop();
        if (b->kind == V_LISTS && b->cur < 0)
            auto_ouvre((int)b->cur + AUTOS - 1, 1);
        else if (b->kind == V_LISTS)
            play_list(b->cur, 0, g_lists[b->cur].name);
        else if (s_osec == LS_GENRES || s_osec == LS_YEARS)   /* (the albums: the section before) */
            play_rows(b->vol, s_osec - 1, s_orow.c, (int)s_orow.d, B.name);
        else if (b->kind == V_LIST)
            play_list(b->list, 0, b->name);
        else
            s_suite = est_album(s_osec) && id == O_PLAY, play_range(B.vol, LS_ALBTRK, B.first, B.n, B.first, B.name);
        break;
    case O_FAV:
        nav_pop();
        add_to(0);
        break;
    case O_UNFAV: {
        int k;

        nav_pop();
        if (lib_ref_path(&s_orow.ref, s_e.path, sizeof s_e.path) == 0 && (k = fav_index(s_e.path)) >= 0 && m3u_remove(0, k) == 0)
            nav_toast(0, TOAST_TEXT, MOT_REMOVED_FROM_FAVORITES), s_nfav = -1;
        else
            nav_toast(0, TOAST_WARN, MOT_CANT_REMOVE_IT);
        break;
    }
    case O_ADDPL:
        push(&pg_lpick, V_PICK, b->vol, 0, 0, 0, MOT_ADD_TO_A_PLAYLIST);
        break;
    case O_REMOVE:
    case O_UP:
    case O_DOWN: {
        int k = b->list, cur = b->cur, rc;

        nav_pop();
        rc = id == O_REMOVE ? m3u_remove(k, cur) : m3u_move(k, cur, id == O_UP ? -1 : 1);
        list_reload();
        if (rc)
            nav_toast(0, TOAST_WARN, MOT_CANT_CHANGE_THE_PLAYLIST);
        else if (id != O_REMOVE)
            nav_set_cursor(cur + (id == O_UP ? -1 : 1));
        break;
    }
    case O_RENAME:
        push(&pg_ltext, V_TEXT, b->vol, 0, (uint32_t)b->cur, 0, g_lists[b->cur].name);
        break;
    case O_DELETE:
        push(&pg_lask, V_ASK, b->vol, 0, (uint32_t)b->cur, 0, g_lists[b->cur].name);
        break;
    }
}

static void opt_enter(int first)
{
    if (first)
        opt_build();
}

const page_t pg_lopts = {
    .name = "options", .kind = PK_LIST, .icon = TU_REGLAGES, .keys = k_opts, .title_fn = opt_title,
    .count = opt_count, .row = opt_row, .act = opt_act, .enter = opt_enter,
};

/* ---- the playlist picker ---- */

static int pick_count(void) { return g_nlists; }    /* "New playlist", then the playlists */

static void pick_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    r->icon = i ? TU_LISTES : TU_AJOUTER;
    snprintf(r->text, sizeof r->text, "%s", i ? g_lists[i].name : MOT_NEW_PLAYLIST);
    if (!i && B.name[0] && B.what == AB_ROWS && B.n > 1)
        snprintf(r->value, sizeof r->value, "%s", B.name);
}

static void pick_act(int a, int i)
{
    int k = i;

    if (a != A_OPEN || i >= g_nlists)
        return;
    if (i == 0 && (k = cree(B.what == AB_ROWS && B.n > 1 ? B.name : 0)) < 0)
        return;
    nav_pop_to(nav_depth() - 2);        /* the picker and the options */
    add_to(k);
}

static void pick_enter(int first)
{
    if (first)
        m3u_lists();
}

const page_t pg_lpick = {
    .name = "ajouter", .kind = PK_LIST, .icon = TU_LISTES, .keys = k_opts, .title = MOT_ADD_TO_A_PLAYLIST,
    .count = pick_count, .row = pick_row, .act = pick_act, .enter = pick_enter,
};

/* ---- renommer : une roue de lettres (dans le module des cartes : comptes.h bil) ---- */

static const char k_chars[] OVL_RODATA(bil) = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-'&!?.,()#+";
#define NCHARS ((int)sizeof k_chars - 1)
static struct { char s[32]; int ch, lower; } X;

OVL_TEXT(bil) static char lettre(int k)
{
    char c = k_chars[((X.ch + k) % NCHARS + NCHARS) % NCHARS];

    return X.lower && c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
}

OVL_TEXT(bil) static void txt_draw(void)
{
    int l = largeur(&P_s20, X.s, -1), x = l > 280 ? 290 - l : 160 - l / 2;

    d_rond(14, 38, 292, 34, 12, HEX(0x262626), 32);
    d_texte(&P_s20, x, 62, X.s, BLANC, 0, 0, 32);
    d_rond_arc(x + l + 2, 44, 3, 22, 1);
    for (int k = -5; k <= 5; k++) {
        char c = lettre(k), b[4] = { c, 0, 0, 0 };
        int d = k < 0 ? -k : k;

        if (c == ' ')
            memcpy(b, "\xC2\xB7", 3);
        if (!k)
            c_pastille(143, 86, 34, 38);
        d_texte(k ? &P_s17 : &P_s20, 160 + k * 27, 112, b, k ? mele(GRIS, HEX(0x202020), (unsigned)d * 5) : BLANC, 0, 1, 32);
    }
    d_texte(&P_f12, 160, 146, MOT_PLAY_TYPE_BACK_DELETE, GRIS, 300, 1, 32);
    d_texte(&P_f12, 160, 162, MOT_MENU_DONE_HOLD_PLAY_AA, SOMBRE, 300, 1, 32);
}

OVL_TEXT(bil) static void txt_act(int a)
{
    int n = (int)strlen(X.s);

    switch (a) {
    case A_UP:
    case A_DOWN: {
        int st = g_ev && g_ev->gesture == IG_REPEAT ? g_ev->steps : 1;

        X.ch = (X.ch + (a == (nav_kmap(KEY_LIST_DN) == KEY_DOWN ? A_DOWN : A_UP) ? st : -st) % NCHARS + NCHARS) % NCHARS;
        break;
    }
    case A_OPEN:
        if (n < (int)sizeof X.s - 1) {
            char c = lettre(0);

            X.s[n] = c;
            X.s[n + 1] = 0;
            if (n == 0 && c != ' ')
                X.lower = 1;             /* (after a capital: small letters, as names go) */
        }
        break;
    case A_OPEN_HOLD:
        X.lower = !X.lower;
        break;
    case A_SAFE:                         /* BACK: the last character (an empty name: leave) */
        if (!n) {
            nav_pop();
            return;
        }
        while (n > 0 && ((uint8_t)X.s[n - 1] & 0xC0u) == 0x80u)
            n--;                         /* (a whole character) */
        X.s[n > 0 ? n - 1 : 0] = 0;
        if (!X.s[0])
            X.lower = 0;
        break;
    case A_CANCEL:
        nav_pop();
        return;
    case A_DONE: {
        ctx_t *c = C();
        int k = (int)c->first, rc;
        char nm[32];

        while (n && X.s[n - 1] == ' ')
            X.s[--n] = 0;
        snprintf(nm, sizeof nm, "%s", X.s);
        nav_pop_to(nav_depth() - 2);    /* the entry and the options */
        if (!nm[0])
            return;
        rc = m3u_rename(k, nm);
        m3u_lists();
        list_reload();
        nav_toast(0, rc ? TOAST_WARN : TOAST_TEXT, rc ? MOT_CANT_RENAME_IT : MOT_RENAMED, nm);
        return;
    }
    default:
        return;
    }
    console_change();
}

OVL_TEXT(bil) void lib_ui_txt(int quoi, int a)
{
    if (quoi == BIL_TXT_DRAW) {
        txt_draw();
    } else if (quoi == BIL_TXT_ACT) {
        txt_act(a);
    } else if (a) {
        snprintf(X.s, sizeof X.s, "%s", C()->name);
        X.ch = 1;
        X.lower = X.s[0] != 0;
    }
}

static void t_draw(void) { bil(BIL_TXT_DRAW, 0, 0, 0); }
static void t_act(int a, int i) { bil(BIL_TXT_ACT, 0, 0, a); }
static void t_enter(int first) { bil(BIL_TXT_ENTER, 0, 0, first); }

const page_t pg_ltext = {
    .name = "renommer", .kind = PK_CUSTOM, .icon = TU_CRAYON, .keys = k_txt, .title = MOT_RENAME_THE_PLAYLIST,
    .act = t_act, .enter = t_enter, .draw = t_draw,
};

/* ---- supprimer ? ---- */

static int ask_count(void) { return 2; }
static void ask_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    r->icon = i ? TU_COCHE : TU_RETIRER;
    snprintf(r->text, sizeof r->text, "%s", i ? MOT_KEEP_IT : MOT_DELETE_IT);
}
static void ask_enter(int first)
{
    static char l1[64];

    snprintf(l1, sizeof l1, MOT_DELETE, C()->name);
    g_question = (struct question){ l1, MOT_THE_SONGS_STAY_ONLY_THE_LIST, TU_RETIRER };
    if (first)
        nav_set_cursor(1);
}
static void ask_act(int a, int i)
{
    int k = (int)C()->first;

    if (a != A_OPEN && a != A_SAFE)
        return;
    nav_pop_to(nav_depth() - 2);        /* the question and the options */
    if (a == A_OPEN && i == 0) {
        int rc = m3u_delete(k);

        m3u_lists();
        list_reload();
        nav_toast(0, rc ? TOAST_WARN : TOAST_TEXT, rc ? MOT_CANT_DELETE_IT : MOT_PLAYLIST_DELETED);
    }
}

const page_t pg_lask = {
    .name = "supprimer", .kind = PK_QUESTION, .icon = TU_LISTES, .keys = k_question, .title = MOT_PLAYLISTS,
    .count = ask_count, .row = ask_row, .act = ask_act, .enter = ask_enter,
};

/* ---- l'etagere (pg_home, ecrans.c) ---- */

static void etagere_lit(void)
{
    ctx_t *c = &s_ctx[0];

    if (!(g_lib_view[s_vol].ok && g_lib_view[s_vol].tr.ntracks))
        s_vol = default_vol();
    memset(c, 0, sizeof *c);
    c->kind = V_ETAGERE;
    c->vol = (uint8_t)s_vol;
    c->sec = LS_ARTALB;
    c->n = g_lib_view[s_vol].ok ? idx_rows(s_vol, LS_ARTALB) : 0;
}

static void etagere_vide(const char **l1, const char **l2)
{
    static char b[48];
    int bv, pct;

    if (lib_busy(&bv, &pct)) {
        snprintf(b, sizeof b, MOT_PERCENT, (unsigned)pct);
        *l1 = MOT_SORTING_YOUR_MUSIC;
        *l2 = b;
    } else if (!g_lib.mounted[1]) {
        *l1 = MOT_NO_MICROSD_CARD;
        *l2 = MOT_SLIDE_YOURS_IN_TO_GET_YOUR;
    } else {
        *l1 = MOT_NO_MUSIC_YET;
        *l2 = MOT_COPY_YOUR_ALBUMS_ONTO_THE_CARD;
    }
}

/* L'album du titre en cours, dans la section sec : sa ligne, ou -1. D'abord celle ou l'on est. */
static int album_en_cours(int v, int sec, int pres, lib_row_t *x)
{
    audio_status_t st;
    lib_row_t t;
    int n;

    audio_status(&st);
    if (!st.seq || st.track.ref.vol != v || !g_lib_view[v].ok)
        return -1;
    n = (int)idx_rows(v, sec);
    for (int k = -1; k < n; k++) {
        int i = k < 0 ? pres : k;

        if (i < 0 || i >= n || rd(v, sec, (uint32_t)i, x) || rd(v, LS_ALBTRK, x->a, &t) || t.ref.pclus != st.track.ref.pclus)
            continue;
        for (uint32_t p = 0; p < x->b && p < 400u; p++)
            if (!rd(v, LS_ALBTRK, x->a + p, &t) && playing(&t.ref))
                return i;
    }
    return -1;
}

/* The playing track as a list entry: its path (from the index, else the queue's folder). */
static int np_entry(m3u_ent_t *e)
{
    audio_status_t st;
    track_info_t ti;
    char name[FS_NAME_MAX];

    memset(e, 0, sizeof *e);
    audio_status(&st);
    if (!st.seq)
        return -1;
    if (lib_ref_path(&st.track.ref, e->path, sizeof e->path)) {
        const char *src = player_source();

        if (!src || src[0] != '/' || fs_ref_name(&st.track.ref, name, sizeof name) ||
            snprintf(e->path, sizeof e->path, "%s/%s", src, name) >= (int)sizeof e->path)
            return -1;
        {
            fs_ref_t r;              /* (a queue of a whole tree: the source is not its folder) */

            if (lib_path_ref(e->path, &r) || r.clus != st.track.ref.clus)
                return -1;
        }
    }
    player_get_track(&ti);
    snprintf(e->title, sizeof e->title, "%s", ti.title);
    snprintf(e->artist, sizeof e->artist, "%s", ti.artist);
    e->dur = ti.duration_ms > 0 ? (int)(ti.duration_ms / 1000) : -1;
    return 0;
}

static uint32_t s_fav_seq;
static int s_fav;

int lib_ui_np_fav(void)
{
    audio_status_t st;

    audio_status(&st);
    if (st.seq != s_fav_seq) {
        s_fav_seq = st.seq;
        if (!g_nlists)
            m3u_lists();
        s_fav = np_entry(&s_e) == 0 && m3u_has(0, s_e.path);
    }
    return s_fav;
}

void lib_ui_np(int what)
{
    if (what == LIB_NP_ALBUM) {
        lib_row_t x;
        int v = g_lect.ref.vol, i = album_en_cours(v, LS_ARTALB, -1, &x);

        if (i < 0) {
            nav_toast(0, TOAST_WARN, MOT_ITS_ALBUM_ISNT_IN_THE_LIBRARY);
            return;
        }
        nav_home();
        if (!rd(v, LS_ARTALB, (uint32_t)i, &x) && x.b > 1)   /* (relue : l'accueil s'est servi du tampon) */
            ouvre_album(v, &x, 0);
        return;
    }
    if (!g_nlists)
        m3u_lists();
    if (np_entry(&s_e)) {
        nav_toast(0, TOAST_WARN, MOT_CANT_FIND_THAT_SONG_ANYMORE);
        return;
    }
    if (what == LIB_NP_FAV) {
        char p[M3U_PATH];

        snprintf(p, sizeof p, "%s", s_e.path);
        fav_bascule(p, g_lect.titre, g_lect.artiste, g_lect.dur ? (int)g_lect.dur : -1);
        s_fav_seq = 0;
        return;
    }
    if (!g_lib.writable[lib_lists_vol()]) {
        nav_toast(0, TOAST_WARN, MOT_CANT_SAVE_PLAYLISTS_HERE);
        return;
    }
    memset(&B, 0, sizeof B);
    B.one = s_e;
    B.what = AB_PATH;
    m3u_lists();
    push(&pg_lpick, V_PICK, s_vol, 0, 0, 0, "");
}

/* ---- les autres entrees ---- */

static void compte(int quoi, char *o, int cap)
{
    const lib_trailer_t *t = &g_lib_view[s_vol].tr;
    int ok = g_lib_view[s_vol].ok, bv, pct;
    unsigned n = 0;

    if (quoi == LIBV_JOURNAL || (ok && quoi == LIBV_HASARD)) {
        snprintf(o, (unsigned)cap, "%s", quoi == LIBV_HASARD ? MOT_YOUR_WHOLE_LIBRARY_SHUFFLED : MOT_EVERYTHING_YOUVE_PLAYED);
        return;
    }
    if (quoi != LIBV_FAVORIS && quoi != LIBV_LISTES && !ok) {
        snprintf(o, (unsigned)cap, lib_busy(&bv, &pct) ? MOT_SORTING_PERCENT : MOT_NO_MUSIC, pct);
        return;
    }
    switch (quoi) {
    case LIBV_ALBUMS:   nombre_dit(o, cap, t->nalbums, MOT_N_ALBUM, MOT_N_ALBUMS); break;
    case LIBV_ARTISTES: nombre_dit(o, cap, t->nartists, MOT_N_ARTIST, MOT_N_ARTISTS); break;
    case LIBV_TITRES:   nombre_dit(o, cap, t->ntracks, MOT_N_SONG, MOT_N_SONGS); break;
    case LIBV_GENRES:   nombre_dit(o, cap, idx_rows(s_vol, LS_GENRES), MOT_N_GENRE, MOT_N_GENRES); break;
    case LIBV_ANNEES:   nombre_dit(o, cap, idx_rows(s_vol, LS_YEARS), MOT_N_YEAR, MOT_N_YEARS); break;
    case LIBV_LISTES:
        if (!g_nlists)
            m3u_lists();
        n = (g_nlists > 0 ? (unsigned)g_nlists - 1u : 0u) + (ok ? L_N : 0u);
        n ? nombre_dit(o, cap, n, MOT_N_PLAYLIST, MOT_N_PLAYLISTS) : (void)snprintf(o, (unsigned)cap, "%s", MOT_NO_LISTS_YET);
        break;
    case LIBV_BILAN: bilan_dit(o, cap); break;
    case LIBV_FAVORIS:
        if (s_nfav < 0) {
            m3u_lists();
            s_nfav = (int16_t)(g_nlists && g_lists[0].size ? m3u_open(0) : 0);
        }
        n = s_nfav > 0 ? (unsigned)s_nfav : 0u;
        n ? nombre_dit(o, cap, n, MOT_N_SONG, MOT_N_SONGS) : (void)snprintf(o, (unsigned)cap, "%s", MOT_NO_SONGS_YET);
        break;
    }
}

static void ouvre(int quoi)
{
    if (quoi == LIBV_JOURNAL) {
        ap_journal(J_OUVRE, 0, 0, 0, 0);
        return;
    }
    if (quoi != LIBV_FAVORIS && quoi != LIBV_LISTES && !(g_lib_view[s_vol].ok && g_lib_view[s_vol].tr.ntracks)) {
        nav_toast(0, TOAST_WARN, lib_busy(0, 0) ? MOT_STILL_SORTING_YOUR_MUSIC : MOT_NO_MUSIC);
        return;
    }
    switch (quoi) {
    case LIBV_ARTISTES: push(&pg_lview, V_ARTISTS, s_vol, LS_ARTISTS, 0, idx_rows(s_vol, LS_ARTISTS), MOT_ARTISTS); break;
    case LIBV_TITRES:   push(&pg_lview, V_SONGS, s_vol, LS_SONGS, 0, idx_rows(s_vol, LS_SONGS), MOT_SONGS); break;
    case LIBV_GENRES:   push(&pg_lview, V_GENRES, s_vol, LS_GENRES, 0, idx_rows(s_vol, LS_GENRES), MOT_GENRES); break;
    case LIBV_ANNEES:   push(&pg_lview, V_GENRES, s_vol, LS_YEARS, 0, idx_rows(s_vol, LS_YEARS), MOT_YEARS); break;
    case LIBV_FAVORIS:  m3u_lists(); list_open(0); break;
    case LIBV_LISTES:   m3u_lists(); push(&pg_llists, V_LISTS, s_vol, 0, 0, 0, ""); break;
    case LIBV_HASARD:   play_rows(s_vol, 0, 0, -1, MOT_SHUFFLE); break;
    case LIBV_BILAN:    nav_push(&pg_bilan, 0); break;
    }
}

int lib_ui_home(int op, int i, void *a, void *b, void *c)
{
    ctx_t *h = &s_ctx[0];
    lib_row_t x;

    switch (op) {
    case LH_COUNT:
        if (g_lib.changed != s_changed) {                /* (un index est arrive, ou parti) */
            s_changed = g_lib.changed;
            s_nfav = -1;
            etagere_lit();
        }
        return (int)h->n;
    case LH_ROW:
        if (!rd(h->vol, LS_ARTALB, (uint32_t)i, &x)) {
            row_t *r = a;

            r->id = (uint16_t)i;
            put(r->text, sizeof r->text, x.s1, MOT_UNKNOWN_ALBUM);
            put(r->value, sizeof r->value, x.s2, MOT_UNKNOWN_ARTIST);
        }
        break;
    case LH_COUV:
        if (!rd(h->vol, LS_ARTALB, (uint32_t)i, &x))
            couv_piste(h->vol, x.a, a);
        break;
    case LH_ACT:
        if (*(int *)a == A_DONE)
            nav_push(&pg_lopts, V_OPTS);
        else if (*(int *)a == A_OPEN && !rd(h->vol, LS_ARTALB, (uint32_t)i, &x))
            ouvre_album(h->vol, &x, 0);
        break;
    case LH_ENTER:
        etagere_lit();
        s_changed = g_lib.changed;
        break;
    case LH_TICK:
        h->cur = nav_cursor();
        break;
    case LH_SAUT:
        return saut_lignes(h, i, (int)h->n, *(int *)a, 1, b, *(int *)c);
    case LH_VIDE:
        etagere_vide(a, b);
        break;
    case LH_OUVRE:
        ouvre(i);
        break;
    case LH_COMPTE:
        compte(i, a, *(int *)b);
        break;
    case LH_SUIT:
        i = album_en_cours(h->vol, LS_ARTALB, h->cur, &x);
        if (i >= 0) {
            h->cur = i;
            nav_root_cursor(i);
        }
        break;
    case LH_CHEMIN: {
        int k = dirlist_kind(a);

        if (c)
            *(int *)c = k;
        return k ? lib_path_ref(a, b) : -1;
    }
    case LH_CHEMIN_LU: {
        static m3u_ent_t e;

        comptes_ferme();                 /* (c'est pour ecrire dans le journal, qu'ils sont peut-etre en train de lire) */
        if (np_entry(&e))
            return -1;
        snprintf(a, (unsigned)i, "%s", e.path);
        return 0;
    }
    case LH_FAVORI: {
        char p[M3U_PATH], t[96], ar[64];                 /* (les mots sont dans le tampon du journal) */

        snprintf(p, sizeof p, "%s", (const char *)a);
        snprintf(t, sizeof t, "%s", (const char *)b);
        snprintf(ar, sizeof ar, "%s", (const char *)c);
        fav_bascule(p, t, ar, -1);
        s_fav_seq = 0;
        break;
    }
    case LH_FILE: {
        int (*get)(int, fs_ref_t *, int *) = (int (*)(int, fs_ref_t *, int *))a;

        return player_open_list(i, 0, get, "");
    }
    case LH_RELIRE:
        lib_request(s_vol, 1);
        break;
    case LH_SOURCE:
        if (i >= 0 && g_lib_view[!s_vol].ok && g_lib_view[!s_vol].tr.ntracks) {
            s_vol = !s_vol;
            s_changed = g_lib.changed - 1u;
        }
        return s_vol | (g_lib_view[!s_vol].ok && g_lib_view[!s_vol].tr.ntracks ? 2 : 0);
    }
    return 0;
}

void lib_notice(const char *s)
{
    nav_toast(0, TOAST_WARN, "%s", s);
}
