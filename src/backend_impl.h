/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef KP_BACKEND_IMPL_H
#define KP_BACKEND_IMPL_H

#include "backend.h"

/* For the backend implementations only (mpv.c, audioback.c): each struct
 * starts with kp_backend, and backend.c forwards the public calls through
 * its ops. */

typedef struct {
    const char *name;
    unsigned caps; /* KP_CAP_* */
    bool (*start)(kp_backend *b, char **err);
    bool (*running)(const kp_backend *b);
    int (*pid)(const kp_backend *b);
    void (*load)(kp_backend *b, const char *path, const kp_load_opts *lo);
    void (*queue)(kp_backend *b, const char *path); /* only with KP_CAP_GAPLESS */
    void (*stop)(kp_backend *b);
    void (*set_pause)(kp_backend *b, bool paused);
    void (*seek)(kp_backend *b, double seconds, bool relative);
    void (*set_volume)(kp_backend *b, int volume);
    void (*set_ticking)(kp_backend *b, bool on);
    /* Optional (KP_CAP_TRACKS): */
    void (*step_frame)(kp_backend *b, bool back);
    void (*set_track)(kp_backend *b, kp_track_type type, int id);
    void (*add_sub)(kp_backend *b, const kp_sub_file *file, bool select);
    void (*set_delay)(kp_backend *b, kp_track_type type, double seconds);
    void (*set_aspect)(kp_backend *b, const char *aspect);
    void (*set_spherical)(kp_backend *b, int mode);                   /* KP_CAP_SPHERICAL */
    void (*set_view)(kp_backend *b, double yaw, double pitch, double fov,
                     double scale);
    void (*show_text)(kp_backend *b, const char *text);
    void (*overlay)(kp_backend *b, const char *path, int x, int y, int w, int h, int stride);
    void (*set_margin_right)(kp_backend *b, double ratio);
    bool (*levels)(kp_backend *b, kp_levels *out);
    void (*set_levels)(kp_backend *b, unsigned what);
    void (*free)(kp_backend *b);
} kp_backend_ops;

struct kp_backend {
    const kp_backend_ops *ops;
};

#endif
