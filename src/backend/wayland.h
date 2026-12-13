#ifndef NOTIFD_BACKEND_WAYLAND_H
#define NOTIFD_BACKEND_WAYLAND_H

#include <stdbool.h>
#include <stdint.h>

#include <cairo.h>

/*
 * Backend Wayland: koneksi, layer-shell, dan buffer shm. Header ini sengaja
 * tidak memuat tipe Wayland apa pun, dan backend tidak tahu soal Notification,
 * Theme, atau Layout: ia hanya menyediakan "kanvas" untuk digambar callback.
 */
typedef struct WlBackend WlBackend;

typedef struct {
    int width, height;              /* ukuran logis (px) */
    int margin_top, margin_right;   /* dari pojok kanan-atas layar */
} WlCardGeometry;

/* Menggambar kartu pada (0,0), dalam koordinat logis (skala sudah diterapkan). */
typedef void (*WlDrawFn)(cairo_t *cr, uint32_t id, void *userdata);

typedef enum {
    WLB_BUTTON_LEFT,
    WLB_BUTTON_MIDDLE,
    WLB_BUTTON_RIGHT,
    WLB_BUTTON_OTHER,
} WlButton;

typedef enum {
    WLB_CURSOR_DEFAULT,   /* panah */
    WLB_CURSOR_POINTER,   /* tangan, untuk elemen yang bisa diklik */
} WlCursorShape;

/*
 * Semua koordinat pointer dalam piksel logis, relatif terhadap pojok kiri-atas
 * kartu `id`. Handler boleh memanggil wl_backend_hide() untuk kartu itu sendiri.
 */
typedef struct {
    /* Compositor menutup surface (mis. output dicabut). Surface sudah dibuang. */
    void (*on_surface_closed)(uint32_t id, void *userdata);

    /* Pointer bergerak di atas kartu (juga saat baru masuk). */
    void (*on_pointer_motion)(uint32_t id, double x, double y, void *userdata);
    /* Pointer meninggalkan kartu. */
    void (*on_pointer_leave)(uint32_t id, void *userdata);
    void (*on_pointer_button)(uint32_t id, double x, double y, WlButton button,
                              bool pressed, void *userdata);
} WlHandlers;

WlBackend *wl_backend_create(const WlHandlers *handlers, void *userdata);
void       wl_backend_destroy(WlBackend *wl);

/*
 * Integrasi event loop. Tiap putaran:
 *   wl_backend_prepare_poll();  poll(fd, events);  wl_backend_dispatch(revents);
 * dispatch() WAJIB dipanggil setelah prepare_poll() walau poll() gagal
 * (beri revents = 0), agar pembacaan event tetap seimbang.
 */
int wl_backend_fd(const WlBackend *wl);
int wl_backend_events(const WlBackend *wl);          /* mask untuk pollfd.events */
int wl_backend_prepare_poll(WlBackend *wl);          /* 0 atau -errno */
int wl_backend_dispatch(WlBackend *wl, short revents);

/* Buat atau perbarui kartu `id`: geometri + gambar ulang. 0 atau -errno. */
int  wl_backend_show(WlBackend *wl, uint32_t id, const WlCardGeometry *geo,
                     WlDrawFn draw, void *userdata);
/* Hapus kartu `id`; tidak apa-apa bila tidak ada. */
void wl_backend_hide(WlBackend *wl, uint32_t id);

/* Gambar ulang kartu `id` dengan geometri yang sama (mis. setelah state hover berubah). */
void wl_backend_redraw(WlBackend *wl, uint32_t id);

/* Bentuk kursor selama pointer ada di atas salah satu kartu. */
void wl_backend_set_cursor(WlBackend *wl, WlCursorShape shape);

#endif
