#ifndef NOTIFD_TESTS_FAKE_WAYLAND_H
#define NOTIFD_TESTS_FAKE_WAYLAND_H

#include <stdbool.h>
#include <stddef.h>

#include "backend/wayland.h"

/*
 * Pengganti backend/wayland.c untuk tes: tidak ada Wayland, hanya mencatat
 * kartu apa yang sedang "tampil" dan di mana. Dilink sebagai ganti wayland.c.
 */
typedef struct {
    uint32_t       id;
    WlCardGeometry geo;
    WlDrawFn       draw;
    void          *userdata;
    bool           alive;
    size_t         redraws;   /* jumlah wl_backend_redraw() */
} FakeSurface;

WlBackend         *fake_wl_backend(void);
void               fake_wl_reset(void);
size_t             fake_wl_alive_count(void);
const FakeSurface *fake_wl_find(uint32_t id);   /* NULL jika tidak tampil */
WlCursorShape      fake_wl_cursor(void);        /* kursor terakhir yang diminta */

/* Panggil callback gambar milik kartu pada surface sebesar geometrinya. Caller destroy. */
cairo_surface_t *fake_wl_render(uint32_t id);

#endif
