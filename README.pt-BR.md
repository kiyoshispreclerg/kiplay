# Kiplay

[English](README.md) · **Português**

Player de áudio e vídeo leve para o KiDesktop, em C + GTK2. Junta as
playlists em abas do Audacious com a configuração do SMPlayer, toca vídeo
por um programa externo (mpv ou MPlayer) e música num motor próprio e
pequeno.

<table align="center"><tr><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_083942.png" width="100%" alt="Legendas do YouTube com estilo, animadas sobre o vídeo"><br><sub>Legendas do YouTube com estilo, animadas sobre o vídeo</sub></td><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_083726.png" width="100%" alt="Chat de live gravado ao lado do vídeo"><br><sub>Chat de live gravado ao lado do vídeo</sub></td><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_082703.png" width="100%" alt="Vídeo 360º do Youtube"><br><sub>Vídeo 360º do Youtube</sub></td></tr></table>
<table align="center"><tr><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_084314.png" width="100%" alt="Playlists em abas"><br><sub>Playlists em abas</sub></td><td align="center" width="30%"><img src="docs/img/Screenshot_20261230_082803.png" width="100%" alt="Janela mínima"><br><sub>Janela mínima</sub></td></tr></table>

## Instalar

Baixe o `.deb` da sua distro na
[página de Releases](https://github.com/kiyoshispreclerg/kiplay/releases)
(há para Ubuntu 22.04, 24.04 e 26.04, e Devuan daedalus e excalibur; amd64) e
instale com o `apt`, que traz as bibliotecas de que ele precisa, mais o
`mpv` e o `curl` (pacotes recomendados; vídeo precisa do mpv ou do MPlayer,
música toca sem eles):

```sh
sudo apt install ./kiplay_<versão>-1_<distro>_amd64.deb
```

Há também um AppImage (`kiplay-<versão>-x86_64.AppImage`) que roda sem
instalar nada: `chmod +x` e execute. Ele leva as bibliotecas junto (libav*
inclusive), mas ainda precisa das bibliotecas X11, ALSA, harfbuzz e
fontconfig do sistema, e usa o mpv e o curl do sistema.

Para baixar legendas do YouTube, aponte `[tools] ytdlp` para um binário do
yt-dlp (veja [uso](docs/uso.pt-BR.md)). Para desinstalar: `sudo apt remove kiplay`.

## Mais

- [Estado, uso, configuração e compilação](docs/uso.pt-BR.md)
- [Plano](PLANO.md) e [comparação com o Audacious](docs/BENCH.md)

## Licença

GPL-3.0-or-later.
