/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "app.h"
#include "i18n.h"
#include "peaks.h"

#include <string.h>

/* The heat bar in the transport bar: the seek bar as the music itself
 * (peaks.h draws it), the part already heard bright and the rest dim.
 * Optional ([playback] heat_bar, off by default) and only for audio:
 * while it shows it takes the seek bar's place, and clicking or
 * dragging seeks. Until the data arrives (or for streams, MIDI and
 * game music, which have no scan) the plain seek bar stays. */

static struct {
    GtkWidget *area;
    char *for_location; /* the file the data (or the request) is for */
    kp_peaks peaks;
    bool ready;
    bool dragging;
    double drag_fraction;
} heat;

static void on_peaks(const char *location, const kp_peaks *peaks, void *data)
{
    (void)data;
    if (!heat.for_location || strcmp(heat.for_location, location))
        return;
    heat.ready = peaks != NULL;
    if (peaks)
        heat.peaks = *peaks;
    if (heat.area)
        gtk_widget_queue_draw(heat.area);
}

static gboolean on_expose(GtkWidget *w, GdkEventExpose *ev, gpointer data)
{
    (void)ev;
    kp_app *app = data;
    const kp_playing *p = &app->playing;
    if (!heat.ready)
        return TRUE;
    double fraction = heat.dragging ? heat.drag_fraction
                      : p->duration > 0 ? p->position / p->duration : 0;
    int column = kp_prefs_get_int(app->prefs, "playback", "heat_bar_column", 1, 1, 8);
    kp_peaks_draw(w->window, 0, 0, w->allocation.width, w->allocation.height,
                  &heat.peaks, fraction, column);
    return TRUE;
}

static double fraction_at(GtkWidget *w, double x)
{
    return CLAMP(x / MAX(w->allocation.width, 1), 0, 1);
}

static gboolean on_press(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    (void)data;
    if (ev->button != 1)
        return FALSE;
    heat.dragging = true;
    heat.drag_fraction = fraction_at(w, ev->x);
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean on_motion(GtkWidget *w, GdkEventMotion *ev, gpointer data)
{
    (void)data;
    if (!heat.dragging)
        return FALSE;
    heat.drag_fraction = fraction_at(w, ev->x);
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean on_release(GtkWidget *w, GdkEventButton *ev, gpointer data)
{
    kp_app *app = data;
    if (ev->button != 1 || !heat.dragging)
        return FALSE;
    heat.dragging = false;
    if (app->playing.duration > 0)
        kp_player_seek(app, heat.drag_fraction * app->playing.duration);
    gtk_widget_queue_draw(w);
    return TRUE;
}

static gboolean on_scroll(GtkWidget *w, GdkEventScroll *ev, gpointer data)
{
    (void)w;
    kp_player_seek_relative(data, ev->direction == GDK_SCROLL_UP ? 5 : -5);
    return TRUE;
}

GtkWidget *kp_heatbar_new(kp_app *app)
{
    heat.area = gtk_drawing_area_new();
    gtk_widget_set_size_request(heat.area, -1, 30);
    gtk_widget_add_events(heat.area, GDK_BUTTON_PRESS_MASK |
                                          GDK_BUTTON_RELEASE_MASK |
                                          GDK_POINTER_MOTION_MASK |
                                          GDK_SCROLL_MASK);
    g_signal_connect(heat.area, "expose-event", G_CALLBACK(on_expose), app);
    g_signal_connect(heat.area, "button-press-event", G_CALLBACK(on_press), app);
    g_signal_connect(heat.area, "motion-notify-event", G_CALLBACK(on_motion),
                     app);
    g_signal_connect(heat.area, "button-release-event", G_CALLBACK(on_release),
                     app);
    g_signal_connect(heat.area, "scroll-event", G_CALLBACK(on_scroll), app);
    gtk_widget_set_tooltip_text(heat.area, _("The music, loud parts in red; "
                                             "click or drag to seek"));
    gtk_widget_set_no_show_all(heat.area, TRUE);
    return heat.area;
}

/* Called with the transport bar's updates: decide what shows, ask for
 * the playing track's peaks, and keep the heard part moving. */
void kp_heatbar_update(kp_app *app)
{
    const kp_playing *p = &app->playing;
    bool want = kp_prefs_get_bool(app->prefs, "playback", "heat_bar", false) &&
                p->loaded && !p->has_video && p->location &&
                p->location[0] == '/' && p->duration > 0;
    if (want && (!heat.for_location ||
                 strcmp(heat.for_location, p->location))) {
        g_free(heat.for_location);
        heat.for_location = g_strdup(p->location);
        heat.ready = false;
        kp_peaks_request(p->location, 1500, on_peaks, NULL);
    }
    bool show = want && heat.ready && heat.for_location &&
                !strcmp(heat.for_location, p->location);
    if (show) {
        gtk_widget_hide(app->seek);
        gtk_widget_show(heat.area);
        gtk_widget_queue_draw(heat.area);
    } else {
        gtk_widget_hide(heat.area);
        gtk_widget_show(app->seek);
    }
}
