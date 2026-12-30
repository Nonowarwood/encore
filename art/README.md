# The letters and the icons

These scripts make the three data files the interface needs. The files are already in `firmware/ui`, so you only need this
to change a font, a letter or an icon.

| Run | Makes | Needs |
|---|---|---|
| `node art/glyphes.mjs` | `art/cuit/tuiles.json`, `firmware/ui/tuiles.h`: the icons, drawn in `dessins.mjs` | Node, Playwright and its Chromium |
| `python3 art/donnees.py` | `firmware/ui/donnees.bin`: icons, Latin letters, Vietnamese tones | Pillow, fontTools, brotli, `NotoSans.ttf` |
| `python3 art/monde.py` | `firmware/ui/monde.bin`: every other alphabet (Telugu syllables: `telougou.py`) | Pillow, fontTools, uharfbuzz, freetype-py, the Noto fonts |

Sora and Figtree are in `fonts/`. The Noto fonts are too large to keep here: put these files in `fonts/noto/`.

- `NotoSans.ttf` (2.015, variable): https://github.com/notofonts/latin-greek-cyrillic
- `NotoSansThai.ttf` (2.002, variable): https://github.com/notofonts/thai
- `NotoSansTelugu.ttf` (variable, from Google Fonts): https://github.com/notofonts/telugu
- `NotoSansSymbols2.ttf` (2.008): https://github.com/notofonts/symbols
- `NotoSansCJKjp-Medium.otf` and `NotoSansCJKjp-Bold.otf` (2.004): https://github.com/notofonts/noto-cjk

All of them are under the SIL Open Font License 1.1 (`licenses/`).
