# Kiplay

**English** · [Português](README.pt-BR.md)

A lightweight audio and video player for KiDesktop, in C + GTK2. It
combines Audacious's tabbed playlists with SMPlayer's configurability,
plays video through an external program (mpv or MPlayer) and music through
its own small engine.

<table align="center"><tr><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_083942.png" width="100%" alt="Styled, animated YouTube captions over the video"><br><sub>Styled, animated YouTube captions over the video</sub></td><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_083726.png" width="100%" alt="Recorded live chat beside the video"><br><sub>Recorded live chat beside the video</sub></td><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_082703.png" width="100%" alt="360º Youtube video"><br><sub>360º Youtube video</sub></td></tr></table>
<table align="center"><tr><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_084314.png" width="100%" alt="Tabbed playlists"><br><sub>Tabbed playlists</sub></td><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_082803.png" width="100%" alt="Minimal window"><br><sub>Minimal window</sub></td></tr></table>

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
(see [usage](docs/usage.md)). Uninstall with `sudo apt remove kiplay`.

## More

- [Status, usage, configuration and build](docs/usage.md)
- [Plan](PLANO.md) and [comparison with Audacious](docs/BENCH.md) (both in Portuguese)

## License

GPL-3.0-or-later.
