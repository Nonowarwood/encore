/*
 * nav.c -- Console : la pile des ecrans, les listes, les gestes (nav.h).
 *
 * La bascule agit des l'appui dans une liste ; tenue, elle avance de plus en plus vite puis saute de
 * lettre en lettre (ou de jour en jour). Pendant la lecture, un appui change de titre et la tenir regle
 * le son : c'est le tour (nav_tick) qui compte le temps, pas la touche.
 */
#include <stdio.h>
#include <string.h>

#include "console.h"
#include "ecrans.h"
#include "langue.h"
#include "ui.h"
#include "drivers/clock.h"
#include "drivers/display.h"
#include "player.h"
#include "services/config.h"
#include "services/log.h"
#include "services/power.h"

const input_event_t *g_ev;
int g_locked;
uint8_t g_tuile;
struct question g_question;

#define TIENT 380u                        /* au-dela, la bascule est tenue (ms) */
#define REVIENT 20000u                    /* sans toucher a rien, l'ecran de lecture revient (ms) */

/* ---- la pile ----------------------------------------------------------------------------------- */

#define NAV_MAX 16
static struct { const page_t *p; int16_t cur, arg; } s_nav[NAV_MAX];
static int s_n;
static uint32_t s_modele, s_live, s_touche;
static int s_force;

const page_t *nav_top(void) { return s_n ? s_nav[s_n - 1].p : NULL; }
const page_t *nav_below(void) { return s_n > 1 ? s_nav[s_n - 2].p : NULL; }
int nav_depth(void) { return s_n; }
int nav_arg(void) { return s_n ? s_nav[s_n - 1].arg : 0; }
int nav_cursor(void) { return s_n ? s_nav[s_n - 1].cur : 0; }
static int est_liste(const page_t *p) { return p && p->kind != PK_CUSTOM; }

static void titre(void)
{
    const page_t *p = nav_top();
    char t[sizeof g_vue->titre];

    g_tuile = p->icon;
    t[0] = 0;
    if (p->title_fn)
        p->title_fn(t, sizeof t);
    else if (p->title)
        snprintf(t, sizeof t, "%s", p->title);
    if (strcmp(t, g_vue->titre) || g_tuile != g_vue->tuile) {
        memcpy(g_vue->titre, t, sizeof t);
        g_vue->tuile = g_tuile;
        console_change();
    }
}

static void curseur(int i)
{
    s_nav[s_n - 1].cur = (int16_t)i;
    if (g_vue->cur != i) {
        g_vue->cur = (int16_t)i;
        g_vue->choisi = time_ms();
    }
    console_change();
}

/* L'ecran du dessus de la pile devient celui qu'on voit, par un passage (sens : 1 en avant, -1 retour). */
static void entre_dans(int first, int sens)
{
    const page_t *p = nav_top();

    console_passe(sens);
    g_vue->p = p;
    g_vue->arg = s_nav[s_n - 1].arg;
    g_vue->cur = s_nav[s_n - 1].cur;
    g_vue->choisi = time_ms();
    s_force = 1;
    if (p->enter)
        p->enter(first);
    if (nav_top() != p)                   /* (il en a ouvert un autre) */
        return;
    if (est_liste(p))
        list_reload();
    g_vue->pos = g_vue->cur * 65536;
    titre();
}

void nav_reset(const page_t *root)
{
    s_n = 0;
    s_touche = time_ms();
    nav_push(root, 0);
    console_nouveau();
}

void nav_push(const page_t *p, int arg)
{
    if (s_n == NAV_MAX) {                 /* (plus profond que tout : les derniers niveaux restent) */
        memmove(s_nav + 1, s_nav + 2, (NAV_MAX - 2) * sizeof *s_nav);
        s_n--;
    }
    s_nav[s_n].p = p;
    s_nav[s_n].cur = 0;
    s_nav[s_n].arg = (int16_t)arg;
    s_n++;
    log_printf("ui: open %s", p->name);
    entre_dans(1, 1);
}

void nav_pop(void)
{
    const page_t *p = nav_top();

    if (s_n <= 1)
        return;
    s_n--;
    if (p->leave)
        p->leave();
    entre_dans(0, -1);
}

void nav_pop_to(int depth)
{
    if (s_n <= depth || s_n <= 1)
        return;
    while (s_n > depth && s_n > 1) {
        const page_t *p = s_nav[--s_n].p;

        if (p->leave)
            p->leave();
    }
    entre_dans(0, -1);
}

void nav_home(void) { nav_pop_to(1); }

void nav_remplace(const page_t *p, int arg, int cur, int sens)
{
    s_nav[s_n - 1].p = p;
    s_nav[s_n - 1].arg = (int16_t)arg;
    s_nav[s_n - 1].cur = (int16_t)cur;
    log_printf("ui: open %s", p->name);
    entre_dans(1, sens);
}

void nav_root_cursor(int i)
{
    if (s_n > 1)
        s_nav[0].cur = (int16_t)i;
}

int nav_find(const page_t *p)
{
    for (int i = s_n - 1; i >= 0; i--)
        if (s_nav[i].p == p)
            return i;
    return -1;
}

/* ---- les listes -------------------------------------------------------------------------------- */

int list_count(void) { return g_vue->n; }

static int est_jour(int i)
{
    static row_t r;

    if (!(nav_top()->live & 2))
        return 0;
    memset(&r, 0, sizeof r);
    nav_top()->row(i, &r);
    return r.flags & R_JOUR;
}

void list_reload(void)
{
    const page_t *p = nav_top();
    int c = nav_cursor();

    if (!est_liste(p))
        return;
    g_vue->n = (int16_t)(p->count ? p->count() : 0);
    c = c >= g_vue->n ? g_vue->n - 1 : c;
    c = c < 0 ? 0 : c;
    if (g_vue->n && est_jour(c))
        c += c + 1 < g_vue->n ? 1 : -1;
    if (p->kind != PK_RELEVE)
        vue_vide(g_vue);
    curseur(c < 0 ? 0 : c);
}

void list_row_changed(int i)
{
    if (est_liste(nav_top()) && nav_top()->kind != PK_RELEVE) {
        g_vue->u.c[i & 7].i = -1;
        console_change();
    }
}

void nav_set_cursor(int i)
{
    s_nav[s_n - 1].cur = (int16_t)i;
    if (est_liste(nav_top()))
        list_reload();
    else
        curseur(i);
}

void list_move(int d, int wrap)
{
    int n = g_vue->n, c = nav_cursor() + d;
    const page_t *p = nav_top();

    if (n <= 0)
        return;
    if (wrap)
        c = (c % n + n) % n;
    c = c < 0 ? 0 : c >= n ? n - 1 : c;
    if (est_jour(c))
        c += c + d / (d < 0 ? -d : d) >= 0 && c + d / (d < 0 ? -d : d) < n ? d / (d < 0 ? -d : d) : -(d / (d < 0 ? -d : d));
    if (c == nav_cursor())
        return;
    if (p->kind == PK_RELEVE) {           /* une page entiere : elle glisse */
        nav_remplace(p, nav_arg(), c, d > 0 ? 1 : -1);
        return;
    }
    curseur(c);
}

/* ---- les touches ------------------------------------------------------------------------------- */

int ap_power_ok(void);                    /* ap_ui.c : la touche marche a ete pressee apres le demarrage */
void ap_screen(int on);
static int s_menu_montre;                 /* le menu d'extinction est venu pour cet appui */
static struct { uint8_t key, longue; int8_t sens; int16_t coups; uint32_t t0; int reste; } H;   /* la bascule tenue */

int nav_kmap(int k)
{
    if ((unsigned)(k - KEY_LIST_UP) < 4u)
        k = ((k & 1) ^ (k < KEY_VOL_UP ? g_cfg.keys_list : g_cfg.keys_vol)) ? KEY_DOWN : KEY_UP;
    return k;
}

static int en_musique(const page_t *p) { return p == &pg_np || p == &pg_paroles; }

int nav_volume_keys(void) { return !power_screen_on() || en_musique(nav_top()); }

static const keydef_t *cherche(const page_t *p, const input_event_t *ev)
{
    for (const keydef_t *d = p ? p->keys : NULL; d && d->key; d++)
        if (nav_kmap(d->key) == ev->key && d->gest == ev->gesture)
            return d;
    return NULL;
}

int go_np(void)
{
    int k = nav_find(&pg_np);

    if (!np_loaded())
        return 0;
    if (k == s_n - 1)
        return 1;
    if (k >= 0)
        nav_pop_to(k + 1);
    else
        nav_push(&pg_np, 0);
    return 1;
}

void nav_wake(void)
{
    const page_t *p = nav_top();

    s_touche = time_ms();
    if (p && p->kind != PK_QUESTION && p != g_dac_page && !p->draw && player_get_state() == PLAYER_PLAYING && g_cfg.retour)
        go_np();
    console_nouveau();
}

static void agir(int a)
{
    const page_t *p = nav_top();

    switch (a) {
    case A_BACK:
        nav_pop();
        break;
    case A_HOME:
        nav_home();
        break;
    case A_NP:
        if (!go_np() && p != &pg_home)
            nav_toast(0, TOAST_TEXT, L("Choisis d\xE2\x80\x99" "abord un titre", "Pick a song first"));
        break;
    case A_MENU:
        nav_push(&pg_menu, 0);
        break;
    case A_OPTIONS:
        nav_push(p->options ? p->options : &pg_opts, 0);
        break;
    case A_NOP:
        break;
    default:
        if (p->act && (!est_liste(p) || g_vue->n || a == A_SAFE || a == A_CANCEL))
            p->act(a, nav_cursor());
        break;
    }
}

/* ecran eteint, ou la touche de lecture du casque : la musique se commande a l'aveugle */
static void aveugle(const input_event_t *ev)
{
    int sens = ev->key == nav_kmap(KEY_VOL_UP) ? 1 : -1;

    if (g_dac_page && nav_top() == g_dac_page) {
        const keydef_t *d = cherche(g_dac_page, ev);

        if (d)
            g_dac_page->act(d->act, 0);
    } else if (ev->key == KEY_SELECT) {
        if (ev->gesture == IG_TAP)
            np_act(A_PLAY, 0);
    } else if (ev->gesture == IG_REPEAT) {
        volume_regle(sens * ev->steps);
    } else if (ev->gesture == IG_TAP) {
        np_act(sens > 0 ? A_NEXT : A_PREV, 0);
    }
}

void nav_key(const input_event_t *ev)
{
    const keydef_t *d;
    int on = power_screen_on(), bascule = ev->key == KEY_UP || ev->key == KEY_DOWN;

    if (ev->gesture == IG_END && nav_top() != g_dac_page)
        return;
    g_ev = ev;
    s_force = 1;
    if (ev->gesture != IG_REPEAT && ev->gesture != IG_END)
        log_printf("ui: key %s.%s on %s", input_key_name(ev->key), input_gesture_name(ev), nav_top() ? nav_top()->name : "-");
    if (ev->gesture != IG_END) {
        power_activity();
        s_touche = time_ms();
    }
    if (ev->key == KEY_POWER) {           /* appui : l'ecran s'eteint ou s'allume ; tenue : nav_tick */
        if ((ev->gesture == IG_TAP || (!on && ev->gesture == IG_HOLD)) && ap_power_ok() && !s_menu_montre)
            ap_screen(!on);
        if (ev->gesture == IG_TAP || ev->gesture == IG_RELEASE)
            s_menu_montre = 0;
        return;
    }
    if (g_locked) {
        if (ev->key == KEY_MENU && ev->gesture == IG_HOLD && on) {
            g_locked = 0;
            nav_toast(0, TOAST_TEXT, L("Touches d\xC3\xA9verrouill\xC3\xA9" "es", "Keys unlocked"));
        } else if (ev->gesture == IG_TAP && on) {
            nav_toast(0, TOAST_WARN, L("Verrouill\xC3\xA9 : tiens la touche menu", "Locked: hold the menu key"));
        } else if (ev->gesture == IG_TAP && !bascule && ev->key != KEY_SELECT) {
            ap_screen(1);
        }
        return;
    }
    if (!on) {
        if (bascule || ev->key == KEY_SELECT)
            aveugle(ev);
        else if (ev->gesture == IG_TAP)
            ap_screen(1);
        return;
    }
    display_mark_input(ev->t_ms - (ev->gesture == IG_DOWN ? ev->in_ms : 0u), ev->in_ms);
    if (bascule && (est_liste(nav_top()) || en_musique(nav_top()))) {
        if (ev->gesture == IG_DOWN) {
            memset(&H, 0, sizeof H);
            H.key = ev->key;
            H.t0 = time_ms();
            if (est_liste(nav_top())) {
                H.sens = ev->key == nav_kmap(KEY_LIST_DN) ? 1 : -1;
                list_move(H.sens, nav_top()->kind == PK_TUILES);
            } else {
                H.sens = ev->key == nav_kmap(KEY_VOL_UP) ? 1 : -1;
            }
        } else if (ev->gesture == IG_TAP && en_musique(nav_top()) && !H.longue) {
            np_act(ev->key == nav_kmap(KEY_VOL_UP) ? A_NEXT : A_PREV, 0);
        }
        return;
    }
    d = cherche(nav_top(), ev);
    if (d && d->act != A_NONE)
        agir(d->act);
}

/* La bascule est tenue : de plus en plus vite, puis de lettre en lettre ; en lecture, le son. */
static void tenue(uint32_t now)
{
    uint32_t duree = now - H.t0;
    const page_t *p = nav_top();
    int voulu;

    if (!H.key)
        return;
    if (!input_held_ms(H.key)) {
        H.key = 0;
        console_lettre("");
        return;
    }
    if (duree <= TIENT)
        return;
    s_touche = now;
    H.longue = 1;
    duree -= TIENT;
    if (en_musique(p)) {                  /* une vingtaine de crans par seconde */
        voulu = 1 + (int)(duree / 48u);
        if (voulu > H.coups) {
            volume_regle(H.sens * (voulu - H.coups));
            H.coups = (int16_t)voulu;
        }
        return;
    }
    if (!est_liste(p))
        return;
    if (p->kind == PK_RELEVE)
        voulu = 9 + 1 + (int)(duree / 430u), H.coups = H.coups < 9 ? 9 : H.coups;
    else
        voulu = duree < 9 * 105u || !p->saut ? (int)(duree / 105u) : 9 + (int)((duree - 9 * 105u) / 520u);
    while (H.coups < voulu) {
        H.coups++;
        if (H.coups <= 9 || !p->saut) {
            list_move(H.sens, p->kind == PK_TUILES);
        } else {
            char mot[28];
            int c;

            mot[0] = 0;
            c = p->saut(nav_cursor(), H.sens, mot, sizeof mot);
            if (c != nav_cursor())
                list_move(c - nav_cursor(), 0);
            console_lettre(mot);
        }
    }
}

void nav_live_now(void) { s_live = time_ms() - 1000u; }

static int occupe(const page_t *p)        /* un ecran qu'on ne quitte pas tout seul */
{
    return en_musique(p) || p->kind == PK_QUESTION || p->kind == PK_RELEVE || p->kind == PK_CUSTOM || p == g_dac_page;
}

void nav_tick(void)
{
    uint32_t now = time_ms();
    const page_t *p = nav_top();

    if (!s_menu_montre && ap_power_ok() && input_held_ms(KEY_POWER) >= 1000u) {
        s_menu_montre = 1;                /* (tenue deux secondes : elle eteint, ap_ui.c) */
        if (!power_screen_on())
            ap_screen(1);
        np_power_menu();
    }
    tenue(now);
    if (s_force || now - s_modele >= 40u) {
        s_force = 0;
        s_modele = now;
        lecture_suit();
        if (p && p->tick)
            p->tick();
        p = nav_top();
        if (p && p->live && now - s_live >= 250u && est_liste(p) && p->kind != PK_RELEVE) {
            int n = p->count ? p->count() : 0;

            s_live = now;
            if (n != g_vue->n) {          /* des lignes sont venues ou parties : on reste sur la sienne */
                static row_t r;
                int id = g_vue->u.c[nav_cursor() & 7].i == nav_cursor() ? g_vue->u.c[nav_cursor() & 7].id : -1;

                for (int i = 0; id >= 0 && i < n; i++) {
                    memset(&r, 0, sizeof r);
                    p->row(i, &r);
                    if (r.id == id) {
                        s_nav[s_n - 1].cur = (int16_t)i;
                        break;
                    }
                }
                list_reload();
            } else if (!n) {                /* (le pourcentage du rangement) */
                console_change();
            } else if (p->live & 1) {
                for (int i = 0; i < 8; i++)
                    g_vue->u.c[i].i = -1;
                console_change();
            }
            titre();
        }
        if (p && p->title_fn && p->kind != PK_RELEVE)
            titre();
        /* on a pose l'appareil : l'ecran de lecture revient tout seul */
        if (g_cfg.retour && now - s_touche > REVIENT && player_get_state() == PLAYER_PLAYING && p && !occupe(p)) {
            s_touche = now;
            go_np();
        }
    }
    console_tic(now);
}

void nav_draw(void) { console_dessine(); }
