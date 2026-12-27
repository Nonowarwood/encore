// Les dessins des tuiles pour l'appareil : node art/glyphes.mjs
// Des autocollants. Un pixel vaut de 0 à 15 : 0 à 7, le contour qui apparaît ; 8 à 15, du contour vers
// le blanc du dessin (ses détails restent à la couleur du contour). Les tuiles d'avant (Retro, Pastel, Logo) ne gardent
// que le blanc. Les couleurs, elles, se calculent sur l'appareil.
// Rangés serrés, quatre bits à la fois : 0, 7 et 15 sont suivis de leur nombre de répétitions en plus (0 à 15).
import { mkdirSync, writeFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { DESSINS, NOMS } from "./dessins.mjs";
import { chromium } from "playwright";
const ouvrir = () => chromium.launch();

const TAILLES = [50, 36, 20], CONTOUR = { 50: 5.4, 36: 5.4, 20: 5.6 };   // (11 sur 64, moitié dehors)
// En grand (50, et 36 sur les cotes d'une rangee) : seulement celles d'un menu, d'une question ou d'un ecran vide. Les autres n'ont
// que leur mini ; si l'une etait demandee en grand, dessin.c glyphe() agrandirait la mini. (8 Ko rendus aux lettres du monde.)
const MENUS = "encours albums artistes titres favoris explorer journal hasard reglages listes genres annees dossiers son affichage bluetooth usb batterie touches horloge systeme langue bilan".split(" ");
const EN = { 50: new Set([...MENUS, "casque", "file"]), 36: new Set([...MENUS, "alerte", "retirer", "marche"]) };
for (const n of [...EN[50], ...EN[36]]) if (!DESSINS[n]) throw new Error(n);
const svg = (d, t) => {
  const pied = t > 40 ? 3 : t > 30 ? 2 : 1, h = t - pied, k = (t * (t > 30 ? 0.62 : 0.67)) / 50, x = t / 2 - 32 * k, y = h / 2 - 32 * k - (t > 40 ? 1.2 : t > 30 ? 0.8 : 0.4);
  const pose = (q) => `<svg xmlns="http://www.w3.org/2000/svg" width="${t * 8}" height="${t * 8}" viewBox="0 0 ${t} ${t}"><g transform="translate(${x} ${y}) scale(${k})" style="color:#fff" fill="#fff">${q}</g></svg>`;
  return [pose(d.corps), pose((t > 30 ? d.encre : d.mini ?? d.encre) ?? ""), CONTOUR[t] * k * 8];
};
// Les pictogrammes posés sans tuile, chacun à sa taille.
const TRAIT = (d, l) => `<path d="${d}" fill="none" stroke="currentColor" stroke-width="${l}" stroke-linecap="round" stroke-linejoin="round"/>`;
const PETITS = { coeur: [DESSINS.favoris.corps, 14], note: [DESSINS.titres.corps, 17], son: [DESSINS.volume.corps, 14], bluetooth: [DESSINS.bluetooth.corps, 13], cadenas: [DESSINS.cadenas.corps, 13], lune: [DESSINS.lune.corps, 13], eclair: ['<path d="M36 6 14 36H30L26 58 50 26H34Z" stroke="currentColor" stroke-width="3" stroke-linejoin="round"/>', 11], chevron: [TRAIT("M24 14 42 32 24 50", 9), 12], pause: ['<rect x="16" y="12" width="11" height="40" rx="3.500"/><rect x="37" y="12" width="11" height="40" rx="3.500"/>', 40], casque: [DESSINS.casque.corps, 13] };
const petit = (corps, t) => [`<svg xmlns="http://www.w3.org/2000/svg" width="${t * 8}" height="${t * 8}" viewBox="4 4 56 56"><g style="color:#fff" fill="#fff">${corps}</g></svg>`, `<svg xmlns="http://www.w3.org/2000/svg" width="8" height="8" viewBox="0 0 8 8"></svg>`];
const b = await ouvrir(), p = await b.newPage({ viewport: { width: 1000, height: 700 } });
p.on("pageerror", (e) => console.log("ERREUR", e.message));
const vues = await p.evaluate(async (liste) => {
  const cuire = async (s, t, r) => {
    const im = new Image(); im.src = "data:image/svg+xml," + encodeURIComponent(s); await im.decode();
    const N = t * 8, g = Object.assign(document.createElement("canvas"), { width: N, height: N }).getContext("2d"); g.drawImage(im, 0, 0);
    if (r) for (const q of [1, 0.6, 0.3]) for (let i = 0; i < 48; i++) g.drawImage(im, Math.cos(i / 48 * 2 * Math.PI) * r * q, Math.sin(i / 48 * 2 * Math.PI) * r * q);
    const d = g.getImageData(0, 0, N, N).data, a = [];
    for (let y = 0; y < t; y++) for (let x = 0; x < t; x++) { let A = 0; for (let j = 0; j < 8; j++) for (let i = 0; i < 8; i++) A += d[((y * 8 + j) * N + x * 8 + i) * 4 + 3]; a.push(A / 16320); }
    return a;
  };
  const s = [];
  for (const [nom, t, [f, c, r]] of liste) s.push([nom, t, await cuire(f, t), await cuire(c, t), r ? await cuire(f, t, r) : null]);
  return s;
}, [...NOMS.flatMap((n) => TAILLES.map((t) => [n, t, svg(DESSINS[n], t)])), ...Object.entries(PETITS).map(([n, [d, t]]) => [n, t, petit(d, t)])]);
await b.close();

const octets = [], fiches = [];
for (const [nom, t, f, c, o] of vues) {
  if (o && EN[t] && !EN[t].has(nom)) { fiches.push([nom, 0, 0, 0, 0, octets.length]); continue; }
  const v = f.map((q, i) => { if (!o) return Math.round(q * 7); const blanc = q * (1 - c[i]); return blanc > 0.07 && o[i] > 0.9 ? 8 + Math.round(blanc * 7) : Math.round(o[i] * 7); });
  let x0 = t, y0 = t, x1 = 0, y1 = 0;
  v.forEach((q, i) => { if (q) { const x = i % t, y = (i / t) | 0; x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); } });
  const w = x1 - x0 + 1, h = y1 - y0 + 1, off = octets.length, suite = [], brins = [];
  for (let y = y0; y <= y1; y++) for (let x = x0; x <= x1; x++) suite.push(v[y * t + x]);
  if (!o) brins.push(...suite);                            // (les petits restent tels quels)
  else for (let i = 0; i < suite.length;) {
    const q = suite[i]; let n = 1;
    if (q % 8 === 7 || !q) { while (n < 16 && suite[i + n] === q) n++; brins.push(q, n - 1); } else brins.push(q);
    i += n;
  }
  for (let i = 0; i < brins.length; i += 2) octets.push(brins[i] | (brins[i + 1] ?? 0) << 4);
  fiches.push([nom, x0, y0, w, h, off]);
}
const ici = (q) => fileURLToPath(new URL(`../firmware/ui/${q}`, import.meta.url));
const lignes = (l, n) => { const s = []; for (let i = 0; i < l.length; i += n) s.push("    " + l.slice(i, i + n).join(", ") + ","); return s.join("\n"); };
mkdirSync(new URL("cuit/", import.meta.url), { recursive: true });
writeFileSync(new URL("cuit/tuiles.json", import.meta.url), JSON.stringify({ noms: NOMS, petits: Object.keys(PETITS),
  fiches: fiches.map(([, ...f]) => f), px: Buffer.from(octets).toString("base64") }));
writeFileSync(ici("tuiles.h"), `/* Fabrique par art/glyphes.mjs : les dessins des tuiles (50, 36 et 20 pixels, serres : ui/dessin.c glyphe). */
#ifndef CONSOLE_TUILES_H
#define CONSOLE_TUILES_H

#include <stdint.h>

enum {
${NOMS.map((n) => `    TU_${n.toUpperCase()},`).join("\n")}
    TU_N,
    TU_AUCUNE = 255
};
enum { ${Object.keys(PETITS).map((n) => `PT_${n.toUpperCase()}`).join(", ")}, PT_N };   /* sans tuile, a leur taille */
typedef struct { uint8_t x, y, w, h; uint32_t off; } glyphe_tuile_t;
extern const glyphe_tuile_t *g_tuiles, *g_petits;   /* ui/dessin.c d_donnees : trois tailles par tuile */
extern const uint8_t *g_tuiles_px;

#endif
`);
console.log(NOMS.length, "dessins,", Math.round((octets.length + fiches.length * 8) / 1024), "Ko");
