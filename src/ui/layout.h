#ifndef NOTIFD_UI_LAYOUT_H
#define NOTIFD_UI_LAYOUT_H

#include <stdbool.h>
#include <stddef.h>

#include "core/notification.h"
#include "ui/text.h"
#include "ui/theme.h"

#define LAYOUT_MAX_BUTTONS 4

typedef struct {
    double x, y, w, h;
} Rect;

/*
 * Hasil perhitungan posisi dan ukuran, dalam koordinat kartu (0,0 = pojok
 * kiri-atas kartu). Render menggambar dari struct ini, dan input memakainya
 * untuk hit-test, sehingga tampilan dan area klik tidak bisa berselisih.
 */
typedef struct {
    double width, height;

    Rect header;
    Rect app_name;
    Rect close;
    Rect icon;
    Rect badge;
    Rect title;
    Rect body;

    size_t n_buttons;
    Rect   buttons[LAYOUT_MAX_BUTTONS];
    size_t button_action[LAYOUT_MAX_BUTTONS];   /* indeks ke Notification.actions */

    /* Opsi teks yang dipakai saat mengukur; render memakai yang sama. */
    TextOpts app_name_opts;
    TextOpts title_opts;
    TextOpts body_opts;
} Layout;

typedef enum {
    HIT_NONE,     /* di luar kartu */
    HIT_CARD,     /* badan kartu */
    HIT_CLOSE,
    HIT_BUTTON,   /* index = nomor tombol di Layout.buttons */
} HitKind;

typedef struct {
    HitKind kind;
    size_t  index;
} Hit;

void layout_compute(Layout *out, TextEngine *te, const Theme *theme,
                    const Notification *n);

bool rect_contains(Rect r, double x, double y);
Hit  layout_hit_test(const Layout *l, double x, double y);

#endif
