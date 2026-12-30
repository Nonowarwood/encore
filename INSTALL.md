# Installing ENcore

[En français](INSTALLATION.md)

Read this from start to end before you begin. It takes about fifteen minutes. A failed install can leave the player with
a black screen, and nobody but you is responsible for yours.

## Before you start

1. **Check your model.** Plug the player into a computer and look at the size of its own drive: about 512 MB, or about
   8 GB. ENcore 1.3 is for the 512 MB model: nobody has tried it on an 8 GB one yet.
2. **Check your version**, in the player's settings. ENcore has been installed over official versions older than
   5.0.0, and one user runs it over 5.1.0. With 5.0.0, one user reports that it refuses other firmwares; another got
   through by formatting the player's memory first.
3. **Copy what's in the player's own memory** to your computer. The install can erase it. Your microSD card isn't touched.
4. **Keep a way back.** Download the official firmware for your model from
   [FiiO's support site](https://fiiosupport.freshdesk.com/support/solutions/articles/69000869715-how-to-update-the-firmware-for-echo-mini-).
5. **Charge the battery**, and keep a paperclip nearby for the reset hole.

## 1. Your album covers

Put your microSD card in the computer and open ENcore Studio in Chrome, Edge or Brave: `ENcore Studio.html` from the
folder you downloaded, or [the same page online](https://nonowarwood.github.io/encore/studio/). Brave needs one setting
changed first, and the page shows you how. In **Library**, open the card: the page writes one small picture file next to
each album. Your music isn't changed. An album without a picture waits in **Covers**, where you can choose one.

You can skip this and do it later: everything works without it, but the covers stay grey.

## 2. The file

1. Plug the player in and choose **USB drive** on its screen.
2. Copy the firmware to the top of the player's own memory, not into a folder: `MINIV898.IMG`. Don't
   rename it.
3. If that memory has been used a lot, erase it first (FAT32, or "MS-DOS (FAT)" on a Mac). The file has to be in one
   piece, and an empty memory makes sure it is. Check twice that you're erasing the player and not another drive.

## 3. Install

1. Eject the player, unplug it and **take the microSD card out**.
2. Turn it off, then on. The update starts by itself. If it doesn't, look for the firmware update in the player's settings.
3. **Don't turn anything off** until it says it's done.
4. Put the card back. **Hold the power key for a second** to turn ENcore on. The first time, it goes through your music,
   which takes a minute or so.

## 4. Your language

ENcore starts in English. For French, Spanish, Korean or Japanese, press **Menu**, open **Settings** and go to **Language**,
the globe. It's the last tile, so it's also one step back from the first. It changes right away, and you can change it
again whenever you like.

## The keys

The two volume keys are the **rocker**. The full list is on the player: Settings, Keys, What each key does.

| | While a song plays | In a list |
|---|---|---|
| Rocker | Next, previous song | Move |
| Rocker, held | Volume | Letter by letter |
| Play | Pause | Open |
| Play, held | Add to favorites | Favorite, or play it all |
| Menu | Lyrics | The menu |
| Menu, held | Options | Options |
| Back | The last screen. Held: your albums | The same |
| Power | Screen off. Held: turn off, or lock the keys | The same |

## ENcore Studio, once it's installed

Plug the player in and choose **USB drive** on its screen. The computer then sees two drives: your microSD card, and the
player's own memory, usually called ECHO MINI.

- **Library** shows the albums on your card. **Add music** puts new songs in the right artist and album folders and makes
  their covers. When a file doesn't say what it is, the page guesses from its name, and you can correct it first. Nothing
  already on the card is written over.
- **Journal** shows what you've played, day by day. Choose the player's own memory.
- **Wallpapers** turns any picture into a wallpaper and saves it to the player's own memory. Then on the player:
  Settings, Display, Wallpaper.

Eject both drives before you unplug.

## Updating

Copy the new file the same way and eject. ENcore offers to install it and shows the start of its fingerprint: compare
it with the first line of `SHA256.txt`. Your settings, your journal and your wallpapers stay. If you had ENcore 1.0 in
French, the menus come back in English: choose French in Settings, Language.

## Going back to the official firmware

Copy the official file to the player's own memory, then Settings, System, Look for an update.

## If something goes wrong

- **ENcore crashes or doesn't get further.** At the next start it opens a **Recovery** menu by itself. You can also open
  it by holding VOL+ while you turn the player on. From there, copy a firmware over the cable and install it.
- **The screen stays black.** Press the reset hole with the paperclip and start again. If it's still black, the
  processor has its own way in over the cable that no firmware can break. You need a computer and some patience:
  [the method, on Linux](docs/DEBRICK-LINUX.md), and
  [someone who did it from a Mac](https://github.com/TheMVS/snowsky-echo-mini-recovery). The people we know of who did it
  had the 8 GB model.
