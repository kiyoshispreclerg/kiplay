/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "media.h"

#include <glib.h>
#include <string.h>

/* Plain audio formats, game music (libgme) and MIDI go to kiplay-audio. */
static const char *const audio_exts[] = {
    "mp3", "mp2", "mp1", "ogg", "oga", "opus", "flac", "wav", "m4a", "aac", "wma", "ape",
    "wv",  "mpc", "spx", "aif", "aiff", "tta", "ac3", "dts", "mka", "au",  "snd", "w64",
    "nsf", "nsfe", "spc", "gbs", "vgm", "vgz", "gym", "hes", "kss", "ay",  "sap",
    "mid", "midi", "kar", NULL};

/* Video, and audio only mpv plays. */
static const char *const video_exts[] = {
    "mp4", "m4v", "mkv", "webm", "avi", "mov", "wmv", "asf", "flv", "mpg", "mpeg", "mpe",
    "ts",  "m2ts", "mts", "vob", "ogv", "ogm", "3gp", "3g2", "rm", "rmvb", "divx", "f4v",
    "dv",  "nsv", "mod", "xm", "it", "s3m", NULL};

static const char *const playlist_exts[] = {"m3u", "m3u8", "pls", NULL};

/* The extension, lower case, without a "?N" subtune; NULL if none. */
static char *extension(const char *location)
{
    char *s = g_ascii_strdown(location, -1);
    char *q = strrchr(s, '?');
    if (q && q[1] && q[1 + strspn(q + 1, "0123456789")] == '\0')
        *q = '\0';
    const char *slash = strrchr(s, '/');
    const char *dot = strrchr(slash ? slash : s, '.');
    char *ext = dot && dot[1] ? g_strdup(dot + 1) : NULL;
    g_free(s);
    return ext;
}

static bool in(const char *const list[], const char *ext)
{
    for (int i = 0; ext && list[i]; i++)
        if (!strcmp(list[i], ext))
            return true;
    return false;
}

kp_media_kind kp_media_kind_of(const char *location)
{
    char *ext = extension(location);
    kp_media_kind k = in(audio_exts, ext) ? KP_MEDIA_AUDIO
                      : in(video_exts, ext) ? KP_MEDIA_VIDEO
                                            : KP_MEDIA_NONE;
    g_free(ext);
    return k;
}

bool kp_media_video_has_sound(const char *location)
{
    char *ext = extension(location);
    static const char *const trackers[] = {"mod", "xm", "it", "s3m", NULL};
    bool yes = kp_media_kind_of(location) == KP_MEDIA_VIDEO && !in(trackers, ext);
    g_free(ext);
    return yes;
}

bool kp_media_is_playlist(const char *location)
{
    char *ext = extension(location);
    bool yes = in(playlist_exts, ext);
    g_free(ext);
    return yes;
}

char *kp_media_location(const char *location)
{
    char *path = g_str_has_prefix(location, "file://") ? g_filename_from_uri(location, NULL, NULL)
                 : location[0] == '/'                    ? g_strdup(location)
                                                         : NULL;
    if (!path)
        return g_strdup(location);
    char *q = strrchr(path, '?');
    if (q && q[1] && q[1 + strspn(q + 1, "0123456789")] == '\0' &&
        !g_file_test(path, G_FILE_TEST_EXISTS)) {
        *q = '\0';
        if (g_file_test(path, G_FILE_TEST_EXISTS)) {
            char *uri = g_filename_to_uri(path, NULL, NULL);
            char *with = uri ? g_strdup_printf("%s?%s", uri, q + 1) : NULL;
            g_free(uri);
            if (with) {
                g_free(path);
                return with;
            }
        }
        *q = '?';
    }
    return path;
}

/* ---- sequential files ---------------------------------------------------- */

/* A name split around its number: the last run of digits in the stem
 * ("ep02" -> "ep" + 2 + ""), or, when the stem starts with a short
 * number and a separator ("01 - Song"), that leading track number with
 * the rest ignored. False when there is no number to go by. The pieces
 * point into stem. */
static bool split_number(char *stem, char **prefix, long *number, char **suffix,
                         bool *track)
{
    size_t len = strlen(stem);
    size_t end = len;
    while (end > 0 && !g_ascii_isdigit(stem[end - 1]))
        end--;
    if (end == 0)
        return false;
    size_t start = end;
    while (start > 0 && g_ascii_isdigit(stem[start - 1]))
        start--;
    *track = start == 0 && end <= 3 && end < len &&
             strchr(" -_.)", stem[end]) != NULL;
    if (*track) {
        *prefix = stem;
        *suffix = stem + len; /* the rest of the title is not compared */
    } else {
        *prefix = stem;
        *suffix = stem + end;
    }
    *number = strtol(stem + start, NULL, 10);
    stem[start] = '\0';
    return true;
}

typedef struct {
    long number;
    char *path;
} sequential;

static gint cmp_sequential(gconstpointer a, gconstpointer b)
{
    const sequential *x = a, *y = b;
    if (x->number != y->number)
        return x->number < y->number ? -1 : 1;
    return strcmp(x->path, y->path);
}

char **kp_media_sequential(const char *path)
{
    if (!path || path[0] != '/')
        return NULL;
    char *dir = g_path_get_dirname(path);
    char *base = g_path_get_basename(path);
    char *dot = strrchr(base, '.');
    if (!dot || dot == base || !dot[1]) {
        g_free(dir);
        g_free(base);
        return NULL;
    }
    char *ext = g_ascii_strdown(dot + 1, -1);
    char *stem = g_strndup(base, (size_t)(dot - base));
    char *prefix, *suffix;
    long number;
    bool track;
    if (!split_number(stem, &prefix, &number, &suffix, &track)) {
        g_free(dir);
        g_free(base);
        g_free(ext);
        g_free(stem);
        return NULL;
    }
    GArray *found = g_array_new(FALSE, FALSE, sizeof(sequential));
    GDir *d = g_dir_open(dir, 0, NULL);
    const char *name;
    while (d && (name = g_dir_read_name(d))) {
        char *ndot = strrchr(name, '.');
        if (!ndot || ndot == name || g_ascii_strcasecmp(ndot + 1, ext))
            continue;
        char *nstem = g_strndup(name, (size_t)(ndot - name));
        char *nprefix, *nsuffix;
        long nnumber;
        bool ntrack;
        bool alike = split_number(nstem, &nprefix, &nnumber, &nsuffix, &ntrack) &&
                     ntrack == track && !strcmp(nprefix, prefix) &&
                     !strcmp(nsuffix, suffix);
        if (alike) {
            sequential s = {nnumber, g_build_filename(dir, name, NULL)};
            if (!g_file_test(s.path, G_FILE_TEST_IS_DIR))
                g_array_append_val(found, s);
            else
                g_free(s.path);
        }
        g_free(nstem);
    }
    if (d)
        g_dir_close(d);
    g_free(dir);
    g_free(base);
    g_free(ext);
    g_free(stem);
    if (found->len < 2) {
        for (guint i = 0; i < found->len; i++)
            g_free(g_array_index(found, sequential, i).path);
        g_array_free(found, TRUE);
        return NULL;
    }
    g_array_sort(found, cmp_sequential);
    char **out = g_new0(char *, found->len + 1);
    for (guint i = 0; i < found->len; i++)
        out[i] = g_array_index(found, sequential, i).path;
    g_array_free(found, TRUE);
    return out;
}
