"""Les lettres et les dessins de l'appareil, en un seul bloc : firmware/ui/donnees.bin (un module de l'image) et sa
copie en C pour le simulateur. Deux bits par pixel pour les lettres, quatre pour les dessins.

  node art/glyphes.mjs && python3 art/donnees.py
  Tout l'alphabet latin ; les autres écritures : art/monde.py
"""
import base64, json, struct, sys
from pathlib import Path
from commun import UI
from polices import cuire, BASE, POLICES

FENETRE = 102400 - 5632 - 10240                     # firmware_ap.ld : la fenetre des lettres, moins le fond d'ecran (dessin.h FOND_RAM) et les textes (langue.h MOTS_PLACE)
NOMS = ["s28", "s20", "s17", "s14", "f15", "f13", "f12"]
LATIN = ({chr(c) for c in range(0xA1, 0x100)} - {"\u00ad"}) | set("ŁłŚśĆćŻżŹźĘęĄąŃńĞğŞşİıŠšČčŘřŽžĚě")   # (les autres accents : dessin.c replie)
RARES = set("ĽľŇňŤťĎďŐőŰűŮůȘșȚțĀāĒēĪīŌōŪū")
LATIN |= RARES | set("€™„‚‹›") ; LATIN -= set("¢£¤¥¦§¨ª¬¯±²³´¶¸¹º¼½¾÷")   # (les plus rares : monde.py)
tous = sorted(BASE | LATIN)
grands = sorted(set("ABCDEFGHIJKLMNOPQRSTUVWXYZÉÛ0123456789#:?.…−- "))   # s28 : l'initiale d'une liste, l'heure
polices = {**cuire(grands, ["s28"]), **cuire(tous, NOMS[1:])}
if True:                                            # (les deux petites se passent des accents rares : ceux de monde.py leur ressemblent)
    from viet import ajoute
    polices.update(ajoute({n: polices[n] for n in NOMS[1:5]}))
    polices.update(cuire(sorted(set(tous) - RARES), NOMS[5:]))
    polices.update(ajoute({n: polices[n] for n in NOMS[5:]}))
# Le nom au demarrage, ENcore : « core » est maigre. Ces quatre minuscules ne servent qu'a lui.
POLICES["s28"] = ("sora", 340, 28)
maigre, gras = cuire(sorted("core") + ["H"], ["s28"])["s28"], polices["s28"]
deja = base64.b64decode(gras["b"])
gras["g"].update({k: v[:5] + [v[5] + len(deja)] for k, v in maigre["g"].items() if chr(k) in "core"})
gras["b"] = base64.b64encode(deja + base64.b64decode(maigre["b"])).decode()
tuiles = json.loads((Path(__file__).parent / "cuit/tuiles.json").read_text())

# Les couleurs des tuiles : [haut, bas] pour neuf teintes, dans l'ordre de tuiles= (services/config.c).
#            violet                turquoise             jaune                 raisin                baie                  kiwi                  orange                gris                  glacier
PALETTES = [
    [(0x9179cf, 0x7059b3), (0x2fa9a9, 0x1d878c), (0xeeab2e, 0xd08614), (0x5d4aa6, 0x463688), (0xd6457f, 0xb32d66), (0x8dbb41, 0x6b982b), (0xea7440, 0xcb5526), (0x8b8b90, 0x6b6b70), (0x4f8fd0, 0x3571b0)],   # Retro
    [(0xccabf7, 0xaa8ad3), (0x96b5f5, 0x7795d2), (0xf6b38c, 0xd3926d), (0xf6c4e8, 0xd3a3c6), (0xef96a1, 0xcc7481), (0xafdfa0, 0x8fbb80), (0x97dbd1, 0x77b5ad), (0xc4cad8, 0xa0a6b5), (0x9bdcf0, 0x7cb9cc)],   # Pastel (Catppuccin)
    [(0x41d2f2, 0x26b0ce), (0x4aaff8, 0x2e8fd4), (0x5d92ff, 0x4173db), (0x8786ff, 0x6967db), (0xac77ff, 0x8c59db), (0xd57eea, 0xb360c8), (0xff87d7, 0xdb69b4), (0x9a9a9f, 0x79797e), (0x52c0ff, 0x369edb)],   # Logo
    # les autocollants : bleu, violet, orange, rose, jaune, vert, cyan, ardoise, rouge
    [(0x46d8ff, 0x2467f5), (0xc29bff, 0x6a38f0), (0xffc46b, 0xf4581f), (0xff9fd2, 0xee2f7f), (0xffe27a, 0xf0a010), (0x8df5a8, 0x0f9d8a), (0x7ff0ea, 0x1296c8), (0xc6c6ca, 0x6e6e74), (0xffa39a, 0xe8283f)],
]
DESSIN = [0xfff8ea, 0x24273a, 0xffffff, 0xffffff]
def par_teinte(noms, **k): return {t: noms.index(n) for n, l in k.items() for t in l.split()}
TEINTES = par_teinte("violet turquoise jaune raisin baie kiwi orange gris glacier".split(),
    violet="encours touches casque suivant avance paroles", turquoise="albums son maj volume", jaune="artistes annees affichage crayon bilan etoile",
    raisin="titres usb lune", baie="favoris alerte marche retirer", kiwi="journal listes batterie ajouter coche", orange="hasard genres horloge repete",
    gris="reglages systeme cadenas lettre puce", glacier="explorer dossiers bluetooth file carte langue")
SITE = par_teinte("bleu violet orange rose jaune vert cyan ardoise rouge".split(),
    bleu="encours dossiers son casque suivant", violet="albums usb lune paroles", orange="artistes genres horloge repete", rose="titres touches avance",
    jaune="hasard annees affichage crayon bilan etoile", vert="journal listes batterie ajouter coche", cyan="explorer bluetooth file carte maj volume langue",
    ardoise="reglages systeme cadenas lettre puce", rouge="favoris alerte marche retirer")

corps, tete = bytearray(), bytearray()
DEBUT = 4 + 4 + 7 * 12 + 16
def pose(b):
    while len(corps) % 4: corps.append(0)
    o = DEBUT + len(corps); corps.extend(b); return o
for nom in NOMS:
    p = polices[nom]; px, bits, fiches = base64.b64decode(p["b"]), bytearray(), bytearray()
    for code, (avance, gx, gy, w, h, off) in sorted(p["g"].items()):
        fiches += struct.pack("<HHbbBBBx", code, len(bits), gx, gy, avance // 16, w, h)
        brut = px[off:off + w * h]
        for i in range(0, w * h, 4):
            bits.append(sum(v << (2 * k) for k, v in enumerate(brut[i:i + 4])))
    assert len(bits) < 65536
    n = len(p["g"]); tete += struct.pack("<BxHII", p["haut"], n, pose(fiches), pose(bits))
    print(f"{nom} : {n} signes, {len(fiches) + len(bits)} octets")
nt, np = len(tuiles["noms"]), len(tuiles["petits"])
fiche = lambda l: b"".join(struct.pack("<BBBBI", *f) for f in l)
ecran = lambda c: ((c >> 16) * 31 + 127) // 255 << 11 | ((c >> 8 & 255) * 63 + 127) // 255 << 5 | ((c & 255) * 31 + 127) // 255   # (dessin.h HEX)
couleurs = struct.pack("<76H", *(ecran(c) for pal in PALETTES for deux in pal for c in deux), *map(ecran, DESSIN))
for table in (TEINTES, SITE): couleurs += bytes(table[n] for n in tuiles["noms"])
fin = struct.pack("<IIII", pose(fiche(tuiles["fiches"][:nt * 3])), pose(fiche(tuiles["fiches"][nt * 3:])), pose(base64.b64decode(tuiles["px"])), pose(couleurs))
bloc = b"CNS1" + struct.pack("<BBH", nt, np, 7) + bytes(tete) + fin + bytes(corps)
while len(bloc) % 4: bloc += b"\0"
cases = (FENETRE - len(bloc) - 1024) // 72          # ui/monde.c : les lettres du monde gardees en memoire (un ecran coreen en montre 60 a 80)
print(f"en tout {len(bloc)} octets sur {FENETRE}, {cases} lettres du monde gardees")
assert cases >= 100, "trop gros : il ne reste pas assez de place aux lettres du monde"
ui = UI
(ui / "donnees.bin").write_bytes(bloc)
mots = struct.unpack(f"<{len(bloc) // 4}I", bloc)
(ui / "donnees_sim.c").write_text("/* Fabrique par art/donnees.py (donnees.bin, pour le simulateur) : ne pas modifier a la main. */\n#include <stdint.h>\n\n"
    f"const uint32_t k_donnees[{len(mots)}] = {{\n" + "\n".join("    " + ", ".join(f"0x{m:x}" for m in mots[i:i + 12]) + "," for i in range(0, len(mots), 12)) + "\n};\n" + f"const uint32_t k_donnees_n = {len(bloc)}u;\n")
