#ifndef NOTIFD_UI_ICON_H
#define NOTIFD_UI_ICON_H

#include <cairo.h>

#include "core/notification.h"
#include "ui/icon_lookup.h"

/* Piksel mentah RGB/RGBA 8-bit -> image surface ARGB32 (premultiplied). NULL jika gagal. */
cairo_surface_t *icon_from_raw(const NotifImage *img);

/*
 * Surface baru (atau referensi baru bila sudah cukup kecil) dengan sisi
 * terpanjang <= max_px. Caller cairo_surface_destroy(). NULL jika gagal.
 */
cairo_surface_t *icon_fit(cairo_surface_t *src, int max_px);

typedef struct {
    cairo_surface_t *main;    /* gambar di lingkaran ikon; NULL = placeholder */
    cairo_surface_t *badge;   /* lencana kecil; NULL = tanpa lencana */
} NotifIcons;

/*
 * Memilih dan memuat gambar sesuai prioritas spesifikasi:
 * image-data > image-path > app_icon. Lencana = app_icon, hanya bila gambar
 * utama berasal dari sumber lain. Surface milik caller.
 */
NotifIcons icons_load(const IconEnv *env, const Notification *n, int main_px, int badge_px);

#endif
