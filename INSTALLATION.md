# Installer ENcore

[In English](INSTALL.md)

Lis tout avant de commencer. Il faut environ un quart d'heure. Une installation ratée peut laisser l'appareil sur un
écran noir, et tu le fais à tes risques.

## Avant de commencer

1. **Vérifie ton modèle.** Branche l'appareil à un ordinateur et regarde la taille de sa propre mémoire : environ 512 Mo,
   ou environ 8 Go. ENcore 1.3 est pour le modèle 512 Mo : personne ne l'a encore essayé sur un 8 Go.
2. **Vérifie ta version**, dans les réglages. ENcore a été installé par-dessus des versions officielles plus anciennes
   que la 5.0.0, et un utilisateur s'en sert par-dessus la 5.1.0. Avec la 5.0.0, un utilisateur signale qu'elle refuse
   les autres firmwares ; un autre y est arrivé en formatant d'abord la mémoire de l'appareil.
3. **Copie sur ton ordinateur ce que contient la mémoire de l'appareil.** L'installation peut l'effacer. La microSD, elle,
   n'est pas touchée.
4. **Garde un moyen de revenir.** Télécharge le firmware officiel de ton modèle sur
   [le site d'assistance de FiiO](https://fiiosupport.freshdesk.com/support/solutions/articles/69000869715-how-to-update-the-firmware-for-echo-mini-).
5. **Charge la batterie**, et garde un trombone à portée de main pour le trou de réinitialisation.

## 1. Tes pochettes

Mets ta microSD dans l'ordinateur et ouvre ENcore Studio avec Chrome, Edge ou Brave : `ENcore Studio.html` dans le dossier
téléchargé, ou [la même page en ligne](https://nonowarwood.github.io/encore/studio/). Dans Brave, il faut d'abord changer
un réglage, et la page te montre comment. Dans **Bibliothèque**, ouvre la carte : la page écrit une petite image à
côté de chaque album. Ta musique n'est pas modifiée. Un album sans image t'attend dans **Pochettes**, où tu peux en
choisir une.

Tu peux le faire plus tard : tout marche sans, mais les pochettes restent grises.

## 2. Le fichier

1. Branche l'appareil et choisis **Disque USB** sur son écran.
2. Copie le firmware tout en haut de la mémoire de l'appareil, pas dans un dossier : `MINIV898.IMG`. Ne le
   renomme pas.
3. Si cette mémoire a beaucoup servi, efface-la d'abord (FAT32, ou « MS-DOS (FAT) » sur un Mac). Le fichier doit être
   d'un seul morceau, et une mémoire vide le garantit. Vérifie bien que tu effaces l'appareil et pas un autre disque.

## 3. L'installation

1. Éjecte l'appareil, débranche-le et **retire la microSD**.
2. Éteins-le et rallume-le. La mise à jour démarre seule. Sinon, cherche la mise à jour du firmware dans les réglages.
3. **N'éteins rien** avant qu'il dise que c'est fini.
4. Remets la carte. **Tiens la touche d'allumage une seconde** pour lancer ENcore. La première fois, il parcourt ta
   musique : compte une minute environ.

## 4. Le français

ENcore démarre en anglais. Appuie sur **Menu**, ouvre **Settings** et va sur **Language**, le globe : c'est la dernière
tuile, donc aussi un cran avant la première. Choisis **Français**. Ça change tout de suite. Il y a aussi l'espagnol, le
coréen et le japonais.

## Les touches

Les deux touches de volume forment la **bascule**. La liste complète est sur l'appareil : Réglages, Touches, À quoi sert
chaque touche.

| | Pendant un titre | Dans une liste |
|---|---|---|
| Bascule | Titre suivant, précédent | Se déplacer |
| Bascule tenue | Le son | De lettre en lettre |
| Lecture | Pause | Ouvrir |
| Lecture tenue | Mettre en favori | Favori, ou tout lire |
| Menu | Les paroles | Le menu |
| Menu tenu | Les options | Les options |
| Retour | L'écran d'avant. Tenu : tes albums | Pareil |
| Allumage | Éteindre l'écran. Tenue : éteindre, ou verrouiller les touches | Pareil |

## ENcore Studio, une fois installé

Branche l'appareil et choisis **Disque USB** sur son écran. L'ordinateur voit alors deux disques : ta microSD, et la
mémoire de l'appareil, en général appelée ECHO MINI.

- **Bibliothèque** montre les albums de ta carte. **Ajouter de la musique** range les nouveaux titres dans le dossier de
  leur artiste et de leur album, et fait leurs pochettes. Quand un fichier ne dit pas ce qu'il est, la page devine son
  nom, et tu peux le corriger avant. Rien de ce qui est déjà sur la carte n'est remplacé.
- **Journal** montre ce que tu as écouté, jour par jour. Choisis la mémoire de l'appareil.
- **Fonds d'écran** transforme n'importe quelle image en fond et l'enregistre dans la mémoire de l'appareil. Ensuite, sur
  l'appareil : Réglages, Affichage, Fond d'écran.

Éjecte les deux disques avant de débrancher.

## Mettre à jour

Copie le nouveau fichier de la même façon et éjecte. ENcore propose de l'installer et montre le début de son empreinte :
compare-la avec la première ligne de `SHA256.txt`. Tes réglages, ton journal et tes fonds d'écran restent. Si tu avais
ENcore 1.0 en français, les menus reviennent en anglais : choisis Français dans Settings, Language.

## Revenir au firmware officiel

Copie le fichier officiel dans la mémoire de l'appareil, puis Réglages, Système, Chercher une mise à jour.

## Si ça se passe mal

- **ENcore plante ou ne va pas plus loin.** Au démarrage suivant, il ouvre seul un menu **Secours**. Tu peux aussi
  l'ouvrir en tenant VOL+ pendant l'allumage. De là, tu copies un firmware par le câble et tu l'installes.
- **L'écran reste noir.** Appuie dans le trou de réinitialisation avec le trombone et recommence. S'il est toujours noir,
  le processeur a sa propre entrée par le câble, qu'aucun firmware ne peut casser. Il faut un ordinateur et de la
  patience : [la méthode, sous Linux](docs/DEBRICK-LINUX.md) (en anglais), et
  [quelqu'un qui l'a fait depuis un Mac](https://github.com/TheMVS/snowsky-echo-mini-recovery). Ceux que nous connaissons
  l'ont fait sur le modèle 8 Go.
