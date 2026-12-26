/*
 * reglages.c -- Console : les reglages (huit tuiles, puis des lignes qui sont des donnees), et les questions
 * de l'appareil : le cable, la touche marche, l'ordinateur branche. Les tables et leur code sont dans
 * l'overlay reg ; ce qui doit pouvoir paraitre a tout moment (cable, marche, disque USB) reste en memoire.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/audio.h"
#include "drivers/board.h"
#include "drivers/bt_jieli.h"
#include "drivers/clock.h"
#include "drivers/usb_uac.h"
#include "player.h"
#include "services/config.h"
#include "services/fs.h"
#include "services/lib.h"
#include "services/log.h"
#include "services/ovl.h"
#include "services/power.h"
#include "services/queue.h"
#include "services/wallclock.h"
#include "console.h"
#include "ecrans.h"
#include "langue.h"
#include "lib_ui.h"
#include "np_extra.h"
#include "reglages.h"
#include "ui.h"

#define REG OVL_TEXT(reg)
#define REGD OVL_RODATA(reg)

/* startup/ap_ui.c, ap_ovl.c */
void ap_later(void (*fn)(void));
int ap_cable(void);
void ap_usb_disk(void), ap_usb_dac(void), ap_self_test(void), ap_update(void), ap_power_off(void), ap_screen(int on);
void ap_cable_choice(int c);
void ap_eq(int a, int i);
const char *bt_state_text(bt_state_t st);

/* ---- les donnees ------------------------------------------------------------------------------- */

enum { S_TOUR, S_CHOIX, S_CURSEUR, S_OUVRE, S_FAIT, S_INFO, S_DEUX };
typedef struct {
    uint8_t tuile, genre, n, cable;                       /* cable : seulement branche */
    const char *nom;
    uint8_t *champ;
    const char *const *noms;
    void (*fn)(void);
    const page_t *page;
} set_t;

extern const page_t pg_fonds, pg_groupe, pg_choix, pg_curseur, pg_couleurs, pg_eq, pg_date, pg_aide, pg_apropos, pg_restore, pg_casque;

REG static void f_lecture(void) { queue_set_mode(g_cfg.play); }
REG static void f_eq(void) { audio_eq(); }
REG static void f_lumiere(void) { power_brightness_changed(); }
REG static void f_listes(void) { g_lib.data = g_cfg.libdata; ap_lib_data_changed(); }
REG static void f_dac(void)
{
    if (!board_usb_switchable())                          /* (cette carte charge toujours) */
        g_cfg.dac_charge = CFG_DAC_CHARGE;
}

REG static void f_fond(void) { }                          /* (dit a valeur() d'ecrire le nom du fond) */

static void t_relire(void)
{
    ap_lib_home(LH_RELIRE, 0, 0, 0, 0);
    nav_toast(0, TOAST_TEXT, L("Je relis ta musique", "Reading your music again"));
}
static void t_restaure(void)
{
    ouvre_question(&pg_restore, TU_ALERTE, L("Tout remettre à zéro ?", "Reset every setting?"), L("Le son, tes listes et ton journal restent", "Your volume, playlists and journal stay"));
}
static void t_casque(void)
{
    ap_eq(-2, 0);
    if (g_hp_n)
        nav_push(&pg_casque, 0);
    else
        nav_toast(0, TOAST_WARN, L("Aucun fichier dans GILB/EQ", "No file in GILB/EQ"));
}
static void t_heure(void) { ap_npx_clock(); console_change(); }

static const char *const n_nonoui[2] REGD = { L("Non", "Off"), L("Oui", "On") };
static const char *const n_eq[9] REGD = { L("Aucun", "Off"), L("Rétro", "Retro"), L("Basses", "Bass"), L("Basses fortes", "Heavy bass"), "Pop", "Jazz", "Unique",
                                          L("Le mien", "My own"), L("Pour un casque", "For my headphones") };
static const char *const n_rg[3] REGD = { L("Non", "Off"), L("Titre par titre", "Song by song"), L("Album par album", "Album by album") };
static const char *const n_reprise[2] REGD = { L("Ne rien lancer", "Do nothing"), L("Reprendre le titre", "Resume the song") };
static const char *const n_fin[2] REGD = { L("S’arrêter", "Stop"), L("Album suivant", "Next album") };
static const char *const n_ecran[5] REGD = { L("10 secondes", "10 seconds"), L("30 secondes", "30 seconds"), "1 minute", "5 minutes", L("Jamais", "Never") };
static const char *const n_auto[4] REGD = { "5 minutes", "15 minutes", "30 minutes", L("Jamais", "Never") };
static const char *const n_usb[4] REGD = { L("Demander", "Ask me"), L("Disque USB", "USB drive"), L("DAC USB", "USB DAC"), L("Charger seulement", "Charge only") };
static const char *const n_dac[3] REGD = { L("Batterie seule", "Battery only"), L("Charger", "Charge"), L("Sans charger", "Don’t charge") };
static const char *const n_vbus[2] REGD = { L("Première voie", "First way"), L("Deuxième voie", "Second way") };
static const char *const n_heure[3] REGD = { L("12 heures", "12-hour"), L("24 heures", "24-hour"), L("Cachée", "Hidden") };
static const char *const n_liste[2] REGD = { "VOL −", "VOL +" };        /* keys_list 1 : VOL- recule, VOL+ avance */
static const char *const n_son[2] REGD = { "VOL +", "VOL −" };
static const char *const n_place[2] REGD = { L("Carte microSD", "microSD card"), L("Mémoire interne", "Internal memory") };
static const char *const n_journal[2] REGD = { L("En pause", "Paused"), L("En marche", "On") };
static const char *const n_couleurs[4] REGD = NOMS_COULEURS;

static const set_t g_son[] REGD = {
    { TU_SON, S_CHOIX, 9, 0, L("Égaliseur", "Equalizer"), &g_cfg.eq, n_eq, f_eq },
    { TU_VOLUME, S_TOUR, 3, 0, L("Même volume partout", "Even out the volume"), &g_cfg.rg, n_rg },
    { TU_REPETE, S_TOUR, 4, 0, L("Lecture", "Play mode"), &g_cfg.play, k_modes, f_lecture },
    { TU_ALBUMS, S_TOUR, 2, 0, L("À la fin d’un album", "When an album ends"), &g_cfg.suite, n_fin },
    { TU_MARCHE, S_DEUX, 2, 0, L("À l’allumage", "When it turns on"), &g_cfg.resume, n_reprise },
};
static const set_t g_aff[] REGD = {
    { TU_AFFICHAGE, S_OUVRE, 4, 0, L("Couleurs des tuiles", "Tile colors"), &g_cfg.tuiles, n_couleurs, 0, &pg_couleurs },
    { TU_CRAYON, S_OUVRE, 0, 0, L("Fond d’écran", "Wallpaper"), 0, 0, f_fond, &pg_fonds },
    { TU_LUNE, S_CURSEUR, 8, 0, L("Luminosité", "Brightness"), &g_cfg.brightness, 0, f_lumiere },
    { TU_AFFICHAGE, S_CHOIX, 5, 0, L("Éteindre l’écran après", "Screen off after"), &g_cfg.screen_off, n_ecran },
    { TU_SON, S_TOUR, 2, 0, L("Fond qui suit le rythme", "Bars follow the beat"), &g_cfg.rythme, n_nonoui },
    { TU_ENCOURS, S_TOUR, 2, 0, L("Revenir à la lecture", "Go back to Now playing"), &g_cfg.retour, n_nonoui },
    { TU_MARCHE, S_TOUR, 2, 0, L("Animation à l’allumage", "Startup animation"), &g_cfg.demarrage, n_nonoui },
};
static const set_t g_usb[] REGD = {
    { TU_USB, S_FAIT, 0, 1, L("Disque USB", "USB drive"), 0, 0, ap_usb_disk },
    { TU_CASQUE, S_FAIT, 0, 1, L("DAC USB", "USB DAC"), 0, 0, ap_usb_dac },
    { TU_USB, S_CHOIX, 4, 0, L("Quand je branche le câble", "When I plug in the cable"), &g_cfg.usb, n_usb },
    { TU_BATTERIE, S_TOUR, 3, 0, L("En DAC USB", "As a USB DAC"), &g_cfg.dac_charge, n_dac, f_dac },
    { TU_CASQUE, S_TOUR, 2, 0, L("Écouteurs USB-C", "USB-C earphones"), &g_cfg.usb_out, n_nonoui },
    { TU_CASQUE, S_TOUR, 2, 0, L("Leur courant", "Their power"), &g_cfg.usb_vbus, n_vbus },
};
static const set_t g_bat[] REGD = {
    { TU_BATTERIE, S_INFO, 0, 0, "Charge" }, { TU_USB, S_INFO, 1, 0, L("État", "Status") }, { TU_HORLOGE, S_INFO, 2, 0, L("Autonomie", "Time left") },
    { TU_MARCHE, S_CHOIX, 4, 0, L("S’éteindre tout seul", "Turn off by itself"), &g_cfg.auto_off, n_auto },
};
static const set_t g_tou[] REGD = {
    { TU_TOUCHES, S_OUVRE, 0, 0, L("À quoi sert chaque touche", "What each key does"), 0, 0, 0, &pg_aide },
    { TU_LISTES, S_TOUR, 2, 0, L("Avancer dans les listes", "Move down in lists"), &g_cfg.keys_list, n_liste },
    { TU_VOLUME, S_TOUR, 2, 0, L("Monter le son", "Turn it up"), &g_cfg.keys_vol, n_son },
};
static const set_t g_hor[] REGD = {
    { TU_HORLOGE, S_TOUR, 3, 0, L("Heure affichée", "Clock"), &g_cfg.clock, n_heure },
    { TU_ANNEES, S_OUVRE, 0, 0, L("Régler la date et l’heure", "Set the date and time"), 0, 0, 0, &pg_date },
};
static const set_t g_sys[] REGD = {
    { TU_JOURNAL, S_TOUR, 2, 0, L("Journal des écoutes", "Listening journal"), &g_cfg.journal, n_journal },
    { TU_CARTE, S_INFO, 3, 0, L("Musique affichée", "Music shown") },
    { TU_REPETE, S_FAIT, 0, 0, L("Relire la musique", "Read my music again"), 0, 0, t_relire },
    { TU_LISTES, S_TOUR, 2, 0, L("Listes rangées sur", "Playlists kept on"), &g_cfg.libdata, n_place, f_listes },
    { TU_MAJ, S_FAIT, 0, 0, L("Chercher une mise à jour", "Look for an update"), 0, 0, ap_update },
    { TU_COCHE, S_FAIT, 0, 0, L("Tester l’appareil", "Test the player"), 0, 0, ap_self_test },
    { TU_ALERTE, S_FAIT, 0, 0, L("Réglages d’origine", "Factory settings"), 0, 0, t_restaure },
    { TU_PUCE, S_OUVRE, 0, 0, L("À propos", "About"), 0, 0, 0, &pg_apropos },
};
#define N(t) (uint8_t)(sizeof t / sizeof t[0])
static const struct { const char *nom; uint8_t tuile, n; const set_t *l; } k_g[G_N] REGD = {
    { L("Son", "Sound"), TU_SON, N(g_son), g_son }, { L("Affichage", "Display"), TU_AFFICHAGE, N(g_aff), g_aff }, { "Bluetooth", TU_BLUETOOTH, 0, 0 },
    { "USB", TU_USB, N(g_usb), g_usb }, { L("Batterie", "Battery"), TU_BATTERIE, N(g_bat), g_bat }, { L("Touches", "Keys"), TU_TOUCHES, N(g_tou), g_tou },
    { L("Date et heure", "Date and time"), TU_HORLOGE, N(g_hor), g_hor }, { L("Système", "System"), TU_SYSTEME, N(g_sys), g_sys },
};
static const char *const k_mois[12] REGD = { L("janvier", "January"), L("février", "February"), L("mars", "March"), L("avril", "April"),
    L("mai", "May"), L("juin", "June"), L("juillet", "July"), L("août", "August"), L("septembre", "September"), L("octobre", "October"),
    L("novembre", "November"), L("décembre", "December") };

static const set_t *s_ed;                                 /* le reglage ouvert (choix, curseur) */
static uint8_t s_avant;
static uint16_t s_d[5];                                   /* la date qu'on regle : jour, mois, annee, heure, minute */
static uint8_t s_dk, s_bande;

REG static const char *valeur(const set_t *s, char *b, int cap)
{
    const power_battery_t *p = power_battery();
    int v = s->champ ? *s->champ : 0;

    b[0] = 0;
    switch (s->genre) {
    case S_TOUR:
    case S_CHOIX:
    case S_OUVRE:
        if (s->fn == f_dac && !board_usb_switchable())
            return L("Charge toujours", "Always charging");
        if (s->fn == f_fond)
            return g_cfg.fond[0] ? g_cfg.fond : L("Les barres", "The bars");
        if (s->champ == &g_cfg.eq && v == 8 && g_cfg.eq_file[0])
            return g_cfg.eq_file;
        return s->noms ? s->noms[v < (s->n ? s->n : 3) ? v : 0] : b;
    case S_DEUX:
        return s->noms[v == 2];
    case S_CURSEUR:
        snprintf(b, (unsigned)cap, L("%d sur %u", "%d of %u"), v, s->n);
        break;
    case S_INFO:
        if (s->n == 0)
            snprintf(b, (unsigned)cap, p->mv ? L("%u %%", "%u%%") : "…", p->pct10 / 10u);
        else if (s->n == 1)
            return !p->vbus ? L("Sur batterie", "On battery") : p->full ? L("Pleine", "Full") : L("En charge", "Charging");
        else if (s->n == 3)
            return n_place[ap_lib_home(LH_SOURCE, -1, 0, 0, 0) & 1 ? 0 : 1];
        else if (p->left_min)
            snprintf(b, (unsigned)cap, "%u h %02u", p->left_min / 60u, p->left_min % 60u);
        else
            return p->vbus ? L("Débranche pour savoir", "Unplug to find out") : L("Je calcule…", "Working it out…");
        break;
    }
    return b;
}

/* ---- les huit tuiles --------------------------------------------------------------------------- */

REG static void set_row(int i, row_t *r)
{
    const power_battery_t *p = power_battery();
    char *v = r->value;
    const int n = sizeof r->value;
    uint32_t s;

    snprintf(r->text, sizeof r->text, "%s", k_g[i].nom);
    switch (i) {
    case G_SON:       snprintf(v, n, g_cfg.eq ? L("Égaliseur : %s", "Equalizer: %s") : L("Égaliseur, lecture, reprise", "Equalizer, play mode, resume"), n_eq[g_cfg.eq % 9u]); break;
    case G_AFFICHAGE: snprintf(v, n, L("Fond d’écran, couleurs, luminosité", "Wallpaper, colors, brightness")); break;
    case G_BT:
        if (bt_state() == BT_CONNECTED && bt_peer()->name[0])
            snprintf(v, n, L("Connecté à %s", "Connected to %s"), bt_peer()->name);
        else
            snprintf(v, n, "%s", bt_state_text(bt_state()));
        break;
    case G_USB:       snprintf(v, n, L("Disque, DAC, écouteurs USB-C", "Drive, DAC, USB-C earphones")); break;
    case G_BATTERIE:  snprintf(v, n, p->vbus ? p->full ? L("Pleine", "Full") : L("%u %%, en charge", "%u%%, charging") : L("%u %%", "%u%%"), p->pct10 / 10u); break;
    case G_TOUCHES:   snprintf(v, n, L("À quoi elles servent, dans quel sens", "What they do, and which way")); break;
    case G_HORLOGE:
        if (wallclock_now(&s)) {
            snprintf(v, n, L("À régler", "Not set yet"));
        } else {
            uint16_t d[6];

            wallclock_split(s, d);
            snprintf(v, n, "%u%s %s %u, %02u:%02u", d[2], L(d[2] == 1 ? "er" : "", ""), k_mois[d[1] - 1u], d[0], d[3], d[4]);
        }
        break;
    case G_SYSTEME:   snprintf(v, n, L("Journal, musique, mise à jour", "Journal, music, updates")); break;
    }
}

REG static void set_act(int a, int i)
{
    if (a == A_OPEN)
        nav_push(i == G_BT ? &pg_bt : &pg_groupe, i);
}

/* ---- un groupe : ses lignes -------------------------------------------------------------------- */

#define GRP (k_g[(unsigned)nav_arg() < G_N ? nav_arg() : 0])

REG static void g_row(int i, row_t *r)
{
    const set_t *s = &GRP.l[i];
    char b[48];

    r->id = (uint16_t)i;
    r->icon = s->tuile;
    snprintf(r->text, sizeof r->text, "%s", s->nom);
    snprintf(r->value, sizeof r->value, "%s", valeur(s, b, sizeof b));
    if (s->genre == S_CHOIX || s->genre == S_CURSEUR || s->genre == S_OUVRE)
        r->flags = R_CHEV;
    if (s->cable && !ap_cable()) {
        r->flags = R_OFF;
        snprintf(r->value, sizeof r->value, L("pas de câble", "no cable"));
    }
}

REG static void applique(const set_t *s)
{
    if (s->fn)
        s->fn();
    config_save_later();
    console_change();
}

REG static void g_act(int a, int i)
{
    const set_t *s = &GRP.l[i];

    if (a != A_OPEN)
        return;
    log_printf("ui: reglage %s", s->nom);
    if (s->cable && !ap_cable()) {
        nav_toast(0, TOAST_WARN, L("Branche d’abord le câble", "Plug in the cable first"));
        return;
    }
    switch (s->genre) {
    case S_TOUR:
        *s->champ = (uint8_t)((*s->champ + 1u) % s->n);
        applique(s);
        list_row_changed(i);
        break;
    case S_DEUX:
        *s->champ = *s->champ == 2 ? 0 : 2;
        applique(s);
        list_row_changed(i);
        break;
    case S_CHOIX:
        s_ed = s;
        nav_push(&pg_choix, 0);
        break;
    case S_CURSEUR:
        s_ed = s;
        nav_push(&pg_curseur, 0);
        break;
    case S_OUVRE:
        nav_push(s->page, 0);
        break;
    case S_FAIT:
        ap_later(s->fn);
        break;
    case S_INFO:
        if (s->n == 3) {                                  /* la musique montree : la carte, la memoire */
            if (ap_lib_home(LH_SOURCE, -1, 0, 0, 0) & 2)
                ap_lib_home(LH_SOURCE, 0, 0, 0, 0);
            else
                nav_toast(0, TOAST_TEXT, L("Il n’y a de la musique qu’à un endroit", "All your music is in one place"));
            list_row_changed(i);
        }
        break;
    }
}

/* ---- un choix parmi plusieurs ------------------------------------------------------------------ */

REG static void c_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    r->flags = (uint16_t)(R_RADIO | (*s_ed->champ == i ? R_ON : 0) | (s_ed->champ == &g_cfg.eq && i > 6 ? R_CHEV : 0));
    snprintf(r->text, sizeof r->text, "%s", s_ed->noms[i]);
    if (s_ed->champ == &g_cfg.eq && i == 8 && g_cfg.eq_file[0])
        snprintf(r->value, sizeof r->value, "%s", g_cfg.eq_file);
}

REG static void c_act(int a, int i)
{
    if (a != A_OPEN)
        return;
    if (s_ed->champ == &g_cfg.eq && i == 8) {             /* (sa liste de fichiers : un autre overlay) */
        ap_later(t_casque);
        return;
    }
    *s_ed->champ = (uint8_t)i;
    applique(s_ed);
    if (s_ed->champ != &g_cfg.eq)
        nav_pop();
    else if (i == 7)
        nav_push(&pg_eq, 0);
    else
        list_reload();                                    /* (l'egaliseur : on compare a l'oreille, sans repartir) */
}

REG static void h_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    r->flags = (uint16_t)(R_RADIO | (g_cfg.eq == 8 && !strcmp(g_hp_noms[i], g_cfg.eq_file) ? R_ON : 0));
    snprintf(r->text, sizeof r->text, "%s", g_hp_noms[i]);
}
static void t_casque_pris(void)
{
    ap_eq(-4, 0);
    list_reload();
}
REG static void h_act(int a, int i)
{
    if (a != A_OPEN)
        return;
    g_hp_ici = (uint8_t)i;
    g_cfg.eq = 8;
    config_save_later();
    ap_later(t_casque_pris);
}

/* ---- un curseur -------------------------------------------------------------------------------- */

REG static void l_act(int a)
{
    int v = *s_ed->champ;

    if (a == A_VOL_UP || a == A_VOL_DN) {
        v += a == A_VOL_UP ? 1 : -1;
        if (v < 1 || v > s_ed->n)
            return;
        *s_ed->champ = (uint8_t)v;
        applique(s_ed);
        return;
    }
    if (a == A_CANCEL) {
        *s_ed->champ = s_avant;
        applique(s_ed);
    }
    nav_pop();
}

REG static void l_draw(void)
{
    int v = *s_ed->champ;

    for (int i = 0; i < s_ed->n; i++) {                   /* des barres qui montent, comme le logo */
        int h = 14 + i * 9, x = 160 - s_ed->n * 15 + i * 30 + 6;

        if (i < v)
            d_rond(x, 122 - h, 18, h, 6, arc(i * 64 / (s_ed->n - 1)), 32);
        else
            d_rond(x, 122 - h, 18, h, 6, HEX(0x303030), 32);
    }
    d_texte(&P_f12, 160, 154, L("Bascule : régler · Lecture : garder", "Rocker: adjust · Play: keep"), SOMBRE, 300, 1, 32);
}

/* ---- les couleurs des tuiles, en vrai ---------------------------------------------------------- */

REG static void t_act(int a)
{
    if (a == A_VOL_UP || a == A_VOL_DN) {
        g_cfg.tuiles = (uint8_t)((g_cfg.tuiles + (a == A_VOL_UP ? 1u : 3u)) & 3u);
        console_change();
        return;
    }
    if (a == A_CANCEL)
        g_cfg.tuiles = s_avant;
    else
        config_save_later();
    nav_pop();
}

REG static void t_draw(void)
{
    static const uint8_t t[7] REGD = { TU_ALBUMS, TU_ARTISTES, TU_TITRES, TU_FAVORIS, TU_EXPLORER, TU_JOURNAL, TU_REGLAGES };

    for (int i = 0; i < 7; i++)                           /* celle du milieu comme si elle etait choisie */
        d_tuile(t[i], 28 + i * 44, 72, i == 3 ? 50 : 36, 32);
    d_texte(&P_s20, 160, 122, n_couleurs[g_cfg.tuiles & 3u], BLANC, 300, 1, 32);
    for (int i = 0; i < 4; i++)
        d_rond(144 + i * 9, 134, 5, 5, 2, i == g_cfg.tuiles ? BLANC : HEX(0x4a4a4a), 32);
    d_texte(&P_f12, 160, 160, L("Bascule : changer · Lecture : garder", "Rocker: change · Play: keep"), SOMBRE, 300, 1, 32);
}

/* ---- le fond d'ecran, en vrai ------------------------------------------------------------------ */

#define FONDS ENCORE_DOSSIER "/" ENCORE_FONDS
static uint8_t s_fk, s_fn;                                /* le fond montre, 0 : les barres ; combien d'images */
static char s_fa[32];                                     /* celui d'avant */

struct cherche { int i, n; const char *nom; fs_ref_t f; char t[32]; };
REG static int fond_vu(void *u, const char *nom, const fs_ref_t *r)
{
    struct cherche *c = u;
    int l = (int)strlen(nom) - 4;

    if ((r->flags & FS_REF_DIR) || l < 1 || l >= (int)sizeof c->t || nom[0] == '.' || nom[l] != '.' || (nom[l + 1] | 32) != 'f' ||
        (nom[l + 2] | 32) != 'n' || (nom[l + 3] | 32) != 'd')
        return 0;
    if (c->nom ? !strncmp(nom, c->nom, (unsigned)l) && !c->nom[l] : c->n == c->i) {
        c->i = c->n;
        c->f = *r;
        memcpy(c->t, nom, (unsigned)l);
        c->t[l] = 0;
    }
    return ++c->n >= 99;
}

/* L'image numero i (nom NULL), ou celle qui porte ce nom. Le fond montre change tout de suite. */
REG static void fond_pose(int i, const char *nom)
{
    struct cherche c = { nom ? -1 : i, 0, nom, { 0 }, { 0 } };
    fs_file_t *f;

    fs_scan(FONDS, fond_vu, &c);
    s_fn = (uint8_t)c.n;
    s_fk = 0;
    g_fond.f.size = 0;
    g_fond.la[0] = g_fond.la[1] = -1;
    if (c.f.size && (f = fs_open_ref(&c.f)) != NULL) {
        s_fk = (uint8_t)(c.i + 1);                        /* (abimee : les barres, mais la bascule passe outre) */
        if (fs_read(f, FOND_T, 512) == 512 && !memcmp(FOND_T, "FND1", 4)) {
            memcpy(FOND_T + 5120, FOND_T + 256, 2 * FOND_COULEURS);
            fs_ref_tenant(&c.f);
            g_fond.f = c.f;
            d_fond_clair(g_fond.clair < 0 ? 32 : g_fond.clair);
        }
        fs_close(f);
    }
    if (!nom)
        snprintf(g_cfg.fond, sizeof g_cfg.fond, "%s", s_fk ? c.t : "");
}

REG static void f_act(int a)
{
    if (a == A_VOL_UP || a == A_VOL_DN) {
        int n = s_fn + 1, k = (s_fk + (a == A_VOL_UP ? 1 : n - 1)) % n;

        fond_pose(k - 1, 0);
        console_change();
        return;
    }
    if (a == A_CANCEL) {
        memcpy(g_cfg.fond, s_fa, sizeof s_fa);
        fond_pose(-1, g_cfg.fond);
    } else {
        config_save_later();
    }
    nav_pop();
}

REG static void f_draw(void)
{
    const char *t = s_fk ? g_cfg.fond : L("Les barres", "The bars");
    int w = largeur(&P_s20, t, -1) + 40;
    char b[48];

    w = w < 150 ? 150 : w > 300 ? 300 : w;
    d_rond(160 - w / 2, 104, w, 50, 16, HEX(0x0c0c0c), 25);
    d_texte(&P_s20, 160, 128, t, BLANC, w - 24, 1, 32);
    snprintf(b, sizeof b, s_fn ? L("%u sur %u", "%u of %u") : L("Aucune image sur l’appareil", "No picture on the player yet"), s_fk + 1u, s_fn + 1u);
    d_texte(&P_f12, 160, 145, b, GRIS, 290, 1, 32);
}

/* ---- l'egaliseur a dix bandes ------------------------------------------------------------------ */

REG static void e_act(int a)
{
    int8_t *g = &g_cfg.eq_gain[s_bande];
    int v = *g < -12 ? -12 : *g > 12 ? 12 : *g;

    if (a == A_DONE) {
        s_bande = (uint8_t)((s_bande + 1u) % 10u);
    } else if (a == A_PREV) {
        s_bande = (uint8_t)((s_bande + 9u) % 10u);
    } else if (a == A_VOL_UP || a == A_VOL_DN || a == A_DEFAULT) {
        v += a == A_VOL_UP ? 1 : -1;
        *g = (int8_t)(a == A_DEFAULT ? 0 : v > 12 ? 12 : v < -12 ? -12 : v);
        g_cfg.eq = 7;                                     /* (le mien : ce qu'on regle s'entend) */
        audio_eq();
        config_save_later();
    } else {
        nav_pop();
        return;
    }
    console_change();
}

REG static void e_draw(void)
{
    static const char *const hz[10] REGD = { "31", "62", "125", "250", "500", "1k", "2k", "4k", "8k", "16k" };
    char b[24];
    int v = g_cfg.eq_gain[s_bande];

    snprintf(b, sizeof b, "%s Hz · %s%d dB", hz[s_bande], v > 0 ? "+" : v < 0 ? "−" : "", v < 0 ? -v : v);
    d_texte(&P_f13, 160, 38, b, BLANC, 0, 1, 32);
    for (int i = 0; i < 10; i++) {
        int x = 16 + i * 30, g = g_cfg.eq_gain[i], h;

        g = g < -12 ? -12 : g > 12 ? 12 : g;
        h = (g < 0 ? -g : g) * 45 / 12;
        if (i == s_bande)
            c_pastille(x - 4, 44, 26, 104);
        d_rond(x + 6, 50, 6, 92, 3, HEX(0x383838), 32);
        d_rond(x + 2, (g > 0 ? 96 - h : 96) - 3, 14, h + 6, 5, arc(i * 7), 32);
        d_texte(&P_f12, x + 9, 162, hz[i], i == s_bande ? BLANC : SOMBRE, 0, 1, 32);
    }
}

/* ---- la date et l'heure ------------------------------------------------------------------------ */

REG static int jours_du(int m, int a) { return m == 2 ? 28 + !(a % 4) : 30 + ((m + (m > 7)) & 1); }

REG static void d_enter(int first)
{
    uint32_t s;
    uint16_t v[6] = { 2026, 12, 25, 12, 0, 0 };

    if (!first)
        return;
    if (!wallclock_now(&s))
        wallclock_split(s, v);
    s_d[0] = v[2], s_d[1] = v[1], s_d[2] = v[0], s_d[3] = v[3], s_d[4] = v[4];
    s_dk = 0;
}

REG static void d_act(int a)
{
    static const uint16_t bas[5] REGD = { 1, 1, 2024, 0, 0 }, haut[5] REGD = { 31, 12, 2099, 23, 59 };

    if (a == A_VOL_UP || a == A_VOL_DN) {
        int pas = g_ev && g_ev->gesture == IG_REPEAT ? g_ev->steps : 1, n, v, hi = s_dk ? haut[s_dk] : jours_du(s_d[1], s_d[2]);

        n = hi - bas[s_dk] + 1;
        v = s_d[s_dk] - bas[s_dk] + (a == A_VOL_UP ? pas : -pas);
        s_d[s_dk] = (uint16_t)(bas[s_dk] + (v % n + n) % n);
        if (s_d[0] > jours_du(s_d[1], s_d[2]))
            s_d[0] = (uint16_t)jours_du(s_d[1], s_d[2]);
    } else if (a == A_PREV) {
        if (!s_dk) {
            nav_pop();
            return;
        }
        s_dk--;
    } else if (a == A_CANCEL) {
        nav_pop();
        return;
    } else if (a == A_DONE && s_dk < 4) {
        s_dk++;
    } else if (a == A_DONE || a == A_DEFAULT) {           /* l'horloge de l'appareil la prend dans ce fichier */
        char b[32];
        fs_file_t *f;
        int n = snprintf(b, sizeof b, "%04u-%02u-%02u %02u:%02u:00\n", s_d[2], s_d[1], s_d[0], s_d[3], s_d[4]), ok = 0;

        fs_mkdir("/Internal/GILB");
        if ((f = fs_open_write("/Internal/GILB/TIME.TXT")) != NULL)
            ok = fs_write(f, b, (unsigned long)n) == n, ok = !fs_close(f) && ok;
        nav_pop();
        if (ok)
            ap_later(t_heure);
        nav_toast(0, ok ? TOAST_TEXT : TOAST_WARN, ok ? L("C’est réglé", "All set") : L("Impossible de régler l’heure", "Can’t set the time"));
        return;
    }
    console_change();
}

REG static void d_draw(void)
{
    char b[5][16];
    int x, tot = 0, l[5];

    snprintf(b[0], sizeof b[0], "%u", s_d[0]);
    snprintf(b[1], sizeof b[1], "%s", k_mois[(s_d[1] - 1u) % 12u]);
    snprintf(b[2], sizeof b[2], "%u", s_d[2]);
    snprintf(b[3], sizeof b[3], "%02u", s_d[3]);
    snprintf(b[4], sizeof b[4], "%02u", s_d[4]);
    for (int i = 0; i < 3; i++)
        l[i] = largeur(&P_s20, b[i], -1), tot += l[i] + 26;
    x = 160 - tot / 2;
    for (int i = 0; i < 3; i++) {
        if (i == s_dk)
            c_pastille(x, 36, l[i] + 20, 34);
        d_texte(&P_s20, x + 10, 60, b[i], i == s_dk ? BLANC : GRIS, 0, 0, 32);
        x += l[i] + 26;
    }
    for (int i = 3; i < 5; i++) {
        x = i == 3 ? 92 : 168;
        if (i == s_dk)
            c_pastille(x, 80, 60, 46);
        d_texte(&P_s28, x + 30, 113, b[i], i == s_dk ? BLANC : GRIS, 0, 1, 32);
    }
    d_texte(&P_s28, 160, 111, ":", GRIS, 0, 1, 32);
    d_texte(&P_f12, 160, 146, L("Bascule : changer · Lecture : la suite", "Rocker: change · Play: next"), SOMBRE, 300, 1, 32);
    d_texte(&P_f12, 160, 162, L("Menu : valider · Retour : revenir", "Menu: save · Back: go back"), SOMBRE, 300, 1, 32);
}

/* ---- a quoi sert chaque touche ----------------------------------------------------------------- */

#define A_BASCULE L("Bascule", "Rocker")
#define A_BASCULE_T L("Bascule tenue", "Hold the rocker")
#define A_LECTURE L("Lecture", "Play")
#define A_LECTURE_T L("Lecture tenue", "Hold play")
#define A_MENU_T L("Menu tenu", "Hold menu")
static const char *const k_aide[][2] REGD = {
    { L("En écoutant", "While it plays"), 0 },
    { A_BASCULE, L("titre suivant, précédent", "next, previous song") }, { A_BASCULE_T, L("le son", "volume") }, { A_LECTURE, "pause" },
    { A_LECTURE_T, L("mettre en favori", "add to favorites") }, { "Menu", L("les paroles", "lyrics") }, { A_MENU_T, L("les options", "options") },
    { L("Retour", "Back"), L("l’écran d’avant", "the last screen") }, { L("Retour tenu", "Hold back"), L("tes albums", "your albums") },
    { L("Dans une liste", "In a list"), 0 },
    { A_BASCULE_T, L("de lettre en lettre", "letter by letter") }, { A_LECTURE, L("ouvrir", "open") }, { A_LECTURE_T, L("favori, ou tout lire", "favorite, or play all") },
    { "Menu", L("le menu", "the menu") }, { A_MENU_T, L("les options", "options") },
    { L("Dans le menu", "In the menu"), 0 },
    { A_LECTURE_T, L("l’écran de lecture", "now playing") },
    { L("Dans le journal", "In the journal"), 0 },
    { "Menu", L("images ou texte", "covers or text") }, { A_BASCULE_T, L("de jour en jour", "day by day") },
    { L("Touche marche", "Power key"), 0 },
    { L("Un appui", "Press"), L("éteindre l’écran", "screen off") }, { L("Tenue", "Hold"), L("éteindre, verrouiller", "turn off, lock") },
    { L("Écran éteint", "Screen off"), 0 },
    { A_BASCULE, L("titre suivant, précédent", "next, previous song") }, { A_BASCULE_T, L("le son", "volume") }, { A_LECTURE, "pause" },
};

REG static void a_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    r->flags = k_aide[i][1] ? 0 : R_JOUR;
    snprintf(r->text, sizeof r->text, "%s", k_aide[i][0]);
    if (k_aide[i][1])
        snprintf(r->value, sizeof r->value, "%s", k_aide[i][1]);
}

/* ---- a propos ---------------------------------------------------------------------------------- */

REG static void p_row(int i, row_t *r)
{
    static const char *const nom[] REGD = { "ENcore", L("Construit sur", "Built on"), L("Appareil", "Player"), L("Allumé depuis", "Up for") };
    uint32_t s = time_ms() / 1000u;
    char *v = r->value;
    const int n = sizeof r->value;

    snprintf(r->text, sizeof r->text, "%s", nom[i]);
    switch (ENCORE_PUBLIC && i ? i + 1 : i) {
#ifdef LANGUE_EN
    case 0: snprintf(v, n, "%s", ENCORE_VERSION ", " __DATE__); break;
#else
    case 0: {                                             /* "Dec 25 2026" : 25/12/2026 */
        static const char k_m[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
        int m = 0;

        while (m < 11 && memcmp(k_m + 3 * m, __DATE__, 3))
            m++;
        snprintf(v, n, ENCORE_VERSION ", %d/%02d/%s", atoi(__DATE__ + 4), m + 1, __DATE__ + 7);
        break;
    }
#endif
    case 2: snprintf(v, n, L("GILB d’AlanRSV, GPL 3", "GILB by AlanRSV, GPL 3")); break;
    case 3: snprintf(v, n, "Echo Mini %s", BOARD == BOARD_8G ? L("8 Go", "8 GB") : L("512 Mo", "512 MB")); break;
    case 4: snprintf(v, n, "%u h %02u", (unsigned)(s / 3600u), (unsigned)(s / 60u % 60u)); break;
    }
}

/* ---- les reglages d'origine -------------------------------------------------------------------- */

REG static void r_act(int a, int i)
{
    if (a != A_OPEN && a != A_SAFE)
        return;
    nav_pop();
    if (a == A_OPEN && i == 0) {
        config_defaults();                                /* (ni le son, ni l'appareil Bluetooth) */
        queue_set_mode(g_cfg.play);
        power_brightness_changed();
        audio_eq();
        config_save_later();
        nav_toast(0, TOAST_TEXT, L("Réglages d’origine remis", "Factory settings are back"));
    }
}

/* ---- l'entree ---------------------------------------------------------------------------------- */

REG int reg_op(int op, int i, void *a, void *b)
{
    switch (op) {
    case RG_SET_ROW: set_row(i, a); break;
    case RG_SET_ACT: set_act(*(int *)a, i); break;
    case RG_G_COUNT: return GRP.n;
    case RG_G_ROW:   g_row(i, a); break;
    case RG_G_ACT:   g_act(*(int *)a, i); break;
    case RG_G_TITRE:
        g_tuile = GRP.tuile;
        snprintf(a, (unsigned)*(int *)b, "%s", GRP.nom);
        break;
    case RG_C_COUNT: return s_ed->n;
    case RG_C_ROW:   c_row(i, a); break;
    case RG_C_ACT:   c_act(*(int *)a, i); break;
    case RG_C_TITRE:
        g_tuile = s_ed->tuile;
        snprintf(a, (unsigned)*(int *)b, "%s", s_ed->nom);
        break;
    case RG_C_ENTER:
        if (i)
            nav_set_cursor(*s_ed->champ < s_ed->n ? *s_ed->champ : 0);
        break;
    case RG_L_ACT:   l_act(*(int *)a); break;
    case RG_L_DRAW:  l_draw(); break;
    case RG_L_ENTER:
        if (i)
            s_avant = *s_ed->champ;
        break;
    case RG_T_ACT:   t_act(*(int *)a); break;
    case RG_T_DRAW:  t_draw(); break;
    case RG_T_ENTER:
        if (i)
            s_avant = g_cfg.tuiles;
        break;
    case RG_F_ACT:   f_act(*(int *)a); break;
    case RG_F_DRAW:  f_draw(); break;
    case RG_F_ENTER:
        if (!i)
            break;
        memcpy(s_fa, g_cfg.fond, sizeof s_fa);
        /* fall through */
    case RG_FOND:    fond_pose(-1, g_cfg.fond); break;
    case RG_E_ACT:   e_act(*(int *)a); break;
    case RG_E_DRAW:  e_draw(); break;
    case RG_D_ACT:   d_act(*(int *)a); break;
    case RG_D_DRAW:  d_draw(); break;
    case RG_D_ENTER: d_enter(i); break;
    case RG_A_COUNT: return (int)(sizeof k_aide / sizeof k_aide[0]);
    case RG_A_ROW:   a_row(i, a); break;
    case RG_P_ROW:   p_row(i, a); break;
    case RG_R_ACT:   r_act(*(int *)a, i); break;
    case RG_H_ROW:   h_row(i, a); break;
    case RG_H_ACT:   h_act(*(int *)a, i); break;
    }
    return 0;
}

/* ---- les ecrans (toujours en memoire) ---------------------------------------------------------- */

char g_hp_noms[HP_MAX][24];
uint8_t g_hp_n, g_hp_ici;

#define LIGNE_DE(nom, op) static void nom(int i, row_t *r) { ap_reg(op, i, r, 0); }
#define GESTE_DE(nom, op) static void nom(int a, int i) { ap_reg(op, i, &a, 0); }
#define TITRE_DE(nom, op) static void nom(char *o, int cap) { ap_reg(op, 0, o, &cap); }
#define IMAGE_DE(nom, op) static void nom(void) { ap_reg(op, 0, 0, 0); }
#define ENTRE_DE(nom, op) static void nom(int first) { ap_reg(op, first, 0, 0); }
#define NOMBRE_DE(nom, op) static int nom(void) { return ap_reg(op, 0, 0, 0); }

LIGNE_DE(x_set_row, RG_SET_ROW) GESTE_DE(x_set_act, RG_SET_ACT)
NOMBRE_DE(x_g_n, RG_G_COUNT) LIGNE_DE(x_g_row, RG_G_ROW) GESTE_DE(x_g_act, RG_G_ACT) TITRE_DE(x_g_t, RG_G_TITRE)
NOMBRE_DE(x_c_n, RG_C_COUNT) LIGNE_DE(x_c_row, RG_C_ROW) GESTE_DE(x_c_act, RG_C_ACT) TITRE_DE(x_c_t, RG_C_TITRE)
ENTRE_DE(x_c_e, RG_C_ENTER)
GESTE_DE(x_l_act, RG_L_ACT) IMAGE_DE(x_l_draw, RG_L_DRAW) ENTRE_DE(x_l_e, RG_L_ENTER)
GESTE_DE(x_t_act, RG_T_ACT) IMAGE_DE(x_t_draw, RG_T_DRAW) ENTRE_DE(x_t_e, RG_T_ENTER)
GESTE_DE(x_f_act, RG_F_ACT) IMAGE_DE(x_f_draw, RG_F_DRAW) ENTRE_DE(x_f_e, RG_F_ENTER)
GESTE_DE(x_e_act, RG_E_ACT) IMAGE_DE(x_e_draw, RG_E_DRAW)
GESTE_DE(x_d_act, RG_D_ACT) IMAGE_DE(x_d_draw, RG_D_DRAW) ENTRE_DE(x_d_e, RG_D_ENTER)
NOMBRE_DE(x_a_n, RG_A_COUNT) LIGNE_DE(x_a_row, RG_A_ROW) LIGNE_DE(x_p_row, RG_P_ROW) GESTE_DE(x_r_act, RG_R_ACT)
LIGNE_DE(x_h_row, RG_H_ROW) GESTE_DE(x_h_act, RG_H_ACT)

static int set_n(void) { return G_N; }
static int set_tuile(int i)
{
    static const uint8_t t[G_N] = { TU_SON, TU_AFFICHAGE, TU_BLUETOOTH, TU_USB, TU_BATTERIE, TU_TOUCHES, TU_HORLOGE, TU_SYSTEME };

    return t[i];
}
static int quatre(void) { return 4; }
static int casque_n(void) { return g_hp_n; }
static void casque_entre(int first)
{
    if (first)
        nav_set_cursor(g_hp_ici);
}

/* une valeur : la bascule la change, lecture la garde, retour l'annule */
static const keydef_t k_valeur[] = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP }, { KEY_VOL_DN, IG_DOWN, A_VOL_DN },
    { KEY_VOL_DN, IG_REPEAT, A_VOL_DN }, { KEY_SELECT, IG_TAP, A_DONE }, { KEY_MENU, IG_TAP, A_CANCEL },
    { KEY_BACK, IG_TAP, A_CANCEL }, { KEY_BACK, IG_HOLD, A_HOME }, { 0 }
};
static const keydef_t k_eqz[] = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP }, { KEY_VOL_DN, IG_DOWN, A_VOL_DN },
    { KEY_VOL_DN, IG_REPEAT, A_VOL_DN }, { KEY_SELECT, IG_TAP, A_DONE }, { KEY_SELECT, IG_HOLD, A_DEFAULT },
    { KEY_MENU, IG_TAP, A_PREV }, { KEY_BACK, IG_TAP, A_CANCEL }, { KEY_BACK, IG_HOLD, A_HOME }, { 0 }
};
static const keydef_t k_dates[] = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP }, { KEY_VOL_DN, IG_DOWN, A_VOL_DN },
    { KEY_VOL_DN, IG_REPEAT, A_VOL_DN }, { KEY_SELECT, IG_TAP, A_DONE }, { KEY_MENU, IG_TAP, A_DEFAULT },
    { KEY_BACK, IG_TAP, A_PREV }, { KEY_BACK, IG_HOLD, A_CANCEL }, { 0 }
};

const page_t pg_set = {
    .name = "reglages", .kind = PK_TUILES, .icon = TU_REGLAGES, .live = 1, .keys = k_tuiles_t, .title = L("Réglages", "Settings"),
    .count = set_n, .row = x_set_row, .act = x_set_act, .tuile = set_tuile,
};
const page_t pg_groupe = {
    .name = "groupe", .kind = PK_LIST, .icon = TU_REGLAGES, .live = 1, .keys = k_opts, .title_fn = x_g_t,
    .count = x_g_n, .row = x_g_row, .act = x_g_act,
};
const page_t pg_choix = {
    .name = "choix", .kind = PK_LIST, .icon = TU_REGLAGES, .keys = k_opts, .title_fn = x_c_t,
    .count = x_c_n, .row = x_c_row, .act = x_c_act, .enter = x_c_e,
};
const page_t pg_casque = {
    .name = "casque", .kind = PK_LIST, .icon = TU_CASQUE, .keys = k_opts, .title = L("Égaliseur pour un casque", "EQ for my headphones"),
    .count = casque_n, .row = x_h_row, .act = x_h_act, .enter = casque_entre,
};
const page_t pg_curseur = {
    .name = "curseur", .kind = PK_CUSTOM, .icon = TU_AFFICHAGE, .keys = k_valeur, .title_fn = x_c_t,
    .act = x_l_act, .draw = x_l_draw, .enter = x_l_e,
};
const page_t pg_couleurs = {
    .name = "couleurs", .kind = PK_CUSTOM, .icon = TU_AFFICHAGE, .keys = k_valeur, .title = L("Couleurs des tuiles", "Tile colors"),
    .act = x_t_act, .draw = x_t_draw, .enter = x_t_e,
};
const page_t pg_fonds = {
    .name = "fonds", .kind = PK_CUSTOM, .icon = TU_CRAYON, .keys = k_valeur, .title = L("Fond d’écran", "Wallpaper"),
    .act = x_f_act, .draw = x_f_draw, .enter = x_f_e,
};
const page_t pg_eq = {
    .name = "egaliseur", .kind = PK_CUSTOM, .icon = TU_SON, .keys = k_eqz, .title = L("Mon égaliseur", "My equalizer"),
    .act = x_e_act, .draw = x_e_draw,
};
const page_t pg_date = {
    .name = "date", .kind = PK_CUSTOM, .icon = TU_HORLOGE, .keys = k_dates, .title = L("Date et heure", "Date and time"),
    .act = x_d_act, .draw = x_d_draw, .enter = x_d_e,
};
const page_t pg_aide = {
    .name = "touches", .kind = PK_LIST, .icon = TU_TOUCHES, .live = 2, .keys = k_opts, .title = L("À quoi sert chaque touche", "What each key does"),
    .count = x_a_n, .row = x_a_row,
};
const page_t pg_apropos = {
    .name = "apropos", .kind = PK_LIST, .icon = TU_PUCE, .live = 1, .keys = k_opts, .title = L("À propos", "About"),
    .count = quatre,
    .row = x_p_row,
};

void ouvre_reglages(int groupe)
{
    nav_push(&pg_set, 0);
    if (groupe >= 0)
        nav_push(groupe == G_BT ? &pg_bt : &pg_groupe, groupe);
}

/* ---- les questions, et l'ordinateur branche (toujours en memoire) ------------------------------ */

static struct question s_qu;

void ouvre_question(const page_t *p, int tuile, const char *l1, const char *l2)
{
    s_qu = g_question = (struct question){ l1, l2, (uint8_t)tuile };
    nav_push(p, 0);
}

static int deux(void) { return 2; }
static void rq_row(int i, row_t *r)
{
    r->id = (uint16_t)i;
    r->icon = i ? TU_COCHE : TU_ALERTE;
    snprintf(r->text, sizeof r->text, "%s", i ? L("Garder les miens", "Keep mine") : L("Remettre", "Reset"));
}
static void rq_enter(int first)
{
    g_question = s_qu;
    if (first)
        nav_set_cursor(1);
}
const page_t pg_restore = {
    .name = "restaurer", .kind = PK_QUESTION, .icon = TU_SYSTEME, .keys = k_question, .title = L("Réglages d’origine", "Factory settings"),
    .count = deux, .row = rq_row, .act = x_r_act, .enter = rq_enter,
};

/* Le cable. Rien ne part tout seul : la question attend la reponse, ou que le cable s'en aille (demande du proprietaire,
 * 2026-12-25). « DAC USB » est choisi d'avance, ou « Charger » si une musique joue ou si l'on vient de quitter le DAC
 * (nav_arg 1). L'ecran s'eteint comme d'habitude et la retrouve en se rallumant. */
static uint32_t s_q_in;

static int trois(void) { return 3; }
static void cq_row(int i, row_t *r)
{
    static const char *const l[3][2] = { { L("Disque USB", "USB drive"), L("copier de la musique", "copy music") },
        { L("DAC USB", "USB DAC"), L("le son de ton appareil", "your device’s sound") }, { L("Charger", "Charge"), L("la musique continue", "the music goes on") } };
    static const uint8_t t[3] = { TU_USB, TU_CASQUE, TU_BATTERIE };

    r->id = (uint16_t)i;
    r->icon = t[i];
    snprintf(r->text, sizeof r->text, "%s", l[i][0]);
    snprintf(r->value, sizeof r->value, "%s", l[i][1]);
}
static void cq_enter(int first)
{
    g_question = (struct question){ L("Câble branché", "Cable plugged in"), L("Que veux-tu faire ?", "What would you like to do?"), TU_USB };
    if (first) {
        s_q_in = time_ms();
        nav_set_cursor(nav_arg() || player_get_state() == PLAYER_PLAYING ? 2 : 1);
    }
}
static void cq_choisit(int c)
{
    log_printf("usb: question: %d", c);                   /* (0 disque, 1 DAC, 2 et 3 charger) */
    nav_pop();
    ap_cable_choice(c);
}
static void cq_tick(void)
{
    if (!ap_cable())
        cq_choisit(time_ms() - s_q_in < 1500u ? 3 : 2);   /* (3 : un chargeur qui coupe et revient sans cesse) */
}
static void cq_act(int a, int i) { cq_choisit(a == A_OPEN ? i : 2); }
const page_t pg_cable = {
    .name = "cable", .kind = PK_QUESTION, .icon = TU_USB, .keys = k_question, .title = "USB",
    .count = trois, .row = cq_row, .act = cq_act, .enter = cq_enter, .tick = cq_tick,
};

/* La touche marche tenue (tenue plus longtemps, elle eteint). */
static void pm_row(int i, row_t *r)
{
    static const char *const l[3] = { L("Éteindre", "Turn off"), L("Verrouiller les touches", "Lock the keys"), L("Éteindre seulement l’écran", "Screen off only") };
    static const uint8_t t[3] = { TU_MARCHE, TU_CADENAS, TU_LUNE };

    r->id = (uint16_t)i;
    r->icon = t[i];
    snprintf(r->text, sizeof r->text, "%s", l[i]);
}
static void pm_enter(int first)
{
    (void)first;
    g_question = (struct question){ L("On s’arrête là ?", "Calling it a night?"), L("Garde la touche appuyée pour éteindre", "Keep holding to turn off"), TU_MARCHE };
}
static void pm_act(int a, int i)
{
    nav_pop();
    if (a != A_OPEN)
        return;
    if (i == 0) {
        ap_later(ap_power_off);
    } else if (i == 1) {
        g_locked = 1;
        nav_toast(0, TOAST_TEXT, L("Verrouillé : tiens la touche menu", "Locked: hold the menu key"));
    } else {
        ap_screen(0);
    }
}
const page_t pg_power = {
    .name = "marche", .kind = PK_QUESTION, .icon = TU_MARCHE, .keys = k_question, .title = L("Marche", "Power"),
    .count = trois, .row = pm_row, .act = pm_act, .enter = pm_enter,
};
void np_power_menu(void)
{
    if (nav_top() != &pg_power && nav_top() != g_dac_page)
        nav_push(&pg_power, 0);
}

/* L'ordinateur a les fichiers (ap_ui.c usb_session tient la boucle pendant ce temps). */
static const keydef_t k_rien[] = { { 0 } };
static void disque_draw(void)
{
    d_tuile(TU_USB, 160, 58, 50, 32);
    d_texte(&P_s20, 160, 112, L("Relié à l’ordinateur", "Connected to the computer"), BLANC, 300, 1, 32);
    d_texte(&P_f13, 160, 134, L("Éjecte les disques avant de débrancher,", "Eject the drives before you unplug,"), GRIS, 310, 1, 32);
    d_texte(&P_f13, 160, 151, L("sinon la carte sera longue à revenir.", "or the card will be slow to come back."), GRIS, 310, 1, 32);
}
const page_t pg_usbdisk = {
    .name = "disque", .kind = PK_CUSTOM, .icon = TU_USB, .keys = k_rien, .title = L("Disque USB", "USB drive"), .draw = disque_draw,
};

/* ---- le son de l'ordinateur (DAC USB) : cet ecran est dans l'overlay de la session ------------- */

usb_uac_status_t g_uac;
int g_uac_leave;
const page_t *g_dac_page;

OVL_TEXT(usbdac) static void dac_draw(void)
{
    const usb_uac_status_t *u = &g_uac;
    char b[48];
    int v = volume_cran();

    d_tuile(TU_CASQUE, 44, 72, 50, 32);
    d_texte(&P_s20, 84, 66, L("Le son par le câble", "Sound over the cable"), BLANC, 230, 0, 32);
    if (!u->configured)
        snprintf(b, sizeof b, L("J’attends qu’il me voie…", "Waiting for your device…"));
    else if (!u->bits)
        snprintf(b, sizeof b, L("Prêt, rien ne joue", "Ready, nothing playing"));
    else
        snprintf(b, sizeof b, L("%u bits · %u,%u kHz%s", "%u-bit · %u.%u kHz%s"), (unsigned)u->bits, (unsigned)(u->rate / 1000u),
                 (unsigned)(u->rate % 1000u / 100u), u->mute ? L(" · muet", " · muted") : "");
    d_texte(&P_f13, 84, 86, b, GRIS, 230, 0, 32);
    d_petit(PT_SON, 20, 118, BLANC, 32);
    c_jauge(44, 122, 220, 8, 220 * v / VOL_MAX, HEX(0x3c3c3c));
    snprintf(b, sizeof b, "%d", v);
    d_texte(&P_f13, 300, 131, b, BLANC, 0, 2, 32);
    d_texte(&P_f12, 160, 160, u->configured ? L("Lecture : pause · Retour : quitter", "Play: pause · Back: leave") :
            L("Déverrouille ta tablette ou ton téléphone", "Unlock your tablet or phone"), u->configured ? SOMBRE : GRIS, 300, 1, 32);
}

OVL_TEXT(usbdac) static void dac_tick(void)
{
    static usb_uac_status_t s;

    if (s.bits != g_uac.bits || s.rate != g_uac.rate || s.mute != g_uac.mute || s.configured != g_uac.configured)
        console_change();
    s = g_uac;
}

OVL_TEXT(usbdac) static void dac_act(int a, int i)
{
    const input_event_t *ev = g_ev;

    (void)i;
    switch (a) {
    case A_VOL_UP:
    case A_VOL_DN: {
        int n = ev->gesture == IG_REPEAT ? ev->steps : 1, v = volume_cran() + (a == A_VOL_UP ? n : -n);

        v = v < 0 ? 0 : v > VOL_MAX ? VOL_MAX : v;
        player_set_volume(v ? v - VOL_MAX : -90);
        console_change();
        break;
    }
    case A_PLAY_END:                                      /* les appuis comptes : pause, suivant, precedent */
        usb_uac_key(ev->taps >= 3 ? USB_UAC_PREV : ev->taps == 2 ? USB_UAC_NEXT : USB_UAC_PLAY_PAUSE);
        break;
    case A_PLAY_HOLD:
        usb_uac_key(USB_UAC_NEXT);
        break;
    case A_END:
        g_uac_leave = 1;
        break;
    }
}

static const keydef_t k_dac[] OVL_RODATA(usbdac) = {
    { KEY_VOL_UP, IG_DOWN, A_VOL_UP }, { KEY_VOL_UP, IG_REPEAT, A_VOL_UP }, { KEY_VOL_DN, IG_DOWN, A_VOL_DN },
    { KEY_VOL_DN, IG_REPEAT, A_VOL_DN }, { KEY_SELECT, IG_END, A_PLAY_END }, { KEY_SELECT, IG_HOLD, A_PLAY_HOLD },
    { KEY_BACK, IG_TAP, A_END }, { KEY_BACK, IG_HOLD, A_END }, { 0 }
};
OVL_RODATA(usbdac) const page_t pg_dac = {
    .name = "dac", .kind = PK_CUSTOM, .icon = TU_CASQUE, .keys = k_dac, .title = L("DAC USB", "USB DAC"),
    .act = dac_act, .draw = dac_draw, .tick = dac_tick,
};
