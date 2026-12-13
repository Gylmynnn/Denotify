#include "ui/icon.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

#include "ui/icon_file.h"
#include "util/log.h"

static unsigned premultiply(unsigned c, unsigned a)
{
    return (c * a + 127) / 255;
}

cairo_surface_t *icon_from_raw(const NotifImage *img)
{
    if (!img || !img->data || img->width < 1 || img->height < 1 ||
        (img->channels != 3 && img->channels != 4))
        return NULL;

    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
                                                    img->width, img->height);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s);
        return NULL;
    }

    unsigned char *dst = cairo_image_surface_get_data(s);
    const int stride = cairo_image_surface_get_stride(s);

    cairo_surface_flush(s);
    for (int y = 0; y < img->height; y++) {
        const uint8_t *row = img->data + (size_t)y * (size_t)img->rowstride;
        uint32_t *out = (uint32_t *)(void *)(dst + (size_t)y * (size_t)stride);

        for (int x = 0; x < img->width; x++) {
            const uint8_t *px = row + (size_t)x * (size_t)img->channels;
            const unsigned a = img->has_alpha ? px[3] : 255;

            out[x] = ((uint32_t)a << 24) |
                     ((uint32_t)premultiply(px[0], a) << 16) |
                     ((uint32_t)premultiply(px[1], a) << 8) |
                     (uint32_t)premultiply(px[2], a);
        }
    }
    cairo_surface_mark_dirty(s);
    return s;
}

cairo_surface_t *icon_fit(cairo_surface_t *src, int max_px)
{
    const int w = cairo_image_surface_get_width(src);
    const int h = cairo_image_surface_get_height(src);
    const int longest = w > h ? w : h;

    if (longest <= max_px)
        return cairo_surface_reference(src);

    const double scale = (double)max_px / longest;
    const int nw = (int)fmax(1, lround(w * scale));
    const int nh = (int)fmax(1, lround(h * scale));

    cairo_surface_t *dst = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, nw, nh);
    if (cairo_surface_status(dst) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(dst);
        return NULL;
    }

    cairo_t *cr = cairo_create(dst);
    cairo_scale(cr, (double)nw / w, (double)nh / h);
    cairo_set_source_surface(cr, src, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_paint(cr);
    cairo_destroy(cr);
    return dst;
}

/* Mengambil alih s; mengembalikan versi yang sudah dipastikan <= px. */
static cairo_surface_t *fitted(cairo_surface_t *s, int px)
{
    if (!s)
        return NULL;

    cairo_surface_t *f = icon_fit(s, px);
    cairo_surface_destroy(s);
    return f;
}

static cairo_surface_t *load_named(const IconEnv *env, const char *name, int px)
{
    char *path = icon_lookup_path(env, name, px);
    if (!path) {
        log_debug("icon \"%s\" not found", name);
        return NULL;
    }

    cairo_surface_t *s = fitted(icon_load_file(path, px), px);
    free(path);
    return s;
}

static bool has(const char *s)
{
    return s && s[0];
}

NotifIcons icons_load(const IconEnv *env, const Notification *n, int main_px, int badge_px)
{
    NotifIcons out = { NULL, NULL };
    bool main_is_app_icon = false;

    if (n->image)
        out.main = fitted(icon_from_raw(n->image), main_px);
    if (!out.main && has(n->image_path))
        out.main = load_named(env, n->image_path, main_px);
    if (!out.main && has(n->app_icon)) {
        out.main = load_named(env, n->app_icon, main_px);
        main_is_app_icon = out.main != NULL;
    }

    if (out.main && !main_is_app_icon && has(n->app_icon))
        out.badge = load_named(env, n->app_icon, badge_px);

    return out;
}
