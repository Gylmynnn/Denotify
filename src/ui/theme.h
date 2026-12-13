#ifndef NOTIFD_UI_THEME_H
#define NOTIFD_UI_THEME_H

#include <stdint.h>

typedef struct {
    double r, g, b, a;   /* 0.0 - 1.0 */
} Color;

Color color_rgb(uint32_t rgb);               /* 0xRRGGBB, opak */
Color color_with_alpha(Color c, double a);

typedef struct {
    char   family[64];   /* boleh daftar dipisah koma: "Inter, Noto Sans" */
    double size;         /* px */
    int    weight;       /* 400 normal, 500 medium, 600 semibold, 700 bold */
} FontSpec;

/*
 * Semua tampilan ada di sini. Theme sengaja berupa struct data biasa
 * (tanpa pointer/heap) supaya mudah disalin, dites, dan diisi dari
 * config Lua nanti: nama field = nama key di tabel Lua.
 */
typedef struct {
    double scale;            /* faktor yang sudah diterapkan (diisi theme_scaled), 1 = asli */

    /* --- ukuran (px) --- */
    double width;
    double radius;
    double border_width;
    double pad_x;            /* padding kiri/kanan kartu */
    double header_height;
    double header_gap;       /* header -> konten */
    double actions_gap;      /* konten -> baris tombol */
    double bottom_pad;
    double icon_size;        /* diameter ikon termasuk ring */
    double icon_ring;
    double text_gap;         /* ikon -> teks */
    double line_gap;         /* judul -> isi */
    double close_size;       /* diameter tombol close */
    double close_ring;
    double button_height;
    double button_gap;       /* antar tombol */
    double button_radius;
    int    body_max_lines;
    char   icon_theme[64];   /* tema ikon pilihan; kosong = cari di semua tema */

    /* --- tumpukan di layar (pojok kanan-atas) --- */
    double margin_top;       /* tepi atas layar -> kartu teratas */
    double margin_right;
    double stack_gap;        /* antar kartu */
    int    max_visible;      /* sisanya menunggu di Store; <= 0 = tanpa batas */

    /* --- font --- */
    FontSpec font_header;
    FontSpec font_title;
    FontSpec font_body;
    FontSpec font_button;

    /* --- warna --- */
    Color bg, header_bg, border;
    Color text, text_dim;
    Color button_bg, button_hover_bg;
    Color accent_low, accent_normal, accent_critical;
} Theme;

/* Proporsi dari gambar referensi, warna Everblush. */
void theme_default(Theme *t);

/*
 * Salinan `base` yang semua ukurannya dikali `factor` (panjang dibulatkan ke piksel
 * utuh, minimal 1 bila aslinya > 0; ukuran font tidak dibulatkan). Layout dan render
 * bekerja langsung pada hasilnya, jadi metrik teks tetap pas pada ukuran akhir.
 */
void theme_scaled(Theme *out, const Theme *base, double factor);

#endif
