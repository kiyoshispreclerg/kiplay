# Kiplay

[English](README.md) · **Português**

Player de áudio e vídeo leve para o KiDesktop, em C + GTK2. Junta as
playlists em abas do Audacious com a configuração do SMPlayer, toca vídeo
por um programa externo (mpv ou MPlayer) e música num motor próprio e
pequeno.

- legendas do YouTube com estilo, posição e animação (srv3/json3);
- chat de live gravado (`live_chat.json`), ao lado do vídeo ou atravessando
  a tela (danmaku);
- vídeos 360º do Youtube;
- as legendas comuns (srt, ass, vtt...).

<p align="center">
  <img src="docs/img/Screenshot_20261230_083942.png" width="30%" alt="Legendas do YouTube com estilo, animadas sobre o vídeo">
  <img src="docs/img/Screenshot_20261230_083726.png" width="30%" alt="Chat de live gravado ao lado do vídeo">
  <img src="docs/img/Screenshot_20261230_082703.png" width="30%" alt="Vídeo 360º do Youtube">
</p>
<p align="center">
  <img src="docs/img/Screenshot_20261230_084314.png" width="30%" alt="Playlists em abas">
  <img src="docs/img/Screenshot_20261230_082803.png" width="30%" alt="Janela mínima">
</p>

**Estado:** em desenvolvimento, fase 6: já é um player de uso diário
(vídeo pelo mpv, música pelo motor próprio `kiplay-audio` com gapless e
música de console NSF/SPC/GBS/VGM, inclusive o FM do Master System, com
os nomes e durações do `.m3u` ao lado, e MIDI com um SoundFont à escolha; playlists em abas com tags, fila,
busca, arrastar para reordenar, importar e exportar m3u/pls; layout
configurável; preferências em abas, atalhos editáveis, continuar de onde
parou, faixas de áudio e legenda, MPRIS, bandeja, modo compacto; legendas
do YouTube com estilo e posição, como no site; chat de live gravado em
painel ao lado do vídeo). O chat em danmaku ainda não existe. Veja o [plano](PLANO.md) e a [comparação com o
Audacious](docs/BENCH.md).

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
yt-dlp (veja Uso). Para desinstalar: `sudo apt remove kiplay`.

## Uso

```sh
kiplay                      # abre a janela
kiplay video.mkv musica.mp3 # adiciona à playlist da tela e toca o primeiro
kiplay ~/Música/Album       # pastas entram inteiras, por nome
kiplay -e *.mp3             # só adiciona (enfileira)
kiplay -n ~/Música/Album    # numa playlist nova (aba nova)
```

Com o Kiplay aberto, `kiplay ARQUIVO` manda o arquivo para a janela que
já existe. Depois do `make install` ele aparece no "Abrir com" dos tipos
de áudio e vídeo, e no menu do gerenciador de arquivos aparecem "Adicionar
à playlist do Kiplay" (a playlist atual, sem tocar) e "Adicionar a nova
playlist do Kiplay", esta também para pastas. Em Preferências → Geral dá
para fazer abrir um arquivo trazer também os arquivos sequenciais da
pasta (ep01, ep02, ep03) para a playlist, em ordem numérica, tocando o
arquivo aberto.

| Tecla | Faz |
|---|---|
| Espaço, tecla de mídia | tocar / pausar |
| ← / → | volta / avança 5 s (Shift: 1 min) |
| Ctrl+← / Ctrl+→, < / > | faixa anterior / próxima |
| + / −, M | volume, mudo |
| F, F11, duplo clique no vídeo | tela cheia, só pra vídeo: áudio sozinho nunca entra, e uma faixa de áudio depois de um vídeo em tela cheia sai dela (Esc sai; a barra de controle aparece ao mexer o mouse perto da borda, embaixo ou no topo) |
| Ctrl+C | modo compacto: só o vídeo e os controles |
| Ctrl+L | mostrar/ocultar as playlists (também o botão na barra de controle) |
| # , J, V | próxima faixa de áudio, próxima legenda, mostrar/esconder legenda |
| Ctrl++ / Ctrl+−, X / Z | atraso do áudio, atraso da legenda (100 ms) |
| A | próxima proporção (4:3, 16:9...) |
| 3 | vídeo 360° liga/desliga (arrastar no vídeo olha em volta, Ctrl+roda dá zoom) |
| Enter, duplo clique na lista | toca a faixa |
| Duplo clique numa aba | toca a playlist da faixa onde estava |
| Del | remove da playlist |
| Q | põe na fila (ou tira); a fila toca antes do resto |
| Ctrl+X, Ctrl+Ins, Ctrl+V | recortar, copiar e colar arquivos na playlist (Shift+Del e Shift+Ins também) |
| Ctrl+J | ir para arquivo: busca na playlist da tela |
| Ctrl+F | painel de busca ao lado das playlists: faixas de todas as playlists; duplo clique toca e mostra a aba, botão direito abre o menu da linha da playlist, passar o mouse mostra o que o arquivo é; Esc fecha |
| Ctrl+M, Ctrl+R, Ctrl+S | parar após esta faixa, repetir, aleatório |
| Alt+↑ / Alt+↓, arrastar | move as faixas selecionadas |
| Ctrl+O, Ctrl+Shift+O | adicionar arquivos, adicionar pasta |
| Ctrl+T, F2, Ctrl+W | nova playlist, propriedades (nome, tipo), fechar |
| Ctrl+P | preferências |
| Alt+1..9 | vai para a playlist |

Os atalhos se trocam em Opções → Preferências → Atalhos (até duas teclas
por comando). Clique direito no vídeo ou na barra de controle abre um menu
com o essencial (útil no modo compacto e na tela cheia), inclusive as faixas de áudio e legendas do vídeo. Clique direito numa faixa da playlist: tocar, pôr na fila, recortar/copiar/colar, remover, abrir a pasta do arquivo e separar em faixas.

**Legendas do YouTube:** se o nome do vídeo termina com o ID entre colchetes
(`Título [dQw4w9WgXcQ].mp4`, como o yt-dlp grava), o menu Legendas e o clique
direito no vídeo oferecem "Baixar legendas do YouTube...": o Kiplay pergunta
ao yt-dlp se o vídeo existe e quais idiomas tem (as enviadas e a automática no
idioma do vídeo), baixa as escolhidas ao lado do arquivo (no formato com estilo)
e já as carrega. O caminho do yt-dlp fica em Opções → Preferências → Avançado
(`[tools] ytdlp`).

**Baixar com o yt-dlp:** Arquivo → Baixar... recebe um ou mais links
(separados por espaço ou linha), a pasta de destino e as opções comuns do
yt-dlp: qualidade do vídeo, só áudio (m4a, mp3, opus...), modelo do nome do
arquivo (há prontos para playlists e títulos longos; o padrão é
`Título [ID].ext`, que o download de legendas acima entende), legendas,
miniatura, itens da playlist (`1:3`, `1,2,5`) e argumentos extras. O comando
que vai rodar aparece conforme você escolhe. A janela não bloqueia a
principal, que continua usável com ela aberta e durante um download.
Enquanto roda, as opções ficam
travadas, uma barra de progresso acompanha a saída do yt-dlp (item N de M numa
playlist) e só o Cancelar funciona. Ele pode adicionar cada arquivo baixado a
uma playlist conforme ele chega: a visível, outra pelo nome, ou uma nova
criada pelo primeiro arquivo. Uma rodada também aparece como job no
servidor de jobs do desktop (xispanel, Plasma), se houver um, e o botão de
cancelar de lá cancela o download. Fechar a janela só esconde ela: o
download continua, e reabrir mostra ele como está; cancelar é um botão
próprio. As escolhas ficam em `[download]`; o
caminho do yt-dlp é o mesmo `[tools] ytdlp`.

**Separar em faixas:** clique direito numa faixa → "Separar em faixas..."
corta um arquivo de áudio (um álbum num arquivo só, um set de DJ, um show)
em vários. Você digita um tempo por linha, como as descrições de vídeos
marcam capítulos (`0:00 Intro`, `[12:34] Título`, `1:02:03 - Título`; uma
lista de durações como `Título (3:45)` que soma a duração do arquivo também
serve); o texto já vem com os capítulos do próprio arquivo, ou os do
`.info.json` ou da `.description` do yt-dlp ao lado. O que vem antes do
primeiro tempo também vira faixa. Uma lista mostra cada faixa com as tags, e
o botão ▶ dela toca o original a partir de onde a faixa começa, para conferir
o corte. Tags: do texto (como título, artista ou álbum, ou "Artista -
Título" para os dois), as do original, ou digitadas uma a uma na lista; o
resto das tags do original, capa inclusive, vai junto, com o número da faixa.
Os arquivos vão ao lado do original (ou numa pasta nova com o nome dele) como
`01 - Título.ext`, e podem tomar o lugar dele na playlist. Nada é
recodificado onde isso custaria qualidade: os formatos com perdas (MP3, AAC,
Opus, Vorbis) são cortados copiando os pacotes, então cada corte cai a uns
25 ms do seu tempo; os sem perdas (FLAC, WAV, ALAC, WavPack) são cortados na
amostra exata. O original nunca é alterado e um arquivo que já existe nunca é
substituído. Vídeos, música de videogame e MIDI não podem ser separados.

**Linha de status:** a faixa tocando à esquerda — o que o arquivo é
(`▶ MP3 · joint stereo · 44.1 kHz · 320 kbps`, `MP4 · H.264 1920×1080 ·
23.976 fps · AAC stereo · 48 kHz · 192 kbps`, `MIDI · 16 tracks`),
ou a selecionada quando nada toca; passar o mouse numa linha da
playlist mostra as tags, o nome do arquivo e o mesmo dela num popup que
fica enquanto o mouse se move dentro daquela linha e some assim que
sai dela, e arquivo que não existe avisa em vermelho. O número de faixas e o tempo total da playlist
ficam à direita, seguidos da contagem e do total da seleção quando
várias linhas estão selecionadas.

**Barra de calor:** em Preferências → Áudio dá para mostrar a própria
música no lugar da barra de progresso enquanto toca áudio: uma coluna
por trecho, altura pelo pico e cor pelo volume, do azul dos trechos
baixos ao vermelho dos altos, com a parte já ouvida acesa. Clique ou
arraste para buscar. Também pode aparecer no tooltip das faixas, e
num vídeo em playlist só-áudio é o som dele que aparece. Cada
música é analisada uma vez, preguiçosamente em segundo plano, e fica
em cache. Numa janela estreita, a barra de progresso ou de calor vai
para uma linha própria abaixo dos botões, e a janela pode encolher
até virar um playerzinho; em Preferências → Interface dá para
mantê-la abaixo em qualquer tamanho de janela. O título da janela
mostra o título da faixa tocando, e a mesma aba pode somar artista e
álbum, juntos com " - ".

**Vídeo 360°:** Vídeo → Vídeo 360° (tecla `3`) enrola um vídeo
equiretangular em volta de você; Vídeo → cubemap 360° faz o mesmo com os
downloads mesh do YouTube (cubemap equiangular), cujas faces não batem
como equiretangular: arrastar no vídeo olha em volta (a vista
persegue o mouse suavemente; dá pra desligar e ajustar o atraso em
Preferências → Vídeo),
Ctrl+roda dá zoom, Vídeo → Restaurar vista 360° volta para a frente. Quem
desenha é o renderizador de GPU do mpv, então custa uma passada no tamanho
da janela além de decodificar o vídeo em si; Preferências → Vídeo →
resolução do 360° desenha essa passada menor (50% é um quarto do trabalho)
e estica, para placas de vídeo mais fracas. Precisa do mpv com a saída
gpu/gpu-next (não o MPlayer, não `vo = xv`). A escolha fica lembrada para
o arquivo, como a proporção.

O Kiplay lembra de cada vídeo onde ele parou, as faixas de áudio e
legenda escolhidas, os atrasos e a proporção (em
`~/.local/share/kiplay/files/`), e continua dali da próxima vez. Em
Preferências → Geral dá para estender a música ou desligar.

As colunas (número, posição na fila, artista, álbum, duração, caminho) ficam em Exibir →
Colunas da playlist, ou clique com o botão direito num cabeçalho de coluna e marque ali. As tags são lidas em segundo plano, num processo à
parte, e guardadas na playlist.

O tipo de uma playlist (botão direito na aba → Propriedades, ou F2) é
"Mista" ou "Só áudio". Numa playlist só de áudio tudo toca no motor leve
de música, vídeos também (só o som: poucos MB de memória e quase nada de
CPU, mesmo num arquivo grande), e um vídeo aberto enquanto ela é a atual
vai para a próxima playlist mista (uma nova, se não houver), e essa
playlist vem pra frente com o vídeo selecionado, já que é ele que toca.

O Kiplay aparece para a área de trabalho por MPRIS (teclas de mídia,
applets, o kikarinhas) e pode ter um ícone na bandeja.

A configuração fica em `~/.config/kiplay/kiplay.ini`, que a janela de
preferências escreve e que também pode ser editado à mão (comentários são
mantidos; só o que difere do padrão é gravado):

```ini
[mpv]
# o programa, ou o caminho completo
program = mpv
# true: lê também o seu ~/.config/mpv/mpv.conf
use_config = false
# opções extras, como no SMPlayer
extra = --deband

[mplayer]
program = mplayer
use_config = false
extra = -framedrop
# os nomes -vo / -ao do próprio MPlayer ([video] vo e [audio] ao do mpv não valem)
vo = xv
ao = pulse

[tools]
# yt-dlp (binário do Linux) para baixar legendas do YouTube; vazio: procura no PATH
ytdlp = ~/Downloads/yt-dlp_linux

[video]
# mpv (padrão, tudo) ou mplayer (modo slave: sem menu de faixas, sem
# gapless, sem o chat desenhado sobre o vídeo em tela cheia; as legendas ao
# lado do vídeo, as do YouTube com estilo inclusive, aparecem). Sem um mpv
# que rode, o MPlayer é usado mesmo assim (com um aviso), se estiver instalado
backend = mpv
hwdec = auto-safe

[subtitles]
languages = pt-BR,pt,en
font_size = 48

[playback]
# auto: música no kiplay-audio (leve, gapless); mpv: tudo pelo mpv
engine = auto
# saída do kiplay-audio: default (PulseAudio/PipeWire, ou o ALSA se não
# houver servidor) ou um dispositivo ALSA (hw:0, null...)
device = default

[files]
# off, video ou all: continuar de onde parou
resume = video

[shortcuts]
# teclas no formato do GTK; vazio: nenhuma
next = <Control>Right,greater
mute =
```

(Comentários só em linha própria: depois do valor, o `#` faria parte
dele.)

A configuração e as playlists (`~/.config/kiplay/playlists/`) são gravadas
de um jeito que uma queda de energia não as deixe vazias: primeiro num
arquivo `.tmp`, gravado de verdade no disco, depois renomeado sobre o
antigo. A versão anterior fica ao lado como `kiplay.ini.backup`
(`N.m3u8.backup` numa playlist) e é lida no lugar quando o arquivo some,
está vazio ou zerado. Um arquivo que você estragou à mão não é trocado
pelo backup. Para "resetar" apagando um arquivo, apague também o
`.backup`, senão o conteúdo antigo volta.

Para baixar um vídeo com as legendas no formato certo:

```sh
yt-dlp --write-subs --sub-langs all,live_chat --sub-format srv3/json3/best URL
```

O formato padrão do yt-dlp é vtt, que perde posição, cores e tamanhos.

O Kiplay acha os arquivos ao lado do vídeo pelo nome (`Título [ID].mp4` →
`Título [ID].ko.srv3`, `.json3`, `.vtt`, `.srt`, `.ass`...). De cada
idioma, o srv3 (ou o json3) vence os comuns: ele é convertido para ASS
(em `~/.cache/kiplay/subs`) e entra no menu Legendas como "estilo do
YouTube". O idioma é escolhido pela lista de [subtitles] languages.
Para converter à mão, para usar em outro player:

```sh
kiplay --convert "Título [ID].ko.srv3" > ko.ass
```

O chat gravado (`Título [ID].live_chat.json`, que o yt-dlp salva com
`--sub-langs live_chat`) aparece num painel ao lado do vídeo, seguindo o
tempo do vídeo e refazendo-se a cada pulo: mensagens com os emojis do
canal e os avatares (baixados uma vez com o `curl` para
`~/.cache/kiplay/chat`, com botão para limpar o cache em Preferências → Chat), Super Chats e novos membros em cartões coloridos,
nome em dourado/azul/verde para o canal, moderadores e membros. Menu Exibir
→ Chat (tecla `c`; em tela cheia o próprio mpv desenha o chat à direita do vídeo); em Preferências → Chat: largura e filtro ("só Super
Chats e membros").

Em [subtitles], `youtube_edge = strong` troca o contorno fino do YouTube por
um grosso e borrado, mais fácil de ler; `auto = no` desliga a busca.

## Compilar

Precisa de GTK 2, GLib, ALSA, zlib, um compilador de C++ e das
bibliotecas do FFmpeg (libavformat, libavcodec, libswresample), com os
pacotes `-dev`. O libpulse (`libpulse-dev`) é opcional, mas recomendado: o
`make` o usa se achar os cabeçalhos; senão avisa e compila só com ALSA
(`make PULSE=0` força isso, `make PULSE=1` exige o PulseAudio). A música
de console usa uma cópia do [Game_Music_Emu](https://github.com/libgme/game-music-emu)
em `vendor/gme` (LGPL-2.1-or-later). O MIDI usa o
[TinySoundFont e o TinyMidiLoader](https://github.com/schellingb/TinySoundFont)
em `vendor/tsf` (MIT e zlib) e precisa de um SoundFont General MIDI (`.sf2`):
indique o arquivo em Opções → Preferências → Áudio; vazio, vale o primeiro
achado em `/usr/share/sounds/sf2` (o pequeno TimGM6mb antes dos outros). Ele
fica na memória, com o dobro do tamanho do arquivo, só enquanto um MIDI toca.
Não há reverb nem chorus.

```sh
make
make test
make run             # roda do build/, com as traduções
sudo make install    # em /usr/local
```

## Licença

GPL-3.0-or-later.
