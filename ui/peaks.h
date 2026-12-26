/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef KP_UI_PEAKS_H
#define KP_UI_PEAKS_H

#include <gtk/gtk.h>
#include <stdbool.h>
#include <stdint.h>

/* The shape of a song: a peak and an RMS (0-255) per bucket across the
 * whole file, for drawing it as a heat bar. Shared by whoever wants to
 * show it (the transport bar today, maybe the track tooltip later), so
 * the data, the cache and the drawing live here, not in a widget.
 *
 * Getting the data is lazy on purpose: kp_peaks_request waits until
 * the file has been asked for a moment (skipping through tracks scans
 * nothing), then decodes it once at 8 kHz in a low-priority
 * kiplay-audio --peaks process and caches the result in
 * ~/.cache/kiplay/peaks, checked against size and mtime, so a song is
 * scanned once ever. A cached song answers at once. */

#define KP_PEAKS_BUCKETS 1000

typedef struct {
    uint8_t peak[KP_PEAKS_BUCKETS];
    uint8_t rms[KP_PEAKS_BUCKETS];
} kp_peaks;

/* Called when the data is ready; peaks is NULL when there is none
 * (stream, MIDI, game music, unreadable). The pointer is only valid
 * during the call: copy it to keep it. */
typedef void (*kp_peaks_cb)(const char *location, const kp_peaks *peaks,
                            void *data);

/* Ask for a local file's peaks, waiting delay_ms before scanning so
 * passing over tracks scans nothing. Several askers can wait at once
 * (the transport bar, a tooltip); asking again with the same cb+data
 * replaces that asker's earlier request. A cached song answers at
 * once, during this call. */
void kp_peaks_request(const char *location, int delay_ms, kp_peaks_cb cb,
                      void *data);

/* Draw the heat bar into window at x,y,w,h: columns column_px wide
 * (1 = finest), height by peak, colour by loudness (quiet blue to
 * loud red), the part before fraction (0-1, <0 for none) bright and
 * the rest dim, with a playhead line at fraction. */
void kp_peaks_draw(GdkWindow *window, int x, int y, int width, int height,
                   const kp_peaks *peaks, double fraction, int column_px);

#endif
