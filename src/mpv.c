/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <gio/gio.h>
#include <gio/gunixsocketaddress.h>
#include <locale.h>
#include <math.h>
#include <string.h>
#include <unistd.h>

#include "backend_impl.h"
#include "cJSON.h"
#include "child.h"
#include "json.h"
#include "lineio.h"
#include "log.h"
#include "util.h"

/* mpv in --idle mode, driven over its JSON IPC socket
 * (https://mpv.io/manual/stable/#json-ipc). One JSON object per line each
 * way. Properties we care about are observed (mpv pushes changes), except
 * time-pos, which changes every frame: that one is asked for on a timer. */

enum {
    OBS_DURATION = 1,
    OBS_PAUSE,
    OBS_TITLE,
    OBS_TRACKS,
    OBS_METADATA,
    OBS_VO,
};
#define REQ_TIME 100

#define CONNECT_RETRY_MS 30
#define CONNECT_GIVE_UP_MS 10000
#define TICK_MS 250

typedef struct {
    kp_backend base;
    kp_backend_opts opts;
    char *program, *extra;
    char **args, **test_args;
    kp_event_cb cb;
    void *ud;

    char *sock_path;
    kp_child *child;
    GSocketConnection *conn;
    kp_lineio *io; /* queues commands until the socket exists */
    guint connect_timer, tick_timer;
    int connect_elapsed;
    bool loaded;
    /* Subtitle files to add once the file is open (mpv can't take a list
     * with titles and languages as an option), and the track to choose
     * after them: -1 = mpv's choice. */
    GArray *subs; /* of owned kp_sub_file strings */
    int sub_choice;
    /* 360° video: whether the file wants it (spherical), whether the
     * shader is in mpv's list now (shader_on, and the file it is), where
     * the view looks, and whether the output runs shaders at all
     * (gpu/gpu-next; xv and friends don't). */
    char *shader_path;
    int shader_serial;
    double view_yaw, view_pitch, view_fov, view_scale;
    int spherical; /* 0 off, 1 equirectangular, 2 cubemap (EAC) */
    bool shader_on, vo_gpu;
} mpv;

static void emit(mpv *m, kp_event_type type, double value, bool flag, const char *text)
{
    kp_event ev = {.type = type, .value = value, .flag = flag, .text = text};
    m->cb(m->ud, &ev);
}

/* ---- parsing ------------------------------------------------------------- */

/* JSON numbers use a dot, but cJSON reads and writes them with strtod and
 * sprintf, which follow LC_NUMERIC: under pt_BR "268.05" fails to parse
 * and a seek would go out as "12,5". Every cJSON call here runs in the C
 * locale, whatever the program's. */
static locale_t c_locale(void)
{
    static locale_t loc;
    if (!loc)
        loc = newlocale(LC_ALL_MASK, "C", (locale_t)0);
    return loc;
}

/* A track list has a real video track if one isn't just embedded cover art. */
static bool has_real_video(const cJSON *tracks)
{
    const cJSON *t;
    cJSON_ArrayForEach(t, tracks)
    {
        const char *type = kp_json_str(t, "type");
        if (type && !strcmp(type, "video") && !cJSON_IsTrue(cJSON_GetObjectItem(t, "albumart")))
            return true;
    }
    return false;
}

/* Tag names vary in case (ID3 "title", Vorbis "TITLE"). */
static const char *tag(const cJSON *meta, const char *name)
{
    const cJSON *t;
    cJSON_ArrayForEach(t, meta)
    {
        if (t->string && !g_ascii_strcasecmp(t->string, name) && cJSON_IsString(t) &&
            *t->valuestring)
            return t->valuestring;
    }
    return NULL;
}

static int track_type(const char *type)
{
    if (!type)
        return -1;
    if (!strcmp(type, "video"))
        return KP_TRACK_VIDEO;
    if (!strcmp(type, "audio"))
        return KP_TRACK_AUDIO;
    if (!strcmp(type, "sub"))
        return KP_TRACK_SUB;
    return -1;
}

/* The track list as kp_tracks pointing into the JSON (valid while it is). */
static kp_track *tracks_of(const cJSON *list, int *n)
{
    *n = 0;
    int size = cJSON_IsArray(list) ? cJSON_GetArraySize(list) : 0;
    kp_track *t = g_new0(kp_track, size > 0 ? size : 1);
    const cJSON *it;
    cJSON_ArrayForEach(it, list)
    {
        int type = track_type(kp_json_str(it, "type"));
        int id = (int)kp_json_num(it, "id", -1);
        if (type < 0 || id < 1)
            continue;
        t[*n] = (kp_track){
            .type = (kp_track_type)type,
            .id = id,
            .title = kp_json_str(it, "title"),
            .lang = kp_json_str(it, "lang"),
            .codec = kp_json_str(it, "codec"),
            .file = kp_json_str(it, "external-filename"),
            .selected = cJSON_IsTrue(cJSON_GetObjectItem(it, "selected")),
            .external = cJSON_IsTrue(cJSON_GetObjectItem(it, "external")),
            .albumart = cJSON_IsTrue(cJSON_GetObjectItem(it, "albumart")),
        };
        (*n)++;
    }
    return t;
}

static kp_event make_event(kp_event_type type, double value, bool flag, const char *text)
{
    return (kp_event){.type = type, .value = value, .flag = flag, .text = text};
}

void kp_mpv_parse_line(const char *line, kp_event_cb cb, void *ud)
{
    locale_t old = uselocale(c_locale());
    cJSON *j = cJSON_Parse(line);
    uselocale(old);
    if (!j)
        return;
    kp_event ev = {.type = 0};
    bool send = false;
    char *owned = NULL;
    const char *event = kp_json_str(j, "event");
    const cJSON *data = cJSON_GetObjectItem(j, "data");
    if (event && !strcmp(event, "property-change")) {
        switch ((int)kp_json_num(j, "id", 0)) {
        case OBS_DURATION:
            ev = make_event(KP_EV_DURATION, cJSON_IsNumber(data) ? data->valuedouble : -1, false, NULL);
            send = true;
            break;
        case OBS_PAUSE:
            ev = make_event(KP_EV_PAUSED, 0, cJSON_IsTrue(data), NULL);
            send = true;
            break;
        case OBS_TITLE:
            if (cJSON_IsString(data)) {
                ev = make_event(KP_EV_TITLE, 0, false, data->valuestring);
                send = true;
            }
            break;
        case OBS_TRACKS: {
            /* Whether there is a picture to show, then the tracks for the
             * menus. */
            ev = make_event(KP_EV_VIDEO, 0, has_real_video(data), NULL);
            cb(ud, &ev);
            int n;
            kp_track *tracks = tracks_of(data, &n);
            ev = (kp_event){.type = KP_EV_TRACKS, .tracks = tracks, .n_tracks = n};
            cb(ud, &ev);
            g_free(tracks);
            break;
        }
        case OBS_VO:
            ev = make_event(KP_EV_VO, 0,
                            cJSON_IsString(data) && (!strcmp(data->valuestring, "gpu") ||
                                                     !strcmp(data->valuestring, "gpu-next")),
                            cJSON_IsString(data) ? data->valuestring : NULL);
            send = true;
            break;
        case OBS_METADATA: {
            /* Audacious's "Artist - Title"; the title alone if no artist. */
            const char *title = tag(data, "title"), *artist = tag(data, "artist");
            if (title && artist)
                owned = g_strdup_printf("%s - %s", artist, title);
            ev = make_event(KP_EV_TAGS, 0, false, owned ? owned : title);
            send = true;
            break;
        }
        default:
            break;
        }
    } else if (event && !strcmp(event, "file-loaded")) {
        ev = make_event(KP_EV_LOADED, 0, false, NULL);
        send = true;
    } else if (event && !strcmp(event, "end-file")) {
        /* "stop", "quit" and "redirect" are ours or mpv's business: only
         * a file that ran out (or failed) moves the playlist on. */
        const char *reason = kp_json_str(j, "reason");
        if (reason && (!strcmp(reason, "eof") || !strcmp(reason, "error"))) {
            ev = make_event(KP_EV_ENDED, 0, !strcmp(reason, "error"), kp_json_str(j, "file_error"));
            send = true;
        }
    } else if (event && !strcmp(event, "idle")) {
        ev = make_event(KP_EV_IDLE, 0, false, NULL);
        send = true;
    } else if (!event && kp_json_num(j, "request_id", 0) == REQ_TIME && cJSON_IsNumber(data)) {
        ev = make_event(KP_EV_TIME, data->valuedouble, false, NULL);
        send = true;
    }
    if (send)
        cb(ud, &ev);
    g_free(owned);
    cJSON_Delete(j);
}

static void send_json(mpv *m, cJSON *cmd);
static cJSON *command(const char *name);
static cJSON *args_of(cJSON *cmd);
static void set_property(mpv *m, const char *name, cJSON *value);
static void set_spherical(kp_backend *b, int mode);
static void set_view(kp_backend *b, double yaw, double pitch, double fov,
                     double scale);

static void clear_subs(mpv *m)
{
    if (!m->subs)
        return;
    for (guint i = 0; i < m->subs->len; i++) {
        kp_sub_file *f = &g_array_index(m->subs, kp_sub_file, i);
        g_free((char *)f->path);
        g_free((char *)f->title);
        g_free((char *)f->lang);
    }
    g_array_set_size(m->subs, 0);
}

/* The pending subtitle files go in as sub-add, then the track is chosen:
 * the remembered one, or else mpv picks among all of them (the language
 * preference decides). */
static void add_subs(mpv *m)
{
    if (!m->subs || m->subs->len == 0)
        return;
    for (guint i = 0; i < m->subs->len; i++) {
        const kp_sub_file *f = &g_array_index(m->subs, kp_sub_file, i);
        cJSON *cmd = command("sub-add");
        cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(f->path));
        cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString("cached"));
        cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(f->title ? f->title : ""));
        cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(f->lang ? f->lang : ""));
        send_json(m, cmd);
    }
    clear_subs(m);
    /* "auto" runs mpv's own choice again, now that they are there. */
    set_property(m, "sid", m->sub_choice < 0   ? cJSON_CreateString("auto")
                           : m->sub_choice > 0 ? cJSON_CreateNumber(m->sub_choice)
                                               : cJSON_CreateString("no"));
}

static void apply_spherical(mpv *m);

static void on_parsed(void *ud, const kp_event *ev)
{
    mpv *m = ud;
    if (ev->type == KP_EV_VO) {
        m->vo_gpu = ev->flag;
        if (m->spherical && !m->vo_gpu && ev->text)
            kp_log_warn("mpv: 360 video needs the gpu output, this is %s", ev->text);
        apply_spherical(m);
        return; /* the window has no use for it */
    }
    if (ev->type == KP_EV_LOADED) {
        m->loaded = true;
        add_subs(m);
    }
    else if (ev->type == KP_EV_ENDED || ev->type == KP_EV_IDLE)
        m->loaded = false;
    m->cb(m->ud, ev);
}

/* ---- commands ------------------------------------------------------------ */

/* Takes ownership of cmd ({"command": [...]}). */
static void send_json(mpv *m, cJSON *cmd)
{
    locale_t old = uselocale(c_locale());
    char *text = cJSON_PrintUnformatted(cmd);
    uselocale(old);
    cJSON_Delete(cmd);
    if (!text)
        return;
    kp_lineio_send(m->io, text);
    cJSON_free(text);
}

static cJSON *command(const char *name)
{
    cJSON *cmd = cJSON_CreateObject();
    cJSON *arr = cJSON_AddArrayToObject(cmd, "command");
    cJSON_AddItemToArray(arr, cJSON_CreateString(name));
    return cmd;
}

static cJSON *args_of(cJSON *cmd)
{
    return cJSON_GetObjectItem(cmd, "command");
}

static void set_property(mpv *m, const char *name, cJSON *value)
{
    cJSON *cmd = command("set_property");
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(name));
    cJSON_AddItemToArray(args_of(cmd), value);
    send_json(m, cmd);
}

static void observe(mpv *m, int id, const char *name)
{
    cJSON *cmd = command("observe_property");
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateNumber(id));
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(name));
    send_json(m, cmd);
}

static void on_line(void *ud, const char *line)
{
    mpv *m = ud;
    if (!line)
        return; /* the process is going away; its exit reports it */
    if (!strstr(line, "\"request_id\":100"))
        kp_log_debug("mpv< %.200s", line);
    kp_mpv_parse_line(line, on_parsed, m);
}

static gboolean on_tick(gpointer data)
{
    mpv *m = data;
    if (m->conn && m->loaded) {
        cJSON *cmd = command("get_property");
        cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString("time-pos"));
        cJSON_AddNumberToObject(cmd, "request_id", REQ_TIME);
        send_json(m, cmd);
    }
    return G_SOURCE_CONTINUE;
}

static void set_ticking(kp_backend *b, bool on)
{
    mpv *m = (mpv *)b;
    if (on && !m->tick_timer)
        m->tick_timer = g_timeout_add(TICK_MS, on_tick, m);
    else if (!on && m->tick_timer) {
        g_source_remove(m->tick_timer);
        m->tick_timer = 0;
    }
}

/* ---- the process --------------------------------------------------------- */

static void drop_connection(mpv *m)
{
    if (m->connect_timer) {
        g_source_remove(m->connect_timer);
        m->connect_timer = 0;
    }
    kp_lineio_detach(m->io);
    if (m->conn) {
        g_io_stream_close(G_IO_STREAM(m->conn), NULL, NULL);
        g_clear_object(&m->conn);
    }
}

static gboolean try_connect(gpointer data)
{
    mpv *m = data;
    GSocketClient *client = g_socket_client_new();
    GSocketAddress *addr = g_unix_socket_address_new(m->sock_path);
    /* A unix socket connects (or fails) at once: no waiting here. */
    GSocketConnection *conn = g_socket_client_connect(client, G_SOCKET_CONNECTABLE(addr), NULL, NULL);
    g_object_unref(addr);
    g_object_unref(client);
    if (!conn) {
        m->connect_elapsed += CONNECT_RETRY_MS;
        if (m->connect_elapsed < CONNECT_GIVE_UP_MS)
            return G_SOURCE_CONTINUE;
        m->connect_timer = 0;
        kp_log_warn("mpv: no IPC socket after %d s", CONNECT_GIVE_UP_MS / 1000);
        if (m->child)
            g_subprocess_force_exit(kp_child_proc(m->child));
        return G_SOURCE_REMOVE;
    }
    m->connect_timer = 0;
    m->conn = conn;
    kp_log_debug("mpv: connected after %d ms", m->connect_elapsed);
    kp_lineio_attach(m->io, g_io_stream_get_input_stream(G_IO_STREAM(conn)),
                     g_io_stream_get_output_stream(G_IO_STREAM(conn)));
    return G_SOURCE_REMOVE;
}

static void on_exit(void *ud, const char *why)
{
    mpv *m = ud;
    kp_log_debug("mpv: exited (%s)", why);
    drop_connection(m);
    kp_child_stop(m->child);
    m->child = NULL;
    m->loaded = false;
    emit(m, KP_EV_CRASHED, 0, false, why);
}

static void shutdown_process(mpv *m)
{
    if (!m->child)
        return;
    if (m->conn)
        send_json(m, command("quit"));
    drop_connection(m);
    /* mpv quits on SIGTERM too. */
    kp_child_stop(m->child);
    m->child = NULL;
    m->loaded = false;
    unlink(m->sock_path);
}

static void mpv_free(kp_backend *b)
{
    mpv *m = (mpv *)b;
    set_ticking(b, false);
    shutdown_process(m);
    kp_lineio_free(m->io);
    clear_subs(m);
    if (m->subs)
        g_array_free(m->subs, TRUE);
    if (m->shader_path)
        unlink(m->shader_path);
    g_free(m->shader_path);
    g_free(m->sock_path);
    g_free(m->program);
    g_free(m->extra);
    g_strfreev(m->args);
    g_strfreev(m->test_args);
    g_free(m);
}

static bool running(const kp_backend *b)
{
    return ((const mpv *)b)->child != NULL;
}

static int pid(const kp_backend *b)
{
    return kp_child_pid(((const mpv *)b)->child);
}

static bool start(kp_backend *b, char **err)
{
    mpv *m = (mpv *)b;
    if (m->child)
        return true;
    unlink(m->sock_path);
    GPtrArray *argv = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(argv, g_strdup(m->program));
    if (!m->opts.use_config)
        g_ptr_array_add(argv, g_strdup("--no-config"));
    /* Keys, mouse and the on-screen controller are Kiplay's; mpv only
     * decodes and draws. */
    const char *fixed[] = {"--idle=yes",
                           "--no-terminal",
                           "--force-window=no",
                           "--keep-open=no",
                           "--osc=no",
                           "--input-default-bindings=no",
                           "--input-vo-keyboard=no",
                           "--input-cursor=no",
                           "--cursor-autohide=no",
                           NULL};
    for (int i = 0; fixed[i]; i++)
        g_ptr_array_add(argv, g_strdup(fixed[i]));
    g_ptr_array_add(argv, g_strdup_printf("--input-ipc-server=%s", m->sock_path));
    g_ptr_array_add(argv, g_strdup_printf("--volume=%d", m->opts.volume));
    if (m->opts.wid)
        g_ptr_array_add(argv, g_strdup_printf("--wid=%lu", m->opts.wid));
    for (char **t = m->args; t && *t; t++)
        g_ptr_array_add(argv, g_strdup(*t));
    for (char **t = m->test_args; t && *t; t++)
        g_ptr_array_add(argv, g_strdup(*t));
    if (m->extra && *m->extra) {
        int n;
        char **extra;
        GError *gerr = NULL;
        if (g_shell_parse_argv(m->extra, &n, &extra, &gerr)) {
            for (int i = 0; i < n; i++)
                g_ptr_array_add(argv, extra[i]);
            g_free(extra); /* the strings moved into argv */
        } else {
            kp_log_warn("mpv: extra options: %s", gerr->message);
            g_error_free(gerr);
        }
    }
    g_ptr_array_add(argv, NULL);
    m->child = kp_child_spawn((const char *const *)argv->pdata, G_SUBPROCESS_FLAGS_NONE, on_exit,
                              m, err);
    g_ptr_array_free(argv, TRUE);
    if (!m->child)
        return false;

    observe(m, OBS_DURATION, "duration");
    observe(m, OBS_PAUSE, "pause");
    observe(m, OBS_TITLE, "media-title");
    observe(m, OBS_TRACKS, "track-list");
    observe(m, OBS_METADATA, "metadata");
    observe(m, OBS_VO, "current-vo");
    m->connect_elapsed = 0;
    m->connect_timer = g_timeout_add(CONNECT_RETRY_MS, try_connect, m);
    return true;
}

/* ",name=<seconds>" with a dot whatever the locale. */
static void add_seconds(GString *o, const char *name, double v)
{
    char num[G_ASCII_DTOSTR_BUF_SIZE];
    g_string_append_printf(o, ",%s=%s", name, g_ascii_formatd(num, sizeof num, "%.3f", v));
}

char *kp_mpv_file_options(const kp_load_opts *lo)
{
    GString *o = g_string_new(NULL);
    if (lo->start > 0)
        add_seconds(o, "start", lo->start);
    if (lo->aid >= 0)
        g_string_append_printf(o, lo->aid ? ",aid=%d" : ",aid=no", lo->aid);
    /* With subtitle files the choice waits for them (see add_subs). */
    if (lo->sid >= 0 && lo->n_sub_files == 0)
        g_string_append_printf(o, lo->sid ? ",sid=%d" : ",sid=no", lo->sid);
    if (lo->audio_delay != 0)
        add_seconds(o, "audio-delay", lo->audio_delay);
    if (lo->sub_delay != 0)
        add_seconds(o, "sub-delay", lo->sub_delay);
    /* %N% quotes a value of N bytes, whatever it holds. */
    if (lo->n_sub_files > 0)
        g_string_append(o, ",sub-auto=no");
    if (lo->aspect && *lo->aspect)
        g_string_append_printf(o, ",video-aspect-override=%%%zu%%%s", strlen(lo->aspect),
                               lo->aspect);
    return g_string_free(o, FALSE);
}

static void load(kp_backend *b, const char *path, const kp_load_opts *lo)
{
    mpv *m = (mpv *)b;
    clear_subs(m);
    if (lo->n_sub_files > 0) {
        if (!m->subs)
            m->subs = g_array_new(FALSE, FALSE, sizeof(kp_sub_file));
        for (int i = 0; i < lo->n_sub_files; i++) {
            kp_sub_file f = {g_strdup(lo->sub_files[i].path), g_strdup(lo->sub_files[i].title),
                             g_strdup(lo->sub_files[i].lang)};
            g_array_append_val(m->subs, f);
        }
    }
    m->sub_choice = lo->sid;
    set_spherical(b, lo->spherical);
    set_property(m, "pause", cJSON_CreateFalse());
    /* Named arguments: mpv 0.38 put an index before the options, so the
     * positional form means different things in different versions. */
    cJSON *cmd = cJSON_CreateObject();
    cJSON *c = cJSON_AddObjectToObject(cmd, "command");
    cJSON_AddStringToObject(c, "name", "loadfile");
    cJSON_AddStringToObject(c, "url", path);
    cJSON_AddStringToObject(c, "flags", "replace");
    char *opts = kp_mpv_file_options(lo);
    if (*opts)
        cJSON_AddStringToObject(c, "options", opts + 1); /* without the first comma */
    g_free(opts);
    send_json(m, cmd);
}

static void stop(kp_backend *b)
{
    mpv *m = (mpv *)b;
    send_json(m, command("stop"));
    m->loaded = false;
    clear_subs(m);
}

static void set_pause(kp_backend *b, bool paused)
{
    set_property((mpv *)b, "pause", cJSON_CreateBool(paused));
}

static void seek(kp_backend *b, double seconds, bool relative)
{
    cJSON *cmd = command("seek");
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateNumber(seconds));
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(relative ? "relative" : "absolute"));
    send_json((mpv *)b, cmd);
}

static void step_frame(kp_backend *b, bool back)
{
    send_json((mpv *)b, command(back ? "frame-back-step" : "frame-step"));
}

static void set_volume(kp_backend *b, int volume)
{
    mpv *m = (mpv *)b;
    m->opts.volume = volume;
    set_property(m, "volume", cJSON_CreateNumber(volume));
}

static void set_track(kp_backend *b, kp_track_type type, int id)
{
    static const char *const names[] = {"vid", "aid", "sid"};
    set_property((mpv *)b, names[type], id > 0 ? cJSON_CreateNumber(id) : cJSON_CreateString("no"));
}

static void add_sub(kp_backend *b, const kp_sub_file *f, bool select)
{
    cJSON *cmd = command("sub-add");
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(f->path));
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(select ? "select" : "cached"));
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(f->title ? f->title : ""));
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(f->lang ? f->lang : ""));
    send_json((mpv *)b, cmd);
}

static void set_delay(kp_backend *b, kp_track_type type, double seconds)
{
    set_property((mpv *)b, type == KP_TRACK_SUB ? "sub-delay" : "audio-delay",
                 cJSON_CreateNumber(seconds));
}

static void set_aspect(kp_backend *b, const char *aspect)
{
    set_property((mpv *)b, "video-aspect-override",
                 cJSON_CreateString(aspect && *aspect ? aspect : "no"));
}

static void show_text(kp_backend *b, const char *text)
{
    cJSON *cmd = command("show-text");
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString(text));
    cJSON_AddItemToArray(args_of(cmd), cJSON_CreateNumber(1500));
    send_json((mpv *)b, cmd);
}

/* overlay-add id x y file offset fmt w h stride; numbers as strings, which
 * mpv parses for any command argument. */
static void overlay(kp_backend *b, const char *path, int x, int y, int w, int h, int stride)
{
    if (!path) {
        cJSON *cmd = command("overlay-remove");
        cJSON_AddItemToArray(args_of(cmd), cJSON_CreateString("0"));
        send_json((mpv *)b, cmd);
        return;
    }
    cJSON *cmd = command("overlay-add");
    cJSON *a = args_of(cmd);
    char n[32];
    cJSON_AddItemToArray(a, cJSON_CreateString("0"));
    g_snprintf(n, sizeof n, "%d", x);
    cJSON_AddItemToArray(a, cJSON_CreateString(n));
    g_snprintf(n, sizeof n, "%d", y);
    cJSON_AddItemToArray(a, cJSON_CreateString(n));
    cJSON_AddItemToArray(a, cJSON_CreateString(path));
    cJSON_AddItemToArray(a, cJSON_CreateString("0"));
    cJSON_AddItemToArray(a, cJSON_CreateString("bgra"));
    g_snprintf(n, sizeof n, "%d", w);
    cJSON_AddItemToArray(a, cJSON_CreateString(n));
    g_snprintf(n, sizeof n, "%d", h);
    cJSON_AddItemToArray(a, cJSON_CreateString(n));
    g_snprintf(n, sizeof n, "%d", stride);
    cJSON_AddItemToArray(a, cJSON_CreateString(n));
    send_json((mpv *)b, cmd);
}

/* ---- 360° video ---------------------------------------------------------- */

/* The equirectangular frame wrapped around the viewer, drawn by mpv's own
 * GPU renderer: one fragment pass at the window's size, whatever the
 * video's, and the hardware decoder's frames stay where they are. The
 * hook is before the subtitles, so they (and the chat) stay flat over the
 * view.
 *
 * Where the view looks is compiled into the shader as constants: mpv's
 * tunable shader parameters only update live on newer mpv with gpu-next,
 * and Kiplay runs on mpv 0.34 with the gpu output. So a new view is a new
 * shader file, swapped in over the IPC; the caller throttles how often
 * this happens while dragging. Each view gets
 * a fresh file name, because mpv caches a compiled shader by its path. */
/* The view as a rotation matrix and the tangent of half the field of
 * view, worked out here so the fragment shader only multiplies: per
 * pixel it is two atan and one texture fetch, nothing else. The
 * expensive pass renders into KP360VIEW at the window's size times
 * the chosen scale and a plain upscale pass puts it on screen --
 * MAINPRESUB itself cannot be resized, a saved texture can, and at
 * the video's native size a 4K mesh is millions of wasted pixels a
 * frame. The upscale is bilinear, so a smaller scale trades
 * sharpness for a quarter (at 50%) of the fragment work, which on a
 * weak GPU is the difference between playing and lagging. */
static const char spherical_shader[] =
    "//!HOOK MAINPRESUB\n"
    "//!BIND HOOKED\n"
    "%s" /* SAVE/WIDTH/HEIGHT: window size times the scale */
    "//!DESC kiplay360 equirectangular 360 video\n"
    "\n"
    "vec4 hook()\n"
    "{\n"
    "    vec2 uv = HOOKED_pos * 2.0 - 1.0;\n"
    "    float aspect = target_size.x / target_size.y;\n"
    "    vec3 base = vec3(uv.x * %s, uv.y * %s / aspect, 1.0);\n"
    "    vec3 dir = vec3(dot(vec3(%s, %s, %s), base),\n"
    "                    dot(vec3(%s, %s, %s), base),\n"
    "                    dot(vec3(%s, %s, %s), base));\n"
    "%s" /* where in the frame this direction lives, per projection */
    "    return HOOKED_tex(coord);\n"
    "}\n"
    "%s"; /* the upscale pass when scaled */

static const char spherical_equi[] =
    "    float lon = atan(dir.x, dir.z);\n"
    "    float lat = atan(dir.y, length(dir.xz));\n"
    "    vec2 coord = vec2(0.5 + lon * 0.15915494309189535,\n"
    "                      0.5 + lat * 0.31830988618379067);\n";

/* YouTube's mesh: an equi-angular cubemap, faces in a 3x2 grid --
 * left, front, right upright over bottom, back, top turned a quarter
 * turn. The dominant axis picks the face; within
 * it, atan spreads the pixels evenly by angle -- atan spans only
 * +-pi/4 across a face, so 2/pi (not the equirectangular 1/pi) is
 * what maps it onto the whole cell. */
static const char spherical_eac[] =
    /* HOOKED_pos grows downwards, so dir.y points down the screen and
     * up is -dir.y; negating dir.y itself would swap floor and ceiling
     * and turn the back face upside down. */
    "    vec3 a = abs(dir);\n"
    "    vec2 cell; vec2 fuv;\n"
    "    if (a.z >= a.x && a.z >= a.y) {\n"
    "        if (dir.z > 0.0) { cell = vec2(1.0, 0.0); fuv = vec2(dir.x, dir.y) / a.z; }\n"
    "        else { cell = vec2(1.0, 1.0); fuv = vec2(-dir.y, -dir.x) / a.z; }\n"
    "    } else if (a.x >= a.y) {\n"
    "        if (dir.x > 0.0) { cell = vec2(2.0, 0.0); fuv = vec2(-dir.z, dir.y) / a.x; }\n"
    "        else { cell = vec2(0.0, 0.0); fuv = vec2(dir.z, dir.y) / a.x; }\n"
    "    } else {\n"
    "        if (dir.y < 0.0) { cell = vec2(2.0, 1.0); fuv = vec2(dir.z, -dir.x) / a.y; }\n"
    "        else { cell = vec2(0.0, 1.0); fuv = vec2(-dir.z, -dir.x) / a.y; }\n"
    "    }\n"
    "    vec2 f = atan(fuv) * 0.63661977236758138 + 0.5;\n"
    "    vec2 coord = vec2((cell.x + f.x) / 3.0, (cell.y + f.y) * 0.5);\n";

/* Stereo mesh is the same grid transposed and mirrored, one eye per
 * half of the frame; the left eye is shown. The eye picture's size is
 * the frame turned: height wide, half the width tall. */
static const char spherical_eac_stereo[] =
    /* The stored eye is also rolled a quarter turn; rotate the view
     * back upright. HOOKED_pos grows downwards, so dir.y points down
     * the screen and up is -dir.y. */
    "    dir.xz = -dir.xz;\n"
    "    dir.xy = vec2(dir.y, -dir.x);\n"
    "    vec3 a = abs(dir);\n"
    "    vec2 cell; vec2 fuv;\n"
    "    if (a.z >= a.x && a.z >= a.y) {\n"
    "        if (dir.z > 0.0) { cell = vec2(1.0, 0.0); fuv = vec2(dir.x, dir.y) / a.z; }\n"
    "        else { cell = vec2(1.0, 1.0); fuv = vec2(-dir.y, -dir.x) / a.z; }\n"
    "    } else if (a.x >= a.y) {\n"
    "        if (dir.x > 0.0) { cell = vec2(2.0, 0.0); fuv = vec2(-dir.z, dir.y) / a.x; }\n"
    "        else { cell = vec2(0.0, 0.0); fuv = vec2(dir.z, dir.y) / a.x; }\n"
    "    } else {\n"
    "        if (dir.y < 0.0) { cell = vec2(2.0, 1.0); fuv = vec2(dir.z, -dir.x) / a.y; }\n"
    "        else { cell = vec2(0.0, 1.0); fuv = vec2(-dir.z, -dir.x) / a.y; }\n"
    "    }\n"
    "    vec2 f = atan(fuv) * 0.63661977236758138 + 0.5;\n"
    "    vec2 eye = vec2((cell.x + f.x) / 3.0, (cell.y + f.y) * 0.5);\n"
    "    vec2 coord = vec2((1.0 - eye.y) * 0.5, eye.x);\n";

static const char spherical_upscale[] =
    "\n"
    "//!HOOK MAINPRESUB\n"
    "//!BIND HOOKED\n"
    "//!BIND KP360VIEW\n"
    "//!DESC kiplay360 upscale\n"
    "\n"
    "vec4 hook()\n"
    "{\n"
    "    return KP360VIEW_tex(HOOKED_pos);\n"
    "}\n";

static void change_list(mpv *m, const char *property, const char *op, const char *value)
{
    cJSON *cmd = command("change-list");
    cJSON *a = args_of(cmd);
    cJSON_AddItemToArray(a, cJSON_CreateString(property));
    cJSON_AddItemToArray(a, cJSON_CreateString(op));
    cJSON_AddItemToArray(a, cJSON_CreateString(value));
    send_json(m, cmd);
}

/* Writes the shader for the current view to a fresh file next to the IPC
 * socket; its path (g_free it), or NULL if it can't be written. */
static char *shader_file(mpv *m)
{
    char name[64];
    g_snprintf(name, sizeof name, "kiplay360-%d-%d.glsl", (int)getpid(), ++m->shader_serial);
    char *path = g_build_filename(g_get_user_runtime_dir(), name, NULL);
    /* Pitch (positive up), then yaw (positive right), as one matrix:
     * dir = Ry(yaw) * Rx(-pitch) * base, matching the old shader. */
    double cy = cos(m->view_yaw), sy = sin(m->view_yaw);
    double cp = cos(m->view_pitch), sp = sin(m->view_pitch);
    double t = tan(m->view_fov * 0.5);
    double r[9] = {cy, sy * sp, sy * cp,
                   0, cp, -sp,
                   -sy, cy * sp, cy * cp};
    char num[12][G_ASCII_DTOSTR_BUF_SIZE];
    const char *v[12];
    v[0] = g_ascii_formatd(num[0], sizeof num[0], "%.6f", t);
    v[1] = v[0];
    for (int i = 0; i < 9; i++)
        v[2 + i] = g_ascii_formatd(num[2 + i], sizeof num[2 + i], "%.6f", r[i]);
    /* The expensive pass always renders at the window's size (times
     * the chosen scale), never the video's: MAINPRESUB otherwise runs
     * at the native size, and a 4K mesh video is 8M atan-and-fetch
     * pixels a frame to fill a window a quarter of that. The upscale
     * pass that puts it back is one plain fetch. */
    char save[128];
    char sc[G_ASCII_DTOSTR_BUF_SIZE];
    g_snprintf(save, sizeof save,
               "//!SAVE KP360VIEW\n"
               "//!WIDTH OUTPUT.w %s *\n"
               "//!HEIGHT OUTPUT.h %s *\n",
               g_ascii_formatd(sc, sizeof sc, "%.3f", m->view_scale), sc);
    const char *upscale = spherical_upscale;
    char *text = g_strdup_printf(spherical_shader, save, v[0], v[1],
                                 v[2], v[3], v[4], v[5], v[6], v[7],
                                 v[8], v[9], v[10],
                                 m->spherical == 2 ? spherical_eac
                                 : m->spherical == 3 ? spherical_eac_stereo
                                                     : spherical_equi,
                                 upscale);
    bool ok = kp_save_file(path, text, strlen(text), NULL) == 0;
    g_free(text);
    if (!ok) {
        kp_log_warn("mpv: cannot write the 360 shader to %s", path);
        g_free(path);
        return NULL;
    }
    return path;
}

/* Puts the shader in or takes it out, as spherical and the output say:
 * with another output (xv...) the video stays flat and letterboxed, as it
 * was, instead of stretched by a keepaspect=no nothing compensates. */
static void apply_spherical(mpv *m)
{
    bool on = m->spherical && m->vo_gpu;
    if (on == m->shader_on)
        return;
    if (on) {
        char *path = shader_file(m);
        if (!path)
            return;
        /* The view fills the window: no letterbox bars of its own. */
        set_property(m, "keepaspect", cJSON_CreateBool(false));
        change_list(m, "glsl-shaders", "append", path);
        m->shader_path = path;
    } else {
        change_list(m, "glsl-shaders", "remove", m->shader_path);
        set_property(m, "keepaspect", cJSON_CreateBool(true));
        unlink(m->shader_path);
        g_clear_pointer(&m->shader_path, g_free);
    }
    m->shader_on = on;
}

static void set_spherical(kp_backend *b, int mode)
{
    mpv *m = (mpv *)b;
    bool was_on = m->shader_on;
    m->spherical = mode;
    apply_spherical(m);
    if (was_on && m->shader_on)
        /* Projection changed under a live shader: swap in a new one. */
        set_view(b, m->view_yaw, m->view_pitch, m->view_fov, m->view_scale);
}

static void set_view(kp_backend *b, double yaw, double pitch, double fov,
                     double scale)
{
    mpv *m = (mpv *)b;
    m->view_yaw = yaw;
    m->view_pitch = pitch;
    m->view_fov = fov;
    m->view_scale = scale > 0 && scale <= 1 ? scale : 1;
    if (!m->shader_on)
        return; /* apply_spherical writes it when the shader goes in */
    char *path = shader_file(m);
    if (!path)
        return;
    change_list(m, "glsl-shaders", "append", path);
    change_list(m, "glsl-shaders", "remove", m->shader_path);
    unlink(m->shader_path);
    g_free(m->shader_path);
    m->shader_path = path;
}

static void set_margin_right(kp_backend *b, double ratio)
{
    set_property((mpv *)b, "video-margin-ratio-right", cJSON_CreateNumber(ratio));
}

static const kp_backend_ops mpv_ops = {
    .name = "mpv",
    .caps = KP_CAP_VIDEO | KP_CAP_TRACKS | KP_CAP_SPHERICAL,
    .start = start,
    .running = running,
    .pid = pid,
    .load = load,
    .stop = stop,
    .set_pause = set_pause,
    .seek = seek,
    .set_volume = set_volume,
    .set_ticking = set_ticking,
    .step_frame = step_frame,
    .set_track = set_track,
    .add_sub = add_sub,
    .set_delay = set_delay,
    .set_aspect = set_aspect,
    .set_spherical = set_spherical,
    .set_view = set_view,
    .show_text = show_text,
    .overlay = overlay,
    .set_margin_right = set_margin_right,
    .free = mpv_free,
};

kp_backend *kp_backend_new_mpv(const kp_backend_opts *opts, kp_event_cb cb, void *ud)
{
    mpv *m = g_new0(mpv, 1);
    m->base.ops = &mpv_ops;
    m->opts = *opts;
    m->program = g_strdup(opts->program ? opts->program : "mpv");
    m->extra = g_strdup(opts->extra);
    m->args = g_strdupv((char **)opts->args);
    m->test_args = g_strdupv((char **)opts->test_args);
    m->opts.args = NULL;
    m->opts.program = m->program;
    m->opts.extra = m->extra;
    m->opts.device = NULL;
    m->view_fov = 1.5707963267948966; /* until set_view says otherwise */
    m->view_scale = 1;
    m->cb = cb;
    m->ud = ud;
    m->io = kp_lineio_new("mpv", on_line, m);
    static int serial;
    /* Short: unix socket paths are limited to 108 bytes. */
    char name[64];
    g_snprintf(name, sizeof name, "kiplay-%d-%d.sock", (int)getpid(), ++serial);
    m->sock_path = g_build_filename(g_get_user_runtime_dir(), name, NULL);
    return &m->base;
}
