/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gio/gio.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../harness.h"
#include "backend.h"
#include "cmd.h"
#include "dec.h"
#include "game.h"
#include "midi.h"
#include "split.h"
#include "tagreader.h"
#include "tags.h"

TEST(parses_commands)
{
    ka_cmd c;
    CHECK(ka_cmd_parse("load 12.5 /música/com espaço.mp3", &c));
    CHECK_INT_EQ(c.type, KA_CMD_LOAD);
    CHECK(fabs(c.num - 12.5) < 1e-9);
    CHECK_STR_EQ(c.path, "/música/com espaço.mp3");
    CHECK(ka_cmd_parse("queue /a.ogg", &c));
    CHECK_INT_EQ(c.type, KA_CMD_QUEUE);
    CHECK_STR_EQ(c.path, "/a.ogg");
    CHECK(ka_cmd_parse("queue", &c));
    CHECK_STR_EQ(c.path, "");
    CHECK(ka_cmd_parse("seekrel -5", &c));
    CHECK_INT_EQ(c.type, KA_CMD_SEEKREL);
    CHECK(c.num == -5);
    CHECK(ka_cmd_parse("pause 1", &c) && c.type == KA_CMD_PAUSE && c.num == 1);
    CHECK(ka_cmd_parse("levels 3", &c) && c.type == KA_CMD_LEVELS && c.num == 3);
    CHECK(ka_cmd_parse("stop", &c) && c.type == KA_CMD_STOP);
    CHECK(!ka_cmd_parse("stopx", &c));
    CHECK(!ka_cmd_parse("load abc /x", &c));
    CHECK(!ka_cmd_parse("load 1", &c));
    CHECK(!ka_cmd_parse("volume", &c));
    CHECK(!ka_cmd_parse("", &c));
}

TEST(splits_subtunes)
{
    int n;
    char *p = ka_dec_split_subtune("/m/jogo.nsf?3", &n);
    CHECK_STR_EQ(p, "/m/jogo.nsf");
    CHECK_INT_EQ(n, 3);
    free(p);
    p = ka_dec_split_subtune("file:///m/M%C3%BAsica/a%20b.spc?1", &n);
    CHECK_STR_EQ(p, "/m/Música/a b.spc");
    CHECK_INT_EQ(n, 1);
    free(p);
    p = ka_dec_split_subtune("/m/x.mp3", &n);
    CHECK_STR_EQ(p, "/m/x.mp3");
    CHECK_INT_EQ(n, 0);
    free(p);
    p = ka_dec_split_subtune("/m/what?.mp3", &n);
    CHECK_STR_EQ(p, "/m/what?.mp3");
    CHECK_INT_EQ(n, 0);
    free(p);
    /* A file really named "x?3" is that file. */
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *odd = g_build_filename(dir, "x?3", NULL);
    g_file_set_contents(odd, "", 0, NULL);
    p = ka_dec_split_subtune(odd, &n);
    CHECK_STR_EQ(p, odd);
    CHECK_INT_EQ(n, 0);
    free(p);
    g_remove(odd);
    g_rmdir(dir);
    g_free(odd);
    g_free(dir);
}

/* ---- the engine through kp_backend ---------------------------------------- */

#define MAX_EVENTS 256

typedef struct {
    GMainLoop *loop;
    kp_event_type ev[MAX_EVENTS];
    double val[MAX_EVENTS];
    bool flag[MAX_EVENTS];
    int n;
    kp_event_type wait_for;
    bool got;
} session;

static void on_event(void *ud, const kp_event *ev)
{
    session *s = ud;
    if (s->n < MAX_EVENTS) {
        s->ev[s->n] = ev->type;
        s->val[s->n] = ev->value;
        s->flag[s->n] = ev->flag;
        s->n++;
    }
    if (ev->type == s->wait_for) {
        s->got = true;
        g_main_loop_quit(s->loop);
    }
}

static gboolean on_timeout(gpointer data)
{
    g_main_loop_quit(data);
    return G_SOURCE_REMOVE;
}

static bool wait_event(session *s, kp_event_type type, int ms)
{
    s->wait_for = type;
    s->got = false;
    guint t = g_timeout_add(ms, on_timeout, s->loop);
    g_main_loop_run(s->loop);
    if (s->got)
        g_source_remove(t);
    return s->got;
}

static int count(const session *s, kp_event_type type)
{
    int c = 0;
    for (int i = 0; i < s->n; i++)
        c += s->ev[i] == type;
    return c;
}

static double last(const session *s, kp_event_type type, bool *flag)
{
    for (int i = s->n - 1; i >= 0; i--)
        if (s->ev[i] == type) {
            if (flag)
                *flag = s->flag[i];
            return s->val[i];
        }
    return -1;
}

/* secs of a quiet tone, 16-bit mono 44.1 kHz (the engine resamples). */
static void write_wav(const char *path, double secs)
{
    const int rate = 44100, n = (int)(rate * secs);
    FILE *f = fopen(path, "wb");
    unsigned char h[44] = "RIFF____WAVEfmt ";
    unsigned data = (unsigned)n * 2, riff = 36 + data, fmt_len = 16, byte_rate = rate * 2;
    unsigned short pcm = 1, ch = 1, align = 2, bits = 16;
    memcpy(h + 4, &riff, 4);
    memcpy(h + 16, &fmt_len, 4);
    memcpy(h + 20, &pcm, 2);
    memcpy(h + 22, &ch, 2);
    memcpy(h + 24, &rate, 4);
    memcpy(h + 28, &byte_rate, 4);
    memcpy(h + 32, &align, 2);
    memcpy(h + 34, &bits, 2);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &data, 4);
    fwrite(h, 1, sizeof h, f);
    for (int i = 0; i < n; i++) {
        short v = (short)(2000 * sin(2 * M_PI * 440 * i / rate));
        fwrite(&v, 2, 1, f);
    }
    fclose(f);
}

/* A WAV with RIFF INFO tags (title, artist, album). */
static void write_tagged_wav_secs(const char *path, double secs)
{
    write_wav(path, secs);
    char *data;
    gsize len;
    g_file_get_contents(path, &data, &len, NULL);
    static const char info[] = "LIST\x2e\0\0\0INFO"
                               "INAM\x06\0\0\0Cancao"
                               "IART\x06\0\0\0Banda\0"
                               "IPRD\x06\0\0\0Disco\0";
    GByteArray *out = g_byte_array_new();
    g_byte_array_append(out, (const guint8 *)data, 36); /* RIFF + fmt */
    g_byte_array_append(out, (const guint8 *)info, sizeof info - 1);
    g_byte_array_append(out, (const guint8 *)data + 36, (guint)len - 36);
    unsigned riff = out->len - 8;
    memcpy(out->data + 4, &riff, 4);
    g_file_set_contents(path, (const char *)out->data, out->len, NULL);
    g_byte_array_free(out, TRUE);
    g_free(data);
}

static void write_tagged_wav(const char *path)
{
    write_tagged_wav_secs(path, 0.5);
}

TEST(reads_tags)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *a = g_build_filename(dir, "a.wav", NULL);
    write_tagged_wav(a);
    ka_tags t;
    char err[128];
    CHECK(ka_tags_read(a, &t, err, sizeof err));
    CHECK_STR_EQ(t.title, "Cancao");
    CHECK_STR_EQ(t.artist, "Banda");
    CHECK_STR_EQ(t.album, "Disco");
    CHECK(fabs(t.duration - 0.5) < 0.01);
    CHECK_STR_EQ(t.info, "WAV · mono · 44.1 kHz · 16-bit");
    ka_tags_clear(&t);
    char *missing = g_build_filename(dir, "none.mp3", NULL);
    CHECK(!ka_tags_read(missing, &t, err, sizeof err));
    CHECK(t.title == NULL);
    g_remove(a);
    g_rmdir(dir);
    g_free(a);
    g_free(missing);
    g_free(dir);
}

/* ---- game music (synthetic files in each format's layout) --------------- */

static void put32(unsigned char *p, unsigned v)
{
    for (int i = 0; i < 4; i++)
        p[i] = (unsigned char)(v >> (8 * i));
}

/* A VGM 1.50 of secs seconds: a tone on the Master System's PSG, or (fm)
 * on its YM2413. No loop. */
static void write_vgm(const char *path, int secs, bool fm)
{
    unsigned char v[0x40 + 64] = "Vgm ";
    unsigned n = 0x40;
    put32(v + 0x08, 0x150);
    put32(v + 0x0C, fm ? 0 : 3579545); /* SN76489 clock */
    put32(v + 0x10, fm ? 3579545 : 0); /* YM2413 clock */
    put32(v + 0x18, (unsigned)secs * 44100);
    put32(v + 0x24, 60);
    v[0x28] = 0x09; /* the PSG's noise feedback and width */
    v[0x2A] = 16;
    put32(v + 0x34, 0x40 - 0x34); /* the data, relative to here */
    if (fm) {
        static const unsigned char regs[][2] = {{0x30, 0x10}, {0x10, 0x20}, {0x20, 0x18}};
        for (size_t i = 0; i < sizeof regs / sizeof regs[0]; i++) {
            v[n++] = 0x51; /* instrument 1 at full volume, fnum 288 block 4, key on */
            v[n++] = regs[i][0];
            v[n++] = regs[i][1];
        }
    } else {
        static const unsigned char psg[] = {0x8E, 0x0F, 0x90, 0xBF, 0xDF, 0xFF};
        for (size_t i = 0; i < sizeof psg; i++) {
            v[n++] = 0x50; /* ~440 Hz on channel 0, loud; the rest quiet */
            v[n++] = psg[i];
        }
    }
    for (int s = 0; s < secs; s++) {
        v[n++] = 0x61; /* wait 44100 samples */
        v[n++] = 0x44;
        v[n++] = 0xAC;
    }
    v[n++] = 0x66; /* end */
    put32(v + 0x04, n - 4);
    g_file_set_contents(path, (const char *)v, n, NULL);
}

/* An NSF with three (silent) songs: a header and an RTS. */
static void write_nsf(const char *path)
{
    unsigned char h[0x81] = "NESM\x1a\x01\x03\x01";
    h[0x09] = h[0x0B] = h[0x0D] = 0x80; /* load, init and play at $8000 */
    memcpy(h + 0x0E, "Jogo", 4);
    h[0x6E] = 0x1A; /* NTSC speed 16666 us */
    h[0x6F] = 0x41;
    h[0x80] = 0x60; /* RTS */
    g_file_set_contents(path, (const char *)h, sizeof h, NULL);
}

static double rms(const int16_t *s, long frames)
{
    double sum = 0;
    for (long i = 0; i < frames * 2; i++)
        sum += (double)s[i] * s[i];
    return sqrt(sum / (double)(frames * 2));
}

TEST(plays_game_music)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *psg = g_build_filename(dir, "psg.vgm", NULL);
    char *fm = g_build_filename(dir, "fm.vgm", NULL);
    write_vgm(psg, 3, false);
    write_vgm(fm, 3, true);
    char err[128];
    static int16_t buf[44100 * 2];

    ka_dec *d = ka_dec_open(psg, 0, err, sizeof err);
    CHECK_MSG(d, "%s", err);
    if (d) {
        CHECK_INT_EQ(ka_dec_rate(d), 44100);
        /* It just ends: no fade added. */
        CHECK(fabs(ka_dec_duration(d) - 3) < 0.01);
        CHECK_INT_EQ(ka_dec_read(d, buf, 22050), 22050);
        CHECK(rms(buf + 11025 * 2, 11025) > 500);
        /* A seek past the end ends it; one back plays again. */
        CHECK(ka_dec_seek(d, 10));
        CHECK_INT_EQ(ka_dec_read(d, buf, 1024), 0);
        CHECK(ka_dec_seek(d, 1));
        CHECK_INT_EQ(ka_dec_read(d, buf, 4410), 4410);
        CHECK(rms(buf, 4410) > 500);
        ka_dec_close(d);
    }
    /* Asked for another rate (gapless after a 48 kHz file). */
    d = ka_dec_open(psg, 48000, err, sizeof err);
    CHECK(d && ka_dec_rate(d) == 48000);
    ka_dec_close(d);

    /* The Master System's FM chip, which the system libgme can't play. */
    d = ka_dec_open(fm, 0, err, sizeof err);
    CHECK_MSG(d, "%s", err);
    if (d) {
        CHECK_INT_EQ(ka_dec_read(d, buf, 44100), 44100);
        CHECK(rms(buf + 22050 * 2, 22050) > 200);
        ka_dec_close(d);
    }
    g_remove(psg);
    g_remove(fm);
    g_rmdir(dir);
    g_free(psg);
    g_free(fm);
    g_free(dir);
}

/* ---- MIDI ----------------------------------------------------------------- */

/* A format 0 file: middle C for one second at 120 bpm, with the program
 * change a piano needs. */
static void write_mid(const char *path)
{
    static const unsigned char mid[] = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xE0, /* 480 ticks a quarter note */
        'M', 'T', 'r', 'k', 0, 0, 0, 23,
        0x00, 0xFF, 0x51, 0x03, 0x07, 0xA1, 0x20, /* 500000 us a quarter note */
        0x00, 0xC0, 0x00,                         /* program 0 */
        0x00, 0x90, 60, 100,                      /* note on */
        0x87, 0x40, 0x80, 60, 0,                  /* two quarter notes later: off */
        0x00, 0xFF, 0x2F, 0x00,                   /* end of track */
    };
    g_file_set_contents(path, (const char *)mid, sizeof mid, NULL);
}

TEST(plays_midi)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *mid = g_build_filename(dir, "nota.MID", NULL);
    write_mid(mid);
    CHECK(ka_midi_is(mid));
    CHECK(!ka_midi_is("/m/nota.mp3"));

    /* The length needs no SoundFont (the tag reader runs without one). */
    ka_midi_set_soundfont("/nonexistent/none.sf2");
    ka_tags t;
    char err[256];
    CHECK_MSG(ka_tags_read(mid, &t, err, sizeof err), "%s", err);
    CHECK(fabs(t.duration - 2.5) < 0.01); /* 1 s and the tail */
    CHECK_STR_EQ(t.info, "MIDI · 1 track");
    ka_tags_clear(&t);

    /* Playing it does. */
    ka_dec *d = ka_dec_open(mid, 0, err, sizeof err);
    CHECK(!d);
    CHECK(strstr(err, "SoundFont") != NULL);

    /* Not a MIDI file. */
    char *bad = g_build_filename(dir, "ruim.mid", NULL);
    g_file_set_contents(bad, "not midi at all", -1, NULL);
    CHECK(!ka_tags_read(bad, &t, err, sizeof err));

    /* With one (the system's, if there is any): the note sounds, then
     * only its tail. */
    ka_midi_set_soundfont(NULL);
    d = ka_dec_open(mid, 0, err, sizeof err);
    if (d) {
        static int16_t buf[44100 * 2];
        CHECK_INT_EQ(ka_dec_rate(d), 44100);
        CHECK(fabs(ka_dec_duration(d) - 2.5) < 0.01);
        CHECK_INT_EQ(ka_dec_read(d, buf, 22050), 22050);
        CHECK(rms(buf + 11025 * 2, 11025) > 100);
        /* A seek back to the start plays the note again. */
        CHECK(ka_dec_seek(d, 0));
        CHECK_INT_EQ(ka_dec_read(d, buf, 22050), 22050);
        CHECK(rms(buf + 11025 * 2, 11025) > 100);
        /* Past the end there is nothing. */
        CHECK(ka_dec_seek(d, 10));
        CHECK_INT_EQ(ka_dec_read(d, buf, 1024), 0);
        ka_dec_close(d);
        ka_midi_trim();
    } else {
        g_test_message("no SoundFont installed: %s", err);
    }
    g_remove(mid);
    g_remove(bad);
    g_rmdir(dir);
    g_free(mid);
    g_free(bad);
    g_free(dir);
}

TEST(game_music_follows_its_m3u)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *nsf = g_build_filename(dir, "jogo.nsf", NULL);
    char *m3u = g_build_filename(dir, "jogo.m3u", NULL);
    write_nsf(nsf);
    char err[128];
    ka_tags t;

    /* No playlist: the file's three songs, of unknown length. */
    char *loc = g_strdup_printf("%s?3", nsf);
    CHECK_MSG(ka_tags_read(loc, &t, err, sizeof err), "%s", err);
    CHECK_STR_EQ(t.title, "Jogo");
    CHECK(fabs(t.duration - KA_GAME_LENGTH_S) < 0.01);
    ka_tags_clear(&t);
    g_free(loc);

    /* The rip's playlist names songs and says how long they are (with the
     * fade); song N is still the file's N-th, as in Audacious. */
    static const char list[] = "# Jogo\n"
                               "jogo.nsf::NSF,3,Abertura\\, parte 1,0:01:00,,0:00:05\n"
                               "outro.nsf::NSF,1,De outro arquivo,0:00:10,,\n"
                               "jogo.nsf::NSF,1,Chefe,0:00:30,,0:00:02\n";
    g_file_set_contents(m3u, list, -1, NULL);
    loc = g_strdup_printf("%s?3", nsf);
    CHECK_MSG(ka_tags_read(loc, &t, err, sizeof err), "%s", err);
    CHECK_STR_EQ(t.title, "Abertura, parte 1");
    CHECK_STR_EQ(t.album, "Jogo");
    CHECK(fabs(t.duration - 65) < 0.01);
    ka_tags_clear(&t);
    g_free(loc);
    loc = g_strdup_printf("%s?1", nsf);
    CHECK(ka_tags_read(loc, &t, err, sizeof err));
    CHECK_STR_EQ(t.title, "Chefe");
    CHECK(fabs(t.duration - 32) < 0.01);
    ka_tags_clear(&t);
    g_free(loc);
    /* Not in the list: the file's own. */
    loc = g_strdup_printf("%s?2", nsf);
    CHECK(ka_tags_read(loc, &t, err, sizeof err));
    CHECK_STR_EQ(t.title, "Jogo");
    CHECK(fabs(t.duration - KA_GAME_LENGTH_S) < 0.01);
    ka_tags_clear(&t);
    g_free(loc);
    loc = g_strdup_printf("%s?4", nsf);
    CHECK(!ka_tags_read(loc, &t, err, sizeof err));
    g_free(loc);

    /* A list that counts from 0 (some rips do): song 1 is its "0". */
    g_file_set_contents(m3u,
                        "jogo.nsf::NSF,0,Primeira,0:00:10,,0:0:00\n"
                        "jogo.nsf::NSF,1,Segunda,0:00:20,,0:0:00\n",
                        -1, NULL);
    loc = g_strdup_printf("%s?1", nsf);
    CHECK(ka_tags_read(loc, &t, err, sizeof err));
    CHECK_STR_EQ(t.title, "Primeira");
    CHECK(fabs(t.duration - 10) < 0.01);
    ka_tags_clear(&t);
    g_free(loc);

    g_remove(nsf);
    g_remove(m3u);
    g_rmdir(dir);
    g_free(nsf);
    g_free(m3u);
    g_free(dir);
}

typedef struct {
    GMainLoop *loop;
    int n, wanted;
    long index[8];
    char *title[8];
    int64_t length[8];
    bool failed[8];
} tag_answers;

static void on_tags(void *ud, int list_id, long index, const char *location, const kp_tags *t)
{
    (void)location;
    tag_answers *a = ud;
    if (list_id != 7 || a->n >= 8)
        return;
    a->index[a->n] = index;
    a->failed[a->n] = t == NULL;
    a->title[a->n] = t && t->title ? g_strdup(t->title) : NULL;
    a->length[a->n] = t ? t->length_ms : -1;
    if (++a->n == a->wanted)
        g_main_loop_quit(a->loop);
}

static gboolean give_up(gpointer data)
{
    g_main_loop_quit(data);
    return G_SOURCE_REMOVE;
}

static bool wait_answers(tag_answers *a, int wanted)
{
    a->wanted = wanted;
    guint t = g_timeout_add(10000, give_up, a->loop);
    if (a->n < wanted)
        g_main_loop_run(a->loop);
    g_source_remove(t);
    return a->n == wanted;
}

TEST(tag_reader_in_background)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *a = g_build_filename(dir, "a.wav", NULL);
    char *b = g_build_filename(dir, "b\nnova linha.wav", NULL);
    char *bad = g_build_filename(dir, "bad.mp3", NULL);
    char *missing = g_build_filename(dir, "none.ogg", NULL);
    write_tagged_wav(a);
    write_wav(b, 0.25);
    g_file_set_contents(bad, "not audio at all", -1, NULL);

    tag_answers ans = {.loop = g_main_loop_new(NULL, FALSE)};
    kp_tagreader *tr = kp_tagreader_new(KP_AUDIO_BIN, on_tags, &ans);
    kp_tagreader_add(tr, 7, 0, a);
    kp_tagreader_add(tr, 7, 1, b);
    kp_tagreader_add(tr, 7, 2, bad);
    kp_tagreader_add(tr, 7, 3, missing);
    kp_tagreader_add(tr, 9, 0, a); /* forgotten before it is sent? maybe not */
    kp_tagreader_forget(tr, 9);
    CHECK(wait_answers(&ans, 4));
    CHECK(ans.index[0] == 0 && ans.index[3] == 3);
    CHECK_STR_EQ(ans.title[0], "Cancao");
    CHECK_INT_EQ(ans.length[0], 500);
    /* No tags, but a length; a name with a newline goes as a URI. */
    CHECK(!ans.failed[1] && ans.title[1] == NULL);
    CHECK_INT_EQ(ans.length[1], 250);
    CHECK(ans.failed[2] && ans.failed[3]);

    /* A reader that dies costs the file it was on; the rest goes on. */
    int pid = kp_tagreader_pid(tr);
    CHECK(pid > 0);
    CHECK(kill(pid, SIGKILL) == 0);
    kp_tagreader_add(tr, 7, 4, a);
    CHECK(wait_answers(&ans, 5));
    /* Either answered before the kill landed, or failed and retried. */
    kp_tagreader_add(tr, 7, 5, a);
    CHECK(wait_answers(&ans, 6));
    CHECK_STR_EQ(ans.title[5], "Cancao");
    CHECK_INT_EQ(kp_tagreader_pending(tr), 0);

    kp_tagreader_free(tr);
    for (int i = 0; i < ans.n; i++)
        g_free(ans.title[i]);
    g_main_loop_unref(ans.loop);
    g_remove(a);
    g_remove(b);
    g_remove(bad);
    g_rmdir(dir);
    g_free(a);
    g_free(b);
    g_free(bad);
    g_free(missing);
    g_free(dir);
}

TEST(plays_through_the_engine)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *a = g_build_filename(dir, "a ação.wav", NULL);
    char *b = g_build_filename(dir, "b.wav", NULL);
    write_wav(a, 1.0);
    write_wav(b, 0.8);

    session s = {.loop = g_main_loop_new(NULL, FALSE)};
    kp_backend_opts o = {.program = KP_AUDIO_BIN, .device = "null", .volume = 80};
    kp_backend *be = kp_backend_new_audio(&o, on_event, &s);
    CHECK(kp_backend_caps(be) & KP_CAP_GAPLESS);
    char *err = NULL;
    CHECK(kp_backend_start(be, &err));
    kp_backend_set_ticking(be, true);

    /* A, then B without a gap: one NEXT, and ENDED only after B. */
    kp_backend_load(be, a, NULL);
    kp_backend_queue(be, b);
    CHECK(wait_event(&s, KP_EV_DURATION, 5000));
    CHECK(fabs(last(&s, KP_EV_DURATION, NULL) - 1.0) < 0.01);
    CHECK(count(&s, KP_EV_VIDEO) == 1 && !s.flag[0]);
    CHECK(wait_event(&s, KP_EV_NEXT, 5000));
    CHECK_INT_EQ(count(&s, KP_EV_ENDED), 0);
    CHECK(wait_event(&s, KP_EV_ENDED, 5000));
    bool error = true;
    last(&s, KP_EV_ENDED, &error);
    CHECK(!error);
    CHECK(fabs(last(&s, KP_EV_DURATION, NULL) - 0.8) < 0.01);
    CHECK(count(&s, KP_EV_TIME) >= 4);

    /* Seek and pause land where asked. */
    s.n = 0;
    kp_backend_load(be, a, &(kp_load_opts){.start = 0.5, .aid = -1, .sid = -1});
    CHECK(wait_event(&s, KP_EV_LOADED, 5000));
    CHECK(wait_event(&s, KP_EV_TIME, 2000));
    CHECK(last(&s, KP_EV_TIME, NULL) >= 0.5);
    kp_backend_set_pause(be, true);
    CHECK(wait_event(&s, KP_EV_PAUSED, 2000));
    CHECK(s.flag[s.n - 1]);
    kp_backend_stop(be);

    /* A file that isn't audio ends with an error. */
    s.n = 0;
    char *bad = g_build_filename(dir, "bad.mp3", NULL);
    g_file_set_contents(bad, "not audio at all", -1, NULL);
    kp_backend_load(be, bad, NULL);
    CHECK(wait_event(&s, KP_EV_ENDED, 5000));
    last(&s, KP_EV_ENDED, &error);
    CHECK(error);

    /* If the engine dies, we hear about it and can start it again. */
    s.n = 0;
    CHECK(kill(kp_backend_pid(be), SIGKILL) == 0);
    CHECK(wait_event(&s, KP_EV_CRASHED, 5000));
    CHECK(!kp_backend_running(be));
    CHECK(kp_backend_start(be, &err));
    kp_backend_load(be, b, NULL);
    CHECK(wait_event(&s, KP_EV_ENDED, 5000));

    kp_backend_free(be);
    g_main_loop_unref(s.loop);
    g_remove(a);
    g_remove(b);
    g_remove(bad);
    g_rmdir(dir);
    g_free(a);
    g_free(b);
    g_free(bad);
    g_free(dir);
}

/* ---- splitting (kiplay-audio --split) ------------------------------------ */

/* secs of A-law (lossy as libav sees it: cut by copying packets). */
static void write_alaw_wav(const char *path, double secs)
{
    const int rate = 8000, n = (int)(rate * secs);
    FILE *f = fopen(path, "wb");
    unsigned char h[44] = "RIFF____WAVEfmt ";
    unsigned data = (unsigned)n, riff = 36 + data, fmt_len = 16, byte_rate = rate;
    unsigned short alaw = 6, ch = 1, align = 1, bits = 8;
    memcpy(h + 4, &riff, 4);
    memcpy(h + 16, &fmt_len, 4);
    memcpy(h + 20, &alaw, 2);
    memcpy(h + 22, &ch, 2);
    memcpy(h + 24, &rate, 4);
    memcpy(h + 28, &byte_rate, 4);
    memcpy(h + 32, &align, 2);
    memcpy(h + 34, &bits, 2);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &data, 4);
    fwrite(h, 1, sizeof h, f);
    for (int i = 0; i < n; i++)
        fputc((i * 7) & 0xFF, f);
    fclose(f);
}

/* The bytes of a WAV's data chunk (g_byte_array_unref it). */
static GByteArray *wav_data(const char *path)
{
    char *raw;
    gsize len;
    GByteArray *out = g_byte_array_new();
    if (!g_file_get_contents(path, &raw, &len, NULL))
        return out;
    for (gsize at = 12; at + 8 <= len;) {
        unsigned n;
        memcpy(&n, raw + at + 4, 4);
        if (!memcmp(raw + at, "data", 4)) {
            g_byte_array_append(out, (const guint8 *)raw + at + 8, MIN(n, (unsigned)(len - at - 8)));
            break;
        }
        at += 8 + n + (n & 1);
    }
    g_free(raw);
    return out;
}

/* Runs the engine with args, input on stdin: its output (g_free it). */
static char *run_engine(const char *const *args, const char *input)
{
    const char *argv[8] = {KP_AUDIO_BIN};
    for (int i = 0; i < 6 && args[i]; i++)
        argv[i + 1] = args[i];
    GSubprocess *p = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDOUT_PIPE, NULL);
    char *out = NULL;
    if (p)
        g_subprocess_communicate_utf8(p, input, NULL, &out, NULL, NULL);
    g_clear_object(&p);
    return out;
}

static char *split_job(const char *src, const char *dir, const char *ext)
{
    return g_strdup_printf("src %s\n"
                           "piece 0\t1.2\tUm\t\t\t%s/1.%s\n"
                           "piece 1.2\t2.5\tDois\tOutra\t\t%s/2.%s\n"
                           "piece 2.5\t-1\t\t\t\t%s/3.%s\n"
                           "go\n",
                           src, dir, ext, dir, ext, dir, ext);
}

TEST(splits_exactly)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *src = g_build_filename(dir, "a.wav", NULL);
    write_tagged_wav_secs(src, 3);
    const char *info[] = {"--split-info", src, NULL};
    char *out = run_engine(info, NULL);
    CHECK_STR_HAS(out, "duration 3.000\n");
    CHECK_STR_HAS(out, "mode exact\n");
    g_free(out);

    char *job = split_job(src, dir, "wav");
    const char *split[] = {"--split", NULL};
    out = run_engine(split, job);
    CHECK_STR_HAS(out, "mode exact\n");
    CHECK(g_str_has_suffix(out, "ok\n"));
    g_free(out);
    GByteArray *whole = wav_data(src), *joined = g_byte_array_new();
    static const char *const titles[] = {"Um", "Dois", "Cancao"};
    static const char *const artists[] = {"Banda", "Outra", "Banda"};
    static const double lengths[] = {1.2, 1.3, 0.5};
    for (int i = 0; i < 3; i++) {
        char *piece = g_strdup_printf("%s/%d.wav", dir, i + 1);
        ka_tags t;
        char err[128];
        CHECK(ka_tags_read(piece, &t, err, sizeof err));
        CHECK_STR_EQ(t.title, titles[i]);
        CHECK_STR_EQ(t.artist, artists[i]);
        CHECK_STR_EQ(t.album, "Disco");
        CHECK_MSG(fabs(t.duration - lengths[i]) < 1e-4, "piece %d: %f s", i + 1, t.duration);
        ka_tags_clear(&t);
        GByteArray *d = wav_data(piece);
        g_byte_array_append(joined, d->data, d->len);
        g_byte_array_unref(d);
        g_remove(piece);
        g_free(piece);
    }
    /* Played one after the other, they are the original, to the sample. */
    CHECK_INT_EQ(joined->len, whole->len);
    CHECK(!memcmp(joined->data, whole->data, whole->len));
    g_byte_array_unref(whole);
    g_byte_array_unref(joined);
    g_remove(src);
    g_rmdir(dir);
    g_free(job);
    g_free(src);
    g_free(dir);
}

TEST(splits_by_copying_packets)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *src = g_build_filename(dir, "a.wav", NULL);
    write_alaw_wav(src, 3);
    char *job = split_job(src, dir, "wav");
    const char *split[] = {"--split", NULL};
    char *out = run_engine(split, job);
    CHECK_STR_HAS(out, "mode copy\n");
    CHECK(g_str_has_suffix(out, "ok\n"));
    g_free(out);
    GByteArray *whole = wav_data(src), *joined = g_byte_array_new();
    for (int i = 0; i < 3; i++) {
        char *piece = g_strdup_printf("%s/%d.wav", dir, i + 1);
        GByteArray *d = wav_data(piece);
        CHECK(d->len > 0);
        g_byte_array_append(joined, d->data, d->len);
        g_byte_array_unref(d);
        g_remove(piece);
        g_free(piece);
    }
    /* No packet lost or doubled. */
    CHECK_INT_EQ(joined->len, whole->len);
    CHECK(!memcmp(joined->data, whole->data, whole->len));
    g_byte_array_unref(whole);
    g_byte_array_unref(joined);
    g_remove(src);
    g_rmdir(dir);
    g_free(job);
    g_free(src);
    g_free(dir);
}

TEST(split_never_replaces_a_file)
{
    char *dir = g_dir_make_tmp("kp-test-XXXXXX", NULL);
    char *src = g_build_filename(dir, "a.wav", NULL);
    char *two = g_build_filename(dir, "2.wav", NULL);
    write_wav(src, 3);
    g_file_set_contents(two, "mine", -1, NULL);
    char *job = split_job(src, dir, "wav");
    const char *split[] = {"--split", NULL};
    char *out = run_engine(split, job);
    CHECK_STR_HAS(out, "error ");
    CHECK_STR_HAS(out, "already exists");
    g_free(out);
    char *mine;
    CHECK(g_file_get_contents(two, &mine, NULL, NULL));
    CHECK_STR_EQ(mine, "mine");
    g_free(mine);
    /* Nothing else left behind. */
    GDir *d = g_dir_open(dir, 0, NULL);
    int files = 0;
    while (g_dir_read_name(d))
        files++;
    g_dir_close(d);
    CHECK_INT_EQ(files, 2);
    g_remove(two);
    g_remove(src);
    g_rmdir(dir);
    g_free(job);
    g_free(two);
    g_free(src);
    g_free(dir);
}

int main(void)
{
    RUN(parses_commands);
    RUN(splits_subtunes);
    RUN(reads_tags);
    RUN(plays_game_music);
    RUN(plays_midi);
    RUN(game_music_follows_its_m3u);
    RUN(tag_reader_in_background);
    RUN(plays_through_the_engine);
    RUN(splits_exactly);
    RUN(splits_by_copying_packets);
    RUN(split_never_replaces_a_file);
    return harness_report();
}
