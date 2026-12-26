/* Ce que le code ARM demande au banc (banc.c), un mot ecrit a BANC_PORTE : l'adresse de six mots, n, a, b, c, d, reponse. */
#ifndef BANC_APPEL_H
#define BANC_APPEL_H
#define BANC_PORTE 0x60000000u
enum { H_US, H_TIC, H_DODO, H_TOUCHES, H_LIT, H_ECRIT, H_SECTEURS, H_CARTE, H_PEINT, H_LUMIERE, H_MODULE, H_FIN,
       H_CABLE, H_DISQUE, H_CASQUE, H_SON, H_FAUTE, H_HEURE, H_CYCLES, H_PRETE, H_BALAIE };
#endif
