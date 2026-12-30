# Third-party code and fonts in ENcore

ENcore is licensed under **GPL-3.0** ([LICENSE](LICENSE)), like [GILB](https://github.com/AlanRSV/GILB), which it is a
modified version of. Its images hold the code and fonts below, each under its own licence, all compatible with GPL-3.0.

## Decoders (`firmware/coreb/`)

| Code | Used for | Licence | Licence file |
|---|---|---|---|
| libmad | MP3 | GPL-2.0-or-later | `libmad/COPYING` |
| FAAD2 2.11.4 (libfaad) | AAC, HE-AAC | GPL-2.0-or-later | `faad/COPYING` |
| libdemac (Rockbox) | APE (Monkey's Audio) | GPL-2.0-or-later | `demac/COPYING` |
| libwma, libwmapro (Rockbox, ports of FFmpeg) | WMA v1/v2, WMA Pro | LGPL-2.1-or-later (FFmpeg's files), GPL-2.0-or-later (Rockbox's) | file headers, `wma/README.rechord` |
| FFmpeg n7.1 `wmalosslessdec.c` | WMA Lossless | LGPL-2.1-or-later | file header, `wma/README.rechord` |
| Tremor, libogg (Xiph.Org) | Ogg Vorbis | BSD-3-Clause | `tremor/COPYING`, `ogg/COPYING` |
| libopus 1.5.2, opusfile 0.12 (Xiph.Org and others) | Opus | BSD-3-Clause | `opus/COPYING`, `opus/opusfile/COPYING` |
| WavPack (David Bryant) | WavPack | BSD-3-Clause | `wavpack/COPYING` |
| Apple ALAC | ALAC | Apache-2.0 | `alac/LICENSE` |
| dr_flac (David Reid) | FLAC | public domain or MIT-0 | end of `firmware/player/codecs/dr_flac/dr_flac.h` |

Each directory's `README.rechord` says where its code came from and what was changed.

## Fonts

All under the SIL Open Font License 1.1. ENcore's images hold bitmaps drawn from them; `ENcore Studio.html` holds Sora and
Figtree themselves.

| Font | Used for | Licence file |
|---|---|---|
| Sora (The Sora Project Authors) | titles, tiles, the Studio | `licenses/OFL-Sora.txt` |
| Figtree (The Figtree Project Authors) | everything else in Latin letters, the Studio | `licenses/OFL-Figtree.txt` |
| Noto Sans, Noto Sans Thai, Noto Sans Telugu, Noto Sans Symbols 2 (The Noto Project Authors) | Cyrillic, Greek, Thai, Telugu, symbols, Vietnamese tones, the recovery screens | `licenses/OFL-Noto.txt` |
| Noto Sans CJK (Adobe) | Korean, Japanese, Chinese | `licenses/OFL-NotoCJK.txt` |

## Not included

No official firmware (SNOWSKY, FiiO) and no part of RECHO is in this repository or in ENcore's images.
