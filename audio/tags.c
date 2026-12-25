/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "tags.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "avcompat.h"
#include "dec.h"
#include "game.h"
#include "midi.h"

static const char *meta(const AVDictionary *d, const char *key)
{
    const AVDictionaryEntry *e = av_dict_get(d, key, NULL, 0); /* any case */
    return e && e->value[0] ? e->value : NULL;
}

/* The first of the dictionaries that has the key. */
static char *pick(const AVDictionary *const dicts[], int n, const char *key)
{
    for (int i = 0; i < n; i++) {
        const char *v = dicts[i] ? meta(dicts[i], key) : NULL;
        if (v)
            return strdup(v);
    }
    return NULL;
}

static char *dup_or_null(const char *s)
{
    return s ? strdup(s) : NULL;
}


/* ---- what the file is, for the status line -------------------------------- */

/* A short line built piece by piece, " · " between the pieces. */
typedef struct {
    char buf[256];
    size_t len;
} info_line;

static void info_add(info_line *il, const char *fmt, ...)
{
    if (il->len && il->len + 4 < sizeof il->buf) {
        memcpy(il->buf + il->len, " · ", 4); /* the middle dot is two bytes */
        il->len += 4;
    }
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(il->buf + il->len, sizeof il->buf - il->len, fmt, ap);
    va_end(ap);
    if (n > 0)
        il->len += (size_t)n < sizeof il->buf - il->len ? (size_t)n
                                                        : sizeof il->buf - il->len - 1;
}

static char *info_done(info_line *il)
{
    return il->len ? strdup(il->buf) : NULL;
}

/* The format as people name it: the extension, upper-cased ("MP3", "MKV"),
 * or the container's own first name when there is no extension. */
static void info_format(info_line *il, const char *path, const char *container)
{
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    char name[24];
    if (dot && (!slash || dot > slash) && dot[1] && strlen(dot + 1) < sizeof name) {
        /* cppcheck does not see dot is initialized by strrchr and
         * checked just above. */
        // cppcheck-suppress uninitvar
        const char *ext = dot + 1;
        size_t i = 0;
        while (ext[i]) {
            name[i] = (char)toupper((unsigned char)ext[i]);
            i++;
        }
        name[i] = '\0';
        if (!strcmp(name, "MID") || !strcmp(name, "KAR"))
            memcpy(name, "MIDI", 5);
        else if (!strcmp(name, "M4V"))
            memcpy(name, "MP4", 4);
        info_add(il, "%s", name);
        return;
    }
    if (container) {
        size_t i = 0;
        while (container[i] && container[i] != ',' && i < sizeof name - 1) {
            name[i] = (char)toupper((unsigned char)container[i]);
            i++;
        }
        name[i] = '\0';
        if (!strcmp(name, "MATROSKA"))
            memcpy(name, "MKV", 4);
        else if (!strcmp(name, "MOV"))
            memcpy(name, "MP4", 4);
        info_add(il, "%s", name);
    }
}

static const char *codec_name(enum AVCodecID id)
{
    switch (id) {
    case AV_CODEC_ID_H264: return "H.264";
    case AV_CODEC_ID_HEVC: return "HEVC";
    case AV_CODEC_ID_AV1: return "AV1";
    case AV_CODEC_ID_VP8: return "VP8";
    case AV_CODEC_ID_VP9: return "VP9";
    case AV_CODEC_ID_MPEG4: return "MPEG-4";
    case AV_CODEC_ID_MPEG2VIDEO: return "MPEG-2";
    case AV_CODEC_ID_MPEG1VIDEO: return "MPEG-1";
    case AV_CODEC_ID_AAC: return "AAC";
    case AV_CODEC_ID_MP3: return "MP3";
    case AV_CODEC_ID_MP2: return "MP2";
    case AV_CODEC_ID_VORBIS: return "Vorbis";
    case AV_CODEC_ID_OPUS: return "Opus";
    case AV_CODEC_ID_FLAC: return "FLAC";
    case AV_CODEC_ID_ALAC: return "ALAC";
    case AV_CODEC_ID_AC3: return "AC-3";
    case AV_CODEC_ID_EAC3: return "E-AC-3";
    case AV_CODEC_ID_DTS: return "DTS";
    case AV_CODEC_ID_WMAV1:
    case AV_CODEC_ID_WMAV2: return "WMA";
    case AV_CODEC_ID_WMAPRO: return "WMA Pro";
    case AV_CODEC_ID_APE: return "APE";
    case AV_CODEC_ID_WAVPACK: return "WavPack";
    case AV_CODEC_ID_TTA: return "TTA";
    case AV_CODEC_ID_MUSEPACK7:
    case AV_CODEC_ID_MUSEPACK8: return "Musepack";
    default: {
        const AVCodecDescriptor *d = avcodec_descriptor_get(id);
        return d ? d->name : NULL;
    }
    }
}

static bool is_pcm(enum AVCodecID id)
{
    return id >= AV_CODEC_ID_PCM_S16LE && id <= AV_CODEC_ID_PCM_S64BE;
}

static int par_channels(const AVCodecParameters *par)
{
#ifdef KA_AV_CHLAYOUT
    return par->ch_layout.nb_channels;
#else
    return par->channels;
#endif
}

/* 44100 -> "44.1 kHz", 48000 -> "48 kHz", 22050 -> "22.05 kHz". */
static void info_rate(info_line *il, int rate)
{
    if (rate <= 0)
        return;
    char num[32];
    snprintf(num, sizeof num, "%.3f", rate / 1000.0);
    size_t n = strlen(num);
    while (n && num[n - 1] == '0')
        num[--n] = '\0';
    if (n && num[n - 1] == '.')
        num[--n] = '\0';
    info_add(il, "%s kHz", num);
}

static void info_channels(info_line *il, int channels, bool joint)
{
    switch (channels) {
    case 1: info_add(il, "mono"); break;
    case 2: info_add(il, joint ? "joint stereo" : "stereo"); break;
    case 6: info_add(il, "5.1"); break;
    case 8: info_add(il, "7.1"); break;
    default:
        if (channels > 0)
            info_add(il, "%d channels", channels);
        break;
    }
}

/* An MP3 frame header, for what libavformat doesn't say: joint stereo,
 * and whether the bitrate is variable (a Xing header). */
static void mp3_header(const char *path, bool *joint, bool *vbr)
{
    *joint = *vbr = false;
    FILE *f = fopen(path, "rb");
    if (!f)
        return;
    unsigned char buf[4096];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    size_t at = 0;
    if (n > 10 && !memcmp(buf, "ID3", 3)) { /* skip the ID3v2 tag */
        size_t size = ((size_t)(buf[6] & 0x7f) << 21) | ((size_t)(buf[7] & 0x7f) << 14) |
                      ((size_t)(buf[8] & 0x7f) << 7) | (buf[9] & 0x7f);
        at = 10 + size + (buf[5] & 0x10 ? 10 : 0);
    }
    for (; at + 4 <= n; at++) {
        if (buf[at] != 0xff || (buf[at + 1] & 0xe0) != 0xe0)
            continue;
        int version = (buf[at + 1] >> 3) & 3; /* 3 = MPEG-1, 2/0 = MPEG-2/2.5 */
        int layer = (buf[at + 1] >> 1) & 3;   /* 1 = Layer III */
        if (version == 1 || layer != 1 || (buf[at + 2] >> 4) == 0 ||
            (buf[at + 2] >> 4) == 15 || ((buf[at + 2] >> 2) & 3) == 3)
            continue;
        *joint = (buf[at + 3] >> 6) == 1;
        /* Xing/Info sits after the side information. */
        size_t side = version == 3 ? ((buf[at + 3] >> 6) == 3 ? 17 : 32)
                                   : ((buf[at + 3] >> 6) == 3 ? 9 : 17);
        size_t xing = at + 4 + side;
        if (xing + 4 <= n && !memcmp(buf + xing, "Xing", 4))
            *vbr = true;
        return;
    }
}

/* The audio stream's piece: codec (when the container's name doesn't say
 * it), channels, sample rate, bits or bitrate. */
static void info_audio(info_line *il, AVFormatContext *fmt, const AVStream *st,
                       const char *path, bool with_codec)
{
    const AVCodecParameters *par = st->codecpar;
    bool joint = false, vbr = false;
    if (par->codec_id == AV_CODEC_ID_MP3)
        mp3_header(path, &joint, &vbr);
    if (with_codec) {
        const char *name = codec_name(par->codec_id);
        if (name && !is_pcm(par->codec_id))
            info_add(il, "%s", name);
    }
    info_channels(il, par_channels(par), joint);
    info_rate(il, par->sample_rate);
    int bits = par->bits_per_raw_sample ? par->bits_per_raw_sample
                                        : par->bits_per_coded_sample;
    if (is_pcm(par->codec_id) || par->codec_id == AV_CODEC_ID_FLAC ||
        par->codec_id == AV_CODEC_ID_ALAC) {
        if (bits > 0)
            info_add(il, "%d-bit", bits);
        if (is_pcm(par->codec_id))
            return; /* the bitrate follows from the rest */
    }
    int64_t rate = par->bit_rate;
    if (vbr && fmt->bit_rate > 0)
        rate = fmt->bit_rate; /* the average, not the first frame's */
    if (rate <= 0 && fmt->bit_rate > 0 && fmt->nb_streams == 1)
        rate = fmt->bit_rate;
    if (rate > 0)
        info_add(il, "%s%lld kbps", vbr ? "~" : "", (long long)((rate + 500) / 1000));
}

static char *info_av(AVFormatContext *fmt, const char *path)
{
    info_line il = {{0}, 0};
    info_format(&il, path, fmt->iformat ? fmt->iformat->name : NULL);
    int v = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    int a = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    /* An attached picture is not a video. */
    if (v >= 0 && (fmt->streams[v]->disposition & AV_DISPOSITION_ATTACHED_PIC))
        v = -1;
    if (v >= 0) {
        const AVStream *st = fmt->streams[v];
        const char *name = codec_name(st->codecpar->codec_id);
        if (name)
            info_add(&il, "%s", name);
        if (st->codecpar->width > 0 && st->codecpar->height > 0)
            info_add(&il, "%d×%d", st->codecpar->width, st->codecpar->height);
        double fps = av_q2d(st->avg_frame_rate);
        if (fps <= 0)
            fps = av_q2d(st->r_frame_rate);
        if (fps > 0 && fps < 1000) {
            char num[32];
            snprintf(num, sizeof num, "%.3f", fps);
            size_t n = strlen(num);
            while (n && num[n - 1] == '0')
                num[--n] = '\0';
            if (n && num[n - 1] == '.')
                num[--n] = '\0';
            info_add(&il, "%s fps", num);
        }
    }
    if (a >= 0) {
        /* The codec's name too, unless the format already said it (MP3,
         * FLAC, OPUS in .opus...). */
        const char *name = codec_name(fmt->streams[a]->codecpar->codec_id);
        bool with_codec = v >= 0 || !name || strcasecmp(il.buf, name) != 0;
        info_audio(&il, fmt, fmt->streams[a], path, with_codec);
    } else if (v >= 0 && fmt->bit_rate > 0) {
        info_add(&il, "%lld kbps", (long long)((fmt->bit_rate + 500) / 1000));
    }
    return info_done(&il);
}

/* Game music: the song, its game and who wrote it, as Audacious. */
static bool read_game(const char *path, int subtune, ka_tags *t, char *err, int errsize)
{
    ka_game *g = ka_game_open(path, subtune, 0, err, errsize);
    if (!g)
        return false;
    const char *song = ka_game_song(g), *game = ka_game_name(g);
    t->title = dup_or_null(song ? song : game);
    t->album = dup_or_null(song ? game : NULL);
    t->artist = dup_or_null(ka_game_author(g));
    t->duration = ka_game_duration(g);
    ka_game_close(g);
    info_line il = {{0}, 0};
    info_format(&il, path, NULL);
    if (subtune > 0)
        info_add(&il, "subtune %d", subtune);
    t->info = info_done(&il);
    return true;
}

/* MIDI: only how long it plays, which needs no SoundFont. */
static bool read_midi(const char *path, ka_tags *t, char *err, int errsize)
{
    ka_midi *m = ka_midi_open(path, 0, err, errsize);
    if (!m)
        return false;
    t->duration = ka_midi_duration(m);
    ka_midi_close(m);
    info_line il = {{0}, 0};
    info_add(&il, "MIDI");
    FILE *f = fopen(path, "rb");
    unsigned char head[14];
    if (f && fread(head, 1, sizeof head, f) == sizeof head && !memcmp(head, "MThd", 4)) {
        int tracks = (head[10] << 8) | head[11];
        if (tracks > 0)
            info_add(&il, "%d track%s", tracks, tracks == 1 ? "" : "s");
    }
    if (f)
        fclose(f);
    t->info = info_done(&il);
    return true;
}

bool ka_tags_read(const char *location, ka_tags *t, char *err, int errsize)
{
    memset(t, 0, sizeof *t);
    int subtune;
    char *path = ka_dec_split_subtune(location, &subtune);
    if (!path) {
        snprintf(err, (size_t)errsize, "out of memory");
        return false;
    }
    if (ka_game_is(path)) {
        bool ok = read_game(path, subtune, t, err, errsize);
        free(path);
        return ok;
    }
    if (ka_midi_is(path)) {
        bool ok = read_midi(path, t, err, errsize);
        free(path);
        return ok;
    }
    AVFormatContext *fmt = NULL;
    int r = avformat_open_input(&fmt, path, NULL, NULL);
    /* Most containers say how long they are when opened. The others (MP3
     * without a header, raw AAC) need a look at the first packets, which
     * opens decoders: one thread each (a video decoder with one per core
     * costs megabytes), and only then. */
    if (r >= 0 && fmt->duration <= 0) {
        AVDictionary **per = calloc(fmt->nb_streams ? fmt->nb_streams : 1, sizeof *per);
        for (unsigned i = 0; per && i < fmt->nb_streams; i++)
            av_dict_set(&per[i], "threads", "1", 0);
        r = avformat_find_stream_info(fmt, per);
        for (unsigned i = 0; per && i < fmt->nb_streams; i++)
            av_dict_free(&per[i]);
        free(per);
    }
    if (r < 0) {
        av_strerror(r, err, (size_t)errsize);
        avformat_close_input(&fmt);
        free(path);
        return false;
    }
    int st = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, NULL, 0);
    if (st < 0)
        st = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, NULL, 0);
    const AVDictionary *dicts[] = {fmt->metadata, st >= 0 ? fmt->streams[st]->metadata : NULL};
    t->title = pick(dicts, 2, "title");
    t->artist = pick(dicts, 2, "artist");
    t->album = pick(dicts, 2, "album");
    if (fmt->duration > 0)
        t->duration = (double)fmt->duration / AV_TIME_BASE;
    else if (st >= 0 && fmt->streams[st]->duration > 0)
        t->duration = (double)fmt->streams[st]->duration * av_q2d(fmt->streams[st]->time_base);
    t->info = info_av(fmt, path);
    free(path);
    avformat_close_input(&fmt);
    return true;
}

void ka_tags_clear(ka_tags *t)
{
    free(t->title);
    free(t->artist);
    free(t->album);
    free(t->info);
    memset(t, 0, sizeof *t);
}

/* A field of the reply: no tab or newline in it. */
static void put_field(const char *s)
{
    for (; s && *s; s++)
        putchar(*s == '\t' || *s == '\n' || *s == '\r' ? ' ' : *s);
}

int ka_tags_serve(void)
{
    char *line = NULL;
    size_t cap = 0;
    ssize_t n;
    while ((n = getline(&line, &cap, stdin)) > 0) {
        if (line[n - 1] == '\n')
            line[--n] = '\0';
        ka_tags t;
        char err[256];
        if (ka_tags_read(line, &t, err, sizeof err)) {
            printf("ok %.3f\t", t.duration > 0 ? t.duration : -1.0);
            put_field(t.title);
            putchar('\t');
            put_field(t.artist);
            putchar('\t');
            put_field(t.album);
            putchar('\t');
            put_field(t.info);
            putchar('\n');
            ka_tags_clear(&t);
        } else {
            printf("error ");
            put_field(err);
            putchar('\n');
        }
        fflush(stdout);
    }
    free(line);
    return 0;
}
