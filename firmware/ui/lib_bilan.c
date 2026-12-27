/*
 * lib_bilan.c -- Console : l'ecran du Bilan et sa periode (comptes.h), et les deux ecrans du journal (journal.h). Dans
 * l'overlay de la bibliotheque.
 *
 * Rien n'est recompte tant que le journal, le jour et la musique sont les memes ; et rien ne bouge sous les yeux : on ne
 * regarde qu'en ouvrant. services/lib_job.c donne les tranches (comptes_pas), avant de ranger la musique : les deux se
 * servent de la meme memoire, l'autre recommence.
 */
#include <stdio.h>
#include <string.h>

#include "drivers/clock.h"
#include "services/config.h"
#include "services/lib_int.h"
#include "services/log.h"
#include "services/ovl.h"
#include "services/wallclock.h"
#include "comptes.h"
#include "console.h"
#include "ecrans.h"
#include "journal.h"
#include "lib_ui.h"

cal_t g_cal;
static uint8_t s_per = PER_AUTO;                  /* la periode demandee (g_cal.per : celle qu'on a comptee) */

/* ---- compter ---- */

static uint16_t aujourdhui(void)                  /* des jours depuis 2000 ; 0 : on ne sait pas */
{
    uint32_t s;

    return wallclock_now(&s) ? 0 : (uint16_t)(s / 86400u);
}

int comptes_veut(void) { return g_cal.quoi && g_lib_view[g_cal.vol].ok; }

void comptes_ferme(void)
{
    for (int i = 0; i < 3; i++) {
        if (g_cal.f[i])
            fs_close(g_cal.f[i]);
        g_cal.f[i] = NULL;
    }
    g_cal.phase = 0;
    if (g_cal.quoi == 1)
        g_cal.per = s_per;
}

int comptes_bons(int quoi)
{
    fs_stat_t st;

    st.size = 0;
    fs_stat(JOURNAL_FICHIER, &st);
    return (g_cal.bon & quoi) && g_cal.gen == g_lib.changed && g_cal.vol == lib_ui_vol() &&
           g_cal.jour[quoi - 1] == aujourdhui() && g_cal.taille[quoi - 1] == st.size;
}

void comptes_demande(int quoi, int per)
{
    g_cal.quoi = 0;
    comptes_ferme();
    if (g_cal.gen != g_lib.changed || g_cal.vol != lib_ui_vol())
        g_cal.bon = 0;                            /* (les rangs ne sont plus les memes : les deux sont a refaire) */
    g_cal.bon &= (uint8_t)~quoi;
    g_cal.vol = (uint8_t)lib_ui_vol();
    g_cal.gen = g_lib.changed;
    if (quoi == 1)
        g_cal.per = s_per = (uint8_t)per;
    g_cal.quoi = (uint8_t)quoi;
}

int comptes_pas(void)
{
    static uint32_t s_ms;
    const cal_api_t *m = ovl_get(OVL_CAL);
    uint64_t t = lib_now_us();
    uint32_t us = console_bouge() ? LIB_STEP_US : LIB_STEP_US * 5u / 2u;     /* (rien ne bouge : presque tout le tour, de 10 ms) */
    int r, quoi = g_cal.quoi;

    if (!g_cal.phase)
        s_ms = 0;
    r = m ? m->pas(&g_cal, t + us) : -1;
    s_ms += (uint32_t)(lib_now_us() - t);
    if (!r)
        return 0;
    if (r > 0 && g_cal.f[1]) {                    /* (le fichier prend la place de l'ancien ici) */
        if (fs_close(g_cal.f[1]))
            r = -1;
        g_cal.f[1] = NULL;
    }
    log_printf("comptes %d: %d, %u ecoutes, %u ms", quoi, r, g_cal.np[PER_TOUT], (unsigned)(s_ms / 1000u));
    g_cal.quoi = 0;
    comptes_ferme();
    if (r > 0) {
        g_cal.bon |= (uint8_t)quoi;
        g_cal.fois[quoi - 1]++;
    }
    return 1;
}

void bilan_dit(char *o, int cap)
{
    int su = g_cal.bon & 1 && g_cal.tete[0] && g_cal.jour[0] == aujourdhui();

    snprintf(o, (unsigned)cap, su ? MOT_TOP_THIS_MONTH : MOT_SIX_CARDS, g_cal.tete);
}

/* ---- le Bilan et sa periode : les ecrans sont dans le module des cartes (ui/cartes.c), sauf ce qui tourne pendant qu'on compte ---- */

int bil(int quoi, int i, void *a, int n)
{
    const bil_api_t *m = ovl_get(OVL_BIL);

    return m ? m->entre(quoi, i, a, n) : 0;
}

static uint32_t s_de;
static uint8_t s_ouvre;                          /* on vient du menu : l'astuce, les premieres fois */

static void b_montre(void)                        /* la carte, ou d'abord les comptes */
{
    g_cal.attend = g_cal.quoi == 1;
    s_de = time_ms();
    if (!g_cal.attend) {
        bil(BIL_MONTRE, s_ouvre, 0, 0);
        s_ouvre = 0;
    }
}

static void b_enter(int first)
{
    s_ouvre = first && !nav_arg();
    if (g_cal.quoi != 1 && (s_ouvre ? !comptes_bons(1) : !(g_cal.bon & 1)))
        comptes_demande(1, s_per);
    b_montre();
}

static void b_tick(void)
{
    if (!g_lib_view[g_cal.vol].ok) {              /* (la carte est partie, pendant qu'on comptait ou apres) */
        nav_home();
    } else if (g_cal.quoi == 1) {
        if (g_cal.attend == 1 && time_ms() - s_de >= 300u)
            g_cal.attend = 2, console_change();
    } else if (g_cal.attend) {
        b_montre();
        console_change();
    } else if (g_cal.gen != g_lib.changed) {      /* (la musique vient d'etre rangee autrement) */
        g_vue->n = 0;
        comptes_demande(1, s_per);
        b_montre();
    }
}

static void b_draw(void) { bil(BIL_DESSINE, 0, 0, 0); }
static void b_act(int a, int i) { bil(BIL_ACT, i, 0, a); }

static const keydef_t k_bilan[] = {
    { KEY_LIST_DN, IG_DOWN, A_NEXT }, { KEY_LIST_UP, IG_DOWN, A_PREV }, { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_MENU, IG_TAP, A_VUE },
    { KEY_MENU, IG_HOLD, A_BACK }, { KEY_BACK, IG_TAP, A_BACK }, { KEY_BACK, IG_HOLD, A_HOME }, { 0 }
};
const page_t pg_bilan = {
    .name = "bilan", .kind = PK_CUSTOM, .icon = TU_BILAN, .keys = k_bilan, .title = MOT_RECAP,
    .act = b_act, .enter = b_enter, .draw = b_draw, .tick = b_tick,
};

static int p_count(void) { return PER_N; }
static void p_row(int i, row_t *r) { bil(BIL_PERIODE, i, r, 0); }
static void p_act(int a, int i) { if (a == A_OPEN) bil(BIL_CHOISIT, i, 0, 0); }
static void p_enter(int first) { if (first) nav_set_cursor(g_cal.per < PER_N ? g_cal.per : 0); }

const page_t pg_periode = {
    .name = "periode", .kind = PK_LIST, .icon = TU_BILAN, .keys = k_opts, .title = MOT_PERIOD,
    .count = p_count, .row = p_row, .act = p_act, .enter = p_enter,
};

/* ---- le journal, en images et en texte (ui/journal.c fait le travail, dans son module) ---- */

static int jc(void) { return ap_journal(J_COUNT, 0, 0, 0, 0); }
static void jr(int i, row_t *r) { ap_journal(J_ROW, i, r, 0, 0); }
static void ja(int a, int i) { ap_journal(J_ACT, i, &a, 0, 0); }
static void je(int first) { ap_journal(J_ENTER, 0, 0, 0, 0); }
static void jv(int i, couv_t *c, char *l1, char *l2) { ap_journal(J_COUV, i, c, l1, 0); }
static int js(int i, int sens, char *mot, int cap) { return ap_journal(J_SAUT, i, &sens, mot, &cap); }
static int rc(void) { return ap_journal(R_COUNT, 0, 0, 0, 0); }
static void ra(int a, int i) { ap_journal(R_ACT, i, &a, 0, 0); }
static void re(int first) { ap_journal(R_ENTER, 0, 0, 0, 0); }
static int rs(int i, int sens, char *mot, int cap) { return ap_journal(R_SAUT, i, &sens, mot, &cap); }
static void rt(char *o, int cap) { ap_journal(R_TITRE, nav_cursor(), o, &cap, 0); }

static void vide(const char **l1, const char **l2)
{
    *l1 = g_cfg.journal ? MOT_NOTHING_YET : MOT_JOURNAL_PAUSED;
    *l2 = g_cfg.journal ? MOT_WHAT_YOU_PLAY_WILL_SHOW_UP : MOT_SETTINGS_THEN_SYSTEM;
}

static const keydef_t k_jrn[] = {
    { KEY_SELECT, IG_TAP, A_OPEN }, { KEY_SELECT, IG_HOLD, A_OPEN_HOLD }, { KEY_MENU, IG_TAP, A_VUE },
    { KEY_MENU, IG_HOLD, A_BACK }, { KEY_BACK, IG_TAP, A_BACK }, { KEY_BACK, IG_HOLD, A_HOME }, { 0 }
};

const page_t pg_journal = {
    .name = "journal", .kind = PK_LIST, .icon = TU_JOURNAL, .live = 2, .keys = k_jrn, .title = MOT_JOURNAL,
    .count = jc, .row = jr, .act = ja, .enter = je, .couv = jv, .saut = js, .vide = vide,
};
const page_t pg_releve = {
    .name = "releve", .kind = PK_RELEVE, .icon = TU_JOURNAL, .keys = k_jrn, .title_fn = rt,
    .count = rc, .act = ra, .enter = re, .saut = rs, .vide = vide,
};
