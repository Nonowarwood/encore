/*
 * ecrans.c -- Console : le menu, l'ecran de lecture et ses paroles, ses options, la file d'attente, la
 * minuterie. L'etagere et les listes de musique sont dans lib_ui.c, le journal dans journal.c, les
 * reglages dans reglages.c.
 */
#include <stdio.h>
#include <string.h>

#include "audio/audio.h"
#include "drivers/bt_jieli.h"
#include "drivers/clock.h"
#include "player.h"
#include "services/config.h"
#include "services/lib.h"
#include "services/log.h"
#include "services/power.h"
#include "services/queue.h"
#include "console.h"
#include "ecrans.h"
#include "langue.h"
#include "lib_ui.h"
#include "pochettes.h"
#include "ui.h"

#define SUR " \xC2\xB7 "
#define AP "\xE2\x80\x99"
#define MOINS "\xE2\x88\x92"

lecture_t g_lect;
uint32_t g_sommeil;

/* ---- les tables de touches --------------------------------------------------------------------- */

#define HAUTBAS { KEY_LIST_UP, IG_DOWN, A_UP }, { KEY_LIST_DN, IG_DOWN, A_DOWN }
#define RETOUR { KEY_BACK, IG_TAP, A_BACK }, { KEY_BACK, IG_HOLD, A_HOME }
const keydef_t k_list[] = {
    HAUTBAS, { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_OPEN_HOLD },
    { KEY_MENU, IG_TAP, A_MENU }, { KEY_MENU, IG_HOLD, A_OPTIONS }, RETOUR, { 0 }
};
const keydef_t k_opts[] = {
    HAUTBAS, { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_MENU, IG_TAP, A_BACK }, RETOUR, { 0 }
};
const keydef_t k_question[] = {
    HAUTBAS, { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_BACK, IG_TAP, A_SAFE }, { 0 }
};
const keydef_t k_tuiles_t[] = {
    HAUTBAS, { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_NP }, { KEY_MENU, IG_TAP, A_BACK }, RETOUR, { 0 }
};
static const keydef_t k_np[] = {
    { KEY_SELECT, IG_TAP, A_PLAY }, { KEY_SELECT, IG_HOLD, A_FAV },
    { KEY_MENU, IG_TAP, A_PAROLES }, { KEY_MENU, IG_HOLD, A_OPTIONS }, RETOUR, { 0 }
};
static const keydef_t k_par[] = {
    { KEY_SELECT, IG_TAP, A_PLAY }, { KEY_SELECT, IG_HOLD, A_FAV },
    { KEY_MENU, IG_TAP, A_BACK }, { KEY_MENU, IG_HOLD, A_OPTIONS }, RETOUR, { 0 }
};

/* ---- le son ------------------------------------------------------------------------------------ */

int volume_cran(void)
{
    int v = player_get_volume() + VOL_MAX;

    return v < 0 ? 0 : v > VOL_MAX ? VOL_MAX : v;
}

void volume_regle(int d)
{
    int v = volume_cran() + d;

    v = v < 0 ? 0 : v > VOL_MAX ? VOL_MAX : v;
    player_set_volume(v ? v - VOL_MAX : -90);             /* (tout en bas : le silence) */
    console_volume();
}

/* ---- le titre en cours ------------------------------------------------------------------------- */

static struct { uint8_t type, tard; uint32_t avant, t; char chemin[300]; int (*fn)(void); } s_dem;
enum { DEM_FICHIER = 1, DEM_DOSSIER, DEM_FN };

int np_loaded(void) { return g_lect.seq != 0; }

/* "03 - Nom.flac" : le nom seul, et son numero */
int sans_numero(const char *nom, int fichier, char *out, int cap)
{
    const char *p = nom, *pt = fichier ? strrchr(nom, '.') : NULL;
    int num = 0, nd = 0, n;

    while (*p >= '0' && *p <= '9' && nd < 3)
        num = num * 10 + (*p++ - '0'), nd++;
    if (fichier && nd && (*p == '.' || *p == ' ' || *p == '-' || *p == '_') && p[1] && p != pt) {
        while (*p == '.' || *p == ' ' || *p == '-' || *p == '_')
            p++;
    } else {
        p = nom;
        num = 0;
    }
    n = pt && pt > p ? (int)(pt - p) : (int)strlen(p);
    n = n > cap - 1 ? cap - 1 : n;
    memcpy(out, p, (size_t)n);
    out[n] = 0;
    return num;
}

/* Du coreen, du chinois ou du japonais entre a et b */
static int ideogrammes(const char *a, const char *b)
{
    while (a < b) {
        int c = utf8(&a);

        if ((c >= 0x1100 && c < 0x1200) || (c >= 0x3040 && c < 0x3190) || (c >= 0x4E00 && c < 0xA000) || (c >= 0xAC00 && c < 0xD7A4))
            return 1;
    }
    return 0;
}

/* Un titre coreen suivi de son nom en lettres latines entre parentheses : ce nom, et ce qui le suit. */
void lisible(char *s)
{
    char *o = strchr(s, '('), *f;
    int n = 0;

    if (ENCORE_PUBLIC || !o || !ideogrammes(s, o))        /* (la version a partager montre les noms tels qu'ils sont ecrits) */
        return;
    for (f = o; *f; f++)
        if ((n += (*f == '(') - (*f == ')')) == 0)
            break;
    if (!*f || f == o + 1 || ideogrammes(o + 1, f))
        return;
    memmove(s, o + 1, (size_t)(f - o - 1));
    memmove(s + (f - o - 1), f + 1, strlen(f + 1) + 1u);
}

/* "NewJeans 2nd EP 'Get Up'", de NewJeans : "Get Up" */
void court(char *album, const char *artiste)
{
    static const char q[4][4] = { "'", "\"", "\xE2\x80\x98", "\xE2\x80\x9C" }, r[4][4] = { "'", "\"", "\xE2\x80\x99", "\xE2\x80\x9D" };
    size_t n = strlen(artiste), l = strlen(album);
    char *a = NULL;
    int k = 0, fin = 0;

    if (!n || l <= n + 2u || strncmp(album, artiste, n) || album[n] != ' ')
        return;
    for (int i = 0; i < 4; i++) {
        char *p = strstr(album + n, q[i]);

        if (p && (!a || p < a))
            a = p, k = (int)strlen(q[i]);
        if (l > strlen(r[i]) && !strcmp(album + l - strlen(r[i]), r[i]))
            fin = (int)strlen(r[i]);
    }
    if (!a || !fin || a + k >= album + l - (size_t)fin)
        return;
    l = (size_t)(album + l - (size_t)fin - (a + k));
    memmove(album, a + k, l);
    album[l] = 0;
}

/* Le titre dans sa colonne de 136 pixels : la plus grande police ou il tient en deux lignes. */
static const police_t *const k_titre[3] = { &P_s20, &P_s17, &P_s14 };

static void met_en_page(void)
{
    int coupe;

    for (int f = 0; f < 3; f++) {
        g_lect.police = (uint8_t)f;
        g_lect.nl = (uint8_t)lignes(k_titre[f], g_lect.titre, 136, 3, g_lect.l, &coupe);
        if (g_lect.nl <= 2 && !coupe)
            return;
    }
}

static void charge(const audio_status_t *st)
{
    track_info_t ti;

    memset(&g_lect, 0, sizeof g_lect);
    g_lect.seq = st->seq;
    if (!st->seq)
        return;
    g_lect.ref = st->track.ref;
    player_get_track(&ti);
    sans_numero(ti.title, !ti.artist[0], g_lect.titre, sizeof g_lect.titre);
    snprintf(g_lect.artiste, sizeof g_lect.artiste, "%s", ti.artist);
    snprintf(g_lect.album, sizeof g_lect.album, "%s", ti.album);
    lisible(g_lect.titre);
    lisible(g_lect.artiste);
    lisible(g_lect.album);
    court(g_lect.album, g_lect.artiste);
    g_lect.dur = ti.duration_ms > 0 ? (uint32_t)(ti.duration_ms / 1000) : 0;
    pochette(&st->track.ref, &g_lect.couv);
    g_lect.favori = (uint8_t)ap_lib_np_fav();
    met_en_page();
}

/* Le titre en cours n'existe plus (carte retiree, fichiers changes par l'ordinateur) : l'ecran le quitte. */
static uint32_t s_oubli;

void lecture_oublie(void)
{
    audio_status_t st;
    int k = nav_find(&pg_np);

    audio_status(&st);
    s_oubli = st.seq;
    s_dem.type = 0;
    memset(&g_lect, 0, sizeof g_lect);
    if (k > 0)
        nav_pop_to(k);
    console_change();
}

void lecture_carte_partie(void)
{
    if (np_loaded() && g_lect.ref.vol == 1) {
        player_stop();
        lecture_oublie();
    }
    nav_toast(0, TOAST_WARN, L("Carte microSD retir\xC3\xA9" "e", "microSD card removed"));
}

void lecture_suit(void)
{
    static uint32_t s_jalon, s_ecoute;                    /* le temps vraiment ecoute de ce titre */
    static uint8_t s_note;
    static uint32_t s_arret;                              /* (un titre qui se charge n'est pas une pause) */
    audio_status_t st;
    uint32_t now = time_ms(), pos;
    int joue = player_get_state() == PLAYER_PLAYING, connu;

    audio_status(&st);
    if (st.playing)
        s_oubli = 0;
    /* Le moteur annonce un titre un instant avant de savoir lequel : on attend. Et un arret (fin de la
     * file, disque USB) garde le titre a l'ecran : lecture le reprend. */
    connu = st.seq && (st.track.ref.clus || st.track.rate) && st.seq != s_oubli;
    if (connu && st.seq != g_lect.seq && !(s_dem.type || (g_lect.seq == 0xFFFFFFFFu && st.seq == s_dem.avant))) {
        int meme = g_lect.seq && g_lect.seq != 0xFFFFFFFFu && st.seq && st.track.ref.clus == g_lect.ref.clus &&
                   st.track.ref.vol == g_lect.ref.vol;

        if (meme && player_get_position_ms() > 3000) {
            g_lect.seq = st.seq;                          /* (le meme fichier : on s'est deplace dedans) */
        } else {
            charge(&st);
            s_ecoute = 0;
            s_note = 0;
            lib_etagere_suit();                           /* l'etagere se range sur l'album qui joue */
            console_change();
        }
    }
    if (joue && now - s_jalon < 1000u)
        s_ecoute += now - s_jalon;
    s_jalon = now;
    if (!s_note && g_lect.seq && g_lect.seq != 0xFFFFFFFFu &&
        s_ecoute >= (g_lect.dur && g_lect.dur < 60u ? g_lect.dur * 500u : 30000u)) {
        s_note = 1;                                       /* trente secondes, ou la moitie : c'est ecoute */
        journal_note();
    }
    if (joue || s_dem.type || g_lect.seq == 0xFFFFFFFFu)
        s_arret = now;
    joue = joue || (player_get_state() != PLAYER_PAUSED && now - s_arret < 1500u);
    if (g_lect.seq == 0xFFFFFFFFu && !s_dem.type && !st.playing && now - s_dem.t > 4000u) {
        lecture_oublie();                                 /* (demande, mais jamais partie) */
        nav_toast(0, TOAST_DANGER, L("Impossible de lire ce titre", "Can" AP "t play this song"));
        return;
    }
    if (g_lect.pause != !joue) {
        g_lect.pause = (uint8_t)!joue;
        console_change();
    }
    g_lect.ms = (uint32_t)player_get_position_ms();
    pos = g_lect.ms / 1000u;
    if (pos != g_lect.pos) {
        g_lect.pos = pos;
        if (nav_top() == &pg_np)
            ui_invalidate(172, 122, 311, 153);
    }
}

static void demande(int type, const char *chemin, const char *nom)
{
    audio_status_t st;

    audio_status(&st);
    snprintf(s_dem.chemin, sizeof s_dem.chemin, "%s", chemin);
    s_dem.type = (uint8_t)type;
    s_dem.tard = 0;
    s_dem.avant = st.seq;
    memset(&g_lect, 0, sizeof g_lect);
    g_lect.seq = 0xFFFFFFFFu;                             /* (pas encore un titre : lecture_suit prendra le nouveau) */
    sans_numero(nom, 1, g_lect.titre, sizeof g_lect.titre);
    lisible(g_lect.titre);
    g_lect.couv = g_vue->couv_i == nav_cursor() ? g_vue->couv : (couv_t){ { 0 }, HEX(0x808080) };
    if (g_vue->p && g_vue->p->kind == PK_ETAGERE)
        g_lect.couv = g_vue->u.c[nav_cursor() & 7].c;
    met_en_page();
    go_np();
}

void np_play_fn(const char *nom, int (*fn)(void))
{
    demande(DEM_FN, "", nom);
    s_dem.fn = fn;
}

static long s_va = -1;                                    /* une place a rejoindre apres l'image (ms) */

void nav_after(void)
{
    int t = s_dem.type, rc;

    if (s_va >= 0) {
        if (player_seek(s_va) != PLAYER_OK)
            nav_toast(0, TOAST_WARN, L("Impossible de se d\xC3\xA9placer ici", "Can" AP "t seek in this song"));
        s_va = -1;
    }
    if (!t)
        return;
    if (!s_dem.tard) {                                    /* (l'image de la lecture d'abord, la musique au tour suivant) */
        s_dem.tard = 1;
        return;
    }
    s_dem.type = 0;
    s_dem.t = time_ms();
    rc = t == DEM_FICHIER ? player_open(s_dem.chemin) : t == DEM_DOSSIER ? player_open_tree(s_dem.chemin) : s_dem.fn();
    if (rc == PLAYER_OK) {
        if (audio_paused())                               /* (sinon l'ancien titre reprendrait) */
            player_stop();
        rc = player_play();
    }
    if (rc != PLAYER_OK) {
        log_printf("lecture: refus (%d)", rc);
        log_flush("error");
        s_dem.avant = 0xFFFFFFFFu;
        if (nav_top() == &pg_np)
            nav_pop();
        nav_toast(0, TOAST_DANGER, rc == PLAYER_ERR_EMPTY ? L("Rien \xC3\xA0 \xC3\xA9" "couter ici", "Nothing to play here") : L("Impossible de lire ce titre", "Can" AP "t play this song"));
    }
}

static void suite(int rc)
{
    if (rc != PLAYER_OK)
        nav_toast(0, TOAST_TEXT, L("C" AP "est la fin de la file", "That" AP "s the end of the queue"));
    else if (player_get_state() == PLAYER_PAUSED)
        player_play();
}

void np_act(int a, int i)
{
    (void)i;
    switch (a) {
    case A_PLAY:
        if (player_get_state() == PLAYER_PLAYING)
            player_pause();
        else
            log_printf("ui: play: %d", player_play());
        break;
    case A_NEXT:
        suite(player_next());
        break;
    case A_PREV:
        suite(player_prev());
        break;
    case A_FAV:
        if (np_loaded()) {
            ap_lib_np(LIB_NP_FAV);
            g_lect.favori = (uint8_t)ap_lib_np_fav();
        }
        break;
    case A_PAROLES:
        if (paroles_y())
            nav_push(&pg_paroles, 0);
        else
            nav_toast(0, TOAST_TEXT, L("Pas de paroles", "No lyrics"));
        break;
    }
    console_change();
}

/* ---- l'ecran de lecture ------------------------------------------------------------------------ */

static void np_draw(void)
{
    static const uint8_t pas[3] = { 24, 21, 18 };
    int y = g_lect.nl > 1 ? 50 : 62;
    char b[16];

    if (!g_sans) {
        c_tuile(&g_lect.couv, 12, 12, 146, 15, 0, 32);
        if (g_lect.pause && g_lect.seq != 0xFFFFFFFFu) {
            d_rond(12, 12, 146, 146, 15, 0, 14);
            d_petit(PT_PAUSE, 65, 65, BLANC, 32);
        }
    }
    if (g_lect.favori)
        d_petit(PT_COEUR, 172, 5, ROSE, 32);
    else if (!g_lect.pause)
        c_barres(173, 17);
    for (int i = 0; i < g_lect.nl; i++, y += pas[g_lect.police])
        d_ligne(k_titre[g_lect.police], 172, y, g_lect.titre, &g_lect.l[i], BLANC, 0, 32);
    d_texte(&P_f15, 172, y - 1, g_lect.artiste, HEX(0xc9c9c9), 136, 0, 32);
    c_jauge(172, 124, 136, 8, g_lect.dur ? (int)(136u * (g_lect.pos < g_lect.dur ? g_lect.pos : g_lect.dur) / g_lect.dur) : 0,
            HEX(0x3c3c3c));
    fmt_temps(b, sizeof b, g_lect.pos);
    d_texte(&P_f13, 172, 149, b, GRIS, 0, 0, 32);
    if (g_lect.dur) {
        memcpy(b, MOINS, 4);
        fmt_temps(b + 3, sizeof b - 3, g_lect.pos < g_lect.dur ? g_lect.dur - g_lect.pos : 0);
        d_texte(&P_f13, 308, 149, b, GRIS, 0, 2, 32);
    }
}

const page_t pg_np = {
    .name = "lecture", .kind = PK_CUSTOM, .icon = TU_ENCOURS, .keys = k_np, .act = np_act, .draw = np_draw,
    .options = &pg_np_opts,
};

/* ---- les paroles ------------------------------------------------------------------------------- */

static void par_enter(int first)
{
    if (first)
        g_par.pos = -1;
    paroles_y();
    paroles_suit(0);
}

static void par_tick(void)
{
    static uint32_t s_t;
    static uint32_t s_seq;
    uint32_t now = time_ms(), dt = now - s_t;

    s_t = now;
    if (g_lect.seq != s_seq) {                            /* un autre titre : ses paroles, ou la pochette */
        s_seq = g_lect.seq;
        if (s_seq == 0xFFFFFFFFu || !paroles_y()) {
            nav_pop();
            return;
        }
    }
    if (paroles_suit(dt > 60u ? 60 : (int)dt))
        console_change();
    else if (!g_lect.pause)
        ui_invalidate(0, 166, 319, 169);
}

static void par_draw(void)
{
    plume_t p;
    int f = (int)(g_par.pos >> 16);

    if (!g_sans)
        c_tuile(&g_lect.couv, 10, 6, 28, 6, 0, 32);
    d_texte(&P_f13, 46, 18, g_lect.titre, BLANC, 190, 0, 32);
    d_texte(&P_f12, 46, 32, g_lect.artiste, GRIS, 190, 0, 32);
    p = d_coupe(0, 38, LARG, HAUT - 38);
    for (int i = 0; i < g_par.nb; i++) {
        const bloc_t *b = &g_par.b[i];
        int e = (int)((b->n * 65536 - g_par.pos) >> 11), s = g_par.rang < 0 ? 0 : 32 - (e < 0 ? -e : e);
        uint16_t c = mele(b->n < f || (b->n == f && (g_par.pos & 0xFFFF)) ? HEX(0x565656) : HEX(0x7c7c7c), BLANC,
                          (unsigned)(s < 0 ? 0 : s));

        for (int n = 0; n < b->nl; n++) {
            int y = b->y + n * 27, a = (y - 46) * 2;

            if (a <= 0 || y > HAUT + 24)
                continue;
            a = a > 32 ? 32 : a;
            if (!b->t[0])
                d_petit(PT_NOTE, 12, y - 16, c, (unsigned)a);
            else
                d_ligne(&P_s20, 12, y, b->t, &b->l[n], c, 0, (unsigned)a);
        }
    }
    d_remet(p);
    d_rect(0, 167, LARG, 3, HEX(0x2a2a2a), 32);
    if (g_lect.dur) {
        p = d_coupe(0, 167, (int)((uint64_t)g_lect.ms * LARG / (g_lect.dur * 1000u)), 3);
        d_rond_arc(0, 167, LARG, 3, 0);
        d_remet(p);
    }
}

const page_t pg_paroles = {
    .name = "paroles", .kind = PK_CUSTOM, .icon = TU_PAROLES, .keys = k_par, .act = np_act, .draw = par_draw,
    .enter = par_enter, .tick = par_tick, .options = &pg_np_opts,
};

/* ---- le menu ----------------------------------------------------------------------------------- */

enum { M_ENCOURS, M_ALBUMS, M_ARTISTES, M_TITRES, M_FAVORIS, M_EXPLORER, M_JOURNAL, M_HASARD, M_REGLAGES, M_N };

static int menu_count(void) { return M_N; }

static int menu_tuile(int i)
{
    static const uint8_t t[M_N] = { TU_ENCOURS, TU_ALBUMS, TU_ARTISTES, TU_TITRES, TU_FAVORIS, TU_EXPLORER, TU_JOURNAL,
                                    TU_HASARD, TU_REGLAGES };

    return t[i] | (i == M_ENCOURS && !np_loaded() ? 0x100 : 0);
}

static void menu_row(int i, row_t *r)
{
    static const char *const nom[M_N] = { L("En cours", "Now playing"), "Albums", L("Artistes", "Artists"), L("Titres", "Songs"), L("Favoris", "Favorites"), L("Explorer", "Browse"), "Journal",
                                          L("Au hasard", "Shuffle"), L("R\xC3\xA9glages", "Settings") };

    snprintf(r->text, sizeof r->text, "%s", nom[i]);
    switch (i) {
    case M_ENCOURS:
        if (np_loaded())
            snprintf(r->value, sizeof r->value, g_lect.artiste[0] ? "%.26s" SUR "%s" : "%.50s", g_lect.titre, g_lect.artiste);
        else
            snprintf(r->value, sizeof r->value, L("Rien pour l" AP "instant", "Nothing yet"));
        break;
    case M_EXPLORER: snprintf(r->value, sizeof r->value, L("Listes, genres, ann\xC3\xA9" "es, dossiers", "Playlists, genres, years, folders")); break;
    case M_JOURNAL:  snprintf(r->value, sizeof r->value, L("Tout ce que tu as \xC3\xA9" "cout\xC3\xA9", "Everything you" AP "ve played")); break;
    case M_HASARD:   snprintf(r->value, sizeof r->value, L("Toute la biblioth\xC3\xA8que, m\xC3\xA9lang\xC3\xA9" "e", "Your whole library, shuffled")); break;
    case M_REGLAGES: snprintf(r->value, sizeof r->value, L("Son, \xC3\xA9" "cran, Bluetooth, batterie", "Sound, display, Bluetooth, battery")); break;
    default:         lib_compte(i == M_ALBUMS ? LIBV_ALBUMS : i == M_ARTISTES ? LIBV_ARTISTES : i == M_TITRES ? LIBV_TITRES :
                                LIBV_FAVORIS, r->value, sizeof r->value);
    }
}

static void menu_act(int a, int i)
{
    if (a != A_OPEN)
        return;
    switch (i) {
    case M_ENCOURS:
        if (!go_np())
            nav_toast(0, TOAST_TEXT, L("Choisis d" AP "abord un titre", "Pick a song first"));
        break;
    case M_ALBUMS:   nav_home(); break;
    case M_ARTISTES: lib_ouvre(LIBV_ARTISTES); break;
    case M_TITRES:   lib_ouvre(LIBV_TITRES); break;
    case M_FAVORIS:  lib_ouvre(LIBV_FAVORIS); break;
    case M_EXPLORER: nav_push(&pg_explorer, 0); break;
    case M_JOURNAL:  journal_ouvre(); break;
    case M_HASARD:   lib_ouvre(LIBV_HASARD); break;
    case M_REGLAGES: nav_push(&pg_set, 0); break;
    }
}

static void menu_enter(int first)
{
    static uint8_t s_dernier = M_ALBUMS;

    /* Il s'ouvre sur ce qui joue : menu puis lecture y ramene de partout ; sinon ou on l'avait laisse. */
    if (first)
        nav_set_cursor(np_loaded() ? M_ENCOURS : s_dernier);
    else
        s_dernier = (uint8_t)nav_cursor();
}

const page_t pg_menu = {
    .name = "menu", .kind = PK_TUILES, .icon = TU_ALBUMS, .live = 1, .keys = k_tuiles_t, .title = "Menu",
    .count = menu_count, .row = menu_row, .act = menu_act, .tuile = menu_tuile, .enter = menu_enter,
};

/* ---- explorer : listes, genres, annees, dossiers ----------------------------------------------- */

static int exp_count(void) { return 4; }
static int exp_tuile(int i) { return TU_LISTES + i; }
static void exp_row(int i, row_t *r)
{
    static const char *const nom[4] = { L("Listes de lecture", "Playlists"), "Genres", L("Ann\xC3\xA9" "es", "Years"), L("Dossiers", "Folders") };

    snprintf(r->text, sizeof r->text, "%s", nom[i]);
    if (i < 3)
        lib_compte(i == 0 ? LIBV_LISTES : i == 1 ? LIBV_GENRES : LIBV_ANNEES, r->value, sizeof r->value);
    else
        snprintf(r->value, sizeof r->value, L("Les fichiers, tels qu" AP "ils sont rang\xC3\xA9s", "Your files, just as you sorted them"));
}
static void exp_act(int a, int i)
{
    if (a != A_OPEN)
        return;
    if (i < 3)
        lib_ouvre(i == 0 ? LIBV_LISTES : i == 1 ? LIBV_GENRES : LIBV_ANNEES);
    else
        nav_push(&pg_vols, 0);
}
const page_t pg_explorer = {
    .name = "explorer", .kind = PK_TUILES, .icon = TU_EXPLORER, .live = 1, .keys = k_tuiles_t, .title = L("Explorer", "Browse"),
    .count = exp_count, .row = exp_row, .act = exp_act, .tuile = exp_tuile,
};

/* ---- les options (menu tenu) ------------------------------------------------------------------- */

enum { O_FILE, O_MODE, O_FAV, O_LISTE, O_ALBUM, O_AVANCE, O_SOMMEIL, O_INFO, O_VERROU, O_MENU, O_N };
static const uint8_t k_o_np[] = { O_MODE, O_FILE, O_FAV, O_LISTE, O_ALBUM, O_AVANCE, O_SOMMEIL, O_INFO, O_VERROU, O_MENU };
static const uint8_t k_o_gen[] = { O_MODE, O_SOMMEIL, O_VERROU };
extern const page_t pg_info, pg_avance;

const char *const k_modes[4] = { L("Dans l" AP "ordre", "In order"), L("Au hasard", "Shuffle"),
    L("Ce titre en boucle", "Repeat this song"), L("Tout en boucle", "Repeat all") };
static const uint8_t k_minutes[] = { 0, 15, 30, 45, 60, 90 };

static const uint8_t *opt_ids(int *n)
{
    if (nav_top() == &pg_np_opts)
        return *n = sizeof k_o_np, k_o_np;
    return *n = sizeof k_o_gen, k_o_gen;
}

static int opt_count(void) { int n; opt_ids(&n); return n; }

static void opt_row(int i, row_t *r)
{
    static const char *const nom[O_N] = { L("File d" AP "attente", "Queue"), L("Lecture", "Play mode"), L("Ajouter aux favoris", "Add to favorites"), L("Ajouter \xC3\xA0 une liste", "Add to a playlist"),
        L("Voir l" AP "album", "Go to the album"), L("Avancer dans le titre", "Jump to a time"), L("Minuterie de sommeil", "Sleep timer"), L("Infos du titre", "Song info"), L("Verrouiller les touches", "Lock the keys"), "Menu" };
    static const uint8_t ic[O_N] = { TU_FILE, TU_REPETE, TU_FAVORIS, TU_LISTES, TU_ALBUMS, TU_AVANCE, TU_LUNE, TU_SYSTEME,
                                     TU_CADENAS, TU_EXPLORER };
    int n, id = opt_ids(&n)[i];

    r->id = (uint16_t)id;
    r->icon = ic[id];
    snprintf(r->text, sizeof r->text, "%s", id == O_FAV && g_lect.favori ? L("Retirer des favoris", "Remove from favorites") : nom[id]);
    if (id == O_FILE || id == O_LISTE || id == O_ALBUM || id == O_AVANCE || id == O_INFO || id == O_MENU)
        r->flags = R_CHEV;
    if (id == O_MODE)
        snprintf(r->value, sizeof r->value, "%s", k_modes[queue_mode() & 3]);
    if (id == O_FILE)
        snprintf(r->value, sizeof r->value, queue_count() > 1 ? L("%u titres", "%u songs") : L("%u titre", "%u song"), (unsigned)queue_count());
    if (id == O_SOMMEIL) {
        if (g_sommeil)
            snprintf(r->value, sizeof r->value, L("dans %u min", "in %u min"), (unsigned)((g_sommeil - time_ms()) / 60000u + 1u));
        else
            snprintf(r->value, sizeof r->value, L("non", "off"));
    }
}

static void opt_act(int a, int i)
{
    int n, id = opt_ids(&n)[i];

    if (a != A_OPEN)
        return;
    switch (id) {
    case O_FILE:
        nav_push(&pg_queue, 0);
        break;
    case O_MODE:
        player_cycle_mode();
        list_row_changed(i);
        break;
    case O_FAV:
        nav_pop();
        np_act(A_FAV, 0);
        break;
    case O_LISTE:
        ap_lib_np(LIB_NP_ADDPL);
        break;
    case O_ALBUM:
        ap_lib_np(LIB_NP_ALBUM);
        break;
    case O_AVANCE:
        if (!player_seekable() || !g_lect.dur)
            nav_toast(0, TOAST_WARN, L("Ce format ne permet pas d" AP "avancer", "Can" AP "t seek in this format"));
        else
            nav_push(&pg_avance, 0);
        break;
    case O_SOMMEIL: {
        uint32_t reste = g_sommeil ? (g_sommeil - time_ms()) / 60000u + 1u : 0u;
        unsigned k = 0;

        while (k < sizeof k_minutes && (!g_sommeil ? k_minutes[k] == 0 : k_minutes[k] <= reste))
            k++;
        g_sommeil = k < sizeof k_minutes ? time_stamp(time_ms() + k_minutes[k] * 60000u) : 0;
        list_row_changed(i);
        break;
    }
    case O_INFO:
        nav_push(&pg_info, 0);
        break;
    case O_VERROU:
        nav_pop();
        g_locked = 1;
        nav_toast(0, TOAST_TEXT, L("Verrouill\xC3\xA9 : tiens la touche menu", "Locked: hold the menu key"));
        break;
    case O_MENU:
        nav_pop_to(nav_find(&pg_np) > 0 ? nav_find(&pg_np) : 1);
        nav_push(&pg_menu, 0);
        break;
    }
}

const page_t pg_np_opts = {
    .name = "options", .kind = PK_LIST, .icon = TU_REGLAGES, .live = 1, .keys = k_opts, .title = "Options",
    .count = opt_count, .row = opt_row, .act = opt_act,
};
const page_t pg_opts = {
    .name = "options", .kind = PK_LIST, .icon = TU_REGLAGES, .live = 1, .keys = k_opts, .title = "Options",
    .count = opt_count, .row = opt_row, .act = opt_act,
};

void sommeil_tic(void)
{
    if (g_sommeil && (int32_t)(time_ms() - g_sommeil) >= 0) {
        g_sommeil = 0;
        if (player_get_state() == PLAYER_PLAYING)
            player_pause();
        log_printf("ui: minuterie : pause");
        nav_toast(0, TOAST_TEXT, L("Bonne nuit", "Good night"));
    }
}

/* ---- avancer dans le titre --------------------------------------------------------------------- */

static struct { uint32_t to; uint8_t pris; } S;
static const keydef_t k_avance[] = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP },
    { KEY_VOL_DN, IG_DOWN, A_VOL_DN }, { KEY_VOL_DN, IG_REPEAT, A_VOL_DN },
    { KEY_SELECT, IG_TAP, A_DONE }, { KEY_MENU, IG_TAP, A_CANCEL }, { KEY_BACK, IG_TAP, A_CANCEL }, { KEY_BACK, IG_HOLD, A_HOME },
    { 0 }
};

static void av_enter(int first)
{
    if (first)
        S.to = g_lect.pos, S.pris = 0;
}

static void av_act(int a, int i)
{
    int pas = 5 * (g_ev && g_ev->gesture == IG_REPEAT ? g_ev->steps : 1), v = (int)S.to;

    (void)i;
    if (a == A_VOL_UP || a == A_VOL_DN) {
        v += a == A_VOL_UP ? pas : -pas;
        S.to = v < 0 ? 0 : v > (int)g_lect.dur - 1 ? g_lect.dur - 1 : (uint32_t)v;
        S.pris = 1;
        console_change();
        return;
    }
    if (a == A_DONE && S.pris)
        s_va = (long)S.to * 1000;
    if (a == A_DONE && nav_find(&pg_np) >= 0)
        nav_pop_to(nav_find(&pg_np) + 1);
    else
        nav_pop();
}

static void av_tick(void)
{
    if (!S.pris && S.to != g_lect.pos)
        S.to = g_lect.pos, console_change();
}

static void av_draw(void)
{
    char b[16];
    int x = g_lect.dur ? (int)(288u * S.to / g_lect.dur) : 0;

    fmt_temps(b, sizeof b, S.to);
    d_texte(&P_s28, 160, 82, b, BLANC, 0, 1, 32);
    c_jauge(16, 104, 288, 10, x, HEX(0x3c3c3c));
    d_rond(16 + (x > 288 - 18 ? 288 - 18 : x < 9 ? 0 : x - 9), 100, 18, 18, 9, BLANC, 32);
    d_texte(&P_f13, 16, 137, "0:00", GRIS, 0, 0, 32);
    fmt_temps(b, sizeof b, g_lect.dur);
    d_texte(&P_f13, 304, 137, b, GRIS, 0, 2, 32);
    d_texte(&P_f12, 160, 162, L("Bascule : cinq secondes" SUR "Lecture : aller l\xC3\xA0", "Rocker: five seconds" SUR "Play: go there"), SOMBRE, 300, 1, 32);
}

const page_t pg_avance = {
    .name = "avancer", .kind = PK_CUSTOM, .icon = TU_AVANCE, .keys = k_avance, .title = L("Avancer dans le titre", "Jump to a time"),
    .act = av_act, .enter = av_enter, .tick = av_tick, .draw = av_draw,
};

/* ---- la file d'attente ------------------------------------------------------------------------- */

static void q_title(char *o, int cap)
{
    audio_status_t st;

    audio_status(&st);
    snprintf(o, (unsigned)cap, L("File d" AP "attente" SUR "%u sur %u", "Queue" SUR "%u of %u"), st.seq ? (unsigned)st.track.index + 1u : 0u,
             (unsigned)queue_count());
}
static int q_count(void) { return queue_count() - queue_first(); }
static void q_row(int i, row_t *r)
{
    char nom[FS_NAME_MAX];
    audio_status_t st;

    i += queue_first();
    audio_status(&st);
    r->id = (uint16_t)i;
    r->num = (uint16_t)(i + 1);
    r->flags = R_NUM | (st.seq && (int)st.track.index == i ? R_PLAYING : 0);
    if (r->flags & R_PLAYING)
        snprintf(r->text, sizeof r->text, "%s", g_lect.titre);
    else if (queue_ref(i) && fs_ref_name(queue_ref(i), nom, sizeof nom) == 0) {
        sans_numero(nom, 1, r->text, sizeof r->text);
        lisible(r->text);
    }
}
static void q_couv(int i, couv_t *c, char *l1, char *l2)
{
    const fs_ref_t *f = queue_ref(i + queue_first());

    if (f)
        pochette(f, c);
    if (f && f->clus == g_lect.ref.clus && f->vol == g_lect.ref.vol)
        snprintf(l1, LEGENDE, "%s", g_lect.artiste);
}
static void q_enter(int first)
{
    audio_status_t st;

    audio_status(&st);
    if (first && st.seq)
        nav_set_cursor((int)st.track.index - queue_first());
}
static void q_act(int a, int i)
{
    if (a == A_OPEN && (i += queue_first()) < queue_count()) {
        log_printf("ui: queue: play %d: %d", i, audio_play(i));
        go_np();
    }
}
const page_t pg_queue = {
    .name = "file", .kind = PK_LIST, .icon = TU_FILE, .live = 1, .keys = k_list, .title_fn = q_title,
    .count = q_count, .row = q_row, .act = q_act, .enter = q_enter, .couv = q_couv,
};

/* ---- les dossiers : les volumes, puis leurs fichiers -------------------------------------------- */

#include "services/dirlist.h"

static char s_path[256];                                  /* le dossier ouvert le plus profond */
static char s_vols[2][16];
static int s_nvols;
extern const page_t pg_br;

static int vols_count(void)
{
    fs_dirent_t e;
    uint32_t got, total;

    s_nvols = 0;
    for (uint32_t i = 0; i < 2; i++)
        if (fs_list_dir("/", i, &e, 1, &got, &total) == 0 && got)
            snprintf(s_vols[s_nvols++], sizeof s_vols[0], "%s", e.name);
    return s_nvols < 2 ? s_nvols + 1 : s_nvols;
}
static void vols_row(int i, row_t *r)
{
    int sd = i >= s_nvols || strcmp(s_vols[i], "Internal");

    r->id = (uint16_t)sd;
    r->icon = sd ? TU_CARTE : TU_PUCE;
    r->flags = i >= s_nvols ? R_OFF : R_CHEV;
    snprintf(r->text, sizeof r->text, "%s", sd ? L("Carte microSD", "microSD card") : L("M\xC3\xA9moire interne", "Internal memory"));
    if (i >= s_nvols)
        snprintf(r->value, sizeof r->value, L("pas de carte", "no card"));
}
static void vols_act(int a, int i)
{
    if (i >= s_nvols) {
        nav_toast(0, TOAST_WARN, L("Pas de carte microSD", "No microSD card"));
        return;
    }
    if (a == A_OPEN) {
        snprintf(s_path, sizeof s_path, "/%s", s_vols[i]);
        nav_push(&pg_br, 1);
    }
}
const page_t pg_vols = {
    .name = "dossiers", .kind = PK_LIST, .icon = TU_DOSSIERS, .live = 1, .keys = k_list, .title = L("Dossiers", "Folders"),
    .count = vols_count, .row = vols_row, .act = vols_act,
};

static int s_br_n, s_br_more;
static uint8_t s_br_gen;
static uint16_t s_br_skip[8];                             /* la page de chaque niveau : DL_MAX entrees a la fois */
static uint16_t *s_br_at = s_br_skip;

static void br_load(void)
{
    int more = 0, n;

    s_br_at = &s_br_skip[nav_arg() & 7];
    n = dirlist_load(s_path, NULL, *s_br_at, &more);
    s_br_n = n < 0 ? 0 : n;
    s_br_more = n > 0 && more;
    s_br_gen = g_dl_gen;
}
static int br_count(void) { return s_br_n + (s_br_more || *s_br_at); }
static void br_row(int i, row_t *r)
{
    int dir;

    r->id = (uint16_t)i;
    if (i >= s_br_n) {
        r->icon = TU_DOSSIERS;
        r->flags = R_CHEV;
        snprintf(r->text, sizeof r->text, s_br_more ? L("La suite, \xC3\xA0 partir du %d", "More, from %d on") : L("Revenir au d\xC3\xA9" "but", "Back to the start"), *s_br_at + s_br_n + 1);
        return;
    }
    dir = dirlist_is_dir(i);
    r->icon = dir ? TU_DOSSIERS : TU_TITRES;
    r->flags = dir ? R_CHEV : 0;
    sans_numero(dirlist_name(i), !dir, r->text, sizeof r->text);
    if (!dir && np_loaded() && dirlist_ref(i)->clus == g_lect.ref.clus)
        r->flags |= R_PLAYING;
}
static void br_title(char *o, int cap)
{
    const char *s = strrchr(s_path, '/');

    snprintf(o, (unsigned)cap, "%s", !strcmp(s_path, "/SD") ? L("Carte microSD", "microSD card") : !strcmp(s_path, "/Internal") ?
             L("M\xC3\xA9moire interne", "Internal memory") : s ? s + 1 : s_path);
}
static void br_enter(int first)
{
    if (first)
        s_br_skip[nav_arg() & 7] = 0;
    br_load();
    for (int i = 0; first && np_loaded() && i < s_br_n; i++)
        if (!dirlist_is_dir(i) && dirlist_ref(i)->clus == g_lect.ref.clus)
            nav_set_cursor(i);
}
static void br_leave(void)
{
    char *s = strrchr(s_path, '/');

    if (s && s != s_path)
        *s = 0;
}
static void br_tick(void)
{
    if (s_br_gen != g_dl_gen)                             /* (la file a lu un autre dossier) */
        br_load(), list_reload();
}
static void br_act(int a, int i)
{
    char tout[300];

    if (i >= s_br_n) {
        if (a == A_OPEN) {
            *s_br_at = (uint16_t)(s_br_more ? *s_br_at + s_br_n : 0);
            br_load();
            nav_set_cursor(0);
        }
        return;
    }
    if (snprintf(tout, sizeof tout, "%s/%s", s_path, dirlist_name(i)) >= (int)sizeof tout)
        return;
    if (dirlist_is_dir(i) && a == A_OPEN) {
        if (strlen(tout) < sizeof s_path) {
            strcpy(s_path, tout);
            nav_push(&pg_br, nav_arg() + 1);
        }
    } else if (dirlist_is_dir(i)) {
        demande(DEM_DOSSIER, tout, dirlist_name(i));
    } else {
        demande(DEM_FICHIER, tout, dirlist_name(i));
    }
}
static void br_vide(const char **l1, const char **l2)
{
    *l1 = L("Dossier vide", "Empty folder");
    *l2 = L("Pas de musique ici", "No music in here");
}
const page_t pg_br = {
    .name = "dossier", .kind = PK_LIST, .icon = TU_DOSSIERS, .keys = k_list, .title_fn = br_title,
    .count = br_count, .row = br_row, .act = br_act, .enter = br_enter, .leave = br_leave, .tick = br_tick, .vide = br_vide,
};

/* ---- infos du titre ---------------------------------------------------------------------------- */

static int info_count(void) { return 7; }
static void info_row(int i, row_t *r)
{
    static const char *const nom[] = { L("Titre", "Title"), L("Artiste", "Artist"), "Album", L("Dur\xC3\xA9" "e", "Length"), "Format", L("Son", "Sound"),
        L("Fichier", "File") };
    static const char *const codecs[] = { "", "FLAC", "WAV", "MP3", "AIFF", "AAC", "ALAC", "OGG", "OPUS", "WAV",
                                          "AIFF", "WV", "DSD", "APE", "WMA", "WMA", "WMA" };
    audio_status_t st;
    char *v = r->value;
    const int n = sizeof r->value;

    audio_status(&st);
    snprintf(r->text, sizeof r->text, "%s", nom[i]);
    switch (i) {
    case 0: snprintf(v, n, "%s", g_lect.titre); break;
    case 1: snprintf(v, n, "%s", g_lect.artiste[0] ? g_lect.artiste : MOINS); break;
    case 2: snprintf(v, n, "%s", g_lect.album[0] ? g_lect.album : MOINS); break;
    case 3: fmt_temps(v, n, g_lect.dur); break;
    case 4:
        if (st.track.kbps)
            snprintf(v, n, "%s" SUR "%u kbit/s", codecs[st.track.codec < 17u ? st.track.codec : 0], (unsigned)st.track.kbps);
        else
            snprintf(v, n, L("%s" SUR "%u Mo", "%s" SUR "%u MB"), codecs[st.track.codec < 17u ? st.track.codec : 0], (unsigned)(st.track.ref.size >> 20) + 1u);
        break;
    case 5: snprintf(v, n, L("%u bits" SUR "%u,%u kHz", "%u-bit" SUR "%u.%u kHz"), (unsigned)st.track.bits, (unsigned)(st.track.rate / 1000u),
                     (unsigned)(st.track.rate % 1000u / 100u)); break;
    case 6: snprintf(v, n, "%s", st.track.name); break;
    }
}
const page_t pg_info = {
    .name = "infos", .kind = PK_LIST, .icon = TU_SYSTEME, .keys = k_opts, .title = L("Infos du titre", "Song info"),
    .count = info_count, .row = info_row,
};

/* ---- l'etagere, et ce que la bibliotheque donne (lib_ui.c, son overlay) ------------------------ */

static int h_count(void) { return ap_lib_home(LH_COUNT, 0, 0, 0, 0); }
static void h_row(int i, row_t *r) { ap_lib_home(LH_ROW, i, r, 0, 0); }
static void h_act(int a, int i) { ap_lib_home(LH_ACT, i, &a, 0, 0); }
static void h_enter(int first) { ap_lib_home(LH_ENTER, first, 0, 0, 0); }
static void h_tick(void) { ap_lib_home(LH_TICK, 0, 0, 0, 0); }
static void h_couv(int i, couv_t *c, char *l1, char *l2) { ap_lib_home(LH_COUV, i, c, l1, l2); }
static int h_saut(int i, int sens, char *mot, int cap) { return ap_lib_home(LH_SAUT, i, &sens, mot, &cap); }
static void h_vide(const char **l1, const char **l2) { ap_lib_home(LH_VIDE, 0, l1, l2, 0); }

void lib_ouvre(int quoi) { ap_lib_home(LH_OUVRE, quoi, 0, 0, 0); }
void lib_compte(int quoi, char *o, int cap)
{
    o[0] = 0;
    ap_lib_home(LH_COMPTE, quoi, o, &cap, 0);
}
void lib_etagere_suit(void) { ap_lib_home(LH_SUIT, 0, 0, 0, 0); }

static const keydef_t k_home[] = {
    { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_NP }, { KEY_MENU, IG_TAP, A_MENU }, { KEY_MENU, IG_HOLD, A_DONE },
    { KEY_BACK, IG_TAP, A_NP }, { 0 }
};
const page_t pg_home = {
    .name = "etagere", .kind = PK_ETAGERE, .icon = TU_ALBUMS, .live = 4, .keys = k_home, .title = "Albums",
    .count = h_count, .row = h_row, .act = h_act, .enter = h_enter, .tick = h_tick, .couv = h_couv, .saut = h_saut, .vide = h_vide,
};
