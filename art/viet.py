"""Le vietnamien, pour la version publique : 134 lettres accentuées ne tiennent pas en mémoire, mais douze signes suffisent.
Sept lettres (ă ơ ư et leurs capitales, đ) et cinq tons ; firmware/ui/dessin.c pose le ton sur sa lettre (ton()).
Sora et Figtree n'ont ni la corne, ni le crochet, ni le point du bas : ceux-là viennent de Noto Sans, à la même graisse."""
import base64
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

from commun import SOURCES
from polices import FAMILLES, POLICES

CORNE, TONS = "\u031b", "\u0300\u0301\u0303\u0309\u0323"
M = 24


def ajoute(polices):
    for nom, p in polices.items():
        famille, graisse, taille = POLICES[nom]
        if nom == "s28": continue
        fontes = []
        for f in FAMILLES[famille][:2]:
            t = ImageFont.truetype(str(SOURCES / f), taille); t.set_variation_by_axes([graisse])
            fontes.append((t, TTFont(SOURCES / f).getBestCmap()))
        noto = ImageFont.truetype(str(SOURCES / "noto/NotoSans.ttf"), taille); noto.set_variation_by_axes([graisse, 100])
        octets = bytearray(base64.b64decode(p["b"]))

        def range_(code, im, avance, y0=M):
            niveaux = im.point(lambda v: round(v / 85))
            x0, h, x1, b = niveaux.getbbox()
            p["g"][code] = [avance * 16, x0 - M, h - y0, x1 - x0, b - h, len(octets)]
            octets.extend(niveaux.crop((x0, h, x1, b)).tobytes())

        def cadre(f, c):
            im = Image.new("L", (M * 3, M * 3)); ImageDraw.Draw(im).text((M, M), c, 255, font=f, anchor="ls")
            return im, im.point(lambda v: 255 if v > 60 else 0).getbbox()

        for c, base in (("ơ", "o"), ("Ơ", "O"), ("ư", "u"), ("Ư", "U")):
            b = p["g"][ord(base)]
            im = Image.new("L", (M * 3, M * 3))
            corps = Image.frombytes("L", (b[3], b[4]), base64.b64decode(p["b"])[b[5]:b[5] + b[3] * b[4]]).point(lambda v: v * 85)
            im.paste(corps, (M + b[1], M + b[2]))
            # la corne : là où Noto l'accroche, reportée au coin de notre lettre
            avec, sans = cadre(noto, c), cadre(noto, base)
            corne = Image.new("L", im.size)
            decale = (M + b[1] + b[3]) - sans[1][2], (M + b[2]) - sans[1][1]
            seule = Image.composite(Image.new("L", im.size), avec[0], sans[0].point(lambda v: 255 if v > 90 else 0))
            seule.paste(0, (0, 0, sans[1][2] - max(2, taille // 7), im.height))
            corne.paste(seule, decale)
            im = Image.merge("L", [Image.eval(im, lambda v: v)])
            im.paste(255, (0, 0), corne)
            range_(ord(c), im, b[0] // 16 + (1 if taille > 13 else 1))
        for c in "ăĂđ":
            f = next(f for f, carte in fontes if ord(c) in carte)
            base = p["g"][ord(c.translate(str.maketrans("ăĂđ", "aAd")))]
            im = Image.new("L", (M * 3, M * 3)); ImageDraw.Draw(im).text((M + base[1] - f.getbbox(c, anchor="ls")[0] * 0, M), c, 255, font=f, anchor="ls")
            x0 = im.point(lambda v: round(v / 85)).getbbox()[0]
            propre = Image.new("L", im.size); propre.paste(im, (M + base[1] - x0, 0))
            range_(ord(c), propre, base[0] // 16)
        for c in TONS:
            f = next((f for f, carte in fontes if ord(c) in carte), noto)
            im = Image.new("L", (M * 3, M * 3)); ImageDraw.Draw(im).text((M * 1.5, M), c, 255, font=f, anchor="ls")
            range_(ord(c), im, 0)
        p["b"] = base64.b64encode(bytes(octets)).decode()
    return polices
