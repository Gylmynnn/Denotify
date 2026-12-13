#ifndef NOTIFD_UI_ICON_FILE_H
#define NOTIFD_UI_ICON_FILE_H

#include <cairo.h>

/*
 * Memuat file gambar (PNG, SVG, ...) menjadi image surface ARGB32 dengan sisi
 * terpanjang <= size_px (SVG dirender pada ukuran itu). NULL jika gagal.
 * Implementasi produksi: icon_file_gdk.c (gdk-pixbuf); tes memakai PNG via cairo.
 */
cairo_surface_t *icon_load_file(const char *path, int size_px);

#endif
