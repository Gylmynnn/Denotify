#define _GNU_SOURCE

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "support/icon_file_png.h"
#include "ui/icon.h"
#include "ui/icon_lookup.h"

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n",                     \
                    __FILE__, __LINE__, #cond);                              \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

/* ------------------------------------------------------------ util tes */

static char root[256];

static void mkpath(const char *path)
{
    char tmp[512];

    snprintf(tmp, sizeof(tmp), "%s", path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            mkdir(tmp, 0755);
            *p = '/';
        }
    }
    mkdir(tmp, 0755);
}

/* Tulis PNG 8x8 berwarna rata di root/<rel>, membuat folder induknya. Mengembalikan path penuh. */
static char *make_png(const char *rel)
{
    char *path;

    CHECK(asprintf(&path, "%s/%s", root, rel) > 0);

    char dir[512];
    snprintf(dir, sizeof(dir), "%s", path);
    *strrchr(dir, '/') = '\0';
    mkpath(dir);

    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 8, 8);
    cairo_t *cr = cairo_create(s);
    cairo_set_source_rgb(cr, 0.2, 0.4, 0.8);
    cairo_paint(cr);
    cairo_destroy(cr);
    CHECK(cairo_surface_write_to_png(s, path) == CAIRO_STATUS_SUCCESS);
    cairo_surface_destroy(s);
    return path;
}

static void touch(const char *rel)   /* file kosong: cukup untuk tes pencarian */
{
    char *path;

    CHECK(asprintf(&path, "%s/%s", root, rel) > 0);
    char dir[512];
    snprintf(dir, sizeof(dir), "%s", path);
    *strrchr(dir, '/') = '\0';
    mkpath(dir);
    FILE *f = fopen(path, "w");
    CHECK(f != NULL);
    fclose(f);
    free(path);
}

static uint32_t pixel(cairo_surface_t *s, int x, int y)
{
    cairo_surface_flush(s);
    const unsigned char *d = cairo_image_surface_get_data(s);
    const int stride = cairo_image_surface_get_stride(s);

    return *(const uint32_t *)(const void *)(d + y * stride + x * 4);
}

static bool ends_with(const char *s, const char *suffix)
{
    const size_t a = strlen(s), b = strlen(suffix);

    return a >= b && strcmp(s + a - b, suffix) == 0;
}

/* ------------------------------------------------------------ konversi */

static void test_from_raw(void)
{
    /* RGBA 2x1: merah opak, hijau setengah transparan (premultiplied: g = 128) */
    uint8_t rgba[] = { 255, 0, 0, 255,   0, 255, 0, 128 };
    NotifImage a = { .width = 2, .height = 1, .rowstride = 8, .channels = 4,
                     .has_alpha = true, .data = rgba, .len = sizeof(rgba) };
    cairo_surface_t *s = icon_from_raw(&a);

    CHECK(s != NULL);
    CHECK(cairo_image_surface_get_width(s) == 2 && cairo_image_surface_get_height(s) == 1);
    CHECK(pixel(s, 0, 0) == 0xFFFF0000u);
    CHECK(pixel(s, 1, 0) == 0x80008000u);
    cairo_surface_destroy(s);

    /* RGB 2x2 dengan padding 2 byte per baris; baris terakhir tanpa padding */
    uint8_t rgb[] = { 10, 20, 30,  40, 50, 60,  0, 0,
                      70, 80, 90,  100, 110, 120 };
    NotifImage b = { .width = 2, .height = 2, .rowstride = 8, .channels = 3,
                     .has_alpha = false, .data = rgb, .len = sizeof(rgb) };
    s = icon_from_raw(&b);
    CHECK(s != NULL);
    CHECK(pixel(s, 0, 0) == 0xFF0A141Eu);
    CHECK(pixel(s, 1, 0) == 0xFF28323Cu);
    CHECK(pixel(s, 0, 1) == 0xFF46505Au);
    CHECK(pixel(s, 1, 1) == 0xFF646E78u);
    cairo_surface_destroy(s);

    CHECK(icon_from_raw(NULL) == NULL);
}

static void test_fit(void)
{
    cairo_surface_t *big = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 100, 50);
    cairo_surface_t *f = icon_fit(big, 40);

    CHECK(f != NULL && f != big);
    CHECK(cairo_image_surface_get_width(f) == 40 && cairo_image_surface_get_height(f) == 20);
    cairo_surface_destroy(f);

    f = icon_fit(big, 100);                  /* sudah cukup kecil: referensi yang sama */
    CHECK(f == big);
    cairo_surface_destroy(f);
    cairo_surface_destroy(big);
}

/* ------------------------------------------------------------ pencarian */

static void test_lookup(void)
{
    char data_home[300], data_dirs[300];
    snprintf(data_home, sizeof(data_home), "%s/home/.local/share", root);
    snprintf(data_dirs, sizeof(data_dirs), "%s/sys", root);

    touch("home/.local/share/icons/hicolor/48x48/apps/foo.png");
    touch("home/.local/share/icons/hicolor/128x128/apps/foo.png");
    touch("home/.local/share/icons/hicolor/scalable/apps/foo.svg");
    touch("home/.local/share/icons/hicolor/48x48/apps/only48.png");
    touch("home/.local/share/icons/Papirus/64x64/apps/pap.png");
    touch("home/.local/share/icons/Papirus/48x48/apps/foo.png");
    touch("home/.local/share/icons/Breeze/apps/32/ctx.png");           /* susunan konteks/ukuran */
    touch("sys/icons/hicolor/22x22/actions/act.png");
    touch("sys/pixmaps/legacy.png");

    IconEnv env = { .home = "/nonexistent", .data_home = data_home,
                    .data_dirs = data_dirs, .theme = NULL };
    char *p;

    /* ukuran: PNG pas menang; kalau tidak ada, SVG skalabel lebih baik dari PNG yang meleset jauh */
    p = icon_lookup_path(&env, "foo", 128);
    CHECK(p && ends_with(p, "hicolor/128x128/apps/foo.png"));
    free(p);
    p = icon_lookup_path(&env, "foo", 90);
    CHECK(p && ends_with(p, "hicolor/scalable/apps/foo.svg"));
    free(p);
    p = icon_lookup_path(&env, "only48", 90);
    CHECK(p && ends_with(p, "hicolor/48x48/apps/only48.png"));
    free(p);

    /* tema lain ditemukan sebagai cadangan, kedua susunan folder didukung */
    p = icon_lookup_path(&env, "pap", 64);
    CHECK(p && ends_with(p, "Papirus/64x64/apps/pap.png"));
    free(p);
    p = icon_lookup_path(&env, "ctx", 32);
    CHECK(p && ends_with(p, "Breeze/apps/32/ctx.png"));
    free(p);

    /* XDG_DATA_DIRS dan pixmaps */
    p = icon_lookup_path(&env, "act", 22);
    CHECK(p && ends_with(p, "sys/icons/hicolor/22x22/actions/act.png"));
    free(p);
    p = icon_lookup_path(&env, "legacy", 48);
    CHECK(p && ends_with(p, "sys/pixmaps/legacy.png"));
    free(p);

    /* tema pilihan didahulukan */
    p = icon_lookup_path(&env, "foo", 48);
    CHECK(p && ends_with(p, "hicolor/48x48/apps/foo.png"));
    free(p);
    env.theme = "Papirus";
    p = icon_lookup_path(&env, "foo", 48);
    CHECK(p && ends_with(p, "Papirus/48x48/apps/foo.png"));
    free(p);
    env.theme = NULL;

    /* ekstensi pada nama diabaikan */
    p = icon_lookup_path(&env, "only48.png", 48);
    CHECK(p && ends_with(p, "hicolor/48x48/apps/only48.png"));
    free(p);

    /* tidak ada / tidak didukung */
    CHECK(icon_lookup_path(&env, "tidak-ada", 48) == NULL);
    CHECK(icon_lookup_path(&env, "", 48) == NULL);
    CHECK(icon_lookup_path(&env, NULL, 48) == NULL);
    CHECK(icon_lookup_path(&env, "a/b", 48) == NULL);            /* path relatif */
    CHECK(icon_lookup_path(&env, "/tidak/ada.png", 48) == NULL);

    /* path absolut dan URI file:// (termasuk %20) */
    char *abs = make_png("dir dengan spasi/ikon.png");
    p = icon_lookup_path(&env, abs, 48);
    CHECK(p && strcmp(p, abs) == 0);
    free(p);

    char uri[600];
    snprintf(uri, sizeof(uri), "file://%s/dir%%20dengan%%20spasi/ikon.png", root);
    p = icon_lookup_path(&env, uri, 48);
    CHECK(p && strcmp(p, abs) == 0);
    free(p);
    CHECK(icon_lookup_path(&env, "file://host/x.png", 48) == NULL);   /* host tidak didukung */
    free(abs);
}

/* ------------------------------------------------------------ prioritas gambar */

static void test_icons_load_priority(void)
{
    IconEnv env = { .home = "/nonexistent", .data_home = "/nonexistent",
                    .data_dirs = "/nonexistent", .theme = NULL };
    char *app_png = make_png("app.png");
    char *path_png = make_png("hint.png");
    uint8_t rgba[16] = { 255, 0, 0, 255,  0, 255, 0, 255,  0, 0, 255, 255,  9, 9, 9, 255 };
    NotifIcons ic;

    /* image-data menang atas semuanya; lencana = app_icon */
    Notification *n = notification_new();
    CHECK(notification_set_text(n, "app", app_png, "s", "b") == 0);
    CHECK(notification_set_image(n, 2, 2, 8, true, 8, 4, rgba, 16) == 0);
    CHECK(notification_set_image_path(n, path_png) == 0);
    icon_file_png_reset();
    ic = icons_load(&env, n, 90, 38);
    CHECK(ic.main && ic.badge);
    CHECK(cairo_image_surface_get_width(ic.main) == 2);       /* dari piksel mentah */
    CHECK(icon_file_png_calls() == 1);                        /* hanya lencana yang dari file */
    cairo_surface_destroy(ic.main);
    cairo_surface_destroy(ic.badge);
    notification_destroy(n);

    /* image-path menang atas app_icon; lencana = app_icon */
    n = notification_new();
    CHECK(notification_set_text(n, "app", app_png, "s", "b") == 0);
    CHECK(notification_set_image_path(n, path_png) == 0);
    icon_file_png_reset();
    ic = icons_load(&env, n, 90, 38);
    CHECK(ic.main && ic.badge && icon_file_png_calls() == 2);
    cairo_surface_destroy(ic.main);
    cairo_surface_destroy(ic.badge);
    notification_destroy(n);

    /* hanya app_icon: jadi gambar utama, tanpa lencana */
    n = notification_new();
    CHECK(notification_set_text(n, "app", app_png, "s", "b") == 0);
    ic = icons_load(&env, n, 90, 38);
    CHECK(ic.main && !ic.badge);
    cairo_surface_destroy(ic.main);
    notification_destroy(n);

    /* image-path rusak jatuh ke app_icon (tanpa lencana, karena itu gambar utamanya) */
    n = notification_new();
    CHECK(notification_set_text(n, "app", app_png, "s", "b") == 0);
    CHECK(notification_set_image_path(n, "/tidak/ada.png") == 0);
    ic = icons_load(&env, n, 90, 38);
    CHECK(ic.main && !ic.badge);
    cairo_surface_destroy(ic.main);
    notification_destroy(n);

    /* tanpa gambar sama sekali: placeholder (kedua NULL) */
    n = notification_new();
    CHECK(notification_set_text(n, "app", "", "s", "b") == 0);
    ic = icons_load(&env, n, 90, 38);
    CHECK(!ic.main && !ic.badge);
    notification_destroy(n);

    free(app_png);
    free(path_png);
}

int main(void)
{
    snprintf(root, sizeof(root), "/tmp/notifd-icon-test-XXXXXX");
    CHECK(mkdtemp(root) != NULL);

    test_from_raw();
    test_fit();
    test_lookup();
    test_icons_load_priority();

    char cmd[320];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
    CHECK(system(cmd) == 0);

    puts("icon: all tests passed");
    return 0;
}
