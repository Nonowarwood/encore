"""Les syllabes du telougou, dessinees d'avance (un appareil ne sait pas les composer : il n'affichait que des points).

Une syllabe s'ecrit consonne, puis « ్ » et une autre consonne autant de fois qu'il en faut, puis une voyelle. A l'ecran, la
voyelle se fond dans la premiere consonne, et les suivantes se posent dessous. utf8() (firmware/ui/dessin.c) rend donc :
  0xE000 + consonne * 16 + voyelle     la premiere consonne et sa voyelle, d'un seul dessin (5 : sans voyelle)
  0xE300 + consonne                    une consonne d'en dessous
  consonne : 1 (క) .. 37 (హ), 38 (క్ష) ; voyelle : les quatre derniers bits de son code (U+0C3E .. U+0C4D)
Le reste (voyelles seules, chiffres, « ం ») garde son code. monde.py range ces dessins avec les autres ; ceux qui portent
LARGE dans leur avance ont l'autre forme de case, plus large et moins haute (monde.c)."""
import ctypes
import uharfbuzz as hb, freetype as ft
from pathlib import Path

POLICE = str(Path(__file__).resolve().parent.parent / "art/fonts/noto/NotoSansTelugu.ttf")
#          em, case droite, case large
TAILLES = [(11.25, (13, 13), (19, 9)), (14, (16, 15), (24, 10))]
LARGE = 0x80
VOYELLES = [m for m in range(0x0C3E, 0x0C4E) if m not in (0x0C45, 0x0C49)]


class Plume:
    def __init__(self, em, gras=600):
        self.em, self.gras = em, gras
        self.hb = hb.Font(hb.Face(hb.Blob.from_file_path(POLICE)))
        self.ft = ft.Face(POLICE); self.ft.set_char_size(round(em * 64)); self.k = em / self.hb.face.upem

    def pose(self, texte, chasse):
        """Les morceaux de texte : (glyphe, x, y) en pixels, et l'avance."""
        self.hb.set_variations({"wght": self.gras, "wdth": chasse}); self.ft.set_var_design_coords([chasse, self.gras] if self.ft.get_variation_info().axes[0].tag == "wdth" else [self.gras, chasse])
        b = hb.Buffer(); b.add_str(texte); b.guess_segment_properties(); hb.shape(self.hb, b)
        x, l = 0, []
        for i, p in zip(b.glyph_infos, b.glyph_positions):
            l.append((i.codepoint, (x + p.x_offset) * self.k, p.y_offset * self.k)); x += p.x_advance
        return l, x * self.k

    def encre(self, morceaux):
        """L'encre {(x, y): 0..255}, y vers le bas depuis la ligne de base."""
        e = {}
        for g, x, y in morceaux:
            self.ft.load_glyph(g, ft.FT_LOAD_NO_BITMAP | ft.FT_LOAD_NO_HINTING)
            ft.FT_Outline_Translate(ctypes.byref(self.ft.glyph.outline._FT_Outline), round(x * 64), round(y * 64)); self.ft.glyph.render(ft.FT_RENDER_MODE_NORMAL)
            b = self.ft.glyph.bitmap
            for j in range(b.rows):
                for i in range(b.width):
                    v = b.buffer[j * b.pitch + i]
                    if v: q = self.ft.glyph.bitmap_left + i, j - self.ft.glyph.bitmap_top; e[q] = max(e.get(q, 0), v)
        return {q: (v + 42) // 85 for q, v in e.items() if v >= 43}


def boite(e):
    xs, ys = [q[0] for q in e], [q[1] for q in e]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


def range_(e, av, droite, large):
    """La case qui convient, ou None : (avance, gx, gy, pixels)."""
    if not e: return (round(av), 0, 0, bytes(droite[0] * droite[1]))
    x0, y0, x1, y1 = boite(e)
    for (W, H), marque in ((droite, 0), (large, LARGE)):
        a, b = y0, y1
        while b - a > H and b - a <= H + 1:                 # une rangee de trop : le bord le plus leger s'en va
            rang = lambda y: sum(v for (_, j), v in e.items() if j == y)
            if rang(a) <= rang(b - 1): a += 1
            else: b -= 1
        if x1 - x0 <= W and b - a <= H:
            return (max(0, round(av)) | marque, x0, a, bytes(e.get((x0 + i, a + j), 0) for j in range(H) for i in range(W)))
    return None


def cuit(t, dit=print):
    em, droite, large = TAILLES[t]; plumes = [Plume(em * x) for x in (1, 0.9, 0.8, 0.7, 0.6)]; sortie, serres = {}, []

    def met(code, texte, avant=None):
        for p, chasse in ((p, x) for p in plumes for x in range(100, 61, -2)):   # (de plus en plus etroite, puis plus petite)
            l, av = p.pose(texte, chasse)
            if avant:                                       # (sous une consonne : on enleve celle-ci, la plume est deja apres elle)
                l0, av0 = p.pose(avant, chasse); l = [(g, x - av0, y) for g, x, y in l[len(l0):]]; av -= av0
            r = range_(p.encre(l), av, droite, large)
            if r:
                sortie[code] = r
                if chasse < 100 or p is not plumes[0]: serres.append((texte, round(chasse * p.em / em)))
                return
        raise SystemExit(f"{texte} n'entre dans aucune case")

    connus = set(plumes[0].hb.face.unicodes)
    for k in range(1, 39):
        c = "\u0C15\u0C4D\u0C37" if k == 38 else chr(0x0C14 + k)
        if ord(c[0]) not in connus: continue
        met(0xE005 + k * 16, c)
        for v in VOYELLES: met(0xE000 + k * 16 + (v & 15), c + chr(v))
        if k < 38:                                          # « న » : ni la plus etroite, ni la plus large ; « క్ష » est une lettre a part
            met(0xE300 + k, "\u0C28\u0C4D" + c, "\u0C28")
    for c in connus:                                        # ce qui s'ecrit seul
        if 0x0C00 <= c < 0x0C80 and not 0x0C15 <= c <= 0x0C39:
            if any(p.pose(chr(c), 100)[0][0][0] == p.hb.get_nominal_glyph(0x25CC) for p in plumes[:1]): met(c, "\u0C28" + chr(c), "\u0C28")   # (un signe : sans le rond pointille)
            else: met(c, chr(c))
    dit(f"telougou, {'grandes' if t else 'petites'} : {len(sortie)} dessins, {sum(bool(r[0] & LARGE) for r in sortie.values())} larges, {len(serres)} resserres"
        + (f" (jusqu'a {min(s[1] for s in serres)} % : {' '.join(s[0] for s in sorted(serres, key=lambda s: s[1])[:8])})" if serres else ""))
    return sortie


def codes(s):
    """Ce que rend utf8() pour s : la meme chose qu'en C, pour les essais."""
    r, i = [], 0
    cons = lambda j: ord(s[j]) - 0x0C14 if j < len(s) and 0x0C15 <= ord(s[j]) <= 0x0C39 else 0
    vir = lambda j: j < len(s) and s[j] == "\u0C4D"
    while i < len(s):
        sous = vir(i) and cons(i + 1); k = cons(i + 1) if sous else cons(i)
        if not k: r.append(ord(s[i])); i += 1; continue
        i += 2 if sous else 1; j = i
        if not sous and k == 1 and vir(i) and i + 1 < len(s) and s[i + 1] == "\u0C37": k = 38; i = j = i + 2
        while vir(j) and cons(j + 1): j += 2
        v = ord(s[j]) if j < len(s) and 0x0C3E <= ord(s[j]) <= 0x0C4D else 0
        if v and j == i: i += 1
        r.append(0xE300 + k if sous else 0xE000 + k * 16 + (v & 15 if v else 5))
    return r


if __name__ == "__main__":                                  # planche d'essai : ce que l'appareil dessine, et ce que ferait un ordinateur
    import sys
    from PIL import Image
    TEXTES = ["నా గుండె చప్పుడు నీ పేరే", "నవ్వు పూలు మూడు సూర్యుడు", "లక్ష్మి స్త్రీ ప్రేమ రాత్రి", "అమ్మ కోసం వచ్చాను ఇంకా", "యోగ్యత హృదయం క్షణం దూరం", "తెలుగు పాట ౧౨౩ మళ్ళీ మళ్ళీ"]
    im = Image.new("L", (560, 62 * len(TEXTES)), 0); jeux = [cuit(0), cuit(1)]
    def dessine(e, x, y):
        for (i, j), v in e.items():
            if 0 <= x + i < im.width and 0 <= y + j < im.height: im.putpixel((x + i, y + j), max(im.getpixel((x + i, y + j)), v * 85))
    for n, s in enumerate(TEXTES):
        for t, (x, y) in enumerate(((290, 24), (6, 24))):
            _, d, l = TAILLES[t]; p = Plume(TAILLES[t][0]); dessine(p.encre(p.pose(s, 100)[0]), x, 62 * n + y + 26)
            for c in codes(s):
                if c == 32: x += 4; continue
                av, gx, gy, px = jeux[t][c]; W = (l if av & LARGE else d)[0]
                dessine({(gx + i % W, gy + i // W): v for i, v in enumerate(px) if v}, x, 62 * n + y); x += av & 127
    im.resize((im.width * 3, im.height * 3), Image.NEAREST).save(sys.argv[1]); print(sys.argv[1])
