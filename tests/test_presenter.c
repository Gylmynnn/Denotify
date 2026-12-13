#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "presenter.h"
#include "support/fake_wayland.h"
#include "support/icon_file_png.h"
#include "ui/layout.h"

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n",                     \
                    __FILE__, __LINE__, #cond);                              \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

typedef struct {
    Theme       theme;
    TextEngine *te;
    Store      *store;
    Presenter  *presenter;

    /* Rekaman handler. Seperti App sungguhan, handler langsung menghapus
     * notifikasi dan men-sync presenter: ini menguji tidak ada use-after-free. */
    int      dismissed;
    uint32_t dismissed_id;
    int      actions;
    uint32_t action_id;
    char     action_key[32];
} Fixture;

static void close_like_app(Fixture *f, uint32_t id)
{
    CHECK(store_remove(f->store, id));
    presenter_sync(f->presenter);
}

static void on_dismiss(uint32_t id, void *userdata)
{
    Fixture *f = userdata;

    f->dismissed++;
    f->dismissed_id = id;
    close_like_app(f, id);
}

static void on_action(uint32_t id, const char *key, void *userdata)
{
    Fixture *f = userdata;

    f->actions++;
    f->action_id = id;
    snprintf(f->action_key, sizeof(f->action_key), "%s", key);
    close_like_app(f, id);   /* setelah ini `key` tidak valid lagi */
}

static const PresenterHandlers handlers = {
    .on_dismiss = on_dismiss,
    .on_action  = on_action,
};

static void fixture_init(Fixture *f, int max_visible)
{
    memset(f, 0, sizeof(*f));
    theme_default(&f->theme);
    f->theme.max_visible = max_visible;

    fake_wl_reset();
    f->te        = text_engine_create();
    f->store     = store_create(5000);
    static const IconEnv env = { .home = "/nonexistent", .data_home = "/nonexistent",
                                 .data_dirs = "/nonexistent", .theme = NULL };
    const PresenterDeps deps = {
        .wl = fake_wl_backend(), .store = f->store, .te = f->te,
        .theme = &f->theme, .icon_env = &env,
    };

    icon_file_png_reset();
    f->presenter = presenter_create(&deps, &handlers, f);
    CHECK(f->te && f->store && f->presenter);
}

static void fixture_destroy(Fixture *f)
{
    presenter_destroy(f->presenter);
    store_destroy(f->store);
    text_engine_destroy(f->te);
}

/* Notifikasi dengan tombol "Open"; opsional dengan aksi "default" (klik badan). */
static uint32_t add_ex(Fixture *f, const char *summary, bool with_default)
{
    Notification *n = notification_new();

    CHECK(n != NULL);
    CHECK(notification_set_text(n, "Test", "", summary, "isi notifikasi") == 0);
    if (with_default)
        CHECK(notification_add_action(n, "default", "Buka") == 0);
    CHECK(notification_add_action(n, "open", "Open") == 0);

    uint32_t id = store_add(f->store, n, 1000);
    CHECK(id != 0);
    return id;
}

static uint32_t add(Fixture *f, const char *summary)
{
    return add_ex(f, summary, false);
}

/* ------------------------------------------------------------ tumpukan */

static void test_stack_newest_first(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t a = add(&f, "pertama");
    presenter_sync(f.presenter);
    CHECK(fake_wl_alive_count() == 1);
    CHECK(fake_wl_find(a)->geo.margin_top == (int)f.theme.margin_top);
    CHECK(fake_wl_find(a)->geo.margin_right == (int)f.theme.margin_right);
    CHECK(fake_wl_find(a)->geo.width == (int)ceil(f.theme.width));
    CHECK(fake_wl_find(a)->geo.height > 0);

    uint32_t b = add(&f, "kedua");
    presenter_sync(f.presenter);
    CHECK(fake_wl_alive_count() == 2);

    /* terbaru di atas, yang lama didorong ke bawah sebesar tinggi kartu + jarak */
    const FakeSurface *sa = fake_wl_find(a), *sb = fake_wl_find(b);
    CHECK(sb->geo.margin_top == (int)f.theme.margin_top);
    CHECK(sa->geo.margin_top == sb->geo.margin_top + sb->geo.height + (int)f.theme.stack_gap);

    /* idempoten: sync ulang tidak mengubah apa pun */
    presenter_sync(f.presenter);
    CHECK(fake_wl_alive_count() == 2);
    CHECK(fake_wl_find(a)->geo.margin_top == sa->geo.margin_top);

    fixture_destroy(&f);
    CHECK(fake_wl_alive_count() == 0);   /* destroy menyembunyikan semuanya */
}

static void test_remove_reflows(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t a = add(&f, "a");
    uint32_t b = add(&f, "b");
    presenter_sync(f.presenter);

    CHECK(store_remove(f.store, b));
    presenter_sync(f.presenter);

    CHECK(fake_wl_alive_count() == 1);
    CHECK(fake_wl_find(b) == NULL);
    CHECK(fake_wl_find(a)->geo.margin_top == (int)f.theme.margin_top);   /* naik ke atas */

    fixture_destroy(&f);
}

static void test_max_visible_queue(void)
{
    Fixture f;
    fixture_init(&f, 2);

    uint32_t a = add(&f, "a");
    uint32_t b = add(&f, "b");
    uint32_t c = add(&f, "c");
    presenter_sync(f.presenter);

    /* hanya dua terbaru yang tampil; yang tertua menunggu di Store */
    CHECK(fake_wl_alive_count() == 2);
    CHECK(fake_wl_find(c) && fake_wl_find(b) && !fake_wl_find(a));
    CHECK(store_count(f.store) == 3);

    /* c ditutup: a naik dari antrean */
    CHECK(store_remove(f.store, c));
    presenter_sync(f.presenter);
    CHECK(fake_wl_alive_count() == 2);
    CHECK(fake_wl_find(b) && fake_wl_find(a) && !fake_wl_find(c));
    CHECK(fake_wl_find(b)->geo.margin_top == (int)f.theme.margin_top);

    fixture_destroy(&f);
}

static void test_replace_keeps_slot(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t a = add(&f, "a");
    uint32_t b = add(&f, "b");
    presenter_sync(f.presenter);
    const int top_a = fake_wl_find(a)->geo.margin_top;

    /* mengganti a (replaces_id) tidak membuat kartu baru dan tidak menggeser tumpukan */
    Notification *n = notification_new();
    CHECK(notification_set_text(n, "Test", "", "a versi baru", "") == 0);
    n->replaces_id = a;
    CHECK(store_add(f.store, n, 2000) == a);
    presenter_sync(f.presenter);

    CHECK(fake_wl_alive_count() == 2);
    CHECK(fake_wl_find(a) && fake_wl_find(b));
    CHECK(fake_wl_find(a)->geo.margin_top == top_a);   /* a tetap kartu tertua: di bawah b */

    fixture_destroy(&f);
}

static void test_draw_callback_paints_card(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t id = add(&f, "Screenshot!");
    presenter_sync(f.presenter);

    cairo_surface_t *img = fake_wl_render(id);
    CHECK(img != NULL);

    const int w = cairo_image_surface_get_width(img);
    const int h = cairo_image_surface_get_height(img);
    const int stride = cairo_image_surface_get_stride(img);
    const unsigned char *px = cairo_image_surface_get_data(img);

    /* tengah kartu opak; sudut kiri-atas transparan (sudut membulat) */
    CHECK(px[(h / 2) * stride + (w / 2) * 4 + 3] == 255);
    CHECK(px[3] == 0);
    cairo_surface_destroy(img);

    /* setelah notifikasinya hilang dari Store, callback tidak menggambar apa pun */
    CHECK(store_remove(f.store, id));
    img = fake_wl_render(id);
    CHECK(img != NULL);   /* surface fake masih ada sampai presenter_sync berikutnya */
    px = cairo_image_surface_get_data(img);
    CHECK(px[(h / 2) * stride + (w / 2) * 4 + 3] == 0);
    cairo_surface_destroy(img);

    fixture_destroy(&f);
}

static Layout layout_of(Fixture *f, uint32_t id);

/* ------------------------------------------------------------ ikon */

static void write_png(const char *path)
{
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 8, 8);
    cairo_t *cr = cairo_create(s);

    cairo_set_source_rgb(cr, 0.9, 0.2, 0.2);
    cairo_paint(cr);
    cairo_destroy(cr);
    CHECK(cairo_surface_write_to_png(s, path) == CAIRO_STATUS_SUCCESS);
    cairo_surface_destroy(s);
}

static void test_icons_cached_per_revision(void)
{
    Fixture f;
    fixture_init(&f, 5);

    char path[64] = "/tmp/notifd-presenter-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    close(fd);
    write_png(path);

    /* image-path = gambar utama, app_icon = lencana: dua pemuatan pada sync pertama */
    Notification *n = notification_new();
    CHECK(notification_set_text(n, "Test", path, "berikon", "isi") == 0);
    CHECK(notification_set_image_path(n, path) == 0);
    uint32_t id = store_add(f.store, n, 1000);
    presenter_sync(f.presenter);
    CHECK(icon_file_png_calls() == 2);

    /* sync berikutnya (mis. karena notifikasi lain) memakai cache */
    add(&f, "lain");
    presenter_sync(f.presenter);
    presenter_sync(f.presenter);
    CHECK(icon_file_png_calls() == 2);

    /* hover tidak memuat ulang apa pun, dan menggambar dengan ikon tidak crash */
    presenter_pointer_motion(f.presenter, id, 1, 1);
    cairo_surface_t *img = fake_wl_render(id);
    CHECK(img != NULL);
    cairo_surface_destroy(img);
    CHECK(icon_file_png_calls() == 2);

    /* diganti (replaces_id) = revisi baru: dimuat ulang */
    Notification *r = notification_new();
    CHECK(notification_set_text(r, "Test", path, "versi baru", "isi") == 0);
    CHECK(notification_set_image_path(r, path) == 0);
    r->replaces_id = id;
    CHECK(store_add(f.store, r, 2000) == id);
    presenter_sync(f.presenter);
    CHECK(icon_file_png_calls() == 4);

    /* dihapus lalu sync: tidak bocor (dicek ASan/LSan saat destroy) */
    CHECK(store_remove(f.store, id));
    presenter_sync(f.presenter);

    unlink(path);
    fixture_destroy(&f);
}

static void test_refresh_applies_a_new_theme(void)
{
    Fixture f;
    fixture_init(&f, 5);

    char path[64] = "/tmp/notifd-refresh-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    close(fd);
    write_png(path);

    Notification *n = notification_new();
    CHECK(notification_set_text(n, "Test", "", "skala", "isi") == 0);
    CHECK(notification_set_image_path(n, path) == 0);
    uint32_t id = store_add(f.store, n, 1000);
    presenter_sync(f.presenter);

    CHECK(fake_wl_find(id)->geo.width == 330);
    CHECK(fake_wl_find(id)->geo.margin_top == 14);
    CHECK(icon_file_png_calls() == 1);
    const int old_height = fake_wl_find(id)->geo.height;

    /* config dimuat ulang dengan scale 1.75: presenter memakai Theme baru */
    Theme base = f.theme;
    theme_scaled(&f.theme, &base, 1.75);
    presenter_sync(f.presenter);                         /* layout selalu dihitung ulang... */
    CHECK(fake_wl_find(id)->geo.width == 578);
    CHECK(icon_file_png_calls() == 1);                   /* ...tetapi ikon lama masih dipakai */

    presenter_refresh(f.presenter);                      /* refresh memaksa ikon dimuat ulang */
    CHECK(fake_wl_find(id)->geo.width == 578);
    CHECK(fake_wl_find(id)->geo.margin_top == 25);
    CHECK(fake_wl_find(id)->geo.height > old_height * 3 / 2);
    CHECK(icon_file_png_calls() == 2);

    cairo_surface_t *img = fake_wl_render(id);           /* gambar pada skala baru tidak crash */
    CHECK(img != NULL && cairo_image_surface_get_width(img) == 578);
    cairo_surface_destroy(img);

    unlink(path);
    fixture_destroy(&f);
}

static void test_image_data_and_markup_render(void)
{
    Fixture f;
    fixture_init(&f, 5);

    /* piksel mentah 4x4 merah + isi ber-markup (termasuk tag berbahaya) */
    uint8_t px[4 * 4 * 4];
    for (int i = 0; i < 16; i++) {
        px[i * 4 + 0] = 255; px[i * 4 + 1] = 0; px[i * 4 + 2] = 0; px[i * 4 + 3] = 255;
    }
    Notification *n = notification_new();
    CHECK(notification_set_text(n, "Test", "", "gambar",
                                "<b>tebal</b> & <span size=\"99999\">x</span>") == 0);
    CHECK(notification_set_image(n, 4, 4, 16, true, 8, 4, px, sizeof(px)) == 0);
    uint32_t id = store_add(f.store, n, 1000);
    presenter_sync(f.presenter);
    CHECK(icon_file_png_calls() == 0);     /* piksel mentah tidak lewat pemuat file */

    cairo_surface_t *img = fake_wl_render(id);
    CHECK(img != NULL);

    /* pusat lingkaran ikon berwarna merah dari image-data */
    const Layout l = layout_of(&f, id);
    const int cx = (int)(l.icon.x + l.icon.w / 2), cy = (int)(l.icon.y + l.icon.h / 2);
    const unsigned char *d = cairo_image_surface_get_data(img);
    const int stride = cairo_image_surface_get_stride(img);
    const unsigned char *px0 = d + cy * stride + cx * 4;     /* BGRA */
    CHECK(px0[2] > 200 && px0[1] < 60 && px0[0] < 60);
    cairo_surface_destroy(img);

    fixture_destroy(&f);
}

/* ------------------------------------------------------------ pointer */

static Layout layout_of(Fixture *f, uint32_t id)
{
    Layout l;

    layout_compute(&l, f->te, &f->theme, store_get(f->store, id));
    return l;
}

static void center(Rect r, double *x, double *y)
{
    *x = r.x + r.w / 2;
    *y = r.y + r.h / 2;
}

static void click(Fixture *f, uint32_t id, double x, double y, WlButton b)
{
    presenter_pointer_motion(f->presenter, id, x, y);
    presenter_pointer_button(f->presenter, id, x, y, b, true);
    presenter_pointer_button(f->presenter, id, x, y, b, false);
}

static void test_hover_redraw_and_cursor(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t id = add(&f, "hover");
    presenter_sync(f.presenter);
    const Layout l = layout_of(&f, id);
    double cx, cy, bx, by, tx, ty;
    center(l.close, &cx, &cy);
    center(l.buttons[0], &bx, &by);
    center(l.title, &tx, &ty);

    /* di badan kartu: tidak ada perubahan visual, kursor tetap panah */
    presenter_pointer_motion(f.presenter, id, tx, ty);
    CHECK(fake_wl_find(id)->redraws == 0);
    CHECK(fake_wl_cursor() == WLB_CURSOR_DEFAULT);

    /* masuk ke tombol close: gambar ulang sekali, kursor jadi tangan */
    presenter_pointer_motion(f.presenter, id, cx, cy);
    CHECK(fake_wl_find(id)->redraws == 1);
    CHECK(fake_wl_cursor() == WLB_CURSOR_POINTER);

    /* gerak di dalam elemen yang sama: tidak menggambar ulang */
    presenter_pointer_motion(f.presenter, id, cx + 1, cy);
    CHECK(fake_wl_find(id)->redraws == 1);

    /* pindah ke tombol aksi: gambar ulang lagi */
    presenter_pointer_motion(f.presenter, id, bx, by);
    CHECK(fake_wl_find(id)->redraws == 2);
    CHECK(fake_wl_cursor() == WLB_CURSOR_POINTER);

    /* kembali ke badan, lalu keluar kartu */
    presenter_pointer_motion(f.presenter, id, tx, ty);
    CHECK(fake_wl_find(id)->redraws == 3);
    CHECK(fake_wl_cursor() == WLB_CURSOR_DEFAULT);

    presenter_pointer_motion(f.presenter, id, bx, by);
    presenter_pointer_leave(f.presenter, id);
    CHECK(fake_wl_find(id)->redraws == 5);   /* masuk tombol (+1), keluar (+1) */
    CHECK(fake_wl_cursor() == WLB_CURSOR_DEFAULT);

    /* gambar dengan state hover tidak crash */
    presenter_pointer_motion(f.presenter, id, cx, cy);
    cairo_surface_t *img = fake_wl_render(id);
    CHECK(img != NULL);
    cairo_surface_destroy(img);

    fixture_destroy(&f);
}

static void test_click_close_dismisses(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t id = add(&f, "tutup");
    presenter_sync(f.presenter);
    const Layout l = layout_of(&f, id);
    double x, y;
    center(l.close, &x, &y);

    click(&f, id, x, y, WLB_BUTTON_LEFT);

    CHECK(f.dismissed == 1 && f.dismissed_id == id);
    CHECK(f.actions == 0);
    CHECK(store_count(f.store) == 0);          /* handler sudah menghapusnya */
    CHECK(fake_wl_alive_count() == 0);

    fixture_destroy(&f);
}

static void test_click_button_invokes_action(void)
{
    Fixture f;
    fixture_init(&f, 5);

    /* aksi "default" bukan tombol: tombol pertama adalah "open" */
    uint32_t id = add_ex(&f, "aksi", true);
    presenter_sync(f.presenter);
    const Layout l = layout_of(&f, id);
    CHECK(l.n_buttons == 1);
    double x, y;
    center(l.buttons[0], &x, &y);

    click(&f, id, x, y, WLB_BUTTON_LEFT);

    CHECK(f.actions == 1 && f.action_id == id);
    CHECK(strcmp(f.action_key, "open") == 0);
    CHECK(f.dismissed == 0);

    fixture_destroy(&f);
}

static void test_click_body(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t with = add_ex(&f, "punya default", true);
    uint32_t without = add_ex(&f, "tanpa default", false);
    presenter_sync(f.presenter);

    Layout l = layout_of(&f, with);
    double x, y;
    center(l.title, &x, &y);
    click(&f, with, x, y, WLB_BUTTON_LEFT);
    CHECK(f.actions == 1 && strcmp(f.action_key, "default") == 0 && f.action_id == with);
    CHECK(f.dismissed == 0);

    l = layout_of(&f, without);
    center(l.title, &x, &y);
    click(&f, without, x, y, WLB_BUTTON_LEFT);
    CHECK(f.dismissed == 1 && f.dismissed_id == without);
    CHECK(f.actions == 1);

    fixture_destroy(&f);
}

static void test_right_click_dismisses(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t id = add(&f, "klik kanan");
    presenter_sync(f.presenter);
    const Layout l = layout_of(&f, id);
    double x, y;
    center(l.buttons[0], &x, &y);    /* bahkan di atas tombol aksi */

    click(&f, id, x, y, WLB_BUTTON_RIGHT);
    CHECK(f.dismissed == 1 && f.actions == 0);

    fixture_destroy(&f);
}

static void test_press_release_on_different_elements(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t id = add(&f, "geser");
    presenter_sync(f.presenter);
    const Layout l = layout_of(&f, id);
    double bx, by, cx, cy, tx, ty;
    center(l.buttons[0], &bx, &by);
    center(l.close, &cx, &cy);
    center(l.title, &tx, &ty);

    /* ditekan di tombol, dilepas di badan: bukan klik */
    presenter_pointer_button(f.presenter, id, bx, by, WLB_BUTTON_LEFT, true);
    presenter_pointer_button(f.presenter, id, tx, ty, WLB_BUTTON_LEFT, false);
    CHECK(f.actions == 0 && f.dismissed == 0);

    /* ditekan di X, pointer keluar kartu, lalu lepas: dibatalkan */
    presenter_pointer_button(f.presenter, id, cx, cy, WLB_BUTTON_LEFT, true);
    presenter_pointer_leave(f.presenter, id);
    presenter_pointer_button(f.presenter, id, cx, cy, WLB_BUTTON_LEFT, false);
    CHECK(f.dismissed == 0);

    /* tombol tengah diabaikan */
    click(&f, id, bx, by, WLB_BUTTON_MIDDLE);
    CHECK(f.actions == 0 && f.dismissed == 0);
    CHECK(store_count(f.store) == 1);

    fixture_destroy(&f);
}

static void test_press_survives_sync_of_other_cards(void)
{
    Fixture f;
    fixture_init(&f, 5);

    uint32_t a = add(&f, "a");
    presenter_sync(f.presenter);
    const Layout l = layout_of(&f, a);
    double x, y;
    center(l.close, &x, &y);

    presenter_pointer_motion(f.presenter, a, x, y);
    presenter_pointer_button(f.presenter, a, x, y, WLB_BUTTON_LEFT, true);

    /* notifikasi lain datang di tengah penekanan: daftar kartu dibangun ulang */
    add(&f, "b");
    presenter_sync(f.presenter);
    CHECK(fake_wl_alive_count() == 2);

    presenter_pointer_button(f.presenter, a, x, y, WLB_BUTTON_LEFT, false);
    CHECK(f.dismissed == 1 && f.dismissed_id == a);
    CHECK(fake_wl_find(a) == NULL && store_count(f.store) == 1);

    fixture_destroy(&f);
}

static void test_events_for_unknown_card_are_ignored(void)
{
    Fixture f;
    fixture_init(&f, 5);

    presenter_pointer_motion(f.presenter, 999, 5, 5);
    presenter_pointer_button(f.presenter, 999, 5, 5, WLB_BUTTON_LEFT, true);
    presenter_pointer_button(f.presenter, 999, 5, 5, WLB_BUTTON_LEFT, false);
    presenter_pointer_leave(f.presenter, 999);
    CHECK(f.dismissed == 0 && f.actions == 0);

    fixture_destroy(&f);
}

int main(void)
{
    test_stack_newest_first();
    test_remove_reflows();
    test_max_visible_queue();
    test_replace_keeps_slot();
    test_draw_callback_paints_card();

    test_icons_cached_per_revision();
    test_refresh_applies_a_new_theme();
    test_image_data_and_markup_render();

    test_hover_redraw_and_cursor();
    test_click_close_dismisses();
    test_click_button_invokes_action();
    test_click_body();
    test_right_click_dismisses();
    test_press_release_on_different_elements();
    test_press_survives_sync_of_other_cards();
    test_events_for_unknown_card_are_ignored();

    puts("presenter: all tests passed");
    return 0;
}
