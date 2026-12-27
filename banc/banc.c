/*
 * banc.c -- une puce emulee (Cortex-M3, Unicorn) qui execute console.elf, avec un materiel d'opinion :
 * elle signale tout ce qui planterait, ou ralentirait, le vrai appareil.
 *
 *   build/banc/banc [--sd carte.img] [--script FICHIER] [--duree S] interne.img
 *
 * Scripts : ceux du simulateur (wait, press, hold, down, up, shot, sdin, sdout, usbdisk, jackout, jackin, quit),
 * joues dans le temps de la puce, et  mesure NOM : images par seconde et part du processeur depuis la derniere.
 *
 * Surveille :  - tout acces hors de sa memoire, toute ecriture dans du code (arret, avec la pile d'appels) ;
 *              - un overlay charge par-dessus du code encore en train de tourner (une adresse de retour dedans) ;
 *              - un mot de la memoire qui vise encore l'overlay remplace, s'il est lu ensuite ;
 *              - la profondeur de la pile (16 Kio) ; le temps de chaque image.
 *
 * Le temps : chaque bloc de code coute ses cycles de Cortex-M3 (sans attente memoire), a 96 MHz ; une lecture de
 * la carte, 0,9 ms et 45 us par secteur ; un ecran entier, 13,5 ms de DMA, pendant que le dessin continue.
 */
#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <unicorn/unicorn.h>
#include "appel.h"

/* (macOS n'a pas elf.h) */
typedef struct { uint8_t e_ident[16]; uint16_t e_type, e_machine; uint32_t e_version, e_entry, e_phoff, e_shoff, e_flags; uint16_t e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx; } Elf32_Ehdr;
typedef struct { uint32_t sh_name, sh_type, sh_flags, sh_addr, sh_offset, sh_size, sh_link, sh_info, sh_addralign, sh_entsize; } Elf32_Shdr;
typedef struct { uint32_t st_name, st_value, st_size; uint8_t st_info, st_other; uint16_t st_shndx; } Elf32_Sym;
enum { SHT_PROGBITS = 1, SHT_SYMTAB = 2, SHF_ALLOC = 2, STT_OBJECT = 1, STT_FUNC = 2 };
#define ELF32_ST_TYPE(i) ((i) & 15)

#define RAM 0x03000000u
#define RAM_N 0x90000u
#define PILE_HAUT 0x03004000u
#define RAM_B 0x01020000u         /* celle du second coeur, prete a l'image et aux pochettes (audio.c : audio_place) */
#define RAM_B_N 0x40000u
static uint8_t ram_b[RAM_B_N] __attribute__((aligned(65536)));
#define FIN_TIC 0x70000000u
#define MHZ 96u
#define L 320
#define H 170
static uint8_t *ram;
static uc_engine *uc;
static uint64_t cycles, prochain_tic;
static int veut_tic, dans_tic, fini, fautes, arrets;
static char dossier[600];
static int trace;                      /* --trace N : les N premiers appels */

/* ---- l'ELF : ses segments, ses noms ---- */

typedef struct { uint32_t a, n; const char *nom; uint16_t sec; } nom_t;
static nom_t *noms; static int n_noms;
static char **secs; static int n_secs;
static const char *charge[4] = { "", "", "", "" };   /* la section de l'overlay dans chaque fenetre */
static const struct { uint32_t a, b; const char *nom; } fen[4] = {
    { 0x03040000, 0x03043000, "modes" }, { 0x03045000, 0x0304C400, "bibliotheque" },
    { 0x03043000, 0x03045000, "fichiers" }, { 0x0304C400, 0x0304F000, "phases" } };

static int fenetre(uint32_t a) { for (int i = 0; i < 4; i++) if (a >= fen[i].a && a < fen[i].b) return i; return -1; }

static const char *nom(uint32_t a, const char *sec)       /* sec : l'overlay voulu, NULL : celui qui est charge */
{
    static char t[8][160]; static int k;
    char *o = t[k++ & 7];
    int w = fenetre(a & ~1u), best = -1;

    a &= ~1u;
    if (w >= 0 && !sec) sec = charge[w];
    for (int i = 0; i < n_noms; i++) {
        const char *s = secs[noms[i].sec];
        if (noms[i].a > a || a >= noms[i].a + (noms[i].n ? noms[i].n : 1)) continue;
        if (w >= 0 ? strcmp(s, sec) : !strncmp(s, ".ovl_", 5)) continue;
        if (best < 0 || noms[i].a > noms[best].a) best = i;
    }
    if (best >= 0) snprintf(o, 160, "%s+0x%x%s%s", noms[best].nom, a - noms[best].a, w >= 0 ? " dans " : "", w >= 0 ? sec : "");
    else snprintf(o, 160, "0x%08x%s%s", a, w >= 0 ? " dans " : "", w >= 0 ? sec : "");
    return o;
}
static uint32_t adresse(const char *n) { for (int i = 0; i < n_noms; i++) if (!strcmp(noms[i].nom, n)) return noms[i].a; return 0; }

static uint32_t lit_elf(const char *f)
{
    FILE *h = fopen(f, "rb"); struct stat st; uint8_t *b;
    if (!h || fstat(fileno(h), &st)) { perror(f); exit(2); }
    b = malloc((size_t)st.st_size); if (fread(b, 1, (size_t)st.st_size, h) != (size_t)st.st_size) exit(2); fclose(h);
    Elf32_Ehdr *e = (Elf32_Ehdr *)b; Elf32_Shdr *s = (Elf32_Shdr *)(b + e->e_shoff);
    const char *ns = (char *)b + s[e->e_shstrndx].sh_offset;
    n_secs = e->e_shnum; secs = calloc((size_t)n_secs, sizeof *secs);
    for (int i = 0; i < n_secs; i++) {
        secs[i] = (char *)ns + s[i].sh_name;
        if (s[i].sh_type == SHT_PROGBITS && (s[i].sh_flags & SHF_ALLOC) && strncmp(secs[i], ".ovl_", 5))
            memcpy(ram + s[i].sh_addr - RAM, b + s[i].sh_offset, s[i].sh_size);
        if (s[i].sh_type == SHT_SYMTAB) {
            Elf32_Sym *y = (Elf32_Sym *)(b + s[i].sh_offset); int n = (int)(s[i].sh_size / sizeof *y);
            noms = calloc((size_t)n, sizeof *noms);
            for (int k = 0; k < n; k++) {
                int t = ELF32_ST_TYPE(y[k].st_info);
                if ((t == STT_FUNC || t == STT_OBJECT) && y[k].st_shndx < n_secs)
                    noms[n_noms++] = (nom_t){ y[k].st_value & ~1u, y[k].st_size, (char *)b + s[s[i].sh_link].sh_offset + y[k].st_name, y[k].st_shndx };
            }
        }
    }
    return e->e_entry;
}

/* ---- les registres, la pile d'appels ---- */

static uint32_t reg(int r) { uint32_t v = 0; uc_reg_read(uc, r, &v); return v; }
static uint32_t mot(uint32_t a) { uint32_t v; memcpy(&v, ram + a - RAM, 4); return v; }
/* Une adresse de retour : impaire, dans du code, juste apres un BL ou un BLX. */
static int retour(uint32_t v)
{
    uint32_t a = v & ~1u; uint16_t h1, h2;
    if (!(v & 1) || a < 0x03040004 || a >= 0x03077900) return 0;
    memcpy(&h1, ram + a - 4 - RAM, 2); memcpy(&h2, ram + a - 2 - RAM, 2);
    return ((h1 & 0xF800) == 0xF000 && (h2 & 0xD000) == 0xD000) || (h2 & 0xFF87) == 0x4780;
}
static void pile_d_appels(uint32_t sp)
{
    int n = 0;
    for (uint32_t a = sp & ~3u; a >= RAM && a < PILE_HAUT && n < 24; a += 4)
        if (retour(mot(a))) fprintf(stderr, "        %s\n", nom(mot(a), NULL)), n++;
}
static void faute(const char *quoi, uint32_t a)
{
    fautes++;
    fprintf(stderr, "[banc] %.3f s  FAUTE : %s 0x%08x (%s)\n    pc %s\n    lr %s\n", (double)cycles / MHZ / 1e6, quoi, a, nom(a, NULL),
            nom(reg(UC_ARM_REG_PC), NULL), nom(reg(UC_ARM_REG_LR), NULL));
    pile_d_appels(reg(UC_ARM_REG_SP));
    fprintf(stderr, "    r0-r12 :"); for (int i = 0; i < 13; i++) fprintf(stderr, " %x", reg(i < 8 ? UC_ARM_REG_R0 + i : i == 8 ? UC_ARM_REG_R8 : i == 9 ? UC_ARM_REG_R9 : i == 10 ? UC_ARM_REG_R10 : i == 11 ? UC_ARM_REG_R11 : UC_ARM_REG_R12));
    fprintf(stderr, "\n    pile a %x :", reg(UC_ARM_REG_SP));
    for (uint32_t a = (reg(UC_ARM_REG_SP) & ~3u) - 32; a < reg(UC_ARM_REG_SP) + 32 && a < PILE_HAUT && a >= RAM; a += 4) fprintf(stderr, " %x", mot(a));
    fprintf(stderr, "\n");
}

/* ---- les cycles ---- */

static uint64_t s_profil[4096]; static int profile;   /* --profil : les cycles par fonction, entre deux mesures */
static uint16_t *qui;                  /* la fonction de chaque adresse */
static uint32_t bloc_arret, fin_image; static uint64_t images, max_image, avant_image; static uint8_t *couts;                 /* par adresse de debut de bloc / 2 : 0 inconnu, sinon les cycles (ecretes) */
static int bits(unsigned v) { return __builtin_popcount(v); }
static unsigned cout(uint32_t a, uint32_t n)
{
    unsigned c = 0;
    for (uint32_t p = a, fin = a + n; p < fin;) {
        uint16_t h, g = 0; memcpy(&h, ram + p - RAM, 2);
        if ((h >> 11) >= 0x1D) {
            memcpy(&g, ram + p + 2 - RAM, 2); p += 4;
            if ((h & 0xFE40) == 0xE800) c += 1 + (unsigned)bits(g);                    /* LDM/STM */
            else if ((h & 0xFE40) == 0xE840) c += 3;                                  /* LDRD/STRD, TBB */
            else if ((h & 0xFE00) == 0xF800) c += 2;                                  /* LDR/STR */
            else if ((h & 0xFF80) == 0xFB80) c += (h & 0xF0) == 0x90 || (h & 0xF0) == 0xB0 ? 7 : 5;   /* divisions, longs */
            else if ((h & 0xFF80) == 0xFB00) c += 2;                                  /* MUL, MLA */
            else if ((h & 0xF800) == 0xF000 && (g & 0x8000)) c += (g & 0x5000) == 0 ? 2 : 3;   /* B.W, BL */
            else c += 1;
        } else {
            p += 2;
            if ((h & 0xF600) == 0xB400) c += 1 + (unsigned)bits(h & 0x1FF) + ((h & 0x900) == 0x900 ? 2 : 0);   /* PUSH, POP */
            else if ((h & 0xF000) == 0xC000) c += 1 + (unsigned)bits(h & 0xFF);
            else if ((h & 0xF000) >= 0x5000 && (h & 0xF000) <= 0x9000) c += 2;
            else if ((h & 0xF800) == 0x4800) c += 2;
            else if ((h & 0xFF00) == 0x4700) c += 3;
            else if ((h & 0xF000) == 0xD000) c += 2;
            else if ((h & 0xF800) == 0xE000) c += 2;
            else c += 1;
        }
    }
    return c;
}
static int fonction(uint32_t a)
{
    int w = fenetre(a), best = 0;
    for (int i = 0; i < n_noms && i < 4095; i++) {
        if (noms[i].a > a || a >= noms[i].a + noms[i].n) continue;
        if (w >= 0 ? strcmp(secs[noms[i].sec], charge[w]) : !strncmp(secs[noms[i].sec], ".ovl_", 5)) continue;
        best = i;
    }
    return best;
}
static void montre_profil(double images_)
{
    uint64_t total = 0; for (int i = 0; i < 4096; i++) total += s_profil[i];
    for (int k = 0; k < 9 && total; k++) {
        int m = 0; for (int i = 1; i < 4096; i++) if (s_profil[i] > s_profil[m]) m = i;
        if (s_profil[m] * 50 < total) break;
        fprintf(stderr, "      %4.1f ms/image  %3.0f %%  %s\n", (double)s_profil[m] / MHZ / 1000 / images_, 100.0 * (double)s_profil[m] / (double)total, noms[m].nom);
        s_profil[m] = 0;
    }
    memset(s_profil, 0, sizeof s_profil);
}
static void balayages(void);
static void bloc(uc_engine *u, uint64_t a64, uint32_t n, void *x)
{
    uint32_t a = (uint32_t)a64;
    if (a - RAM < RAM_N) {
        uint8_t *k = &couts[(a - RAM) / 2];
        if (!*k) { unsigned c = cout(a, n); *k = (uint8_t)(c > 250 ? 250 : c < 1 ? 1 : c); }
        cycles += *k;
        if (a == fin_image) { balayages(); uint64_t d = cycles - avant_image; avant_image = cycles; images++; if (d > max_image && d < 96000000u) max_image = d; }   /* display.c : frame_done */
        if (profile) { uint16_t *f = &qui[(a - RAM) / 2]; if (!*f) *f = (uint16_t)(fonction(a) + 1); s_profil[*f - 1] += *k; }
    }
    if (cycles >= prochain_tic && !dans_tic && !veut_tic) { veut_tic = 1; bloc_arret = a; uc_emu_stop(u); }
}

/* ---- les overlays ---- */

/* Un mot de .data ou .bss qui vise l'overlay qu'on remplace est detourne vers une zone vide (PIEGE) : s'il est lu, on le sait,
 * et la lecture se poursuit dans une copie de l'ancien overlay. Le meme overlay revient : le mot retrouve sa valeur.
 * (Les points d'arret memoire d'Unicorn abimaient l'execution : rien de tel ici.) */
#define PERIMES 64
#define PIEGE 0x71000000u
static struct { uint32_t a, v, faux; const char *ovl; int w; uint8_t *copie; } perime[PERIMES]; static int n_perimes;
static char *deja[4096]; static int n_deja;
static int une_fois(const char *s) { for (int i = 0; i < n_deja; i++) if (!strcmp(deja[i], s)) return 0; if (n_deja < 4096) deja[n_deja++] = strdup(s); return 1; }
static uint32_t bss_fin;

static int piege(uint32_t a)                               /* une lecture dans la zone vide : 1 si c'est une des notres */
{
    int i = (int)((a - PIEGE) >> 16);
    if (a < PIEGE || i >= n_perimes || !perime[i].a) return 0;
    int w = perime[i].w; uint32_t vrai = a - PIEGE - ((uint32_t)i << 16) + fen[w].a - 0x1000;
    char m[600]; snprintf(m, sizeof m, "POINTEUR PERIME lu : %s vise %s, lu par %s", nom(perime[i].a, NULL), nom(vrai, perime[i].ovl), nom(reg(UC_ARM_REG_PC), NULL));
    fautes++;
    if (une_fois(m)) { fprintf(stderr, "[banc] %.3f s  FAUTE : %s\n", (double)cycles / MHZ / 1e6, m); pile_d_appels(reg(UC_ARM_REG_SP)); }
    uint32_t base = PIEGE + ((uint32_t)i << 16);
    if (uc_mem_map(uc, base, 0x10000, UC_PROT_READ | UC_PROT_EXEC) == UC_ERR_OK) uc_mem_write(uc, base + 0x1000, perime[i].copie, fen[w].b - fen[w].a);
    return 1;
}
static uint32_t debut(uint32_t a)                          /* le debut de la fonction qui contient a */
{
    int w = fenetre(a & ~1u); a &= ~1u;
    for (int i = 0; i < n_noms; i++)
        if (noms[i].a <= a && a < noms[i].a + noms[i].n && (w >= 0 ? !strcmp(secs[noms[i].sec], charge[w]) : strncmp(secs[noms[i].sec], ".ovl_", 5))) return noms[i].a;
    return 0;
}
static uint32_t cible(uint32_t v)                          /* ou menait l'appel d'ou l'on revient a v ; 0 : par un registre */
{
    uint32_t a = (v & ~1u) - 4; uint16_t h, g; memcpy(&h, ram + a - RAM, 2); memcpy(&g, ram + a + 2 - RAM, 2);
    if ((h & 0xF800) != 0xF000 || (g & 0xD000) != 0xD000) return 0;
    uint32_t S = h >> 10 & 1, i1 = !((g >> 13 & 1) ^ S), i2 = !((g >> 11 & 1) ^ S);
    int32_t o = (int32_t)((S ? 0xFF000000u : 0) | i1 << 23 | i2 << 22 | (uint32_t)(h & 0x3FF) << 12 | (uint32_t)(g & 0x7FF) << 1);
    uint32_t t = a + 4 + (uint32_t)o; memcpy(&h, ram + t - RAM, 2); memcpy(&g, ram + t + 2 - RAM, 2);
    if ((h & 0xF800) == 0xF000 && (g & 0xD000) == 0x9000) return 0;           /* (un saut : la suite est ailleurs) */
    return t;
}
static uint32_t cadre(uint32_t f)                          /* ce que f empile au moins, d'apres ses premieres instructions ; 0 : lr n'y est pas */
{
    uint32_t n = 0; int lr = 0; uint16_t h, g;
    for (uint32_t a = f, fin = f + 40; f && a < fin;) {
        memcpy(&h, ram + a - RAM, 2); memcpy(&g, ram + a + 2 - RAM, 2);
        if ((h & 0xFE00) == 0xB400) { n += 4u * (unsigned)bits(h & 0x1FF); lr |= h >> 8 & 1; a += 2; }                      /* push */
        else if (h == 0xE92D) { n += 4u * (unsigned)bits(g); lr |= g >> 14 & 1; a += 4; }                                   /* push.w */
        else if (h == 0xF84D && (g & 0x0FFF) == 0x0D04) { n += 4; lr |= (g >> 12) == 14; a += 4; }                          /* str rX, [sp, #-4]! */
        else if ((h & 0xFF80) == 0xB080) { n += 4u * (h & 0x7F); a += 2; }                                                  /* sub sp, #n */
        else if ((h & 0xF000) == 0xD000 || (h & 0xF800) == 0xE000 || (h & 0xF500) == 0xB100 || (h & 0xFF00) == 0x4700 || (h & 0xFF00) == 0xBD00
                 || ((h & 0xF800) == 0xF000 && (g & 0x8000)) || (h & 0xFFF0) == 0xE8D0) break;                              /* un saut, un appel, un retour */
        else a += (h >> 11) >= 0x1D ? 4 : 2;
    }
    return lr ? n : 0;
}
static void echange(int w, const char *nouveau)            /* avant la copie du nouveau */
{
    if (!*charge[w]) return;
    uint32_t dans = debut(reg(UC_ARM_REG_PC)), des = 0;     /* des : l'adresse de retour de dans ne peut pas etre plus bas */
    for (uint32_t a = reg(UC_ARM_REG_SP) & ~3u; a < PILE_HAUT; a += 4) {
        if (a < des || !retour(mot(a))) continue;                              /* (plus bas : un reste dans le brouillon de dans) */
        uint32_t vers = cible(mot(a)); int suite = !vers || vers == dans;     /* (sinon : un vieux reste de la pile, ou un appel de fin) */
        if (suite) { uint32_t n; dans = debut(mot(a)); n = cadre(dans); des = n ? a + n : 0; }
        if (fenetre(mot(a) & ~1u) == w && suite) {
            char m[400]; snprintf(m, sizeof m, "%s charge sous du code qui tourne : %s", nouveau, nom(mot(a), NULL));
            if (une_fois(m)) { fautes++; fprintf(stderr, "[banc] %.3f s  FAUTE : %s\n", (double)cycles / MHZ / 1e6, m); pile_d_appels(reg(UC_ARM_REG_SP)); }
        }
    }
    uint8_t *copie = NULL;
    for (uint32_t a = 0x03004000; a < bss_fin; a += 4) {
        uint32_t v = mot(a); int i = -1;
        if (fenetre(v & ~1u) != w || v < fen[w].a + 32) continue;       /* (l'en-tete d'une fenetre se relit exprès) */
        for (int k = 0; k < n_noms; k++) if (noms[k].a <= a && a < noms[k].a + noms[k].n && noms[k].n >= 1024 && a >= 0x03004000 && strncmp(secs[noms[k].sec], ".ovl_", 5)) i = -2;
        if (i == -2) continue;                                          /* (un tampon d'images ou de fichier : des nombres quelconques) */
        for (int k = 0; k < n_perimes; k++) if (!perime[k].a || (perime[k].a == a)) { i = k; break; }
        if (i < 0) { if (n_perimes >= PERIMES) continue; i = n_perimes++; }
        if (!copie) { copie = malloc(fen[w].b - fen[w].a); memcpy(copie, ram + fen[w].a - RAM, fen[w].b - fen[w].a); }
        uc_mem_unmap(uc, PIEGE + ((uint32_t)i << 16), 0x10000);
        perime[i].a = a; perime[i].v = v; perime[i].w = w; perime[i].ovl = charge[w]; perime[i].copie = copie;
        perime[i].faux = PIEGE + ((uint32_t)i << 16) + 0x1000 + (v - fen[w].a);
        memcpy(ram + a - RAM, &perime[i].faux, 4);
    }
}
static void revient(int w)                                  /* le nouvel overlay est en place */
{
    for (int i = 0; i < n_perimes; i++) {
        if (!perime[i].a) continue;
        if (mot(perime[i].a) != perime[i].faux) perime[i].a = 0;      /* ecrase depuis : plus rien a surveiller */
        else if (perime[i].w == w && !strcmp(perime[i].ovl, charge[w])) { memcpy(ram + perime[i].a - RAM, &perime[i].v, 4); perime[i].a = 0; }
    }
}
/* Le fond d'ecran commence a 0x0308E900 : une ecriture dans la meme page, plus bas, abime les lettres. */
static void sur_les_lettres(uc_engine *u, uc_mem_type t, uint64_t a, int n, int64_t v, void *d)
{
    (void)u; (void)t; (void)n; (void)v; (void)d;
    faute("ecriture sur les lettres", (uint32_t)a);
}
#ifdef MONDE
static uc_hook garde_lettres;
#endif
static int module(const char *n, uint32_t dst, uint32_t max)
{
    char f[700]; FILE *h; long k; int w = fenetre(dst);
    if (!strcmp(n, "fonts")) snprintf(f, sizeof f, "%s/../../firmware/ui/donnees.bin", dossier); else if (!strncmp(n, "m_", 2)) snprintf(f, sizeof f, "%s/../langues/%s.bin", dossier, n); else snprintf(f, sizeof f, "%s/%s.bin", dossier, n);
    if (!(h = fopen(f, "rb"))) return -2;
    fseek(h, 0, SEEK_END); k = ftell(h); rewind(h);
    if ((uint32_t)k > max || dst < RAM || dst + (uint32_t)k > RAM + RAM_N) { fclose(h); return -3; }
    if (w >= 0) echange(w, n);
    if (fread(ram + dst - RAM, 1, (size_t)k, h) != (size_t)k) k = -1;
    fclose(h);
    if (w >= 0) {
        uint32_t id = mot(dst + 8);
        static const char *const s[] = { "", ".ovl_usbdac", ".ovl_usbout", ".ovl_dev", ".ovl_fsw", ".ovl_lib", ".ovl_libtag", ".ovl_lwalk", ".ovl_lbuild", ".ovl_npx", ".ovl_viz", ".ovl_jrn", ".ovl_reg", ".ovl_cal", ".ovl_bil" };
        charge[w] = id < sizeof s / sizeof s[0] ? s[id] : "?";
        memset(couts + (fen[w].a - RAM) / 2, 0, (fen[w].b - fen[w].a) / 2);
        memset(qui + (fen[w].a - RAM) / 2, 0, fen[w].b - fen[w].a);
        uc_ctl_remove_cache(uc, fen[w].a, fen[w].b);
        revient(w);
    }
#ifdef MONDE                                              /* apres les lettres : celles du monde, lues a la demande (ui/monde.c) */
    if (!strcmp(n, "fonts")) {
        static uc_hook hm; uint32_t libre = dst + (uint32_t)k, page = libre & ~4095u;
        uc_mem_protect(uc, page, 0x0308E000 - page, UC_PROT_READ | UC_PROT_WRITE | UC_PROT_EXEC);
        uc_hook_del(uc, garde_lettres); uc_hook_add(uc, &hm, UC_HOOK_MEM_WRITE, sur_les_lettres, NULL, page, libre - 1);
    }
#endif
    cycles += (uint64_t)(900 + 45 * (k / 512)) * MHZ;
    return (int)k;
}

/* ---- le materiel ---- */

static void lecteur(int);
static int disque[2] = { -1, -1 }, adc = 1023, marche = 1 /* le doigt qui l'allume : lache a 1 s */, lumiere, casque = 1; static char *usb;
static uint16_t ecran[H][L];
static uint64_t t_disque, m_disque, n_lect, m_lect, n_monde;
static uint64_t libre_dma, m_images, m_t, dodo_total, m_dodo;
static uint32_t secteurs(int d) { struct stat s; return disque[d] >= 0 && !fstat(disque[d], &s) ? (uint32_t)(s.st_size / 512) : 0; }
static void dort(uint64_t jusqu_a) { if (jusqu_a > cycles) { dodo_total += jusqu_a - cycles; cycles = jusqu_a; } }

/* La dalle relit son image colonne par colonne, de gauche a droite (ST7789 tournee), sans jamais s'arreter : une image
 * est dechiree quand elle montre a la fois des pixels d'avant et d'apres, parmi ceux qui ont change. */
#define BALAYAGE_US 16856u              /* un tour : 344 lignes ; la colonne x a la ligne 12 + x */
static int ligne_lue = 1;                /* --sans-ligne : la dalle ne repond pas */
static uint64_t ecrit_a[H][L], peint_de, peint_a; static uint8_t change[H][L]; static uint64_t dechirees, tours, m_dechirees, m_tours; static int prete = 19;
static void balayages(void)
{
    uint64_t T = (uint64_t)BALAYAGE_US * MHZ;
    if (!peint_a) return;
    for (uint64_t k = peint_de / T; k * T < peint_a; k++) {
        int neuf = 0, vieux = 0;
        for (int x = 0; x < L; x++) { uint64_t t = k * T + (uint64_t)(x + 12) * T / 344; for (int y = 0; y < H; y++) if (change[y][x]) { if (ecrit_a[y][x] <= t) neuf++; else vieux++; } }
        tours++; if (neuf > 400 && vieux > 400) dechirees++;
    }
    memset(change, 0, sizeof change); peint_a = peint_de = 0;
}

static uint8_t *hote(uint32_t b, uint32_t n) { return b >= RAM && b + n <= RAM + RAM_N ? ram + b - RAM : b >= RAM_B && b + n <= RAM_B + RAM_B_N ? ram_b + b - RAM_B : NULL; }
static uint64_t rien(uc_engine *u, uint64_t o, unsigned s, void *x) { return 0; }
static void appel(uc_engine *u, uint64_t o, unsigned sz, uint64_t v, void *x)
{
    uint32_t m[7], p = (uint32_t)v; uint64_t t;
    if (p < RAM || p + 28 > PILE_HAUT) { faute("appel du banc hors de la pile", p); uc_emu_stop(u); fini = 1; return; }
    memcpy(m, ram + p - RAM, 28); m[5] = 0;
    if (trace > 0) { trace--; fprintf(stderr, "%.4f appel %u (%x %x %x %x) depuis %s\n", (double)cycles / MHZ / 1e6, m[0], m[1], m[2], m[3], m[4], nom(reg(UC_ARM_REG_LR), NULL)); }
    switch (m[0]) {
    case H_US: t = cycles / MHZ; m[5] = (uint32_t)t; m[6] = (uint32_t)(t >> 32); break;
    case H_CYCLES: m[5] = (uint32_t)cycles; break;
    case H_TIC: if (prochain_tic > cycles) dort(prochain_tic); break;      /* (le tic part au bloc suivant : un arret ici rejouerait cette instruction) */
    case H_DODO: dort(cycles + (uint64_t)m[1] * MHZ); break;
    case H_TOUCHES: m[5] = (uint32_t)(m[1] ? marche : adc); break;
    case H_LIT: case H_ECRIT: {
        uint32_t d = m[1], lba = m[2], n = m[3], b = m[4]; ssize_t r;
        m[5] = (uint32_t)-1;
        if (lba >= 0x80000000u && m[0] == H_LIT) {                       /* le module "monde" de l'image (ui/monde.c) */
            static int f = -2; char nom[700];
            if (f == -2) { snprintf(nom, sizeof nom, "%s/../../firmware/ui/monde.bin", dossier); f = open(nom, O_RDONLY); }
            if (f >= 0 && b >= RAM && b + n * 512 <= RAM + RAM_N) m[5] = pread(f, ram + b - RAM, n * 512, (off_t)(lba - 0x80000000u) * 512) == (ssize_t)n * 512 ? 0 : (uint32_t)-1;
            cycles += (uint64_t)(100 + 130 * n) * MHZ; n_monde++;        /* (mesure sur l'appareil : 2,2 ms pour 15 secteurs, 7,1 pour 52) */
            break;
        }
        if (d > 1 || disque[d] < 0 || lba + n > secteurs((int)d)) break;
        if (!hote(b, n * 512)) { faute("disque : tampon hors memoire", b); break; }
        if (m[0] == H_LIT && (fenetre(b) >= 0 || (b >= 0x0304F000 && b < 0x03077900))) { faute("disque : lecture par-dessus du code", b); break; }
        r = m[0] == H_LIT ? pread(disque[d], hote(b, n * 512), n * 512, (off_t)lba * 512) : pwrite(disque[d], hote(b, n * 512), n * 512, (off_t)lba * 512);
        m[5] = r == (ssize_t)n * 512 ? 0 : (uint32_t)-1;
        t_disque += (uint64_t)((m[0] == H_LIT ? 900 : 2500) + 45 * n) * MHZ; n_lect++; if (profile && m[0] == H_LIT) lecteur((int)n);
        cycles += (uint64_t)((m[0] == H_LIT ? 900 : 2500) + 45 * n) * MHZ;   /* (le pilote attend, le processeur ne fait rien d'autre) */
        break; }
    case H_SECTEURS: m[5] = secteurs((int)(m[1] & 1)); break;
    case H_CARTE: m[5] = disque[1] >= 0; break;
    case H_PEINT: {
        int x0 = (int)(m[1] >> 16), y0 = (int)(m[1] & 0xFFFF) - 35, x1 = (int)(m[2] >> 16), y1 = (int)(m[2] & 0xFFFF) - 35, pas = (int)m[4];
        dort(libre_dma);                                                   /* (la bande d'avant finit de partir) */
        if (m[1] == 0xFFFFFFFFu) break;
        if (x0 < 0 || y0 < 0 || x1 >= L || y1 >= H || x1 < x0 || y1 < y0) { faute("dessin hors de l'ecran", m[1]); break; }
        { uint64_t n = (uint64_t)((x1 - x0 + 1) * (y1 - y0 + 1)), duree = n * 8400u * MHZ / (L * H), i = 0;   /* (8,4 ms par ecran : mesure sur l'appareil) */
          if (!peint_de) peint_de = cycles;
          for (int y = y0; y <= y1; y++) { const uint16_t *s = (const uint16_t *)(const void *)(hote(m[3], 2) + (uint32_t)((y - y0) * pas * 2));
              for (int x = x0; x <= x1; x++, i++, s++) { if (ecran[y][x] != *s) { ecran[y][x] = *s; change[y][x] = 1; } ecrit_a[y][x] = cycles + duree * i / n; } }
          libre_dma = peint_a = cycles + duree; }
        break; }
    case H_LUMIERE: lumiere = (int)m[1]; break;
    case H_MODULE: { char n[32] = ""; if (m[2] - RAM < RAM_N - 32) memcpy(n, ram + m[2] - RAM, 31); m[5] = (uint32_t)module(n, m[3], m[4]); break; }
    case H_FIN: fprintf(stderr, "[banc] %.3f s  l'appareil s'eteint%s\n", (double)cycles / MHZ / 1e6, m[1] ? " (mode secours USB)" : ""); fini = 1; uc_emu_stop(u); break;
    case H_CABLE: m[5] = usb != NULL; break;
    case H_DISQUE: if (usb) { fsync(disque[0]); int r = system(usb); fprintf(stderr, "[banc] disque USB : %s : %d\n", usb, r); usb = NULL; m[5] = 1; } else m[5] = (uint32_t)-1; break;
    case H_CASQUE: m[5] = (uint32_t)casque; break;
    case H_SON: for (uint32_t i = 0; i < m[2]; i++) {                      /* une grosse caisse, une basse, un charley */
            double s = (double)cycles / MHZ / 1e6 + i / 44100.0, b = fmod(s, 0.5), c = fmod(s, 0.25);
            int16_t e = (int16_t)(9000 * exp(-9 * b) * sin(2 * M_PI * 90 * b) + 5000 * sin(2 * M_PI * 440 * s) + 4000 * exp(-25 * c) * ((rand() & 1023) / 512.0 - 1));
            memcpy(ram + m[1] - RAM + 2 * i, &e, 2); } break;
    case H_FAUTE: faute("exception, cadre", m[1]); fini = 1; uc_emu_stop(u); break;
    case H_HEURE: { time_t n = getenv("HORLOGE") ? (time_t)atoll(getenv("HORLOGE")) + (time_t)(cycles / MHZ / 1000000) : time(NULL); struct tm *q = localtime(&n); uint8_t h[6] = { (uint8_t)(q->tm_year - 100), (uint8_t)(q->tm_mon + 1), (uint8_t)q->tm_mday, (uint8_t)q->tm_hour, (uint8_t)q->tm_min, (uint8_t)q->tm_sec }; memcpy(ram + m[1] - RAM, h, 6); break; }
    case H_PRETE: m[5] = (uint32_t)prete; break;
    case H_BALAIE: m[5] = ligne_lue ? (uint32_t)(cycles % ((uint64_t)BALAYAGE_US * MHZ) * 344 / MHZ / BALAYAGE_US) : (uint32_t)-1; cycles += 8 * MHZ; break;
    default: faute("appel inconnu", m[0]);
    }
    memcpy(ram + p - RAM + 20, &m[5], 8);
}
static bool mauvais(uc_engine *u, uc_mem_type t, uint64_t a, int n, int64_t v, void *x)
{
    if (piege((uint32_t)a)) return true;
    faute(t == UC_MEM_FETCH_UNMAPPED || t == UC_MEM_FETCH_PROT ? "execution en" : t == UC_MEM_WRITE_UNMAPPED ? "ecriture hors memoire en" :
          t == UC_MEM_WRITE_PROT ? "ecriture dans du code en" : "lecture hors memoire en", (uint32_t)a);
    return false;
}

static uint32_t garde; static double garde_t;     /* --garde ADRESSE SECONDE : qui ecrit ce mot, a partir de la */
static void gardien(uc_engine *u, uc_mem_type t, uint64_t a, int n, int64_t v, void *x)
{
    if ((double)cycles / MHZ / 1e6 >= garde_t)
        fprintf(stderr, "[garde] %.6f s %08x <- %llx (%d) par %s, sp %x, lr %s%s\n", (double)cycles / MHZ / 1e6, (uint32_t)a, (unsigned long long)v, n, nom(reg(UC_ARM_REG_PC), NULL), reg(UC_ARM_REG_SP), nom(reg(UC_ARM_REG_LR), NULL), dans_tic ? "  [tic]" : "");
}

/* --profil : qui lit la carte (la premiere fonction qui n'est ni un pilote ni le systeme de fichiers) */
static struct { char nom[80]; int n, secteurs; } lecteurs[64]; static int n_lecteurs;
static void lecteur(int secteurs_)
{
    char o[80] = "?"; int trouve = 0;
    for (uint32_t a = reg(UC_ARM_REG_SP) & ~3u; a < PILE_HAUT && trouve < 2; a += 4) {
        if (!retour(mot(a))) continue;
        const char *q = nom(mot(a), NULL);
        if (!strncmp(q, "sd_", 3) || !strncmp(q, "emmc", 4) || !strncmp(q, "fs", 2) || !strncmp(q, "blk", 3) || !strncmp(q, "sector", 6) || !strncmp(q, "fat", 3) || !strncmp(q, "0x", 2) || !strncmp(q, "rd_", 3) || !strncmp(q, "cur_", 4)) continue;
        if (!trouve) snprintf(o, sizeof o, "%.38s", q); else snprintf(o + strlen(o), sizeof o - strlen(o), " < %.38s", q);
        trouve++;
    }
    int i = 0; while (i < n_lecteurs && strcmp(lecteurs[i].nom, o)) i++;
    if (i == n_lecteurs) { if (i == 64) return; n_lecteurs++; strcpy(lecteurs[i].nom, o); lecteurs[i].n = lecteurs[i].secteurs = 0; }
    lecteurs[i].n++; lecteurs[i].secteurs += secteurs_;
}
static void montre_lecteurs(void)
{
    for (int k = 0; k < 7; k++) { int m = -1; for (int i = 0; i < n_lecteurs; i++) if (lecteurs[i].n && (m < 0 || lecteurs[i].n > lecteurs[m].n)) m = i;
        if (m < 0) break; fprintf(stderr, "      %4d lectures, %5d secteurs : %s\n", lecteurs[m].n, lecteurs[m].secteurs, lecteurs[m].nom); lecteurs[m].n = 0; }
    n_lecteurs = 0;
}

/* ---- le script ---- */

static FILE *script; static uint64_t attend; static char releve_[8]; static uint64_t lache;
static int touche(const char *n)
{
    static const struct { const char *n; int v; } k[] = { { "UP", 130 }, { "DOWN", 30 }, { "VOL+", 130 }, { "VOL-", 30 }, { "PLAY", 270 }, { "MENU", 360 }, { "BACK", 500 }, { "POWER", -1 } };
    for (unsigned i = 0; i < sizeof k / sizeof *k; i++) if (!strcmp(n, k[i].n)) return k[i].v;
    fprintf(stderr, "[banc] touche inconnue : %s\n", n); exit(2);
}
static void appuie(const char *n, int bas) { int v = touche(n); if (v < 0) marche = bas; else adc = bas ? v : 1023; }
static void photo(const char *f)
{
    FILE *h = fopen(f, "wb"); uint8_t t[54] = { 'B', 'M' }, l[L * 3]; uint32_t v = 54 + H * L * 3;
    if (!h) { perror(f); return; }
    memcpy(t + 2, &v, 4); t[10] = 54; t[14] = 40; v = L; memcpy(t + 18, &v, 4); v = H; memcpy(t + 22, &v, 4); t[26] = 1; t[28] = 24;
    fwrite(t, 1, 54, h);
    for (int y = H - 1; y >= 0; y--) { for (int i = 0; i < L; i++) { uint16_t c = lumiere ? ecran[y][i] : 0; l[3 * i] = (uint8_t)((c & 31) * 255 / 31); l[3 * i + 1] = (uint8_t)((c >> 5 & 63) * 255 / 63); l[3 * i + 2] = (uint8_t)((c >> 11) * 255 / 31); } fwrite(l, 1, sizeof l, h); }
    fclose(h);
}
static void joue(void)
{
    static char ligne[600]; char c[32], a[500]; int ms;
    static int allume;

    if (!allume && cycles > 1000000ull * MHZ) { allume = 1; marche = 0; }
    if (!script) return;
    if (*releve_) { if (cycles < lache) return; appuie(releve_, 0); *releve_ = 0; attend = cycles + 150000u * MHZ; }
    while (script && cycles >= attend && !*releve_) {
        if (!fgets(ligne, sizeof ligne, script)) { fini = 1; return; }
        ligne[strcspn(ligne, "#\r\n")] = 0; ms = 0; *a = 0;
        if (sscanf(ligne, "%31s %499s %d", c, a, &ms) < 1) continue;
        if (!strcmp(c, "wait")) attend = cycles + (uint64_t)atoi(a) * 1000u * MHZ;
        else if (!strcmp(c, "press") || !strcmp(c, "hold")) { appuie(a, 1); snprintf(releve_, sizeof releve_, "%s", a); lache = cycles + (uint64_t)(ms ? ms : 80) * 1000u * MHZ; }
        else if (!strcmp(c, "down")) appuie(a, 1);
        else if (!strcmp(c, "up")) appuie(a, 0);
        else if (!strcmp(c, "shot")) photo(a);
        else if (!strcmp(c, "sdout")) { if (disque[1] >= 0) close(disque[1]); disque[1] = -1; }
        else if (!strcmp(c, "sdin")) { if (disque[1] < 0) disque[1] = open(a, O_RDWR); }
        else if (!strcmp(c, "usbdisk")) usb = strdup(strstr(ligne, "usbdisk") + 8);
        else if (!strcmp(c, "cableout")) usb = NULL;
        else if (!strcmp(c, "seul")) ram[adresse("g_seul") - RAM] = (uint8_t)atoi(a);
        else if (!strcmp(c, "jackout")) casque = 0;
        else if (!strcmp(c, "jackin")) casque = 1;
        else if (!strcmp(c, "mesure")) {
            double t = (double)(cycles - m_t) / MHZ / 1e6;
            if (m_t) fprintf(stderr, "[mesure] %-22s %5.1f images/s, processeur %3.0f %%, image la plus longue %3.0f ms, carte %4.1f ms et %.1f lectures/image, %.1f affichages dechires/s\n", a, (double)(images - m_images) / t, 100.0 * (1.0 - (double)(dodo_total - m_dodo) / MHZ / 1e6 / t), (double)max_image / MHZ / 1000, (double)(t_disque - m_disque) / MHZ / 1000 / (images > m_images ? (double)(images - m_images) : 1), (double)(n_lect - m_lect) / (images > m_images ? (double)(images - m_images) : 1), (double)(dechirees - m_dechirees) / t);
            if (profile && m_t) montre_lecteurs(), montre_profil(images > m_images ? (double)(images - m_images) : 1);
            m_disque = t_disque; m_lect = n_lect; m_t = cycles; m_images = images; m_dodo = dodo_total; m_dechirees = dechirees; m_tours = tours; max_image = 0; }
        else if (!strcmp(c, "ou")) { fprintf(stderr, "[banc] %.3f s, ici : %s\n", (double)cycles / MHZ / 1e6, nom(reg(UC_ARM_REG_PC), NULL)); pile_d_appels(reg(UC_ARM_REG_SP)); }
        else if (!strcmp(c, "quit")) { fini = 1; return; }
        else fprintf(stderr, "[banc] ? %s\n", ligne);
    }
}

int main(int argc, char **argv)
{
    const char *interne = NULL, *sd = NULL; double duree = 0; uint32_t pc, tic; uc_err e; uc_hook h1, h2; uc_context *avant; uint32_t retour_pc = 0;
    snprintf(dossier, sizeof dossier, "%s", argv[0]); char *q = strrchr(dossier, '/'); if (q) *q = 0; else strcpy(dossier, ".");
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--sd") && i + 1 < argc) sd = argv[++i];
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) { if (!(script = fopen(argv[++i], "r"))) { perror(argv[i]); return 2; } }
        else if (!strcmp(argv[i], "--duree") && i + 1 < argc) duree = atof(argv[++i]);
        else if (!strcmp(argv[i], "--trace") && i + 1 < argc) trace = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--profil")) profile = 1;
        else if (!strcmp(argv[i], "--garde") && i + 2 < argc) { garde = (uint32_t)strtoul(argv[++i], NULL, 0); garde_t = atof(argv[++i]); }
        else if (!strcmp(argv[i], "--phase") && i + 1 < argc) cycles = strtoull(argv[++i], NULL, 10);   /* decale les tics */
        else if (!strcmp(argv[i], "--prete") && i + 1 < argc) prete = atoi(argv[++i]);   /* les morceaux pretes pendant la musique ; -1 : rien, meme a l'arret */
        else if (!strcmp(argv[i], "--sans-ligne")) ligne_lue = 0;
        else if (!strcmp(argv[i], "--headless")) { }
        else interne = argv[i];
    }
    if (!interne || (disque[0] = open(interne, O_RDWR)) < 0) { perror(interne ? interne : "interne.img"); return 2; }
    if (sd && (disque[1] = open(sd, O_RDWR)) < 0) { perror(sd); return 2; }
    if (posix_memalign((void **)&ram, 65536, RAM_N)) return 2;
    for (uint32_t i = 0; i < RAM_N; i++) ram[i] = (uint8_t)(i * 167u + (i >> 9) * 91u + 0x5A);   /* a l'allumage, la memoire contient n'importe quoi */
    couts = calloc(RAM_N / 2, 1); qui = calloc(RAM_N / 2, 2);
    char f[700]; snprintf(f, sizeof f, "%s/console.elf", dossier); pc = lit_elf(f);
    bss_fin = 0; for (int i = 0; i < n_noms; i++) if (!strcmp(secs[noms[i].sec], ".bss") && noms[i].a + noms[i].n > bss_fin) bss_fin = noms[i].a + noms[i].n;
    bss_fin = (bss_fin + 3) & ~3u;
    for (uint32_t a = RAM; a < PILE_HAUT; a += 4) memcpy(ram + a - RAM, "\xEF\xBE\xAD\xDE", 4);
    tic = adresse("SysTick_Handler");
    for (int i = 0; i < n_noms; i++) if (!strncmp(noms[i].nom, "frame_done", 10)) fin_image = noms[i].a;
    if ((e = uc_open(UC_ARCH_ARM, UC_MODE_THUMB | UC_MODE_MCLASS, &uc))) { fprintf(stderr, "%s\n", uc_strerror(e)); return 2; }
    uc_ctl_set_cpu_model(uc, UC_CPU_ARM_CORTEX_M3);
#define CARTE(a, n, p) if ((e = uc_mem_map_ptr(uc, a, n, p, ram + (a) - RAM))) { fprintf(stderr, "%x : %s\n", a, uc_strerror(e)); return 2; }
    CARTE(0x03000000, 0x40000, UC_PROT_READ | UC_PROT_WRITE)               /* pile, donnees, tampon d'entree du son */
    CARTE(0x03040000, 0xF000, UC_PROT_READ | UC_PROT_EXEC)                 /* les fenetres */
    CARTE(0x03050000, 0x3E000, UC_PROT_READ | UC_PROT_EXEC)                /* le code, les lettres */
    CARTE(0x0308E000, 0x2000, UC_PROT_READ | UC_PROT_WRITE)                /* la fin des lettres, puis le fond d'ecran (firmware_ap.ld __fond_ram) */
#ifdef MONDE
    uc_hook_add(uc, &garde_lettres, UC_HOOK_MEM_WRITE, sur_les_lettres, NULL, 0x0308E000, 0x0308E8FF);
#else
    uc_hook hf; uc_hook_add(uc, &hf, UC_HOOK_MEM_WRITE, sur_les_lettres, NULL, 0x0308E000, 0x0308E8FF);
#endif
    memset(ram_b, 0xA7, sizeof ram_b);
    if ((e = uc_mem_map_ptr(uc, RAM_B, RAM_B_N, UC_PROT_READ | UC_PROT_WRITE, ram_b))) { fprintf(stderr, "RAM B : %s\n", uc_strerror(e)); return 2; }
    uc_mem_map(uc, 0x50000000, 0x20000, UC_PROT_READ | UC_PROT_WRITE); uc_mem_map(uc, 0xE000E000, 0x1000, UC_PROT_READ | UC_PROT_WRITE);
    uc_mem_map(uc, FIN_TIC, 0x1000, UC_PROT_READ | UC_PROT_EXEC);
    uc_mmio_map(uc, BANC_PORTE, 0x1000, rien, NULL, appel, NULL);
    uc_hook_add(uc, &h1, UC_HOOK_BLOCK, bloc, NULL, 1, 0);
    uc_hook_add(uc, &h2, UC_HOOK_MEM_INVALID, mauvais, NULL, 1, 0);
    uc_hook h3; if (garde) uc_hook_add(uc, &h3, UC_HOOK_MEM_WRITE, gardien, NULL, garde, garde + 3);
    uc_context_alloc(uc, &avant);
    prochain_tic = 10000u * MHZ;
    uint32_t sp = PILE_HAUT; uc_reg_write(uc, UC_ARM_REG_SP, &sp);
    while (!fini && fautes < 20) {
        e = uc_emu_start(uc, pc | 1, FIN_TIC, 0, 0); pc = reg(UC_ARM_REG_PC); arrets++;
        if (e) { fprintf(stderr, "[banc] arret : %s, pc %s\n", uc_strerror(e), nom(pc, NULL)); if (!fautes) faute("instruction", pc); fautes = fautes ? fautes : 1; break; }
        if (bloc_arret) { if ((pc & ~1u) != bloc_arret) { static int k; if (k++ < 10) fprintf(stderr, "[banc] arret demande a %s mais pc = %s\n", nom(bloc_arret, NULL), nom(pc, NULL)); } bloc_arret = 0; }
        static uint32_t av[17]; static uint8_t avp[16384];
        if (dans_tic && (pc & ~1u) == FIN_TIC) {
            uint32_t sp0 = av[13]; if (memcmp(avp + (sp0 - RAM), ram + (sp0 - RAM), PILE_HAUT - sp0)) { static int k; if (k++ < 10) fprintf(stderr, "[banc] le tic a change la pile de %s\n", nom(retour_pc, NULL)); } uc_context_restore(uc, avant); pc = retour_pc; dans_tic = 0; }
        if (fini) break;
        if (!dans_tic) joue();
        if (duree && (double)cycles / MHZ / 1e6 > duree) break;
        if (veut_tic && !dans_tic) {
            uint32_t x = reg(UC_ARM_REG_XPSR), pm = 0; uc_reg_read(uc, UC_ARM_REG_PRIMASK, &pm);
            if (!(pm & 1) && !(x & 0x0600FC00u) && tic) {                    /* pas au milieu d'un IT, ni interruptions coupees */
                uint32_t s = reg(UC_ARM_REG_SP), lr = FIN_TIC | 1;
                av[13] = s; memcpy(avp, ram, 16384);
                uc_context_save(uc, avant); retour_pc = pc; s = (s - 32) & ~7u;
                uc_reg_write(uc, UC_ARM_REG_SP, &s); uc_reg_write(uc, UC_ARM_REG_LR, &lr);
                pc = tic; dans_tic = 1; veut_tic = 0; prochain_tic = (cycles / (10000u * MHZ) + 1) * 10000u * MHZ;
            } else { veut_tic = 0; prochain_tic = cycles + 200; }
        }
    }
    uint32_t bas = RAM; while (bas < PILE_HAUT && mot(bas) == 0xDEADBEEF) bas += 4;
    fprintf(stderr, "[banc] %.1f s jouees, %llu images, pile : %u octets sur 16384, %d faute%s\n", (double)cycles / MHZ / 1e6, (unsigned long long)images, PILE_HAUT - bas, fautes, fautes > 1 ? "s" : "");
    for (int i = 0; i < 2; i++) if (disque[i] >= 0) close(disque[i]);
    return fautes ? 3 : 0;
}
