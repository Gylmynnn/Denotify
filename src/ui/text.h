#ifndef NOTIFD_UI_TEXT_H
#define NOTIFD_UI_TEXT_H

#include <stdbool.h>

#include <cairo.h>

#include "ui/theme.h"

/*
 * Satu-satunya pintu ke library teks. Layout dan render hanya bicara lewat
 * antarmuka ini, jadi Pango terisolasi di text_pango.c.
 */
typedef struct TextEngine TextEngine;

typedef enum {
    TEXT_ALIGN_LEFT,
    TEXT_ALIGN_CENTER,
} TextAlign;

typedef struct {
    double    max_width;   /* > 0: batas lebar, kelebihan dipotong dengan "…" */
    int       max_lines;   /* jumlah baris maksimum, >= 1 */
    TextAlign align;
    bool      markup;      /* utf8 adalah markup Pango yang sudah disanitasi (core/markup.h) */
} TextOpts;

typedef struct {
    double w, h;
} TextSize;

TextEngine *text_engine_create(void);
void        text_engine_destroy(TextEngine *te);

/* Ukuran teks sebagaimana akan digambar dengan opts yang sama. */
TextSize text_measure(TextEngine *te, const FontSpec *font, const char *utf8,
                      const TextOpts *opts);

/* Gambar dengan pojok kiri-atas kotak teks di (x, y). */
void text_draw(TextEngine *te, cairo_t *cr, const FontSpec *font, const char *utf8,
               double x, double y, const TextOpts *opts, Color color);

#endif
