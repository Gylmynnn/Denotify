#include "ui/icon_file.h"

#include <gdk-pixbuf/gdk-pixbuf.h>

#include "core/notification.h"
#include "ui/icon.h"
#include "util/log.h"

cairo_surface_t *icon_load_file(const char *path, int size_px)
{
    GError *err = NULL;
    GdkPixbuf *pb = gdk_pixbuf_new_from_file_at_size(path, size_px, size_px, &err);

    if (!pb) {
        log_debug("cannot load icon %s: %s", path, err ? err->message : "unknown error");
        g_clear_error(&err);
        return NULL;
    }

    /* Pinjam piksel pixbuf sebagai NotifImage sementara, lalu konversi ke cairo. */
    NotifImage img = {
        .width     = gdk_pixbuf_get_width(pb),
        .height    = gdk_pixbuf_get_height(pb),
        .rowstride = gdk_pixbuf_get_rowstride(pb),
        .channels  = gdk_pixbuf_get_n_channels(pb),
        .has_alpha = gdk_pixbuf_get_has_alpha(pb),
        .data      = gdk_pixbuf_get_pixels(pb),
        .len       = gdk_pixbuf_get_byte_length(pb),
    };
    cairo_surface_t *surface = icon_from_raw(&img);

    g_object_unref(pb);
    return surface;
}
