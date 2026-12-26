/*
 * eq_page.c -- l'egaliseur pour un casque : ses fichiers, GILB/EQ/<nom>.txt, au format ParametricEQ d'AutoEq.
 * Dans l'overlay usbout (startup/ap_ovl.c ap_eq) : des ecouteurs USB-C gardent cette fenetre, et le reglage
 * doit marcher avec eux. L'editeur a dix bandes est dans ui/reglages.c.
 */
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "nav.h"
#include "langue.h"
#include "reglages.h"
#include "audio/audio.h"
#include "services/config.h"
#include "services/fs.h"
#include "services/log.h"

static void eq_file(int op);

void eq_page(int a, int i)
{
    (void)i;
    if (a < -1)
        eq_file(a);
}

/* ---- Headphone (EQ_FILE): GILB/EQ/<name>.txt ---------------------------------------------------------
 * AutoEq's ParametricEQ format (Echo Library writes it, the same file works in Equalizer APO):
 *     # Sennheiser HD 650 (oratory1990), AutoEq: github.com/jaakkopasanen/AutoEq
 *     Preamp: -6.1 dB
 *     Filter 1: ON PK Fc 22 Hz Gain 6.9 dB Q 0.55
 * '#' lines and Preamp (core B designs its own, coreb/eq_design.c) are skipped. ON PK (or PEQ) filters
 * only, at most EQ_BANDS (the rest logged and dropped); a shelf (LSC, HSC) is refused until core B has
 * them (Echo Library converts shelves into peaking filters). Clamped: gain -12..12 dB (Q3.29's range),
 * Fc 20..20000 Hz, Q 0.13..10 (1/2Q in Q30 fits 32 bits down to Q 0.125). Each filter as core B's
 * section takes it: centre in quarter Hz, 1/2Q, A = 10^(dB/40) and 1/A, Q30 (audio.h audio_eq_file). */

#define HP_DIR  "/Internal/GILB/EQ"
enum { EQ_HP_LIST = -2, EQ_HP_READ = -3, EQ_HP_PICK = -4 };   /* eq_page()'s a (startup/ap_ovl.c ap_eq) */

/* A = 10^(dB/40), Q30: whole dB -12..12 (coreb/eq_design.c k_A), times tenths 0..9 */
static const uint32_t k_db[25] = {
    538145694, 570032831, 603809400, 639587356, 677485290, 717628817, 760150998, 805192776, 852903448,
    903441154, 956973408, 1013677647, 1073741824, 1137365027, 1204758142, 1276144550, 1351760868,
    1431857735, 1516700640, 1606570803, 1701766107, 1802602089, 1909412977, 2022552809, 2142396597,
};
static const uint32_t k_tenth[10] = {
    1073741824, 1079940603, 1086175168, 1092445726, 1098752484, 1105095651, 1111475438, 1117892056,
    1124345717, 1130836636,
};

#define NOT_NUM  (-0x7FFFFFFFL)

/* "-6.15" -> -615: the value x 100, rounded (three decimals read); NOT_NUM when it isn't a number */
static long num100(const char *p)
{
    long v = 0;
    int neg = *p == '-', frac = -1, any = 0;

    if (*p == '-' || *p == '+')
        p++;
    for (; (*p >= '0' && *p <= '9') || (*p == '.' && frac < 0); p++) {
        if (*p == '.') {
            frac = 0;
            continue;
        }
        any = 1;
        if (frac >= 3 || v > 100000000L)
            continue;
        v = v * 10 + (*p - '0');
        if (frac >= 0)
            frac++;
    }
    if (!any)
        return NOT_NUM;
    for (frac = frac < 0 ? 0 : frac; frac < 3; frac++)
        v *= 10;
    v = (v + 5) / 10;
    return neg ? -v : v;
}

static long clamp(long v, long lo, long hi, int *c)
{
    if (v < lo || v > hi)
        (*c)++;
    return v < lo ? lo : v > hi ? hi : v;
}

/* (n: the sections read so far; the shared block's n stays 0 until the whole file is in, since core B
 * may design from it at any EQ change, and a half-read file must not pass as the new one) */
static struct { eq_file_t *f; unsigned n; int shelf, drop, clamped; } H;

/* One line of the file: an ON PK filter into H.f (or counted as a shelf, or dropped) */
static void hp_line(char *s)
{
    char *t[14];
    int n = 0;
    long fc = NOT_NUM, g = NOT_NUM, q = NOT_NUM;

    while (n < 14) {
        while (*s == ' ' || *s == '\t')
            *s++ = 0;
        if (!*s)
            break;
        t[n++] = s;
        while (*s && *s != ' ' && *s != '\t')
            s++;
    }
    if (n < 4 || strcasecmp(t[0], "Filter") || strcasecmp(t[2], "ON"))
        return;                                   /* (a comment, Preamp, an OFF filter) */
    if (strcasecmp(t[3], "PK") && strcasecmp(t[3], "PEQ")) {
        H.shelf++;
        return;
    }
    for (int i = 4; i + 1 < n; i++) {
        long v = num100(t[i + 1]);

        if (!strcasecmp(t[i], "Fc"))
            fc = v;
        else if (!strcasecmp(t[i], "Gain"))
            g = v;
        else if (!strcasecmp(t[i], "Q"))
            q = v;
    }
    if (fc == NOT_NUM || g == NOT_NUM || q == NOT_NUM)
        return;
    if (H.n >= EQ_BANDS) {
        H.drop++;
        return;
    }
    {
        eq_sec_t *o = &H.f->s[H.n++];
        long g10 = clamp((g + (g < 0 ? -5 : 5)) / 10, -120, 120, &H.clamped);   /* tenths of a dB */
        long i = g10 >= 0 ? g10 / 10 : -((-g10 + 9) / 10), k = g10 - 10 * i;

        fc = clamp(fc, 2000, 2000000, &H.clamped);
        q = clamp(q, 13, 1000, &H.clamped);
        o->hz4 = (uint32_t)((fc * 4 + 50) / 100);
        o->kq = (uint32_t)((((uint64_t)100 << 29) + (uint64_t)q / 2) / (uint64_t)q);
        o->A = (uint32_t)(((uint64_t)k_db[i + 12] * k_tenth[k] + (1u << 29)) >> 30);
        o->iA = (uint32_t)((((uint64_t)1 << 60) + o->A / 2) / o->A);
    }
}

/* the file's name (no .txt) into names[], sorted; at most S_MAX */
static struct { char (*names)[24]; int n, max; } L;

static int hp_found(void *u, const char *name, const fs_ref_t *ref)
{
    size_t len = strlen(name);
    int at;

    (void)u, (void)ref;
    if (fs_scan_stat()->is_dir || len < 5 || len - 4 >= 24 || name[0] == '.' || L.n >= L.max ||
        (strcasecmp(name + len - 4, ".txt")))
        return 0;
    for (at = L.n; at > 0 && strcasecmp(L.names[at - 1], name) > 0; at--)
        memcpy(L.names[at], L.names[at - 1], 24);
    memcpy(L.names[at], name, len - 4);
    L.names[at][len - 4] = 0;
    L.n++;
    return 0;
}

/* EQ_HP_LIST: GILB/EQ/'s files into the picker's list (ui/reglages.c g_hp_noms, g_hp_n), the
 * cursor on g_cfg.eq_file (g_hp_ici). EQ_HP_READ: g_cfg.eq_file read into the shared block and core
 * B told (audio_eq): no such file is flat. EQ_HP_PICK: the list's pick read, and said in a toast. */

static void eq_file(int op)
{
    char path[48], ln[100], ch[64];
    fs_file_t *h;
    long got, all = 0;
    int k = 0;

    if (op == EQ_HP_LIST) {
        L.names = g_hp_noms, L.n = 0, L.max = HP_MAX;
        g_hp_ici = 0;
        (void)fs_scan(HP_DIR, hp_found, 0);
        for (int i = 0; i < L.n; i++)
            if (!strcasecmp(g_hp_noms[i], g_cfg.eq_file))
                g_hp_ici = (uint8_t)i;
        g_hp_n = (uint8_t)L.n;
        return;
    }
    if (op == EQ_HP_PICK)
        memcpy(g_cfg.eq_file, g_hp_noms[g_hp_ici % (HP_MAX)], sizeof g_hp_noms[0]);
    H.f = audio_eq_file();
    H.f->n = H.n = 0;
    H.shelf = H.drop = H.clamped = 0;
    snprintf(path, sizeof path, HP_DIR "/%s.txt", g_cfg.eq_file);
    h = g_cfg.eq_file[0] ? fs_open_read(path) : 0;
    if (h) {
        while (all < 4096 && (got = fs_read(h, ch, sizeof ch)) > 0)   /* (1 KB files: 4 KB read at most) */
            for (long i = 0; i < got; i++, all++)
                if (ch[i] == '\n' || ch[i] == '\r') {
                    ln[k] = 0;
                    if (k)
                        hp_line(ln);
                    k = 0;
                } else if (k < (int)sizeof ln - 1) {
                    ln[k++] = ch[i];
                }
        ln[k] = 0;
        if (k)
            hp_line(ln);
        fs_close(h);
    }
    H.f->n = H.n;                                  /* the whole file, then a new seq: core B's change */
    H.f->seq++;
    log_printf("eq: Headphone '%s': %s%u filters, %d shelves refused, %d dropped (over %d), %d values clamped",
               g_cfg.eq_file, h ? "" : "no such file, ", (unsigned)H.f->n, H.shelf, H.drop, EQ_BANDS, H.clamped);
    audio_eq();
    if (op != EQ_HP_PICK)
        return;
    if (H.shelf)
        nav_toast(0, TOAST_WARN, L("%s : %d filtres en plateau ignorés", "%s: %d shelf filters left out"), g_cfg.eq_file, H.shelf);
    else
        nav_toast(0, TOAST_TEXT, L("%s : %u filtres", "%s: %u filters"), g_cfg.eq_file, (unsigned)H.f->n);
}
