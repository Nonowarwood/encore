"""ENcore's words, in every language: firmware/ui/langues/<key>.txt -> build/langues/mots.h and one module per language.

Each text has the same address in every language: the table is laid out once (a slot is as long as its longest translation),
MOT_<NAME> is a constant, and changing the language is reading another table over the first (firmware/ui/langues.c).
The three Makefiles run this at each make; nothing is rewritten when nothing changed.

A new language: a line in LANGUES, its <key>.txt (a text left out stays in English), and its letters: Latin ones are in
firmware/ui/donnees.bin, the others in firmware/ui/monde.bin.
"""
import re, sys, unicodedata, zlib
from pathlib import Path

LANGUES = [("en", "English"), ("fr", "Français"), ("es", "Español"), ("ko", "한국어"), ("ja", "日本語")]   # the first: the default
R = Path(__file__).resolve().parent.parent
SOURCE, SORTIE = R / "firmware/ui/langues", R / "build/langues"
# These are drawn with the small font of the emergency screens, which only has ASCII: their accents go, other alphabets stay in English.
SIMPLES = set("""LOOKING_FOR_AN_UPDATE UPDATE_NOT_USABLE UPDATE_ERROR PRESS_ANY_KEY UPDATE_FOUND INSTALL_IT_PLAY_YES_BACK_NO INSTALLING_DONT_TURN_OFF
FAILED_ERROR LEAVE_IT_ON_PLUG_THE_CABLE TO_TRY_AGAIN_OR_RESCUE_MODE UPDATE_DONE POWER_TO_TURN_OFF_THEN_ON""".split())
LONGS = {"DAYS": 7, "DAYS_SHORT": 7, "MONTHS": 12, "MONTHS_SHORT": 12}                                   # lists: how many names
MAX = 55                                                                                                 # bytes: a line's value (ui/nav.h row_t, ui/console.h rc_t)

def erreur(m): sys.exit(f"langues: {m}")
def lit(cle):
    t = {}
    for n, l in enumerate((SOURCE / f"{cle}.txt").read_text(encoding="utf-8").split("\n"), 1):
        if not l or l[0] == "#": continue
        k, egal, v = l.partition("=")
        if not egal or not re.fullmatch(r"[A-Z0-9_]+", k): erreur(f"{cle}.txt:{n}: NAME=text expected: {l!r}")
        if k in t: erreur(f"{cle}.txt:{n}: {k} is there twice")
        t[k] = v
    return t
def simple(s):
    return "".join(c for c in unicodedata.normalize("NFD", s) if not unicodedata.combining(c)).translate({0xBF: None, 0xA1: None, 0x2019: "'", 0x2026: "..."})
formes = lambda s: re.findall(r"%%|%[-+ 0-9.]*l*[a-zA-Z]", s)

base = lit(LANGUES[0][0])
tables = []
for cle, _ in LANGUES:
    t = lit(cle)
    for k, v in t.items():
        if k not in base: erreur(f"{cle}.txt: {k} isn't in {LANGUES[0][0]}.txt")
        if k in SIMPLES or k.startswith("TEST_"): t[k] = v = simple(v)
        if (k in SIMPLES or k.startswith("TEST_")) and not v.isascii(): erreur(f"{cle}.txt: {k} can only have ASCII letters")
        if [f for f in formes(v) if f != "%%"] != [f for f in formes(base[k]) if f != "%%"]: erreur(f"{cle}.txt: {k}: the same % as in English, in the same order: {base[k]!r}")
        if k in LONGS:
            if len(v.split("|")) != LONGS[k]: erreur(f"{cle}.txt: {k}: {LONGS[k]} names expected")
        elif len(v.encode()) > MAX: erreur(f"{cle}.txt: {k}: {len(v.encode())} bytes, {MAX} at most")
    tables.append({k: t.get(k, v) for k, v in base.items()})
    if "--manque" in sys.argv: print(cle, "in English:", " ".join(k for k in base if k not in t) or "-")

# The icons' names (tuiles.h) and their drawings (donnees.bin) are made one after the other: with an old one of the two, the player finds
# no letters at all. So nothing gets built then.
ui = R / "firmware/ui"
noms, faits = (ui / "tuiles.h").read_text(), (ui / "donnees.bin").read_bytes()[4:6]
voulus = tuple(len(re.findall(rf"\b{p}_[A-Z0-9_]+\b", noms[:re.search(rf"\b{p}_N\b", noms).start()])) for p in ("TU", "PT"))
if voulus != tuple(faits): erreur(f"tuiles.h has {voulus} icons and donnees.bin {tuple(faits)}: make donnees.bin again (donnees.py)")

ou, place = {}, 4                                   # (4: the layout's signature)
for k in base:
    ou[k] = place; place += max(len(t[k].encode()) for t in tables) + 1
place = (place + 3) & ~3
signe = zlib.crc32(repr(sorted(ou.items())).encode())
def ecrit(p, b):
    if not p.exists() or p.read_bytes() != b: p.write_bytes(b)
SORTIE.mkdir(parents=True, exist_ok=True)
for (cle, _), t in zip(LANGUES, tables):
    b = bytearray(place); b[:4] = signe.to_bytes(4, "little")
    for k, v in t.items(): v = v.encode(); b[ou[k]:ou[k] + len(v)] = v
    ecrit(SORTIE / f"m_{cle}.bin", bytes(b))
h = ["/* Made by tools/langues.py from firmware/ui/langues: don't edit. */", "#ifndef ENCORE_MOTS_H", "#define ENCORE_MOTS_H",
     f"#define MOTS_SIGNE 0x{signe:08X}u", f"#define MOTS_N {place}u",
     "enum { " + ", ".join(f"LG_{c.upper()}" for c, _ in LANGUES) + ", LG_N };",
     "#define LANGUES_CLES { " + ", ".join(f'"{c}"' for c, _ in LANGUES) + " }", "#define LANGUES_NOMS { " + ", ".join(f'"{n}"' for _, n in LANGUES) + " }"]
h += [f"#define MOT_{k} (MOTS + {o})" for k, o in ou.items()] + ["#endif", ""]
ecrit(SORTIE / "mots.h", "\n".join(h).encode())
if "--manque" in sys.argv: print(place, "bytes a language")
print("ok")
