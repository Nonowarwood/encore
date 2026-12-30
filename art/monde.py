"""Les lettres du reste du monde (coreen, japonais, chinois, cyrillique, grec, thai, telougou) : firmware/ui/monde.bin.
Le vietnamien se compose avec les lettres de l'appareil (art/viet.py), le telougou de syllabes entieres (art/telougou.py).
Ce fichier entre dans l'image (module "monde"). L'appareil n'en garde rien en memoire : il lit chaque lettre quand un titre
la demande, et retient les dernieres (firmware/ui/monde.c).

  python3 art/monde.py          (polices : art/fonts/noto, voir art/README.md)

Le fichier, par secteurs de 512 octets :
  0         pour chaque taille (petite, grande), 256 octets : le numero (1 ..) de la page des lettres c >> 8 (0 : aucune).
            Aux places 0xD8 a 0xDF de la petite (des codes qui n'existent pas), quatre nombres de seize bits : les secteurs
            ou commencent les pages puis les lettres de la petite, et pareil pour la grande.
  puis      les pages : 256 nombres de seize bits ; 0 : pas de lettre, sinon son rang + 1
  et        les petites (13 x 13, 46 octets, 11 par secteur), les grandes (16 x 15, 64 octets, 8 par secteur) :
            les pixels, deux bits chacun, serres ; puis l'avance, et ou commence l'encre (gx, gy)
            (avance + 128 : la case est large, 19 x 9 ou 24 x 10, dans autant d'octets ; art/telougou.py)
"""
import struct, sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
from fontTools.ttLib import TTFont

import telougou

ICI = Path(__file__).resolve().parent.parent
NOTO = ICI / "art/fonts/noto"
SORTIE = ICI / "firmware/ui/monde.bin"
#          em CJK, em des autres, largeur, hauteur, octets, par secteur
TAILLES = [(13, 12.5, 13, 13, 46, 11), (15.25, 15, 16, 15, 64, 8)]

def plage(a, b): return {chr(c) for c in range(a, b + 1)}
def codes(enc, h, l): return {c for a in h for b in l for c in [bytes([a, b]).decode(enc, "ignore")] if len(c) == 1}
TOUT = range(0xA1, 0xFF)
HAN = {c for c in codes("gb2312", TOUT, TOUT) | codes("euc_jp", TOUT, TOUT) | codes("euc_kr", TOUT, TOUT)
       | codes("big5", range(0xA4, 0xC7), [*range(0x40, 0x7F), *TOUT]) if "\u4e00" <= c <= "\u9fff"}
# Les plus rares (ni dans GB 2312, ni dans Big5 niveau 1, ni dans JIS niveau 1) : en grand seulement, la place sert au telougou.
RARES = HAN - codes("gb2312", TOUT, TOUT) - codes("euc_jp", range(0xB0, 0xD0), TOUT) - codes("big5", range(0xA4, 0xC7), [*range(0x40, 0x7F), *TOUT])
HANGUL = plage(0xAC00, 0xD7A3)
COURANTS = {c for c in codes("euc_kr", TOUT, TOUT) if c in HANGUL} | set("똠뷁쀍펲햏찦쑛믜됬뜌쎼쓩첵켘쿡쥰")
KANA = plage(0x3041, 0x30FF) | plage(0x31F0, 0x31FF) | plage(0xFF61, 0xFF9F)
CJK = plage(0x3000, 0x303F) | plage(0x3105, 0x312F) | plage(0x3131, 0x318E) | plage(0xFF01, 0xFF60) | plage(0xFFE0, 0xFFE6) \
    | set("㈜㈱㈲㈹㊙㊗㊤㊥㊦㊧㊨㎎㎏㎜㎝㎞㏄㎡㍉㌔㌢㍍㌘㌧㌃㌶㍑㍗㌍㌦㌣㌫㍊㌻㍻㍼㍽㍾㍿") | plage(0x2460, 0x2473) | plage(0x2160, 0x216B) | plage(0x2170, 0x217B)
SIGNES = plage(0x2010, 0x205E) | plage(0x2070, 0x2099) | plage(0x20A0, 0x20BF) | set("℃℉ℓ№℗™Ω℮⅓⅔⅛⅜⅝⅞←↑→↓↔↕↖↗↘↙↩↪⇄⇒⇔⇦⇨"
    "∀∂∃∅∆∇∈∋∏∑∓√∝∞∟∠∥∧∨∩∪∫∮∴∵∽≈≒≠≡≤≥≦≧≪≫⊂⊃⊆⊇⊙⊥⊿⋯⌒⌘⏎⏏⏩⏪⏭⏮⏯⏰⏳⏸─━│┃■□▢▣▤▥▦▧▨▩▪▫▬▲△▴▵▶▷▸▹►▼▽▾▿◀◁◂◃◄◆◇◈◉◊○◌◎●◐◑◒◓◕◘◙◢◣◤◥◦◯"
    "☀☁☂☃☄★☆☎☏☕☘☜☝☞☠☢☣☪☮☯☸☹☺☻☽☾♀♂♈♉♊♋♌♍♎♏♐♑♒♓♔♕♖♗♘♙♚♛♜♝♞♟♠♡♢♣♤♥♦♧♨♩♪♫♬♭♮♯♻⚀⚁⚂⚃⚄⚅⚓⚔⚖⚘⚙⚛⚜⚠⚡⚢⚣⚤⚪⚫⚽⚾⛄⛅"
    "✁✂✆✈✉✊✋✌✍✎✏✒✓✔✕✖✗✘✙✚✛✜✝✞✟✠✡✢✣✤✥✦✧✨✩✪✫✬✭✮✯✰✱✲✳✴✵✶✷✸✹✺✻✼✽✾✿❀❁❂❃❄❅❆❇❈❉❊❋❌❍❎❓❔❕❗❛❜❝❞❣❤❥❦❧➔➜➝➞➡➤⬅⬆⬇⬛⬜⭐⭕")
LETTRES = set("¢£¤¥¦§¨ª¬¯±²³´¶¸¹º¼½¾÷♥ƀƁƊƏƐƑƒƗƘƙƟƠơƢƯưƳƴƵƶƷǀǁǂǃ") | plage(0x01CD, 0x01DC) | plage(0x01E0, 0x01FF) | plage(0x0218, 0x021B) | set("ȘșȚțȦȧȨȩȮȯȲȳəɑɔɛɡɪʃʊʌʒʻʼʽʾʿˆˇˈˉˊˋˌː˘˙˚˛˜˝") \
        | plage(0x0100, 0x017F) | plage(0x0300, 0x0331) | plage(0x0370, 0x03FF) | plage(0x0400, 0x04FF) | set("ḀḁḂḃḊḋḌḍḎḏḞḟḠḡḢḣḤḥḪḫḰḱḲḳḴḵḶḷḺḻḾḿṀṁṂṃṄṅṆṇṈṉṔṕṖṗṘṙṚṛṞṟṠṡṢṣṪṫṬṭṮṯṼṽṾṿẀẁẂẃẄẅẆẇẊẋẌẍẎẏẐẑẒẓẔẕẖẗẘẙẞ") \
        | plage(0x0E01, 0x0E3A) | plage(0x0E3F, 0x0E5B)

def police(nom, em, gras=None):
    f = ImageFont.truetype(str(NOTO / nom), em)
    if gras: f.set_variation_by_axes([gras, 100])          # (l'ordre des axes : wght, wdth)
    return f
CARTES = {n: set(TTFont(NOTO / n).getBestCmap()) for n in ("NotoSansCJKjp-Medium.otf", "NotoSans.ttf", "NotoSansThai.ttf", "NotoSansSymbols2.ttf")}
CARTES["NotoSansCJKjp-Bold.otf"] = CARTES["NotoSansCJKjp-Medium.otf"]

def cuit(t):
    em, autre, W, H, octets, _ = TAILLES[t]
    P = {("cjk", g): police(f"NotoSansCJKjp-{g}.otf", em) for g in ("Medium", "Bold")}
    P["sans"], P["thai"], P["signes"] = police("NotoSans.ttf", autre, 600), police("NotoSansThai.ttf", autre, 600), police("NotoSansSymbols2.ttf", autre)
    def choix(c):
        o = ord(c)
        if 0xE00 <= o < 0xE80: return P["thai"] if o in CARTES["NotoSansThai.ttf"] else None
        if (c in LETTRES or c in SIGNES) and o in CARTES["NotoSans.ttf"]: return P["sans"]
        if o in CARTES["NotoSansCJKjp-Medium.otf"]: return P["cjk", "Medium" if t == 0 and c in HAN else "Bold"]
        return P["signes"] if o in CARTES["NotoSansSymbols2.ttf"] else None
    liste = sorted(LETTRES | SIGNES | CJK | KANA | (HAN if t else HAN - RARES) | (HANGUL if t else COURANTS))
    M, sortie, rognes, perdu, encre = 40, {}, 0, 0, 0
    for c in liste:
        f = choix(c)
        if not f: continue
        av = f.getlength(c)
        im = Image.new("L", (M * 2, M * 2)); ImageDraw.Draw(im).text((M, M), c, 255, font=f, anchor="ls")
        im = im.point(lambda v: (v + 42) // 85)
        cadre = im.getbbox()
        if not cadre:
            if av >= 1: sortie[ord(c)] = (min(255, round(av)), 0, 0, bytes(W * H))
            continue
        x0, y0, x1, y1 = cadre
        if x1 - x0 > W or y1 - y0 > H:                     # trop grande d'une rangee : on enleve le bord le plus leger
            rognes += 1; avant = sum(im.tobytes())
            poids = lambda b: sum(im.crop(b).tobytes())
            while x1 - x0 > W:
                if poids((x0, y0, x0 + 1, y1)) <= poids((x1 - 1, y0, x1, y1)): x0 += 1
                else: x1 -= 1
            while y1 - y0 > H:
                if poids((x0, y0, x1, y0 + 1)) <= poids((x0, y1 - 1, x1, y1)): y0 += 1
                else: y1 -= 1
            perdu += avant - sum(im.crop((x0, y0, x1, y1)).tobytes())
        encre += sum(im.tobytes())
        avance = 0 if av < 0.5 else max(round(av), x1 - M if c in HAN or c in HANGUL else x1 - M + 1)
        sortie[ord(c)] = (avance, x0 - M, y0 - M, im.crop((x0, y0, x0 + W, y0 + H)).tobytes() if x1 - x0 == W and y1 - y0 == H
                          else propre(im, x0, y0, x1, y1, W, H))
    for c in range(0x200B, 0x2010): sortie[c] = (0, 0, 0, bytes(W * H))   # (des signes sans dessin, frequents en telougou)
    sortie.update(telougou.cuit(t))
    print(f"{'grandes' if t else 'petites'} : {len(sortie)} lettres, {rognes} rognees d'un bord ({100 * perdu / encre:.2f} % de l'encre)")
    return sortie
def propre(im, x0, y0, x1, y1, W, H):
    q = Image.new("L", (W, H)); q.paste(im.crop((x0, y0, x1, y1)), (0, 0)); return q.tobytes()

def range_tout(jeux):
    dossier, pages, blocs, debuts = bytearray(512), bytearray(), [], []
    for t, (jeu, (_, _, W, H, octets, par)) in enumerate(zip(jeux, TAILLES)):
        rang = {c: i for i, c in enumerate(sorted(jeu))}
        debuts.append(1 + len(pages) // 512)
        for n, p in enumerate(sorted({c >> 8 for c in jeu})):
            dossier[256 * t + p] = n + 1
            pages += struct.pack("<256H", *(rang.get(p << 8 | k, -1) + 1 for k in range(256)))
        b = bytearray()
        for i, c in enumerate(sorted(jeu)):
            av, gx, gy, px = jeu[c]; px += bytes(3)
            r = bytearray(sum(px[k + j] << 2 * j for j in range(4)) for k in range(0, W * H, 4)) + struct.pack("<Bbb", av, gx, gy)
            b += r.ljust(octets, b"\0")
            if i % par == par - 1: b += bytes(-len(b) % 512)
        blocs.append(bytes(b + bytes(-len(b) % 512)))
    lettres = 1 + len(pages) // 512
    struct.pack_into("<4H", dossier, 0xD8, debuts[0], lettres, debuts[1], lettres + len(blocs[0]) // 512)
    return bytes(dossier + pages) + blocs[0] + blocs[1]

if __name__ == "__main__":
    tout = range_tout([cuit(0), cuit(1)])
    SORTIE.write_bytes(tout)
    print(f"{SORTIE.name} : {len(tout)} octets")
