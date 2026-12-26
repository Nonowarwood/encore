"""Cuit les polices en pixels, quatre niveaux d'opacité, comme sur l'appareil."""
import base64
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

from commun import SOURCES

FAMILLES = {
    "sora": ["sora-latin-wght-normal.woff2", "sora-latin-ext-wght-normal.woff2"],
    "figtree": ["figtree-latin-wght-normal.woff2", "figtree-latin-ext-wght-normal.woff2"],
}
# nom : famille, graisse, taille, et les caractères du dehors dont elle a besoin
POLICES = {
    "s28": ("sora", 700, 28), "s20": ("sora", 700, 20), "s17": ("sora", 650, 17), "s14": ("sora", 650, 14),
    "f15": ("figtree", 600, 15), "f13": ("figtree", 600, 13), "f12": ("figtree", 600, 12),
}

def cuire(besoin, noms=POLICES):
    sortie, manque, total = {}, set(), 0
    for nom in noms:
        famille, graisse, taille = POLICES[nom]
        fontes = []
        for f in FAMILLES[famille]:
            chemin = SOURCES / f
            fonte = ImageFont.truetype(str(chemin), taille)
            if graisse and "wght" in f:
                fonte.set_variation_by_axes([graisse])
            fontes.append((fonte, TTFont(chemin).getBestCmap()))
        # L'avance se mesure en seizièmes de pixel, sur la lettre dessinée huit fois plus grande.
        grandes = []
        for f in FAMILLES[famille]:
            g = ImageFont.truetype(str(SOURCES / f), taille * 8)
            if graisse and "wght" in f:
                g.set_variation_by_axes([graisse])
            grandes.append((g, TTFont(SOURCES / f).getBestCmap()))
        longue = lambda c: next(g for g, carte in grandes if ord(c) in carte).getlength(c) / 8
        glyphes, octets = {}, bytearray()
        for c in besoin:
            fonte = next((f for f, carte in fontes if ord(c) in carte), None)
            if not fonte:
                manque.add(c)
                continue
            # Chaque lettre commence pile sur un pixel : les jambages sont nets, et les blancs réguliers.
            grande = next(g for g, carte in grandes if ord(c) in carte)
            gx0, _, gx1, _ = (v / 8 for v in grande.getbbox(c, anchor="ls"))
            plume = grande.getlength(c) / 8
            if gx1 - gx0 < 0.2 or c.isspace():
                glyphes[ord(c)] = [max(1, int(plume + 1.1)) * 16, 0, 0, 0, 0, 0]
                continue
            arrondi = lambda v: int(v + 0.5) if v >= 0 else -int(-v + 0.5)
            gauche, large = arrondi(gx0 - 0.04), max(1, int(gx1 - gx0 + 0.72))
            avance = max(1, gauche + large + arrondi(plume - gx1 - 0.04)) * 16
            _, y0, _, y1 = fonte.getbbox(c, anchor="ls")
            y0, y1 = int(y0) - 1, int(y1) + 2
            im = Image.new("L", (int(gx1 - gx0) + 5, y1 - y0))
            ImageDraw.Draw(im).text((1 - gx0, -y0), c, 255, font=fonte, anchor="ls")
            x0 = gauche - 1
            niveaux = im.point(lambda v: round(v / 85))
            cadre = niveaux.getbbox()
            if not cadre:
                continue
            niveaux = niveaux.crop(cadre)
            glyphes[ord(c)] = [avance, x0 + cadre[0], y0 + cadre[1], niveaux.width, niveaux.height, len(octets)]
            octets += niveaux.tobytes()
        haut = -min(g[2] for k, g in glyphes.items() if chr(k) in "HÉ")
        sortie[nom] = {"haut": haut, "g": glyphes, "b": base64.b64encode(bytes(octets)).decode()}
        total += len(octets) // 4 + len(glyphes) * 8
        print(f"{nom:4} {len(glyphes)} signes, {len(octets) // 4 + len(glyphes) * 8} octets sur l'appareil")
    print("en tout", total, "octets ; signes absents :", "".join(sorted(manque)))
    return sortie


BASE = set(map(chr, range(32, 127))) | set("ÀÂÄÇÉÈÊËÎÏÔÖÙÛÜàâäçéèêëîïôöùûüœŒæÆ«»’‘“”…–—·•°×♥−&")
