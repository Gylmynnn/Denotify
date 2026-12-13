#include "backend/wayland.h"

#include <errno.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include <wayland-client.h>
#include <wayland-cursor.h>

#include "backend/shm.h"
#include "util/log.h"
#include "util/macros.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

#define LAYER_NAMESPACE "notifd"
#define SHM_BUFFERS     2   /* double buffering: satu dibaca compositor, satu digambar */

typedef struct Output {
    struct WlBackend *wl;
    struct wl_output *output;
    uint32_t          name;    /* nama global di registry */
    int               scale;
    struct Output    *next;
} Output;

typedef struct CardSurface {
    struct WlBackend             *wl;
    uint32_t                      id;
    struct wl_surface            *surface;
    struct zwlr_layer_surface_v1 *layer;
    bool                          configured;       /* sudah menerima configure pertama */
    bool                          redraw_pending;   /* semua buffer sibuk saat diminta gambar */
    WlCardGeometry                geo;
    ShmBuffer                    *buffers[SHM_BUFFERS];
    WlDrawFn                      draw;
    void                         *draw_userdata;
    struct CardSurface           *next;
} CardSurface;

struct WlBackend {
    struct wl_display            *display;
    struct wl_registry           *registry;
    struct wl_compositor         *compositor;
    struct wl_shm                *shm;
    struct zwlr_layer_shell_v1   *layer_shell;
    uint32_t                      layer_shell_version;

    struct wl_seat               *seat;             /* hanya seat pertama */
    struct wl_pointer            *pointer;
    uint32_t                      pointer_serial;   /* serial enter terakhir, untuk set_cursor */
    CardSurface                  *pointer_focus;
    double                        pointer_x, pointer_y;

    struct wl_cursor_theme       *cursor_theme;
    struct wl_surface            *cursor_surface;
    WlCursorShape                 cursor_shape;

    Output      *outputs;
    CardSurface *surfaces;
    int          scale;          /* skala buffer: terbesar di antara semua output */

    bool read_prepared;
    bool needs_flush;

    WlHandlers handlers;
    void      *userdata;
};

static void surface_redraw(CardSurface *cs);
static void cursor_theme_reload(WlBackend *wl);
static void apply_cursor(WlBackend *wl);

/* ------------------------------------------------------------ buffer & gambar */

static void drop_buffers(CardSurface *cs)
{
    for (int i = 0; i < SHM_BUFFERS; i++) {
        shm_buffer_destroy(cs->buffers[i]);
        cs->buffers[i] = NULL;
    }
}

static void on_buffer_release(void *userdata)
{
    CardSurface *cs = userdata;

    if (cs->redraw_pending && cs->configured)
        surface_redraw(cs);
}

/* Buffer yang bebas dipakai, dibuat saat pertama dibutuhkan. NULL = semua sibuk. */
static ShmBuffer *acquire_buffer(CardSurface *cs, int w, int h)
{
    for (int i = 0; i < SHM_BUFFERS; i++) {
        if (!cs->buffers[i]) {
            cs->buffers[i] = shm_buffer_create(cs->wl->shm, w, h);
            if (!cs->buffers[i]) {
                log_error("cannot allocate %dx%d shm buffer", w, h);
                return NULL;
            }
            shm_buffer_on_release(cs->buffers[i], on_buffer_release, cs);
            return cs->buffers[i];
        }
        if (!cs->buffers[i]->busy)
            return cs->buffers[i];
    }
    return NULL;
}

static void surface_redraw(CardSurface *cs)
{
    const int scale = cs->wl->scale;
    const int bw = cs->geo.width * scale;
    const int bh = cs->geo.height * scale;

    ShmBuffer *buf = acquire_buffer(cs, bw, bh);
    if (!buf) {
        cs->redraw_pending = true;   /* diulang saat ada buffer yang dilepas */
        return;
    }
    cs->redraw_pending = false;

    cairo_surface_t *img = cairo_image_surface_create_for_data(
        buf->data, CAIRO_FORMAT_ARGB32, bw, bh, buf->stride);
    cairo_t *cr = cairo_create(img);

    cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    cairo_scale(cr, scale, scale);
    if (cs->draw)
        cs->draw(cr, cs->id, cs->draw_userdata);

    cairo_destroy(cr);
    cairo_surface_flush(img);
    cairo_surface_destroy(img);

    wl_surface_set_buffer_scale(cs->surface, scale);
    wl_surface_attach(cs->surface, buf->buffer, 0, 0);
    wl_surface_damage_buffer(cs->surface, 0, 0, bw, bh);
    wl_surface_commit(cs->surface);
    buf->busy = true;
}

/* ------------------------------------------------------------ layer surface */

static void layer_configure(void *data, struct zwlr_layer_surface_v1 *layer,
                            uint32_t serial, uint32_t w UNUSED, uint32_t h UNUSED)
{
    CardSurface *cs = data;

    zwlr_layer_surface_v1_ack_configure(layer, serial);

    if (!cs->configured) {
        cs->configured = true;
        surface_redraw(cs);          /* buffer pertama hanya boleh setelah configure */
    } else {
        wl_surface_commit(cs->surface);
    }
}

static void surface_free(CardSurface *cs)
{
    drop_buffers(cs);
    if (cs->layer)
        zwlr_layer_surface_v1_destroy(cs->layer);
    if (cs->surface)
        wl_surface_destroy(cs->surface);
    free(cs);
}

static void surface_unlink(CardSurface *cs)
{
    if (cs->wl->pointer_focus == cs)
        cs->wl->pointer_focus = NULL;

    for (CardSurface **pp = &cs->wl->surfaces; *pp; pp = &(*pp)->next) {
        if (*pp == cs) {
            *pp = cs->next;
            return;
        }
    }
}

static void layer_closed(void *data, struct zwlr_layer_surface_v1 *layer UNUSED)
{
    CardSurface *cs = data;
    WlBackend *wl = cs->wl;
    const uint32_t id = cs->id;

    surface_unlink(cs);
    surface_free(cs);                /* setelah ini cs tidak boleh disentuh lagi */

    if (wl->handlers.on_surface_closed)
        wl->handlers.on_surface_closed(id, wl->userdata);
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {
    .configure = layer_configure,
    .closed    = layer_closed,
};

static CardSurface *find_surface(WlBackend *wl, uint32_t id)
{
    for (CardSurface *cs = wl->surfaces; cs; cs = cs->next) {
        if (cs->id == id)
            return cs;
    }
    return NULL;
}

static CardSurface *find_by_wl_surface(WlBackend *wl, struct wl_surface *surface)
{
    for (CardSurface *cs = wl->surfaces; cs; cs = cs->next) {
        if (cs->surface == surface)
            return cs;
    }
    return NULL;
}

static CardSurface *surface_create(WlBackend *wl, uint32_t id)
{
    CardSurface *cs = calloc(1, sizeof(*cs));
    if (!cs)
        return NULL;

    cs->wl = wl;
    cs->id = id;

    cs->surface = wl_compositor_create_surface(wl->compositor);
    if (!cs->surface)
        goto fail;

    cs->layer = zwlr_layer_shell_v1_get_layer_surface(
        wl->layer_shell, cs->surface, NULL /* biar compositor memilih output */,
        ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, LAYER_NAMESPACE);
    if (!cs->layer)
        goto fail;

    zwlr_layer_surface_v1_add_listener(cs->layer, &layer_listener, cs);
    zwlr_layer_surface_v1_set_anchor(cs->layer,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);

    cs->next = wl->surfaces;
    wl->surfaces = cs;
    return cs;

fail:
    surface_free(cs);
    return NULL;
}

int wl_backend_show(WlBackend *wl, uint32_t id, const WlCardGeometry *geo,
                    WlDrawFn draw, void *userdata)
{
    CardSurface *cs = find_surface(wl, id);
    const bool created = (cs == NULL);

    if (created) {
        cs = surface_create(wl, id);
        if (!cs)
            return -ENOMEM;
    }

    const bool size_changed = created || cs->geo.width != geo->width
                                      || cs->geo.height != geo->height;
    const bool margin_changed = created || cs->geo.margin_top != geo->margin_top
                                        || cs->geo.margin_right != geo->margin_right;

    cs->geo           = *geo;
    cs->draw          = draw;
    cs->draw_userdata = userdata;

    if (size_changed) {
        drop_buffers(cs);   /* ukuran buffer harus sama dengan ukuran surface */
        zwlr_layer_surface_v1_set_size(cs->layer, (uint32_t)geo->width,
                                       (uint32_t)geo->height);
    }
    if (margin_changed)
        zwlr_layer_surface_v1_set_margin(cs->layer, geo->margin_top,
                                         geo->margin_right, 0, 0);

    if (created)
        wl_surface_commit(cs->surface);   /* tanpa buffer: memancing configure pertama */
    else if (cs->configured)
        surface_redraw(cs);

    return 0;
}

void wl_backend_hide(WlBackend *wl, uint32_t id)
{
    CardSurface *cs = find_surface(wl, id);

    if (!cs)
        return;
    surface_unlink(cs);
    surface_free(cs);
}

void wl_backend_redraw(WlBackend *wl, uint32_t id)
{
    CardSurface *cs = find_surface(wl, id);

    if (cs && cs->configured)
        surface_redraw(cs);
}

void wl_backend_set_cursor(WlBackend *wl, WlCursorShape shape)
{
    wl->cursor_shape = shape;
    apply_cursor(wl);
}

/* ------------------------------------------------------------ output & skala */

static void update_scale(WlBackend *wl)
{
    int scale = 1;

    for (Output *o = wl->outputs; o; o = o->next) {
        if (o->scale > scale)
            scale = o->scale;
    }
    if (scale == wl->scale)
        return;

    wl->scale = scale;
    log_info("buffer scale is now %d", scale);

    for (CardSurface *cs = wl->surfaces; cs; cs = cs->next) {
        drop_buffers(cs);
        if (cs->configured)
            surface_redraw(cs);
    }

    cursor_theme_reload(wl);
    apply_cursor(wl);
}

static void output_geometry(void *d UNUSED, struct wl_output *o UNUSED,
                            int32_t x UNUSED, int32_t y UNUSED,
                            int32_t pw UNUSED, int32_t ph UNUSED,
                            int32_t subpixel UNUSED, const char *make UNUSED,
                            const char *model UNUSED, int32_t transform UNUSED)
{
}

static void output_mode(void *d UNUSED, struct wl_output *o UNUSED, uint32_t flags UNUSED,
                        int32_t w UNUSED, int32_t h UNUSED, int32_t refresh UNUSED)
{
}

static void output_done(void *data, struct wl_output *o UNUSED)
{
    Output *out = data;

    update_scale(out->wl);
}

static void output_scale(void *data, struct wl_output *o UNUSED, int32_t factor)
{
    Output *out = data;

    out->scale = factor;
}

static const struct wl_output_listener output_listener = {
    .geometry = output_geometry,
    .mode     = output_mode,
    .done     = output_done,
    .scale    = output_scale,
};

static void output_free(Output *o)
{
    if (wl_output_get_version(o->output) >= 3)
        wl_output_release(o->output);
    else
        wl_output_destroy(o->output);
    free(o);
}

/* ------------------------------------------------------------ kursor */

static void cursor_theme_reload(WlBackend *wl)
{
    const char *size_env = getenv("XCURSOR_SIZE");
    int size = size_env ? atoi(size_env) : 0;

    if (!wl->shm)
        return;
    if (size <= 0)
        size = 24;

    if (wl->cursor_theme) {
        wl_cursor_theme_destroy(wl->cursor_theme);
        wl->cursor_theme = NULL;
    }
    wl->cursor_theme = wl_cursor_theme_load(getenv("XCURSOR_THEME"),
                                            size * wl->scale, wl->shm);
    if (!wl->cursor_theme)
        log_warn("cannot load the cursor theme; pointer shape is left to the compositor");
}

/* Pasang gambar kursor sesuai cursor_shape; hanya bermakna saat pointer ada di kartu. */
static void apply_cursor(WlBackend *wl)
{
    static const char *const pointer_names[] = { "pointer", "hand2", "hand1", "left_ptr", NULL };
    static const char *const default_names[] = { "left_ptr", "default", "arrow", NULL };

    if (!wl->pointer || !wl->pointer_focus || !wl->cursor_theme || !wl->cursor_surface)
        return;

    const char *const *names = (wl->cursor_shape == WLB_CURSOR_POINTER) ? pointer_names
                                                                         : default_names;
    struct wl_cursor *cursor = NULL;
    for (; *names && !cursor; names++)
        cursor = wl_cursor_theme_get_cursor(wl->cursor_theme, *names);
    if (!cursor || cursor->image_count == 0)
        return;

    struct wl_cursor_image *img = cursor->images[0];
    struct wl_buffer *buf = wl_cursor_image_get_buffer(img);
    if (!buf)
        return;

    wl_pointer_set_cursor(wl->pointer, wl->pointer_serial, wl->cursor_surface,
                          (int32_t)img->hotspot_x / wl->scale,
                          (int32_t)img->hotspot_y / wl->scale);
    wl_surface_set_buffer_scale(wl->cursor_surface, wl->scale);
    wl_surface_attach(wl->cursor_surface, buf, 0, 0);
    wl_surface_damage_buffer(wl->cursor_surface, 0, 0,
                             (int32_t)img->width, (int32_t)img->height);
    wl_surface_commit(wl->cursor_surface);
}

/* ------------------------------------------------------------ pointer & seat */

static void notify_motion(WlBackend *wl)
{
    if (!wl->pointer_focus || !wl->handlers.on_pointer_motion)
        return;

    const uint32_t id = wl->pointer_focus->id;   /* salin: handler boleh membuang surface */
    wl->handlers.on_pointer_motion(id, wl->pointer_x, wl->pointer_y, wl->userdata);
}

static void pointer_enter(void *data, struct wl_pointer *pointer UNUSED, uint32_t serial,
                          struct wl_surface *surface, wl_fixed_t sx, wl_fixed_t sy)
{
    WlBackend *wl = data;

    wl->pointer_serial = serial;
    wl->pointer_focus  = find_by_wl_surface(wl, surface);
    wl->pointer_x      = wl_fixed_to_double(sx);
    wl->pointer_y      = wl_fixed_to_double(sy);

    wl->cursor_shape = WLB_CURSOR_DEFAULT;   /* handler motion boleh menggantinya */
    apply_cursor(wl);
    notify_motion(wl);
}

static void pointer_leave(void *data, struct wl_pointer *pointer UNUSED,
                          uint32_t serial UNUSED, struct wl_surface *surface)
{
    WlBackend *wl = data;
    CardSurface *cs = find_by_wl_surface(wl, surface);

    if (!cs || cs != wl->pointer_focus)
        return;

    const uint32_t id = cs->id;
    wl->pointer_focus = NULL;
    if (wl->handlers.on_pointer_leave)
        wl->handlers.on_pointer_leave(id, wl->userdata);
}

static void pointer_motion(void *data, struct wl_pointer *pointer UNUSED,
                           uint32_t time UNUSED, wl_fixed_t sx, wl_fixed_t sy)
{
    WlBackend *wl = data;

    wl->pointer_x = wl_fixed_to_double(sx);
    wl->pointer_y = wl_fixed_to_double(sy);
    notify_motion(wl);
}

static WlButton map_button(uint32_t code)
{
    switch (code) {
    case BTN_LEFT:   return WLB_BUTTON_LEFT;
    case BTN_MIDDLE: return WLB_BUTTON_MIDDLE;
    case BTN_RIGHT:  return WLB_BUTTON_RIGHT;
    default:         return WLB_BUTTON_OTHER;
    }
}

static void pointer_button(void *data, struct wl_pointer *pointer UNUSED,
                           uint32_t serial UNUSED, uint32_t time UNUSED,
                           uint32_t button, uint32_t state)
{
    WlBackend *wl = data;

    if (!wl->pointer_focus || !wl->handlers.on_pointer_button)
        return;

    const uint32_t id = wl->pointer_focus->id;
    wl->handlers.on_pointer_button(id, wl->pointer_x, wl->pointer_y, map_button(button),
                                   state == WL_POINTER_BUTTON_STATE_PRESSED, wl->userdata);
}

static void pointer_axis(void *d UNUSED, struct wl_pointer *p UNUSED, uint32_t time UNUSED,
                         uint32_t axis UNUSED, wl_fixed_t value UNUSED)
{
}

static void pointer_frame(void *d UNUSED, struct wl_pointer *p UNUSED)
{
}

static void pointer_axis_source(void *d UNUSED, struct wl_pointer *p UNUSED,
                                uint32_t source UNUSED)
{
}

static void pointer_axis_stop(void *d UNUSED, struct wl_pointer *p UNUSED,
                              uint32_t time UNUSED, uint32_t axis UNUSED)
{
}

static void pointer_axis_discrete(void *d UNUSED, struct wl_pointer *p UNUSED,
                                  uint32_t axis UNUSED, int32_t discrete UNUSED)
{
}

static const struct wl_pointer_listener pointer_listener = {
    .enter         = pointer_enter,
    .leave         = pointer_leave,
    .motion        = pointer_motion,
    .button        = pointer_button,
    .axis          = pointer_axis,
    .frame         = pointer_frame,
    .axis_source   = pointer_axis_source,
    .axis_stop     = pointer_axis_stop,
    .axis_discrete = pointer_axis_discrete,
};

static void pointer_release(WlBackend *wl)
{
    if (!wl->pointer)
        return;

    if (wl_pointer_get_version(wl->pointer) >= 3)
        wl_pointer_release(wl->pointer);
    else
        wl_pointer_destroy(wl->pointer);
    wl->pointer       = NULL;
    wl->pointer_focus = NULL;
}

static void seat_capabilities(void *data, struct wl_seat *seat, uint32_t caps)
{
    WlBackend *wl = data;
    const bool has_pointer = (caps & WL_SEAT_CAPABILITY_POINTER) != 0;

    if (has_pointer && !wl->pointer) {
        wl->pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(wl->pointer, &pointer_listener, wl);
    } else if (!has_pointer) {
        pointer_release(wl);
    }
}

static void seat_name(void *d UNUSED, struct wl_seat *s UNUSED, const char *name UNUSED)
{
}

static const struct wl_seat_listener seat_listener = {
    .capabilities = seat_capabilities,
    .name         = seat_name,
};

/* ------------------------------------------------------------ registry */

static void registry_global(void *data, struct wl_registry *registry, uint32_t name,
                            const char *interface, uint32_t version)
{
    WlBackend *wl = data;

    if (strcmp(interface, wl_compositor_interface.name) == 0) {
        if (version < 4) {
            log_error("wl_compositor v%u is too old (need >= 4)", version);
            return;
        }
        wl->compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 4);
    } else if (strcmp(interface, wl_shm_interface.name) == 0) {
        wl->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
    } else if (strcmp(interface, zwlr_layer_shell_v1_interface.name) == 0) {
        wl->layer_shell_version = version < 3 ? version : 3;
        wl->layer_shell = wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface,
                                           wl->layer_shell_version);
    } else if (strcmp(interface, wl_seat_interface.name) == 0 && !wl->seat) {
        wl->seat = wl_registry_bind(registry, name, &wl_seat_interface,
                                    version < 5 ? version : 5);
        wl_seat_add_listener(wl->seat, &seat_listener, wl);
    } else if (strcmp(interface, wl_output_interface.name) == 0) {
        Output *out = calloc(1, sizeof(*out));
        if (!out)
            return;

        out->wl     = wl;
        out->name   = name;
        out->scale  = 1;
        out->output = wl_registry_bind(registry, name, &wl_output_interface,
                                       version < 3 ? version : 3);
        wl_output_add_listener(out->output, &output_listener, out);
        out->next   = wl->outputs;
        wl->outputs = out;
    }
}

static void registry_global_remove(void *data, struct wl_registry *registry UNUSED,
                                   uint32_t name)
{
    WlBackend *wl = data;

    for (Output **pp = &wl->outputs; *pp; pp = &(*pp)->next) {
        if ((*pp)->name == name) {
            Output *gone = *pp;

            *pp = gone->next;
            output_free(gone);
            update_scale(wl);
            return;
        }
    }
}

static const struct wl_registry_listener registry_listener = {
    .global        = registry_global,
    .global_remove = registry_global_remove,
};

/* ------------------------------------------------------------ lifecycle */

WlBackend *wl_backend_create(const WlHandlers *handlers, void *userdata)
{
    WlBackend *wl = calloc(1, sizeof(*wl));
    if (!wl)
        return NULL;

    wl->handlers = *handlers;
    wl->userdata = userdata;
    wl->scale    = 1;

    wl->display = wl_display_connect(NULL);
    if (!wl->display) {
        log_error("cannot connect to the Wayland display (is WAYLAND_DISPLAY set?)");
        goto fail;
    }

    wl->registry = wl_display_get_registry(wl->display);
    wl_registry_add_listener(wl->registry, &registry_listener, wl);

    /* Roundtrip pertama: daftar global. Kedua: event awal tiap output (skala). */
    if (wl_display_roundtrip(wl->display) < 0 || wl_display_roundtrip(wl->display) < 0) {
        log_error("Wayland roundtrip failed: %s", strerror(errno));
        goto fail;
    }

    if (!wl->compositor || !wl->shm) {
        log_error("compositor lacks wl_compositor (v4+) or wl_shm");
        goto fail;
    }
    if (!wl->layer_shell) {
        log_error("compositor does not support wlr-layer-shell "
                  "(GNOME/Mutter does not; Hyprland, Sway, river, etc. do)");
        goto fail;
    }

    update_scale(wl);
    wl->cursor_surface = wl_compositor_create_surface(wl->compositor);
    if (!wl->cursor_theme)
        cursor_theme_reload(wl);
    return wl;

fail:
    wl_backend_destroy(wl);
    return NULL;
}

void wl_backend_destroy(WlBackend *wl)
{
    if (!wl)
        return;

    while (wl->surfaces) {
        CardSurface *cs = wl->surfaces;

        wl->surfaces = cs->next;
        surface_free(cs);
    }
    while (wl->outputs) {
        Output *o = wl->outputs;

        wl->outputs = o->next;
        output_free(o);
    }

    pointer_release(wl);
    if (wl->seat) {
        if (wl_seat_get_version(wl->seat) >= 5)
            wl_seat_release(wl->seat);
        else
            wl_seat_destroy(wl->seat);
    }
    if (wl->cursor_surface)
        wl_surface_destroy(wl->cursor_surface);
    if (wl->cursor_theme)
        wl_cursor_theme_destroy(wl->cursor_theme);

    if (wl->layer_shell) {
        if (wl->layer_shell_version >= 3)
            zwlr_layer_shell_v1_destroy(wl->layer_shell);
        else
            wl_proxy_destroy((struct wl_proxy *)wl->layer_shell);
    }
    if (wl->shm)
        wl_shm_destroy(wl->shm);
    if (wl->compositor)
        wl_compositor_destroy(wl->compositor);
    if (wl->registry)
        wl_registry_destroy(wl->registry);

    if (wl->display) {
        if (wl->read_prepared)
            wl_display_cancel_read(wl->display);
        wl_display_flush(wl->display);
        wl_display_disconnect(wl->display);
    }
    free(wl);
}

/* ------------------------------------------------------------ event loop */

int wl_backend_fd(const WlBackend *wl)
{
    return wl_display_get_fd(wl->display);
}

int wl_backend_events(const WlBackend *wl)
{
    return POLLIN | (wl->needs_flush ? POLLOUT : 0);
}

int wl_backend_prepare_poll(WlBackend *wl)
{
    /* prepare_read gagal bila masih ada event tertunda di antrean: habiskan dulu. */
    while (wl_display_prepare_read(wl->display) != 0) {
        if (wl_display_dispatch_pending(wl->display) < 0)
            return -errno;
    }
    wl->read_prepared = true;

    wl->needs_flush = false;
    if (wl_display_flush(wl->display) < 0) {
        if (errno != EAGAIN) {
            const int err = errno;

            wl_display_cancel_read(wl->display);
            wl->read_prepared = false;
            return -err;
        }
        wl->needs_flush = true;   /* socket penuh: tunggu POLLOUT */
    }
    return 0;
}

int wl_backend_dispatch(WlBackend *wl, short revents)
{
    if (wl->read_prepared) {
        wl->read_prepared = false;

        if (revents & POLLIN) {
            if (wl_display_read_events(wl->display) < 0)
                return -errno;
        } else {
            wl_display_cancel_read(wl->display);
        }
    }

    if (revents & (POLLERR | POLLHUP | POLLNVAL))
        return -EPIPE;

    if (wl->needs_flush && (revents & POLLOUT)) {
        if (wl_display_flush(wl->display) < 0 && errno != EAGAIN)
            return -errno;
    }

    if (wl_display_dispatch_pending(wl->display) < 0)
        return -errno;
    return 0;
}
