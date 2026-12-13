#include <stddef.h>

#include "support/icon_file_png.h"

#include "ui/icon_file.h"

static int calls;

int icon_file_png_calls(void)
{
    return calls;
}

void icon_file_png_reset(void)
{
    calls = 0;
}

cairo_surface_t *icon_load_file(const char *path, int size_px)
{
    (void)size_px;
    calls++;

    cairo_surface_t *s = cairo_image_surface_create_from_png(path);
    if (cairo_surface_status(s) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(s);
        return NULL;
    }
    return s;
}
