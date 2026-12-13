#include <stdio.h>
#include <stdlib.h>

#include "ui/layout.h"

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n",                     \
                    __FILE__, __LINE__, #cond);                              \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

static Notification *make(const char *summary, const char *body)
{
    Notification *n = notification_new();

    CHECK(n != NULL);
    CHECK(notification_set_text(n, "Screenshot Tool", "", summary, body) == 0);
    return n;
}

static bool inside_card(const Layout *l, Rect r)
{
    const double eps = 0.01;

    return r.x >= -eps && r.y >= -eps &&
           r.x + r.w <= l->width + eps && r.y + r.h <= l->height + eps;
}

static Hit hit_center(const Layout *l, Rect r)
{
    return layout_hit_test(l, r.x + r.w / 2, r.y + r.h / 2);
}

static void test_reference_card(TextEngine *te, const Theme *th)
{
    Notification *n = make("Screenshot!", "Full screenshot saved and copied to clipboard");
    Layout l;

    CHECK(notification_add_action(n, "open", "Open") == 0);
    CHECK(notification_add_action(n, "delete", "Delete") == 0);
    layout_compute(&l, te, th, n);

    CHECK(l.width == th->width);
    CHECK(l.height > 130 && l.height < 160);   /* proporsi gambar referensi, skala 1.5x */
    CHECK(l.n_buttons == 2);

    CHECK(inside_card(&l, l.header));
    CHECK(inside_card(&l, l.app_name));
    CHECK(inside_card(&l, l.close));
    CHECK(inside_card(&l, l.icon));
    CHECK(inside_card(&l, l.badge));
    CHECK(inside_card(&l, l.title));
    CHECK(inside_card(&l, l.body));
    CHECK(inside_card(&l, l.buttons[0]));
    CHECK(inside_card(&l, l.buttons[1]));

    /* tombol sebaris, sama lebar, tidak bertumpuk, urut sesuai aksi */
    CHECK(l.buttons[0].y == l.buttons[1].y);
    CHECK(l.buttons[0].w == l.buttons[1].w);
    CHECK(l.buttons[0].x + l.buttons[0].w <= l.buttons[1].x);
    CHECK(l.button_action[0] == 0 && l.button_action[1] == 1);

    /* judul di atas isi, keduanya di kanan ikon */
    CHECK(l.title.y + l.title.h <= l.body.y + 0.01);
    CHECK(l.title.x >= l.icon.x + l.icon.w);

    /* hit-test */
    CHECK(hit_center(&l, l.close).kind == HIT_CLOSE);
    CHECK(hit_center(&l, l.buttons[0]).kind == HIT_BUTTON);
    CHECK(hit_center(&l, l.buttons[0]).index == 0);
    CHECK(hit_center(&l, l.buttons[1]).index == 1);
    CHECK(hit_center(&l, l.title).kind == HIT_CARD);
    CHECK(layout_hit_test(&l, -1, -1).kind == HIT_NONE);
    CHECK(layout_hit_test(&l, l.width + 5, 5).kind == HIT_NONE);

    notification_destroy(n);
}

static void test_without_actions(TextEngine *te, const Theme *th)
{
    Notification *plain = make("Halo", "tanpa aksi");
    Notification *with  = make("Halo", "tanpa aksi");
    Layout lp, lw;

    CHECK(notification_add_action(with, "open", "Open") == 0);
    layout_compute(&lp, te, th, plain);
    layout_compute(&lw, te, th, with);

    CHECK(lp.n_buttons == 0);
    CHECK(lp.height < lw.height);
    CHECK(hit_center(&lp, lp.icon).kind == HIT_CARD);

    notification_destroy(plain);
    notification_destroy(with);
}

static void test_default_action_is_not_a_button(TextEngine *te, const Theme *th)
{
    Notification *n = make("Klik aku", "");
    Layout l;

    CHECK(notification_add_action(n, "default", "Buka") == 0);
    CHECK(notification_add_action(n, "reply", "Balas") == 0);
    layout_compute(&l, te, th, n);

    CHECK(l.n_buttons == 1);
    CHECK(l.button_action[0] == 1);
    CHECK(l.body.h == 0);                       /* isi kosong tidak memakan ruang */

    notification_destroy(n);
}

static void test_button_clamp(TextEngine *te, const Theme *th)
{
    Notification *n = make("Banyak aksi", "x");
    Layout l;

    for (int i = 0; i < 6; i++)
        CHECK(notification_add_action(n, "k", "Aksi") == 0);
    layout_compute(&l, te, th, n);

    CHECK(l.n_buttons == LAYOUT_MAX_BUTTONS);
    CHECK(inside_card(&l, l.buttons[LAYOUT_MAX_BUTTONS - 1]));

    notification_destroy(n);
}

static void test_scaled_layout(TextEngine *te, const Theme *th)
{
    Notification *n = make("Screenshot!", "Full screenshot saved and copied to clipboard");
    Theme big, frac;
    Layout a, b, f;

    CHECK(notification_add_action(n, "open", "Open") == 0);
    CHECK(notification_add_action(n, "delete", "Delete") == 0);

    theme_scaled(&big, th, 2.0);
    layout_compute(&a, te, th, n);
    layout_compute(&b, te, &big, n);

    /* ukuran tetap rasional: lebar tepat 2x, tinggi kira-kira 2x (metrik teks ikut font) */
    CHECK(b.width == 2 * a.width);
    CHECK(b.height > 1.9 * a.height && b.height < 2.1 * a.height);
    CHECK(b.close.w == 2 * a.close.w && b.icon.w == 2 * a.icon.w);
    CHECK(b.buttons[0].h == 2 * a.buttons[0].h);
    CHECK(b.n_buttons == 2);

    /* hit-test bekerja pada koordinat berskala, dan area klik tidak ikut skala lama */
    CHECK(hit_center(&b, b.close).kind == HIT_CLOSE);
    CHECK(hit_center(&b, b.buttons[1]).kind == HIT_BUTTON && hit_center(&b, b.buttons[1]).index == 1);
    CHECK(layout_hit_test(&a, b.close.x + b.close.w / 2, b.close.y + b.close.h / 2).kind == HIT_NONE);

    /* 1.75: lebar kartu bulat, dan semua rect tetap di dalam kartu */
    theme_scaled(&frac, th, 1.75);
    layout_compute(&f, te, &frac, n);
    CHECK(f.width == 578);
    CHECK(inside_card(&f, f.close) && inside_card(&f, f.icon) && inside_card(&f, f.title));
    CHECK(inside_card(&f, f.buttons[0]) && inside_card(&f, f.buttons[1]));
    CHECK(f.buttons[0].x == frac.pad_x && f.buttons[1].x + f.buttons[1].w <= f.width - frac.pad_x + 0.01);

    notification_destroy(n);
}

int main(void)
{
    Theme th;
    TextEngine *te = text_engine_create();

    CHECK(te != NULL);
    theme_default(&th);

    test_reference_card(te, &th);
    test_without_actions(te, &th);
    test_default_action_is_not_a_button(te, &th);
    test_button_clamp(te, &th);
    test_scaled_layout(te, &th);

    text_engine_destroy(te);
    puts("layout: all tests passed");
    return 0;
}
