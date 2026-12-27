// Les dessins des tuiles, dans un carré de 64.
// corps : la forme blanche ; encre : ses détails, en creux dans la couleur de la tuile ;
// mini : les mêmes en plus gros traits, pour la tuile de 20 pixels.
export const trait = (d, l) => `<path d="${d}" fill="none" stroke="currentColor" stroke-width="${l}" stroke-linecap="round" stroke-linejoin="round"/>`;
const point = (x, y, r) => `<circle cx="${x}" cy="${y}" r="${r}"/>`;
const bloc = (x, y, w, h, r) => `<rect x="${x}" y="${y}" width="${w}" height="${h}" rx="${r}"/>`;
const forme = (d, l = 2) => `<path d="${d}" stroke="currentColor" stroke-width="${l}" stroke-linejoin="round"/>`;
const rayons = (n, a, b, l, cx = 32, cy = 32) => Array.from({ length: n }, (_, i) => { const t = (i / n) * 2 * Math.PI, c = Math.cos(t), s = Math.sin(t); return trait(`M${(cx + a * c).toFixed(2)} ${(cy + a * s).toFixed(2)} ${(cx + b * c).toFixed(2)} ${(cy + b * s).toFixed(2)}`, l); }).join("");

export const DESSINS = {
  encours: { corps: '<path d="M19 13.500a4 4 0 0 1 6.100-3.400L52 28.500a4.200 4.200 0 0 1 0 7L25.100 53.900A4 4 0 0 1 19 50.500Z" stroke="currentColor" stroke-width="2" stroke-linejoin="round"/>' },
  albums: { corps: '<rect x="8" y="13" width="36" height="38" rx="6"/><circle cx="41" cy="32" r="16"/>', encre: `${trait("M39 14.700a17.400 17.400 0 0 0 0 34.600", 3)}<circle cx="41" cy="32" r="5"/>${trait("M41 21.500a10.500 10.500 0 0 1 10.500 10.500", 3.6)}${trait("M41 42.500a10.500 10.500 0 0 1-10.500-10.500", 3.6)}`, mini: `${trait("M39 12.500a19 19 0 0 0 0 39", 4.6)}<circle cx="42" cy="32" r="5.500"/>` },
  artistes: { corps: '<circle cx="40.500" cy="22.500" r="14"/><path d="M28 25.500 38 35.500 19.500 55 9 44.500Z" stroke="currentColor" stroke-width="2" stroke-linejoin="round"/>', encre: trait("M29.500 21.500 41.500 33.500", 4) + trait("M39 14.500a8 8 0 0 1 8.500 8", 3.6), mini: trait("M28 20 43 35", 5) },
  titres: { corps: '<path d="M21 15.500 53 9v33a9 9 0 1 1-8.500-8.980V21.500L29.500 24.500v24a9 9 0 1 1-8.500-8.980Z" stroke="currentColor" stroke-width="1.500" stroke-linejoin="round"/>' },
  favoris: { corps: '<path d="M32 54C13 42 8 33.500 8 25a12.500 12.500 0 0 1 24-5 12.500 12.500 0 0 1 24 5C56 33.500 51 42 32 54Z"/>', encre: trait("M17 25.500a6 6 0 0 1 4.500-6", 3.8) },
  journal: { corps: '<rect x="14" y="9" width="40" height="46" rx="7"/><rect x="8" y="16" width="13" height="7" rx="3.500"/><rect x="8" y="28.500" width="13" height="7" rx="3.500"/><rect x="8" y="41" width="13" height="7" rx="3.500"/>', encre: trait("M29 21.500H45", 4.6) + trait("M29 32H45", 4.6) + trait("M29 42.500H38", 4.6), mini: trait("M29 25H45", 6) + trait("M29 39.500H45", 6) },
  hasard: { corps: `${trait("M10 45H17C29 45 32 19 44 19H47", 7.5)}${trait("M10 19H17C21 19 24 21.500 26.500 25", 7.5)}${trait("M35.500 39.500C38 43 40.500 45 44 45H47", 7.5)}<path d="M46 9.500 58 19 46 28.500Z" stroke="currentColor" stroke-width="2" stroke-linejoin="round"/><path d="M46 35.500 58 45 46 54.500Z" stroke="currentColor" stroke-width="2" stroke-linejoin="round"/>` },
  // ───── Les suivants ─────
  reglages: { corps: point(32, 32, 16.5) + rayons(8, 14, 21.5, 9.5), encre: point(32, 32, 7), mini: point(32, 32, 7.5) },
  explorer: { corps: point(32, 32, 24), encre: '<path d="M44 20 37.200 37.200 20 44 26.800 26.800Z" stroke="currentColor" stroke-width="2.500" stroke-linejoin="round"/>' },
  listes: { corps: bloc(8, 12, 36, 7.5, 3.75) + bloc(8, 26, 30, 7.5, 3.75) + bloc(8, 40, 18, 7.5, 3.75) + point(38, 47, 8.5) + forme("M42.500 47V25.500L56 22V30.500L46.500 33V47Z", 1.5) },
  genres: { corps: '<path d="M9 15a6 6 0 0 1 6-6h17.500a6 6 0 0 1 4.300 1.800L54.500 28.500a6 6 0 0 1 0 8.500L37 54.500a6 6 0 0 1-8.500 0L10.800 36.800A6 6 0 0 1 9 32.500Z"/>', encre: point(21.5, 21.5, 5) },
  annees: { corps: bloc(9, 13, 46, 42, 8) + bloc(18, 7, 7.5, 14, 3.75) + bloc(38.5, 7, 7.5, 14, 3.75), encre: bloc(16, 28, 8, 7, 2) + bloc(28, 28, 8, 7, 2) + bloc(40, 28, 8, 7, 2) + bloc(16, 40, 8, 7, 2) + bloc(28, 40, 8, 7, 2), mini: bloc(17, 30, 30, 6, 2) + bloc(17, 42, 18, 6, 2) },
  dossiers: { corps: '<path d="M8 18a7 7 0 0 1 7-7h10a5 5 0 0 1 3.700 1.700L33 17.500h16a7 7 0 0 1 7 7V46a7 7 0 0 1-7 7H15a7 7 0 0 1-7-7Z"/>', encre: trait("M9.500 28.500H54.500", 3.4), mini: trait("M9 28.500H55", 4.6) },
  son: { corps: trait("M16 12V52", 6) + trait("M32 12V52", 6) + trait("M48 12V52", 6) + point(16, 39, 8.5) + point(32, 23, 8.5) + point(48, 34, 8.5), encre: point(16, 39, 3.2) + point(32, 23, 3.2) + point(48, 34, 3.2) },
  affichage: { corps: point(32, 32, 12) + rayons(8, 19.5, 24, 6) },
  bluetooth: { corps: trait("M19 21.500 45 43 32 54V10L45 21 19 42.500", 6.5) },
  usb: { corps: trait("M32 16V47", 6) + trait("M32 41 18 33.500V26", 5.5) + trait("M32 35 46 28V22", 5.5) + point(32, 50, 7) + point(18, 24, 5.5) + bloc(41, 14.5, 10.5, 10.5, 2) + forme("M25 17.500 32 7.500 39 17.500Z") },
  batterie: { corps: bloc(6, 18, 46, 28, 8) + bloc(53.5, 26, 5.5, 12, 2.7), encre: bloc(13, 25, 22, 14, 3.5) },
  touches: { corps: bloc(6, 17, 52, 30, 15), encre: trait("M23 25 16 32 23 39", 5) + trait("M41 25 48 32 41 39", 5) },
  horloge: { corps: point(32, 32, 24), encre: trait("M32 18.500V33L41.500 39", 5.4) },
  systeme: { corps: point(32, 32, 24), encre: point(32, 20.5, 4) + trait("M32 31V44.500", 6.5) },
  file: { corps: bloc(8, 12, 44, 8, 4) + bloc(8, 28, 26, 8, 4) + bloc(8, 44, 26, 8, 4) + forme("M42 29 57 40 42 51Z", 3) },
  alerte: { corps: '<path d="M27.500 11.500a5.200 5.200 0 0 1 9 0L57 46.500A5.200 5.200 0 0 1 52.500 54.300h-41A5.200 5.200 0 0 1 7 46.500Z"/>', encre: trait("M32 24V36.500", 6) + point(32, 45.5, 3.6) },
  marche: { corps: trait("M20.500 17.500a19.500 19.500 0 1 0 23 0", 7) + trait("M32 8.500V29", 7) },
  cadenas: { corps: bloc(12, 27, 40, 28, 8) + trait("M20.500 28V20.500a11.500 11.500 0 0 1 23 0V28", 6.5), encre: point(32, 38, 4.6) + trait("M32 40V46.500", 4.6) },
  lune: { corps: '<path d="M52 39.500A22.500 22.500 0 1 1 24.500 12 18 18 0 0 0 52 39.500Z" stroke="currentColor" stroke-width="3" stroke-linejoin="round"/>' },
  ajouter: { corps: point(32, 32, 24), encre: trait("M32 20.500V43.500", 6.5) + trait("M20.500 32H43.500", 6.5) },
  lettre: { corps: trait("M8 52 21 13 34 52", 7) + trait("M13 40H29", 6) + point(47, 43, 10.5) + trait("M56 33.500V52", 6.5), encre: point(47, 43, 4) },
  coche: { corps: point(32, 32, 24), encre: trait("M21 33 29 41 44 24.500", 6.5) },
  repete: { corps: trait("M13 31V27a9 9 0 0 1 9-9H42", 7) + trait("M51 33v4a9 9 0 0 1-9 9H22", 7) + forme("M41 8.500 53 18 41 27.500Z") + forme("M23 36.500 11 46 23 55.500Z") },
  casque: { corps: trait("M12.500 40V33a19.500 19.500 0 0 1 39 0V40", 6.5) + bloc(8, 35, 14, 20, 6) + bloc(42, 35, 14, 20, 6) },
  carte: { corps: '<path d="M13 15a7 7 0 0 1 7-7h16a6 6 0 0 1 4.300 1.800L49.200 18.700A6 6 0 0 1 51 23V49a7 7 0 0 1-7 7H20a7 7 0 0 1-7-7Z"/>', encre: trait("M22.500 16V23.500", 4.6) + trait("M31 16V23.500", 4.6) + trait("M39.500 19V24.500", 4.6) },
  maj: { corps: trait("M32 9V30", 8) + forme("M17.500 28 32 43 46.500 28Z", 4) + bloc(11, 48, 42, 8, 4) },
  suivant: { corps: '<path d="M10 14.500a3.600 3.600 0 0 1 5.500-3L42 29a3.600 3.600 0 0 1 0 6L15.500 52.500A3.600 3.600 0 0 1 10 49.500Z" stroke="currentColor" stroke-width="1.500"/>' + bloc(46, 11, 8.5, 42, 4.2) },
  retirer: { corps: '<path d="M14 23H50L47.300 49.500A7 7 0 0 1 40.300 56H23.700a7 7 0 0 1-7-6.500Z"/>' + bloc(9, 13, 46, 7.5, 3.75) + bloc(23, 7, 18, 9, 4), encre: trait("M26 31.500V46.500", 4.4) + trait("M38 31.500V46.500", 4.4) },
  crayon: { corps: '<path d="M39.500 12.500a5.500 5.500 0 0 1 7.800 0l4.200 4.200a5.500 5.500 0 0 1 0 7.800L24.500 51.500 10 54 12.500 39.500Z" stroke="currentColor" stroke-width="2" stroke-linejoin="round"/>', encre: trait("M34.500 18.500 45.500 29.500", 3.8) },
  avance: { corps: forme("M9 15 30 32 9 49Z", 5) + forme("M33 15 54 32 33 49Z", 5) },
  paroles: { corps: '<path d="M8 18a8 8 0 0 1 8-8H48a8 8 0 0 1 8 8V36a8 8 0 0 1-8 8H32L18.500 55.500V44H16a8 8 0 0 1-8-8Z"/>', encre: trait("M19 22H45", 5) + trait("M19 32H36", 5) },
  puce: { corps: bloc(14, 14, 36, 36, 7) + [21, 32, 43].map((v) => trait(`M${v} 8V56`, 5) + trait(`M8 ${v}H56`, 5)).join(""), encre: bloc(24, 24, 16, 16, 3) },
  volume: { corps: '<path d="M9 26.500a4 4 0 0 1 4-4h8.500L33 11.800a2.800 2.800 0 0 1 4.700 2V50.200a2.800 2.800 0 0 1-4.700 2L21.500 41.500H13a4 4 0 0 1-4-4Z"/>' + trait("M46 23.500a12 12 0 0 1 0 17", 6) },
  langue: { corps: point(32, 32, 24), encre: trait("M9 32H55", 4) + trait("M32 9C19 20 19 44 32 55C45 44 45 20 32 9", 4), mini: trait("M9 32H55", 4.6) + trait("M32 9C18 20 18 44 32 55C46 44 46 20 32 9", 4.6) },
  bilan: { corps: bloc(9, 13, 46, 42, 8) + bloc(18, 7, 7.5, 14, 3.75) + bloc(38.5, 7, 7.5, 14, 3.75), encre: forme("M32.00 26.00L35.06 32.79L42.46 33.60L36.95 38.61L38.47 45.90L32.00 42.20L25.53 45.90L27.05 38.61L21.54 33.60L28.94 32.79Z", 3), mini: forme("M32.00 25.00L35.41 32.31L43.41 33.29L37.52 38.79L39.05 46.71L32.00 42.80L24.95 46.71L26.48 38.79L20.59 33.29L28.59 32.31Z", 3) },
  etoile: { corps: forme("M32.00 10.50L38.47 24.60L53.87 26.39L42.46 36.90L45.52 52.11L32.00 44.50L18.48 52.11L21.54 36.90L10.13 26.39L25.53 24.60Z", 5) },
};
export const NOMS = Object.keys(DESSINS);
