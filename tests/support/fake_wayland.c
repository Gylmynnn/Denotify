#include "support/fake_wayland.h"

#include <string.h>

#define FAKE_MAX 16

struct WlBackend {
    int unused;
};

static struct WlBackend backend;
static FakeSurface surfaces[FAKE_MAX];
static WlCursorShape cursor;

WlBackend *fake_wl_backend(void)
{
    return &backend;
}

void fake_wl_reset(void)
{
    memset(surfaces, 0, sizeof(surfaces));
    cursor = WLB_CURSOR_DEFAULT;
}

static FakeSurface *lookup(uint32_t id)
{
    for (size_t i = 0; i < FAKE_MAX; i++) {
        if (surfaces[i].alive && surfaces[i].id == id)
            return &surfaces[i];
    }
    return NULL;
}

size_t fake_wl_alive_count(void)
{
    size_t n = 0;

    for (size_t i = 0; i < FAKE_MAX; i++)
        n += surfaces[i].alive ? 1 : 0;
    return n;
}

const FakeSurface *fake_wl_find(uint32_t id)
{
    return lookup(id);
}

int wl_backend_show(WlBackend *wl, uint32_t id, const WlCardGeometry *geo,
                    WlDrawFn draw, void *userdata)
{
    (void)wl;

    FakeSurface *s = lookup(id);
    for (size_t i = 0; !s && i < FAKE_MAX; i++) {
        if (!surfaces[i].alive)
            s = &surfaces[i];
    }
    if (!s)
        return -1;

    const size_t redraws = s->alive ? s->redraws : 0;   /* show() tidak mereset hitungan */
    *s = (FakeSurface){ .id = id, .geo = *geo, .draw = draw, .userdata = userdata,
                        .alive = true, .redraws = redraws };
    return 0;
}

void wl_backend_hide(WlBackend *wl, uint32_t id)
{
    (void)wl;

    FakeSurface *s = lookup(id);
    if (s)
        s->alive = false;
}

void wl_backend_redraw(WlBackend *wl, uint32_t id)
{
    (void)wl;

    FakeSurface *s = lookup(id);
    if (s)
        s->redraws++;
}

void wl_backend_set_cursor(WlBackend *wl, WlCursorShape shape)
{
    (void)wl;
    cursor = shape;
}

WlCursorShape fake_wl_cursor(void)
{
    return cursor;
}

cairo_surface_t *fake_wl_render(uint32_t id)
{
    const FakeSurface *s = lookup(id);
    if (!s)
        return NULL;

    cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                      s->geo.width, s->geo.height);
    cairo_t *cr = cairo_create(img);

    s->draw(cr, id, s->userdata);
    cairo_destroy(cr);
    cairo_surface_flush(img);
    return img;
}
