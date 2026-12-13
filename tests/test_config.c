#define _GNU_SOURCE

#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config/config.h"

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n",                     \
                    __FILE__, __LINE__, #cond);                              \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

static char err[256];

static int num(Config *c, const char *path, double v)
{
    err[0] = '\0';
    return config_set_number(c, path, v, err, sizeof(err));
}

static int str(Config *c, const char *path, const char *v)
{
    err[0] = '\0';
    return config_set_string(c, path, v, err, sizeof(err));
}

static bool near(double a, double b)
{
    return fabs(a - b) < 1e-9;
}

/* ------------------------------------------------------------ nilai */

static void test_defaults(void)
{
    Config c;

    config_defaults(&c);
    CHECK(near(c.scale, 1.0));
    CHECK(near(c.default_timeout, 5.0));
    CHECK(near(c.theme.width, 330));
    CHECK(near(c.theme.scale, 1.0));
}

static void test_valid_values_land_in_the_right_fields(void)
{
    Config c;

    config_defaults(&c);

    CHECK(num(&c, "scale", 1.75) == 0 && near(c.scale, 1.75));
    CHECK(num(&c, "default_timeout", 0) == 0 && near(c.default_timeout, 0));
    CHECK(num(&c, "theme.radius", 20) == 0 && near(c.theme.radius, 20));
    CHECK(num(&c, "theme.width", 400.5) == 0 && near(c.theme.width, 400.5));

    /* nama di config berbeda dari nama field: layout.gap -> stack_gap, colors.accent -> accent_normal */
    CHECK(num(&c, "layout.gap", 7) == 0 && near(c.theme.stack_gap, 7));
    CHECK(num(&c, "layout.margin_top", 30) == 0 && near(c.theme.margin_top, 30));
    CHECK(num(&c, "layout.margin_right", 31) == 0 && near(c.theme.margin_right, 31));
    CHECK(num(&c, "layout.max_visible", 3) == 0 && c.theme.max_visible == 3);
    CHECK(num(&c, "layout.max_visible", 0) == 0 && c.theme.max_visible == 0);   /* 0 = tanpa batas */
    CHECK(num(&c, "theme.body_max_lines", 3) == 0 && c.theme.body_max_lines == 3);

    CHECK(num(&c, "theme.font.title.size", 15.5) == 0 && near(c.theme.font_title.size, 15.5));
    CHECK(num(&c, "theme.font.button.weight", 600) == 0 && c.theme.font_button.weight == 600);

    CHECK(str(&c, "theme.colors.accent", "#ff8800") == 0);
    CHECK(near(c.theme.accent_normal.r, 1.0) && near(c.theme.accent_normal.g, 136 / 255.0));
    CHECK(near(c.theme.accent_normal.b, 0) && near(c.theme.accent_normal.a, 1));

    CHECK(str(&c, "theme.icon_theme", "Papirus") == 0);
    CHECK(strcmp(c.theme.icon_theme, "Papirus") == 0);
}

static void test_colors(void)
{
    Config c;

    config_defaults(&c);

    CHECK(str(&c, "theme.colors.bg", "#f80") == 0);                 /* #rgb: tiap digit digandakan */
    CHECK(near(c.theme.bg.r, 1.0) && near(c.theme.bg.g, 0x88 / 255.0) && near(c.theme.bg.b, 0));

    CHECK(str(&c, "theme.colors.bg", "#AbCdEf") == 0);              /* huruf besar/kecil bebas */
    CHECK(near(c.theme.bg.r, 0xab / 255.0) && near(c.theme.bg.b, 0xef / 255.0));

    CHECK(str(&c, "theme.colors.bg", "#11223380") == 0);            /* dengan alpha */
    CHECK(near(c.theme.bg.a, 0x80 / 255.0));

    Color before = c.theme.bg;
    const char *bad[] = { "red", "#12", "#1234", "#gg0000", "123456", "#1234567", "", "#" };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        CHECK(str(&c, "theme.colors.bg", bad[i]) == -EINVAL);
        CHECK(strstr(err, "invalid color") != NULL);
    }
    CHECK(near(c.theme.bg.r, before.r) && near(c.theme.bg.a, before.a));   /* tidak berubah */
}

static void test_font_family_applies_to_all_fonts(void)
{
    Config c;

    config_defaults(&c);
    CHECK(str(&c, "theme.font.family", "JetBrains Mono") == 0);
    CHECK(strcmp(c.theme.font_header.family, "JetBrains Mono") == 0);
    CHECK(strcmp(c.theme.font_title.family, "JetBrains Mono") == 0);
    CHECK(strcmp(c.theme.font_body.family, "JetBrains Mono") == 0);
    CHECK(strcmp(c.theme.font_button.family, "JetBrains Mono") == 0);

    CHECK(str(&c, "theme.font.family", "") == -EINVAL);
    char longname[80];
    memset(longname, 'x', sizeof(longname) - 1);
    longname[sizeof(longname) - 1] = '\0';
    CHECK(str(&c, "theme.font.family", longname) == -EINVAL);
    CHECK(strcmp(c.theme.font_title.family, "JetBrains Mono") == 0);   /* tetap */
}

static void test_string_capacity(void)
{
    Config c;
    char name[80];

    config_defaults(&c);
    memset(name, 'a', 63);
    name[63] = '\0';
    CHECK(str(&c, "theme.icon_theme", name) == 0);       /* 63 karakter + NUL muat */
    name[63] = 'a';
    name[64] = '\0';
    CHECK(str(&c, "theme.icon_theme", name) == -EINVAL);
    CHECK(strstr(err, "too long") != NULL);
    CHECK(str(&c, "theme.icon_theme", "") == 0 && c.theme.icon_theme[0] == '\0');
}

/* ------------------------------------------------------------ kesalahan */

static void test_errors_are_specific_and_leave_config_untouched(void)
{
    Config c;

    config_defaults(&c);

    /* di luar rentang */
    CHECK(num(&c, "scale", 0.1) == -EINVAL && strstr(err, "scale: must be between 0.25 and 4") != NULL);
    CHECK(num(&c, "scale", 9) == -EINVAL);
    CHECK(num(&c, "theme.radius", -1) == -EINVAL);
    CHECK(num(&c, "default_timeout", NAN) == -EINVAL);
    CHECK(num(&c, "default_timeout", INFINITY) == -EINVAL);
    CHECK(near(c.scale, 1.0) && near(c.theme.radius, 14));

    /* bukan bilangan bulat */
    CHECK(num(&c, "theme.body_max_lines", 1.5) == -EINVAL && strstr(err, "whole number") != NULL);
    CHECK(num(&c, "theme.font.body.weight", 400.2) == -EINVAL);
    CHECK(c.theme.body_max_lines == 1 && c.theme.font_body.weight == 400);

    /* tipe salah */
    CHECK(str(&c, "scale", "1.5") == -EINVAL && strstr(err, "expected a number") != NULL);
    CHECK(num(&c, "theme.icon_theme", 3) == -EINVAL && strstr(err, "expected a string") != NULL);
    CHECK(num(&c, "theme.colors.bg", 0xff0000) == -EINVAL && strstr(err, "color string") != NULL);
    CHECK(num(&c, "theme.font.family", 1) == -EINVAL);
    CHECK(near(c.scale, 1.0));
}

static void test_unknown_keys_suggest_the_closest_name(void)
{
    Config c;

    config_defaults(&c);

    CHECK(num(&c, "theme.radiu", 5) == -EINVAL);
    CHECK(strstr(err, "unknown key \"theme.radiu\"") && strstr(err, "did you mean \"theme.radius\"?"));

    CHECK(str(&c, "theme.colours.bg", "#000") == -EINVAL);
    CHECK(strstr(err, "did you mean \"theme.colors.bg\"?") != NULL);

    CHECK(num(&c, "scal", 2) == -EINVAL);
    CHECK(strstr(err, "did you mean \"scale\"?") != NULL);

    CHECK(num(&c, "theme.font.title.sise", 12) == -EINVAL);
    CHECK(strstr(err, "did you mean \"theme.font.title.size\"?") != NULL);

    CHECK(num(&c, "zzzzzzzzzzzzzzzz", 1) == -EINVAL);   /* jauh dari semuanya: tanpa saran */
    CHECK(strstr(err, "did you mean") == NULL && strstr(err, "unknown key") != NULL);

    CHECK(num(&c, "", 1) == -EINVAL);
}

/* ------------------------------------------------------------ dump <-> setter */

static char *dump_to_string(const Config *c)
{
    char *buf = NULL;
    size_t len = 0;
    FILE *f = open_memstream(&buf, &len);

    CHECK(f != NULL);
    config_dump(c, f);
    fclose(f);
    return buf;
}

/* Membaca keluaran config_dump() dan menerapkannya lewat setter yang sama. */
static void apply_dump(Config *c, const char *dump)
{
    char *copy = strdup(dump);
    char *save = NULL;

    for (char *line = strtok_r(copy, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char *sep = strstr(line, " = ");
        CHECK(sep != NULL);
        *sep = '\0';
        const char *path = line;
        char *value = sep + 3;

        if (value[0] == '"') {
            value[strlen(value) - 1] = '\0';
            CHECK(config_set_string(c, path, value + 1, err, sizeof(err)) == 0);
        } else {
            CHECK(config_set_number(c, path, strtod(value, NULL), err, sizeof(err)) == 0);
        }
    }
    free(copy);
}

static void test_every_field_roundtrips_through_dump(void)
{
    Config a, b;

    config_defaults(&a);

    /* ubah banyak nilai supaya berbeda dari bawaan di setiap jenis field */
    CHECK(num(&a, "scale", 1.75) == 0);
    CHECK(num(&a, "default_timeout", 12.5) == 0);
    CHECK(num(&a, "layout.max_visible", 9) == 0);
    CHECK(num(&a, "theme.radius", 22) == 0);
    CHECK(num(&a, "theme.body_max_lines", 4) == 0);
    CHECK(num(&a, "theme.font.header.size", 17.25) == 0);
    CHECK(num(&a, "theme.font.body.weight", 300) == 0);
    CHECK(str(&a, "theme.font.family", "Fira Sans, Sans") == 0);
    CHECK(str(&a, "theme.icon_theme", "Adwaita") == 0);
    CHECK(str(&a, "theme.colors.bg", "#0a0b0c") == 0);
    CHECK(str(&a, "theme.colors.accent_critical", "#ff000080") == 0);

    char *da = dump_to_string(&a);
    config_defaults(&b);
    apply_dump(&b, da);
    char *db = dump_to_string(&b);

    CHECK(strcmp(da, db) == 0);
    CHECK(strstr(da, "scale = 1.75") && strstr(da, "theme.colors.accent_critical = \"#ff000080\""));
    CHECK(strstr(da, "theme.font.family = \"Fira Sans, Sans\""));

    /* bawaan juga stabil */
    Config d1, d2;
    config_defaults(&d1);
    config_defaults(&d2);
    char *s1 = dump_to_string(&d1);
    apply_dump(&d2, s1);
    char *s2 = dump_to_string(&d2);
    CHECK(strcmp(s1, s2) == 0);

    free(da); free(db); free(s1); free(s2);
}

static void test_default_path(void)
{
    char path[256];

    setenv("XDG_CONFIG_HOME", "/tmp/xdg", 1);
    setenv("HOME", "/home/u", 1);
    CHECK(config_default_path(path, sizeof(path)) == 0);
    CHECK(strcmp(path, "/tmp/xdg/notifd/config.lua") == 0);

    unsetenv("XDG_CONFIG_HOME");
    CHECK(config_default_path(path, sizeof(path)) == 0);
    CHECK(strcmp(path, "/home/u/.config/notifd/config.lua") == 0);

    setenv("XDG_CONFIG_HOME", "", 1);              /* kosong dianggap tidak ada */
    CHECK(config_default_path(path, sizeof(path)) == 0);
    CHECK(strcmp(path, "/home/u/.config/notifd/config.lua") == 0);

    unsetenv("XDG_CONFIG_HOME");
    unsetenv("HOME");
    CHECK(config_default_path(path, sizeof(path)) == -ENOENT);
    char tiny[8];
    setenv("HOME", "/home/u", 1);
    CHECK(config_default_path(tiny, sizeof(tiny)) == -ENAMETOOLONG);
}

/* ------------------------------------------------------------ skala */

static void test_theme_scaled(void)
{
    Theme base, t;

    theme_default(&base);

    theme_scaled(&t, &base, 1.0);                        /* 1.0 = identik */
    CHECK(near(t.width, base.width) && near(t.radius, base.radius));
    CHECK(near(t.font_title.size, base.font_title.size) && near(t.scale, 1.0));

    theme_scaled(&t, &base, 2.0);
    CHECK(near(t.width, 660) && near(t.radius, 28) && near(t.icon_size, 90));
    CHECK(near(t.margin_top, 28) && near(t.stack_gap, 20) && near(t.button_height, 48));
    CHECK(near(t.font_header.size, 28) && near(t.font_body.size, 26) && near(t.scale, 2.0));

    /* 1.75: panjang dibulatkan ke piksel utuh, font tidak */
    theme_scaled(&t, &base, 1.75);
    CHECK(near(t.width, 578));                           /* 330 * 1.75 = 577.5 -> 578 */
    CHECK(near(t.radius, 25));                           /* 24.5 -> 25 */
    CHECK(near(t.icon_size, 79));                        /* 78.75 -> 79 */
    const double lengths[] = { t.width, t.radius, t.border_width, t.pad_x, t.header_height,
                               t.header_gap, t.actions_gap, t.bottom_pad, t.icon_size,
                               t.icon_ring, t.text_gap, t.line_gap, t.close_size, t.close_ring,
                               t.button_height, t.button_gap, t.button_radius, t.margin_top,
                               t.margin_right, t.stack_gap };
    for (size_t i = 0; i < sizeof(lengths) / sizeof(lengths[0]); i++)
        CHECK(near(lengths[i], floor(lengths[i])));
    CHECK(near(t.font_title.size, 13 * 1.75));           /* 22.75 */
    CHECK(near(t.scale, 1.75));

    /* yang bukan ukuran tidak berubah */
    CHECK(t.font_title.weight == 700 && t.body_max_lines == 1 && t.max_visible == 5);
    CHECK(near(t.bg.r, base.bg.r) && near(t.accent_normal.b, base.accent_normal.b));
    CHECK(strcmp(t.font_body.family, base.font_body.family) == 0);

    /* mengecil: tidak ada panjang positif yang hilang jadi 0 */
    theme_scaled(&t, &base, 0.25);
    CHECK(t.line_gap >= 1 && t.border_width >= 1 && t.icon_ring >= 1 && t.button_gap >= 1);
    CHECK(near(t.width, 83));                            /* 82.5 -> 83 */

    /* nilai 0 tetap 0 */
    base.border_width = 0;
    base.margin_top = 0;
    theme_scaled(&t, &base, 3.0);
    CHECK(t.border_width == 0 && t.margin_top == 0);

    /* penskalaan bertingkat saling mengalikan faktor */
    Theme t2;
    theme_default(&base);
    theme_scaled(&t, &base, 2.0);
    theme_scaled(&t2, &t, 1.5);
    CHECK(near(t2.scale, 3.0) && near(t2.width, 990));
}

int main(void)
{
    test_defaults();
    test_valid_values_land_in_the_right_fields();
    test_colors();
    test_font_family_applies_to_all_fonts();
    test_string_capacity();
    test_errors_are_specific_and_leave_config_untouched();
    test_unknown_keys_suggest_the_closest_name();
    test_every_field_roundtrips_through_dump();
    test_default_path();
    test_theme_scaled();

    puts("config: all tests passed");
    return 0;
}
