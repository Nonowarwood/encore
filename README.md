# ENcore

**A free firmware for the SNOWSKY Echo Mini that puts your music in front.** Your albums on a shelf, your
pictures behind them, lyrics that follow the song, and a journal of everything
you play. No account, no app, no price.

**[See it, download it and read the guide on its page](https://nonowarwood.github.io/encore/)**, or
[watch the trailer](https://www.youtube.com/watch?v=T_Micvu19JI).

<p>
<img src="images/shelf.png" width="400" alt="The album shelf: the cover you are on, large, with its neighbours on both sides">
<img src="images/playing.png" width="400" alt="A song playing: its cover on the left; its title, artist and progress on the right">
</p>

> ENcore is a fan project. It isn't made, checked or supported by SNOWSKY or FiiO. Installing any firmware can go
> wrong and leave the player with a black screen: read [INSTALL.md](INSTALL.md) from start to end first.

## Which file is mine?

Plug the player into a computer. The size of its own drive, not the microSD card's, tells you which model it is.

- **About 512 MB:** [ENcore 1.3](https://github.com/Nonowarwood/encore/releases/latest/download/ENcore-1.3-512MB.zip). One ZIP for every language,
  with the firmware, ENcore Studio and the guide. Then follow [INSTALL.md](INSTALL.md) ([en français](INSTALLATION.md)).
- **About 8 GB:** not yet. It can be built for that model, but nobody has tried it on one. GILB is made on it.

## What you get

**Your whole library, one thumb.** Flick through your covers, or find a song by artist, album, genre, year, folder or
playlist. Hold the volume rocker in a long list and it jumps from letter to letter.

<p>
<img src="images/genres.png" width="400" alt="The list of genres, with a cover from the chosen one">
<img src="images/letter.png" width="400" alt="Jumping through the songs by first letter: a large letter over the list">
</p>

**Favorites.** Hold ▶ on a song and it's kept. They have their own list.

**Your look.** Four styles for the menu, and any picture you want as the wallpaper.

<p>
<img src="images/menu.png" width="400" alt="The menu: a row of coloured tiles, the chosen one larger">
<img src="images/wallpaper.png" width="400" alt="The shelf over a drawn landscape">
</p>

**Lyrics.** The line being sung, large, with the ones around it. They come from the song's tags or from a `.lrc` file
with the same name next to it.

**The journal.** ENcore writes down what you play, day by day, on the player and nowhere else. It's a plain text file,
`ENCORE/JOURNAL.TXT`, and it's yours. You can also turn it off.

<p>
<img src="images/lyrics.png" width="400" alt="Lyrics: the line being sung in white, the others dimmed">
<img src="images/journal.png" width="400" alt="The journal: a day's songs, with the time each one was played">
</p>

**Recap.** Six cards made from that journal: your month, your top artist, songs and albums, the song you played over and
over, and your busiest hour. Press ▶ on a card and it plays. Menu changes the period: this month, last month, this year
or everything. If 40 songs go by and nobody has touched a key, the journal waits for the next one, so a player left on
all night doesn't count.

**Playlists that fill themselves.** Most played, recently added, not heard for a while, and never played. They're under
Browse, Playlists, above your own.

<p>
<img src="images/recap.png" width="400" alt="Recap: the month's top artist with their cover, and the next two">
<img src="images/lists.png" width="400" alt="The playlists: four that fill themselves, with the covers of the chosen one">
</p>

**Your language, and your music's.** The menus start in English. You can switch them to French, Spanish, Korean or
Japanese on the player: Settings, Language. Titles, artists and lyrics can be in any of the Latin alphabets, Korean,
Japanese, Chinese, Greek, Cyrillic, Thai, Telugu or Vietnamese, with nothing to add. Arabic, Hebrew and the other Indian
scripts aren't there yet.

**And everything a player needs:** gapless, bit-exact playback; FLAC, ALAC, WAV, AIFF, MP3, AAC, Ogg Vorbis, Opus,
WavPack, APE, WMA and DSD; EQ and ReplayGain; Bluetooth earphones; USB DAC for a phone, tablet or computer; a sleep
timer; and the same song, at the same second, when you switch it back on. Most of this comes straight from
[GILB](https://github.com/AlanRSV/GILB), which ENcore is built on.

## ENcore Studio

[One page you open in your browser](https://nonowarwood.github.io/encore/studio/), for everything that's easier with a keyboard. It shows the albums on your card the
way the player sorts them, and adds music to it: each song goes to its artist's and album's folder. When a file doesn't
say what it is, the page guesses from its name and lets you correct it. The player doesn't read the pictures inside your
music files, so the page makes every album's cover too. It turns any picture into a wallpaper while you see it on the
player's screen, and it lets you read your listening journal.

It works offline and sends nothing anywhere. Chrome, Edge and Brave write to the card and the player directly (Brave
needs one setting changed first, and the page shows you how); other browsers give you a ZIP to copy.

## What has been tested

| | |
|---|---|
| Every screen, in the five languages | in the simulator, and on an emulator of the player's processor |
| ENcore on a 512 MB player | on ours, since December 26, 2026 (1.3 since December 30, only a few minutes so far) |
| The Spanish, Korean and Japanese words | **not read by a native speaker yet.** Corrections are welcome, in an issue |
| ENcore on an 8 GB player | **never.** GILB, underneath, is made on that model |
| Installing it over official firmware 5.0.0 or newer | one user runs it over 5.1.0. Another reports that 5.0.0 refuses other firmwares |
| Telugu | drawn like a computer does, **not read by a native speaker yet** |

If you try it, an issue with your model, the version you came from and what happened helps the next person.

## Build it

You need the [Arm GNU toolchain](https://developer.arm.com/downloads/-/arm-gnu-toolchain-downloads) (14.2 here) in your
`PATH`, `make` and Python 3. No official firmware is needed, and none ends up in the files.

```bash
./build.sh                 # both models, in build/
./build.sh 512m            # just one
make -C sim BOARD=512m REVERSE_LISTS=1     # the player in a window (needs SDL2): sim/README.md
```

ENcore's interface is in `firmware/ui`, with its comments in French. `art/` holds the scripts that draw the letters and the
icons, `studio/` the page. `docs/` comes from GILB and ReChord: how the hardware works.

**Correcting a word, or adding a language.** The words are in `firmware/ui/langues`, one text file a language, one
`NAME=text` a line. Change the text after the `=` and build again. For a new language, copy `en.txt`, translate it, and
add a line at the top of `tools/langues.py`. A text you leave out stays in English, and the build tells you when one is
too long.

## Credits

ENcore is the visible part of a lot of work by other people.

- **[GILB](https://github.com/AlanRSV/GILB)** by AlanRSV: the firmware ENcore is a modified version of. It was forked
  from commit `15d3fe5` (December 10, 2026) and changed in December 2026: a new interface, the journal, Recap, wallpapers, the
  Studio, the menus' five languages, the other alphabets, fixes for the microSD card and the USB DAC. Playback, storage,
  Bluetooth and USB are GILB's.
- **ReChord**, which GILB is a fork of, by [dragarok](https://github.com/dragarok/ReChord) and
  [Bruno Moraga](https://github.com/brnomt/ReChord).
- **[RECHO](https://recho.atzkey.workers.dev)** by Atzkey, the first custom firmware for the Echo Mini, which showed it
  could be done. [Support its author](https://ko-fi.com/miauk).
- The decoders and the fonts, with their licences, are in [THIRD_PARTY.md](THIRD_PARTY.md).

ENcore's code and pictures were made with Claude (Anthropic).

## Licence

GPL-3.0, like GILB ([LICENSE](LICENSE)): use it, change it, share it, and keep the source open. The bundled libraries
and fonts keep their own licences. SNOWSKY, FiiO and Echo Mini belong to their owners.
