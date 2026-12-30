# Kiplay

**English** · [Português](README.pt-BR.md)

A lightweight audio and video player for KiDesktop, in C + GTK2. It
combines Audacious's tabbed playlists with SMPlayer's configurability,
plays video through an external program (mpv or MPlayer) and music through
its own small engine.

- YouTube captions with their styling, positioning and animation
  (srv3/json3);
- recorded live chat (`live_chat.json`), beside the video or flying across
  it (danmaku);
- Youtube 360º videos;
- ordinary subtitles (srt, ass, vtt...).

<p align="center">
  <img src="docs/img/Screenshot_20261230_083942.png" width="30%" alt="Styled, animated YouTube captions over the video">
  <img src="docs/img/Screenshot_20261230_083726.png" width="30%" alt="Recorded live chat beside the video">
  <img src="docs/img/Screenshot_20261230_082703.png" width="30%" alt="360º Youtube video">
</p>
<p align="center">
  <img src="docs/img/Screenshot_20261230_084314.png" width="30%" alt="Tabbed playlists">
  <img src="docs/img/Screenshot_20261230_082803.png" width="30%" alt="Minimal window">
</p>

**Status:** in development, phase 6: already an everyday player (video
through mpv, music through its own `kiplay-audio` engine with gapless and
NSF/SPC/GBS/VGM game music, Master System FM included, with the names and
lengths from the `.m3u` beside it, and MIDI with a SoundFont of your choice; tabbed playlists with tags, a play queue,
search, drag to reorder, m3u/pls import and export; configurable layout;
tabbed preferences, editable shortcuts, resume where it stopped, audio
and subtitle tracks, MPRIS, tray icon, compact mode; YouTube captions with
their style and position, as on the site; recorded live chat in a panel
beside the video). Chat as danmaku doesn't exist yet. See
the [plan](PLANO.md) and the [comparison with Audacious](docs/BENCH.md)
(both in Portuguese).

## Install

Download the `.deb` for your distro from the
[Releases page](https://github.com/kiyoshispreclerg/kiplay/releases)
(available for Ubuntu 22.04, 24.04 and 26.04, and Devuan daedalus and
excalibur; amd64) and install it with `apt`, which pulls in the libraries it needs,
plus `mpv` and `curl` (recommended packages; video needs mpv or MPlayer,
music plays without them):

```sh
sudo apt install ./kiplay_<version>-1_<distro>_amd64.deb
```

There is also an AppImage (`kiplay-<version>-x86_64.AppImage`) that runs
without installing anything: `chmod +x` it and run it. It bundles the
libraries (libav* included) but still needs the system's X11, ALSA,
harfbuzz and fontconfig libraries, and uses the mpv and curl of the system.

To download YouTube subtitles, point `[tools] ytdlp` at a yt-dlp binary
(see Usage). Uninstall with `sudo apt remove kiplay`.

## Usage

```sh
kiplay                      # opens the window
kiplay video.mkv song.mp3   # adds to the playlist on screen and plays the first
kiplay ~/Music/Album        # folders go in whole, by name
kiplay -e *.mp3             # only adds (enqueues)
kiplay -n ~/Music/Album     # into a new playlist (new tab)
```

With Kiplay open, `kiplay FILE` sends the file to the existing window.
After `make install` it shows up in "Open with" for audio and video types,
and the file manager menu gets "Add to Kiplay playlist" (the current one,
without playing) and "Add to new Kiplay playlist", the latter for folders
too. Preferences → General can also make opening a file bring the
sequential files from its folder (ep01, ep02, ep03) into the playlist,
in number order, with the file opened playing.

| Key | Does |
|---|---|
| Space, media key | play / pause |
| ← / → | back / forward 5 s (Shift: 1 min) |
| Ctrl+← / Ctrl+→, < / > | previous / next track |
| + / −, M | volume, mute |
| F, F11, double click on the video | fullscreen, for video only: audio alone never goes fullscreen, and an audio track after a fullscreen video leaves it (Esc leaves; the control bar shows when the mouse moves near its edge, at the bottom or top) |
| Ctrl+C | compact mode: only the video and the controls |
| Ctrl+L | show/hide the playlists (also the button on the control bar) |
| # , J, V | next audio track, next subtitle, show/hide subtitles |
| Ctrl++ / Ctrl+−, X / Z | audio delay, subtitle delay (100 ms) |
| A | next aspect ratio (4:3, 16:9...) |
| 3 | 360° video on/off (drag on the video to look around, Ctrl+wheel zooms) |
| Enter, double click on the list | plays the track |
| Double click on a tab | plays that playlist from the track it was at |
| Del | removes from the playlist |
| Q | queues (or unqueues); the queue plays before the rest |
| Ctrl+X, Ctrl+Ins, Ctrl+V | cut, copy and paste files in the playlist (Shift+Del and Shift+Ins too) |
| Ctrl+J | jump to file: search the playlist on screen |
| Ctrl+F | search panel beside the playlists: tracks of all playlists; double click plays and shows its tab, right click opens the playlist row menu, hovering shows what the file is; Esc closes |
| Ctrl+M, Ctrl+R, Ctrl+S | stop after this track, repeat, shuffle |
| Alt+↑ / Alt+↓, drag | moves the selected tracks |
| Ctrl+O, Ctrl+Shift+O | add files, add folder |
| Ctrl+T, F2, Ctrl+W | new playlist, properties (name, type), close |
| Ctrl+P | preferences |
| Alt+1..9 | goes to that playlist |

Shortcuts are changed in Options → Preferences → Shortcuts (up to two
keys per command). A right click on the video or the control bar opens a
menu with the essentials (handy in compact mode and fullscreen), including the audio and subtitle tracks of the video. A right click on a playlist row: play, queue, cut/copy/paste, remove, open the file's folder and split into tracks.

**YouTube subtitles:** if a video's name ends with its ID in square brackets
(`Title [dQw4w9WgXcQ].mp4`, as yt-dlp writes it), the Subtitles menu and the
right click on the video offer "Download subtitles from YouTube...": Kiplay
asks yt-dlp whether the video exists and which languages it has (the uploaded
ones and the automatic captions in the video's language), downloads the chosen
ones next to the file (in the styled format) and loads them at once. The
yt-dlp path is in Options → Preferences → Advanced (`[tools] ytdlp`).

**Downloading with yt-dlp:** File → Download... takes one or more links
(spaces or lines apart), the destination folder and yt-dlp's usual options:
video quality, audio only (m4a, mp3, opus...), file name template (ready-made
ones for playlists and long titles; the default is `Title [ID].ext`, which the
subtitle download above understands), subtitles, thumbnail, playlist items
(`1:3`, `1,2,5`) and extra arguments. The command that will run is shown as
you choose. The window does not block the main one, which stays usable
while it is open and while a download runs. While it runs the choices are
locked and a progress bar follows
yt-dlp's output (item N of M in a playlist). Closing the window only
hides it: the download goes on, and reopening shows it as it is;
cancelling is its own button. It can
add each downloaded file to a playlist as it lands: the visible one, another
by name, or a new one made by the first file. A run also shows as a job in
the desktop's job server (xispanel, Plasma) when there is one, with its
cancel button cancelling the download. The choices
are remembered in `[download]`; the yt-dlp path is the same `[tools] ytdlp`.

**Splitting into tracks:** right click on a track → "Split into tracks..."
cuts one audio file (an album in one file, a DJ set, a live show) into
several. You type one time per line, as video descriptions mark chapters
(`0:00 Intro`, `[12:34] Title`, `1:02:03 - Title`; a list of lengths such
as `Title (3:45)` that adds up to the file's length works too); the text
starts with the file's own chapters, or those of the yt-dlp `.info.json` or
`.description` beside it. Whatever comes before the first time is a track
too. A list shows each track with its tags, and its ▶ button plays the
original from where that track starts, to check the cut. Tags: from the
text (as the title, the artist or the album, or "Artist - Title" for both),
the original's, or typed one by one in the list; the rest of the
original's tags, the cover included, go along, with the track number. The
files go next to the original (or in a new folder named after it) as
`01 - Title.ext`, and can take its place in the playlist. Nothing is
re-encoded where that would cost quality: lossy formats (MP3, AAC, Opus,
Vorbis) are cut by copying their packets, so each cut lands within some
25 ms of its time; lossless ones (FLAC, WAV, ALAC, WavPack) are cut on the
exact sample. The original is never changed and an existing file is never
replaced. Videos, game music and MIDI can't be split.

**Status line:** the playing track on the left — what the file is
(`▶ MP3 · joint stereo · 44.1 kHz · 320 kbps`, `MP4 · H.264 1920×1080 ·
23.976 fps · AAC stereo · 48 kHz · 192 kbps`, `MIDI · 16 tracks`),
or the selected track when nothing plays; hovering a playlist row
shows its tags, file name and the same in a popup that stays while the
mouse moves within that row and goes away as soon as it leaves it, and
a file that is not there says so in red. The playlist's track count and total time are
on the right, with the selection's count and total after them when
several rows are selected.

**Heat bar:** Preferences → Audio can show the music itself instead of
the seek bar while audio plays: a column per slice of the song, height
by peak and colour by loudness, quiet blue to loud red, the part heard
bright. Click or drag to seek. It can also show in track tooltips,
and for a video in an audio-only playlist it is the sound that shows.
Each song is scanned once, lazily in the background, and cached.
In a narrow window the seek or heat bar moves to a row of its own
under the buttons, so the window can shrink to a small player;
Preferences → Interface can keep it below at any window size. The
window title shows the playing track's title, and the same tab can
add its artist and album, joined with " - ".

**360° video:** Video → 360° video (key `3`) wraps an equirectangular
video around you; Video → 360° cubemap does the same for YouTube's mesh
(equi-angular cubemap) downloads, whose faces do not line up as
equirectangular: drag on the video to look around (the view chases the
mouse smoothly; Preferences → Video can turn that off and set how
slowly it catches up), Ctrl+wheel zooms,
Video → Reset 360° view goes back to the front. It is drawn by mpv's GPU
renderer, so it costs a pass at the window's size on top of decoding the
video itself; Preferences → Video → 360° resolution renders that pass
smaller (50% is a quarter of the work) and stretches it, for weaker
graphics cards. It needs mpv with the gpu/gpu-next output (not MPlayer, not
`vo = xv`). The choice is remembered for the file, like the aspect ratio.

Kiplay remembers, for each video, where it stopped, the audio and
subtitle tracks chosen, the delays and the aspect ratio (in
`~/.local/share/kiplay/files/`), and goes on from there next time.
Preferences → General extends this to music or turns it off.

The columns (number, queue position, artist, album, length, path) are under View →
Playlist columns, or right-click a column header and check them there. Tags are read in the background, in a separate process,
and kept in the playlist.

A playlist's type (right-click its tab → Properties, or F2) is "Mixed" or
"Audio only". In an audio-only playlist everything plays on the light
music engine, videos too (just their sound: a few MB of memory and almost
no CPU, even for a big file), and a video you open while it is the current
playlist goes to the next mixed playlist (a new one if there is none), and
that playlist comes to the front with the video selected, as it plays.

Kiplay shows up to the desktop through MPRIS (media keys, applets,
kikarinhas) and can have a tray icon.

Settings live in `~/.config/kiplay/kiplay.ini`, which the preferences
dialog writes and which can also be edited by hand (comments are kept;
only what differs from the default is written):

```ini
[mpv]
# the program, or its full path
program = mpv
# true: also reads your ~/.config/mpv/mpv.conf
use_config = false
# extra options, as in SMPlayer
extra = --deband

[mplayer]
program = mplayer
use_config = false
extra = -framedrop
# MPlayer's own -vo / -ao names (mpv's [video] vo and [audio] ao don't apply)
vo = xv
ao = pulse

[tools]
# yt-dlp (the Linux binary), to download YouTube subtitles; empty: looked up in PATH
ytdlp = ~/Downloads/yt-dlp_linux

[video]
# mpv (default, everything) or mplayer (slave mode: no tracks menu, no
# gapless, no chat drawn over a fullscreen video; subtitle files next to the
# video, YouTube's styled ones included, do show). Without a runnable mpv,
# MPlayer is used anyway (with a warning) if it is installed
backend = mpv
hwdec = auto-safe

[subtitles]
languages = pt-BR,pt,en
font_size = 48

[playback]
# auto: music on kiplay-audio (light, gapless); mpv: everything on mpv
engine = auto
# kiplay-audio's output: default (PulseAudio/PipeWire, or ALSA when there's
# no server) or an ALSA device (hw:0, null...)
device = default

[files]
# off, video or all: resume where it stopped
resume = video

[shortcuts]
# keys in GTK's format; empty: none
next = <Control>Right,greater
mute =
```

(Comments only on lines of their own: after a value, the `#` would be
part of it.)

The settings and the playlists (`~/.config/kiplay/playlists/`) are written
so that a power cut cannot leave them empty: first to a `.tmp` file, flushed
to the disk, then renamed over the old one. The previous version stays next
to it as `kiplay.ini.backup` (`N.m3u8.backup` for a playlist), and is read
instead when the file is missing, empty or zeroed. A file you broke by
hand is not replaced by the backup. To reset by deleting a file, delete its
`.backup` too, or the old content comes back.

To download a video with captions in the right format:

```sh
yt-dlp --write-subs --sub-langs all,live_chat --sub-format srv3/json3/best URL
```

yt-dlp's default format is vtt, which loses positions, colors and sizes.

Kiplay finds the files next to the video by name (`Title [ID].mp4` →
`Title [ID].ko.srv3`, `.json3`, `.vtt`, `.srt`, `.ass`...). For each
language the srv3 (or json3) wins over the plain ones: it is converted to
ASS (in `~/.cache/kiplay/subs`) and shows in the Subtitles menu as "YouTube
style". The language is picked from the `[subtitles] languages` list. To
convert by hand, for another player:

```sh
kiplay --convert "Title [ID].ko.srv3" > ko.ass
```

The recorded chat (`Title [ID].live_chat.json`, which yt-dlp saves with
`--sub-langs live_chat`) shows in a panel beside the video, following the
video's time and starting over at every seek: messages with the channel's
emoji and avatars (downloaded once with `curl` into `~/.cache/kiplay/chat`, with a clear-cache button in Preferences → Chat),
Super Chats and new members as colored cards, names in gold/blue/green for
the channel, moderators and members. View → Chat (key `c`; in fullscreen mpv itself draws the chat right of the video); Preferences →
Chat: width and a filter ("Super Chats and members only").

In `[subtitles]`, `youtube_edge = strong` swaps YouTube's thin outline for a
thick, blurred one that is easier to read; `auto = no` turns the search off.

## Build

Needs GTK 2, GLib, ALSA, zlib, a C++ compiler and the FFmpeg
libraries (libavformat, libavcodec, libswresample), with their `-dev`
packages. libpulse (`libpulse-dev`) is optional but recommended: `make` uses
it when the headers are found; otherwise it prints a note and builds with
ALSA only (`make PULSE=0` forces that, `make PULSE=1` requires PulseAudio). Game music
uses a copy of [Game_Music_Emu](https://github.com/libgme/game-music-emu)
in `vendor/gme` (LGPL-2.1-or-later). MIDI uses
[TinySoundFont and TinyMidiLoader](https://github.com/schellingb/TinySoundFont)
in `vendor/tsf` (MIT and zlib) and needs a General MIDI SoundFont (`.sf2`):
set the file in Options → Preferences → Audio; empty, the first one found in
`/usr/share/sounds/sf2` is used (the small TimGM6mb before the others). It is
kept in memory, at twice the file's size, only while a MIDI plays. There is
no reverb or chorus.

```sh
make
make test
make run             # runs from build/, with the translations
sudo make install    # into /usr/local
```

## License

GPL-3.0-or-later.
