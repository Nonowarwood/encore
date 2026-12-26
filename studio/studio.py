"""ENcore Studio en un seul fichier : la page (studio/studio.html), ses polices et les calques de l'interface dedans.

  python3 studio.py [sortie.html]"""
import base64, json, sys
from pathlib import Path

ICI = Path(__file__).resolve().parent.parent
POLICES = next(d for d in (ICI / "sources", ICI / "art/fonts") if d.exists())
b64 = lambda p: base64.b64encode(p.read_bytes()).decode()
police = lambda nom, f, plage="": f'@font-face {{ font-family: {nom}; src: url(data:font/woff2;base64,{b64(POLICES / f)}) format("woff2"); font-weight: 300 900;{plage} }}'
EXT = " unicode-range: U+0100-02AF, U+1E00-1EFF;"
page = (ICI / "studio/studio.html").read_text()
page = page.replace("/*FONTS*/", "\n".join([police("Sora", "sora-latin-wght-normal.woff2"), police("Sora", "sora-latin-ext-wght-normal.woff2", EXT),
                                            police("Figtree", "figtree-latin-wght-normal.woff2"), police("Figtree", "figtree-latin-ext-wght-normal.woff2", EXT)]))
page = page.replace("/*LAYERS*/{}", json.dumps({p.stem: f"data:image/png;base64,{b64(p)}" for p in sorted((ICI / "studio/images").glob("*.png"))}))
sortie = Path(sys.argv[1]) if len(sys.argv) > 1 else ICI / "studio/ENcore Studio.html"
sortie.parent.mkdir(parents=True, exist_ok=True)
sortie.write_text(page)
print(sortie, len(page) // 1024, "Ko")
