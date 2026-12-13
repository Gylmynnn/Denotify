#ifndef NOTIFD_UI_RENDER_H
#define NOTIFD_UI_RENDER_H

#include <stdbool.h>

#include <cairo.h>

#include "core/notification.h"
#include "ui/layout.h"
#include "ui/text.h"
#include "ui/theme.h"

/* State yang berubah-ubah (hover, sisa waktu); bukan bagian dari Notification. */
typedef struct {
    cairo_surface_t *icon;     /* opsional, image surface; NULL = huruf placeholder */
    cairo_surface_t *badge;    /* opsional; NULL = lencana tidak digambar */
    double progress;           /* sisa waktu 0..1 untuk ring tombol close; < 0 = tanpa timer */
    int    hover_button;       /* indeks tombol yang di-hover, -1 = tidak ada */
    bool   hover_close;
} RenderState;

void render_state_init(RenderState *st);

/* Menggambar satu kartu pada koordinat (0,0) dari cr. Pemanggil mengatur translate/scale. */
void render_notification(cairo_t *cr, TextEngine *te, const Theme *theme,
                         const Layout *layout, const Notification *n,
                         const RenderState *st);

#endif
