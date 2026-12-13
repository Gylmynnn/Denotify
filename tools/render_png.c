/*
 * Render satu notifikasi ke PNG tanpa Wayland/D-Bus, untuk menyetel tampilan.
 *   render_png OUT.png [-S UKURAN_UI] [-s SKALA_PNG] [-b RRGGBB] [-p SISA_WAKTU] [-a APP] [-t JUDUL] [-m ISI]
 *   -S = `scale` di config (mengubah ukuran kartu); -s = pembesaran PNG saja (tanpa mengubah tata letak)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/notification.h"
#include "ui/layout.h"
#include "ui/render.h"
#include "ui/text.h"
#include "ui/theme.h"

#define BACKDROP_MARGIN 14.0

/* Ikon contoh (dua jendela) dan lencana contoh, hanya untuk preview. */
static cairo_surface_t *demo_icon(int size)
{
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(s);

    cairo_set_source_rgb(cr, 0.16, 0.20, 0.22);
    cairo_paint(cr);
    cairo_set_source_rgb(cr, 0.70, 0.73, 0.72);
    cairo_rectangle(cr, size * 0.18, size * 0.25, size * 0.30, size * 0.50);
    cairo_rectangle(cr, size * 0.54, size * 0.25, size * 0.28, size * 0.35);
    cairo_fill(cr);
    cairo_destroy(cr);
    return s;
}

static cairo_surface_t *demo_badge(int size)
{
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size, size);
    cairo_t *cr = cairo_create(s);

    cairo_set_source_rgb(cr, 0.85, 0.87, 0.87);
    cairo_set_line_width(cr, size * 0.12);
    cairo_arc(cr, size / 2.0, size / 2.0, size * 0.26, 0, 2 * M_PI);
    cairo_stroke(cr);
    cairo_destroy(cr);
    return s;
}

static int usage(const char *argv0)
{
    fprintf(stderr, "usage: %s OUT.png [-s scale] [-b RRGGBB] [-p 0..1] "
                    "[-a app] [-t title] [-m body] [-S ui-scale]\n", argv0);
    return 2;
}

int main(int argc, char **argv)
{
    const char *out = NULL;
    const char *app = "Screenshot Tool", *title = "Screenshot!";
    const char *body = "Full screenshot saved and copied to clipboard";
    double scale = 1.0, ui_scale = 1.0, progress = 0.75;
    long backdrop = -1;

    for (int i = 1; i < argc; i++) {
        const bool has_val = i + 1 < argc;

        if (!strcmp(argv[i], "-s") && has_val)      scale = atof(argv[++i]);
        else if (!strcmp(argv[i], "-p") && has_val) progress = atof(argv[++i]);
        else if (!strcmp(argv[i], "-S") && has_val) ui_scale = atof(argv[++i]);
        else if (!strcmp(argv[i], "-b") && has_val) backdrop = strtol(argv[++i], NULL, 16);
        else if (!strcmp(argv[i], "-a") && has_val) app = argv[++i];
        else if (!strcmp(argv[i], "-t") && has_val) title = argv[++i];
        else if (!strcmp(argv[i], "-m") && has_val) body = argv[++i];
        else if (argv[i][0] != '-' && !out)         out = argv[i];
        else return usage(argv[0]);
    }
    if (!out || scale <= 0 || ui_scale <= 0)
        return usage(argv[0]);

    Notification *n = notification_new();
    if (!n || notification_set_text(n, app, "", title, body) < 0 ||
        notification_add_action(n, "open", "Open") < 0 ||
        notification_add_action(n, "delete", "Delete") < 0)
        return 1;

    Theme base, theme;
    theme_default(&base);
    theme_scaled(&theme, &base, ui_scale);

    TextEngine *te = text_engine_create();
    if (!te)
        return 1;

    Layout layout;
    layout_compute(&layout, te, &theme, n);

    const double margin = backdrop >= 0 ? BACKDROP_MARGIN : 0;
    const int w = (int)ceil((layout.width  + 2 * margin) * scale);
    const int h = (int)ceil((layout.height + 2 * margin) * scale);

    cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(surface);
    cairo_scale(cr, scale, scale);

    if (backdrop >= 0) {
        cairo_set_source_rgb(cr, ((backdrop >> 16) & 0xff) / 255.0,
                                 ((backdrop >> 8) & 0xff) / 255.0,
                                 (backdrop & 0xff) / 255.0);
        cairo_paint(cr);
    }
    cairo_translate(cr, margin, margin);

    RenderState st;
    render_state_init(&st);
    st.icon     = demo_icon(64);
    st.badge    = demo_badge(32);
    st.progress = progress;

    render_notification(cr, te, &theme, &layout, n, &st);

    const cairo_status_t status = cairo_surface_write_to_png(surface, out);
    if (status != CAIRO_STATUS_SUCCESS)
        fprintf(stderr, "write %s: %s\n", out, cairo_status_to_string(status));
    else
        printf("wrote %s (%dx%d, card %.0fx%.0f px)\n", out, w, h, layout.width, layout.height);

    cairo_surface_destroy(st.icon);
    cairo_surface_destroy(st.badge);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);
    text_engine_destroy(te);
    notification_destroy(n);
    return status == CAIRO_STATUS_SUCCESS ? 0 : 1;
}
