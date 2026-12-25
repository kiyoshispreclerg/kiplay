/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <string.h>

#include "app.h"

/* A running job's progress shown by the desktop's job server
 * (org.kde.JobViewServerV2: xispanel's jobviewd, Plasma's kuiserver),
 * the way Dolphin shows a copy. It is only a view: the download window
 * keeps its own progress bar, and with no server running nothing here
 * happens at all. The server's cancel button asks back through the
 * callback. No new dependency: GDBus is already used for MPRIS.
 *
 * Memory: one view per job, freed by kp_jobview_finish/free; an update
 * in flight holds a reference, so a late reply is harmless. */

#define SERVER_NAME "org.kde.JobViewServer"
#define SERVER_PATH "/JobViewServer"
#define SERVER_IFACE "org.kde.JobViewServerV2"
#define VIEW_IFACE "org.kde.JobViewV3"
#define UPDATE_MIN_US (250 * 1000) /* updates are throttled to this */
#define CAP_KILLABLE 0x1

struct kp_jobview {
    int refs; /* the owner + each update in flight */
    GDBusConnection *bus;
    char *path;
    guint sub;
    kp_jobview_cancel_cb on_cancel;
    void *data;
    bool lost; /* the server went away: stop sending */
    gint64 last_update;
    int last_percent;
    char *last_info;
};

static void on_view_signal(GDBusConnection *c, const char *sender, const char *path,
                           const char *iface, const char *member, GVariant *params, void *data)
{
    (void)c;
    (void)sender;
    (void)path;
    (void)iface;
    (void)params;
    kp_jobview *v = data;
    if (v->on_cancel && !strcmp(member, "cancelRequested"))
        v->on_cancel(v->data);
}

kp_jobview *kp_jobview_new(const char *title, kp_jobview_cancel_cb on_cancel, void *data)
{
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, NULL);
    if (!bus)
        return NULL;
    GVariantBuilder hints;
    g_variant_builder_init(&hints, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&hints, "{sv}", "application-display-name",
                          g_variant_new_string("Kiplay"));
    g_variant_builder_add(&hints, "{sv}", "application-icon-name",
                          g_variant_new_string("kiplay"));
    /* No auto-start: kuiserver's .service file would otherwise pop up a
     * second, unrelated progress window on a desktop that has no job
     * server running. */
    GVariant *ret = g_dbus_connection_call_sync(
        bus, SERVER_NAME, SERVER_PATH, SERVER_IFACE, "requestView",
        g_variant_new("(sia{sv})", "kiplay", CAP_KILLABLE, &hints), G_VARIANT_TYPE("(o)"),
        G_DBUS_CALL_FLAGS_NO_AUTO_START, 1000, NULL, NULL);
    if (!ret) {
        g_object_unref(bus);
        return NULL;
    }
    kp_jobview *v = g_new0(kp_jobview, 1);
    v->refs = 1;
    v->bus = bus;
    g_variant_get(ret, "(o)", &v->path);
    g_variant_unref(ret);
    v->on_cancel = on_cancel;
    v->data = data;
    v->last_percent = -1;
    v->sub = g_dbus_connection_signal_subscribe(bus, NULL, VIEW_IFACE, NULL, v->path, NULL,
                                                G_DBUS_SIGNAL_FLAGS_NONE, on_view_signal, v, NULL);
    GVariantBuilder props;
    g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&props, "{sv}", "title", g_variant_new_string(title));
    g_dbus_connection_call(bus, SERVER_NAME, v->path, VIEW_IFACE, "update",
                           g_variant_new("(a{sv})", &props), NULL,
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, -1, NULL, NULL, NULL);
    return v;
}

static void unref(kp_jobview *v)
{
    if (--v->refs > 0)
        return;
    g_dbus_connection_signal_unsubscribe(v->bus, v->sub);
    g_free(v->path);
    g_free(v->last_info);
    g_object_unref(v->bus);
    g_free(v);
}

/* An update the server did not take means it went away (xispanel
 * restarted, say): stop sending; the download window still shows it. */
static void on_update_reply(GObject *src, GAsyncResult *res, void *data)
{
    kp_jobview *v = data;
    GVariant *ret = g_dbus_connection_call_finish(G_DBUS_CONNECTION(src), res, NULL);
    if (ret)
        g_variant_unref(ret);
    else
        v->lost = true;
    unref(v);
}

void kp_jobview_update(kp_jobview *v, const char *info, int percent)
{
    if (!v || v->lost)
        return;
    gint64 now = g_get_monotonic_time();
    bool changed = percent != v->last_percent || g_strcmp0(info, v->last_info) != 0;
    if (!changed || now - v->last_update < UPDATE_MIN_US)
        return;
    v->last_update = now;
    v->last_percent = percent;
    g_free(v->last_info);
    v->last_info = g_strdup(info);
    GVariantBuilder props;
    g_variant_builder_init(&props, G_VARIANT_TYPE("a{sv}"));
    g_variant_builder_add(&props, "{sv}", "infoMessage",
                          g_variant_new_string(info ? info : ""));
    if (percent >= 0)
        g_variant_builder_add(&props, "{sv}", "percent",
                              g_variant_new_uint32((guint32)percent));
    v->refs++;
    g_dbus_connection_call(v->bus, SERVER_NAME, v->path, VIEW_IFACE, "update",
                           g_variant_new("(a{sv})", &props), NULL,
                           G_DBUS_CALL_FLAGS_NO_AUTO_START, 2000, NULL, on_update_reply, v);
}

void kp_jobview_finish(kp_jobview *v, unsigned error, const char *message)
{
    if (!v)
        return;
    if (!v->lost) {
        /* Synchronous: the process may be about to exit, and an unsent
         * terminate would read as a crash. */
        GVariant *ret = g_dbus_connection_call_sync(
            v->bus, SERVER_NAME, v->path, VIEW_IFACE, "terminate",
            g_variant_new("(us@a{sv})", error, message ? message : "",
                          g_variant_new_array(G_VARIANT_TYPE("{sv}"), NULL, 0)),
            NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START, 1000, NULL, NULL);
        if (ret)
            g_variant_unref(ret);
    }
    kp_jobview_free(v);
}

void kp_jobview_free(kp_jobview *v)
{
    if (!v)
        return;
    v->on_cancel = NULL; /* the job is gone: no more callbacks into it */
    unref(v);
}
