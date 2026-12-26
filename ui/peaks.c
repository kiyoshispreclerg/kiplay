/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "app.h"
#include "peaks.h"

#include <string.h>
#include <sys/stat.h>

/* See peaks.h. Askers wait in a list; each scan is its own process. */

typedef struct {
    char *location;
    kp_peaks_cb cb;
    void *data;
    guint timer; /* the lazy wait before scanning */
} asker;

static GList *askers;

static char *cache_path(const char *location)
{
    char *sum = g_compute_checksum_for_string(G_CHECKSUM_SHA1, location, -1);
    char *dir = g_build_filename(g_get_user_cache_dir(), "kiplay", "peaks", NULL);
    char *name = g_strdup_printf("%s.bin", sum);
    char *path = g_build_filename(dir, name, NULL);
    g_free(sum);
    g_free(dir);
    g_free(name);
    return path;
}

/* Cache file: "size mtime\n" then 2*BUCKETS bytes, peak and rms pairs. */
static bool cache_load(const char *location, kp_peaks *out)
{
    struct stat st;
    if (stat(location, &st) != 0)
        return false;
    char *path = cache_path(location);
    char *data = NULL;
    gsize len = 0;
    bool ok = g_file_get_contents(path, &data, &len, NULL);
    g_free(path);
    if (!ok)
        return false;
    long long size = 0;
    long mtime = 0;
    int used = 0;
    ok = sscanf(data, "%lld %ld%n", &size, &mtime, &used) == 2 &&
         size == (long long)st.st_size && mtime == (long)st.st_mtime &&
         len == (gsize)used + 1 + 2 * KP_PEAKS_BUCKETS;
    if (ok) {
        const uint8_t *bytes = (const uint8_t *)data + used + 1;
        for (int i = 0; i < KP_PEAKS_BUCKETS; i++) {
            out->peak[i] = bytes[2 * i];
            out->rms[i] = bytes[2 * i + 1];
        }
    }
    g_free(data);
    return ok;
}

static void cache_save(const char *location, const kp_peaks *peaks)
{
    struct stat st;
    if (stat(location, &st) != 0)
        return;
    char *path = cache_path(location);
    char *dir = g_path_get_dirname(path);
    g_mkdir_with_parents(dir, 0755);
    g_free(dir);
    GString *out = g_string_new(NULL);
    g_string_append_printf(out, "%lld %ld\n", (long long)st.st_size,
                           (long)st.st_mtime);
    for (int i = 0; i < KP_PEAKS_BUCKETS; i++) {
        g_string_append_c(out, (char)peaks->peak[i]);
        g_string_append_c(out, (char)peaks->rms[i]);
    }
    g_file_set_contents(path, out->str, (gssize)out->len, NULL);
    g_string_free(out, TRUE);
    g_free(path);
}

static bool parse_peaks(const char *text, kp_peaks *out)
{
    int n = 0, used = 0;
    if (!text || sscanf(text, "peaks %d%n", &n, &used) != 1 ||
        n != KP_PEAKS_BUCKETS)
        return false;
    const char *hex = text + used;
    while (*hex == ' ')
        hex++;
    if (strlen(hex) < 4 * KP_PEAKS_BUCKETS)
        return false;
    for (int i = 0; i < KP_PEAKS_BUCKETS; i++) {
        unsigned p = 0, r = 0;
        if (sscanf(hex + 4 * i, "%2x%2x", &p, &r) != 2)
            return false;
        out->peak[i] = (uint8_t)p;
        out->rms[i] = (uint8_t)r;
    }
    return true;
}

static void report(const char *location, const kp_peaks *peaks)
{
    for (GList *l = askers; l; l = l->next) {
        asker *a = l->data;
        if (!strcmp(a->location, location))
            a->cb(location, peaks, a->data);
    }
}

static void on_scan_done(GObject *src, GAsyncResult *res, gpointer data)
{
    char *location = data;
    char *out = NULL;
    g_subprocess_communicate_utf8_finish(G_SUBPROCESS(src), res, &out, NULL,
                                         NULL);
    kp_peaks peaks;
    if (parse_peaks(out, &peaks)) {
        cache_save(location, &peaks);
        report(location, &peaks);
    } else
        report(location, NULL);
    g_free(out);
    g_free(location);
}

static gboolean scan_now(gpointer data)
{
    asker *a = data;
    a->timer = 0;
    /* Someone else may have scanned it meanwhile. */
    kp_peaks peaks;
    if (cache_load(a->location, &peaks)) {
        report(a->location, &peaks);
        return G_SOURCE_REMOVE;
    }
    char *program = kp_engine_path();
    /* Low priority: the scan never competes with playback. */
    const char *argv[] = {"nice", "-n", "10", program, "--peaks",
                          a->location, NULL};
    GSubprocess *proc =
        g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_STDOUT_PIPE, NULL);
    if (!proc) { /* no nice around: plain, still its own process */
        const char *plain[] = {program, "--peaks", a->location, NULL};
        proc = g_subprocess_newv(plain, G_SUBPROCESS_FLAGS_STDOUT_PIPE, NULL);
    }
    g_free(program);
    if (proc) {
        g_subprocess_communicate_utf8_async(proc, NULL, NULL, on_scan_done,
                                            g_strdup(a->location));
        g_object_unref(proc);
    } else
        report(a->location, NULL);
    return G_SOURCE_REMOVE;
}

void kp_peaks_request(const char *location, int delay_ms, kp_peaks_cb cb,
                      void *data)
{
    if (!location || location[0] != '/') {
        if (cb)
            cb(location, NULL, data);
        return;
    }
    asker *a = NULL;
    for (GList *l = askers; l; l = l->next) {
        asker *x = l->data;
        if (x->cb == cb && x->data == data) {
            a = x;
            break;
        }
    }
    if (!a) {
        a = g_new0(asker, 1);
        a->cb = cb;
        a->data = data;
        askers = g_list_prepend(askers, a);
    }
    if (a->timer) {
        g_source_remove(a->timer);
        a->timer = 0;
    }
    g_free(a->location);
    a->location = g_strdup(location);
    kp_peaks peaks;
    if (cache_load(location, &peaks)) {
        cb(location, &peaks, data);
        return;
    }
    /* Lazy: only scan a file still being asked for after the wait, so
     * skipping or hovering over tracks scans nothing. */
    a->timer = g_timeout_add(delay_ms > 0 ? delay_ms : 1, scan_now, a);
}

/* Loudness to colour: quiet blue through green and yellow to red. */
static void heat_colour(int rms, bool heard, GdkColor *c)
{
    double t = rms / 255.0;
    double r, g, b;
    if (t < 0.33) {
        r = 0.15;
        g = 0.35 + t;
        b = 0.95 - t * 1.5;
    } else if (t < 0.66) {
        r = (t - 0.33) * 2.6;
        g = 0.85;
        b = 0.45 - (t - 0.33) * 1.2;
    } else {
        r = 0.95;
        g = 0.85 - (t - 0.66) * 1.9;
        b = 0.08;
    }
    double dim = heard ? 1.0 : 0.42;
    c->red = (guint16)(CLAMP(r, 0, 1) * dim * 65535);
    c->green = (guint16)(CLAMP(g, 0, 1) * dim * 65535);
    c->blue = (guint16)(CLAMP(b, 0, 1) * dim * 65535);
}

void kp_peaks_draw(GdkWindow *window, int x, int y, int width, int height,
                   const kp_peaks *peaks, double fraction, int column_px)
{
    if (!window || width <= 0 || height <= 0 || !peaks)
        return;
    if (column_px < 1)
        column_px = 1;
    int heard_x = fraction < 0 ? -1
                               : (int)(CLAMP(fraction, 0, 1) * width);
    GdkGC *gc = gdk_gc_new(window);
    for (int px = 0; px < width; px += column_px) {
        int from = px * KP_PEAKS_BUCKETS / width;
        int to = (px + column_px) * KP_PEAKS_BUCKETS / width;
        if (to <= from)
            to = from + 1;
        int peak = 0, rms = 0;
        for (int i = from; i < to && i < KP_PEAKS_BUCKETS; i++) {
            if (peaks->peak[i] > peak)
                peak = peaks->peak[i];
            if (peaks->rms[i] > rms)
                rms = peaks->rms[i];
        }
        int h = 2 + (height - 4) * peak / 255;
        GdkColor c;
        heat_colour(rms, px < heard_x, &c);
        gdk_gc_set_rgb_fg_color(gc, &c);
        gdk_draw_rectangle(window, gc, TRUE, x + px, y + (height - h) / 2,
                           column_px, h);
    }
    if (heard_x >= 0) {
        GdkColor white = {0, 65535, 65535, 65535};
        gdk_gc_set_rgb_fg_color(gc, &white);
        gdk_draw_rectangle(window, gc, TRUE, x + CLAMP(heard_x, 0, width - 1),
                           y, 1, height);
    }
    g_object_unref(gc);
}
