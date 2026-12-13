#include "config/config.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    F_NUMBER,        /* double dalam rentang [min, max] */
    F_INT,           /* int dalam rentang [min, max] */
    F_STRING,        /* char[cap] */
    F_COLOR,         /* "#rgb", "#rrggbb", atau "#rrggbbaa" */
    F_FONT_FAMILY,   /* satu nama untuk keempat font */
} Kind;

typedef struct {
    const char *path;
    Kind        kind;
    size_t      offset;     /* posisi field di dalam Config */
    double      min, max;
    size_t      cap;        /* kapasitas buffer untuk F_STRING */
} Field;

#define OFF(member)        offsetof(Config, member)
#define FNUM(p, m, lo, hi) { p, F_NUMBER, OFF(m), lo, hi, 0 }
#define FINT(p, m, lo, hi) { p, F_INT, OFF(m), lo, hi, 0 }
#define FSTR(p, m)         { p, F_STRING, OFF(m), 0, 0, sizeof(((Config *)0)->m) }
#define FCOL(p, m)         { p, F_COLOR, OFF(m), 0, 0, 0 }

/* Satu-satunya daftar key yang dikenal. Urutannya juga urutan keluaran config_dump(). */
static const Field fields[] = {
    FNUM("scale",           scale,           0.25, 4),
    FNUM("default_timeout", default_timeout, 0,    3600),

    FNUM("layout.margin_top",   theme.margin_top,   0, 2000),
    FNUM("layout.margin_right", theme.margin_right, 0, 2000),
    FNUM("layout.gap",          theme.stack_gap,    0, 500),
    FINT("layout.max_visible",  theme.max_visible,  0, 50),

    FNUM("theme.width",         theme.width,         100, 2000),
    FNUM("theme.radius",        theme.radius,        0,   200),
    FNUM("theme.border_width",  theme.border_width,  0,   20),
    FNUM("theme.pad_x",         theme.pad_x,         0,   200),
    FNUM("theme.header_height", theme.header_height, 0,   200),
    FNUM("theme.header_gap",    theme.header_gap,    0,   200),
    FNUM("theme.actions_gap",   theme.actions_gap,   0,   200),
    FNUM("theme.bottom_pad",    theme.bottom_pad,    0,   200),
    FNUM("theme.icon_size",     theme.icon_size,     16,  300),
    FNUM("theme.icon_ring",     theme.icon_ring,     0,   30),
    FNUM("theme.text_gap",      theme.text_gap,      0,   100),
    FNUM("theme.line_gap",      theme.line_gap,      0,   50),
    FNUM("theme.close_size",    theme.close_size,    8,   100),
    FNUM("theme.close_ring",    theme.close_ring,    0,   20),
    FNUM("theme.button_height", theme.button_height, 8,   200),
    FNUM("theme.button_gap",    theme.button_gap,    0,   100),
    FNUM("theme.button_radius", theme.button_radius, 0,   100),
    FINT("theme.body_max_lines", theme.body_max_lines, 1, 20),
    FSTR("theme.icon_theme",    theme.icon_theme),

    { "theme.font.family", F_FONT_FAMILY, 0, 0, 0, 0 },
    FNUM("theme.font.header.size",   theme.font_header.size,   4, 200),
    FINT("theme.font.header.weight", theme.font_header.weight, 100, 900),
    FNUM("theme.font.title.size",    theme.font_title.size,    4, 200),
    FINT("theme.font.title.weight",  theme.font_title.weight,  100, 900),
    FNUM("theme.font.body.size",     theme.font_body.size,     4, 200),
    FINT("theme.font.body.weight",   theme.font_body.weight,   100, 900),
    FNUM("theme.font.button.size",   theme.font_button.size,   4, 200),
    FINT("theme.font.button.weight", theme.font_button.weight, 100, 900),

    FCOL("theme.colors.bg",              theme.bg),
    FCOL("theme.colors.header_bg",       theme.header_bg),
    FCOL("theme.colors.border",          theme.border),
    FCOL("theme.colors.text",            theme.text),
    FCOL("theme.colors.text_dim",        theme.text_dim),
    FCOL("theme.colors.button_bg",       theme.button_bg),
    FCOL("theme.colors.button_hover_bg", theme.button_hover_bg),
    FCOL("theme.colors.accent",          theme.accent_normal),
    FCOL("theme.colors.accent_low",      theme.accent_low),
    FCOL("theme.colors.accent_critical", theme.accent_critical),
};

#define N_FIELDS (sizeof(fields) / sizeof(fields[0]))

void config_defaults(Config *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->scale           = 1.0;
    cfg->default_timeout = 5.0;
    theme_default(&cfg->theme);
}

/* ------------------------------------------------------------ util */

static void set_err(char *err, size_t size, const char *fmt, ...)
{
    va_list ap;

    if (!err || size == 0)
        return;
    va_start(ap, fmt);
    vsnprintf(err, size, fmt, ap);
    va_end(ap);
}

static const Field *find_field(const char *path)
{
    for (size_t i = 0; i < N_FIELDS; i++) {
        if (strcmp(fields[i].path, path) == 0)
            return &fields[i];
    }
    return NULL;
}

/* Jarak edit; SIZE_MAX bila terlalu panjang untuk dihitung. */
static size_t edit_distance(const char *a, const char *b)
{
    const size_t la = strlen(a), lb = strlen(b);
    size_t prev[64], cur[64];

    if (la > 63 || lb > 63)
        return SIZE_MAX;

    for (size_t j = 0; j <= lb; j++)
        prev[j] = j;
    for (size_t i = 1; i <= la; i++) {
        cur[0] = i;
        for (size_t j = 1; j <= lb; j++) {
            size_t best = prev[j - 1] + (a[i - 1] != b[j - 1] ? 1 : 0);

            if (prev[j] + 1 < best)
                best = prev[j] + 1;
            if (cur[j - 1] + 1 < best)
                best = cur[j - 1] + 1;
            cur[j] = best;
        }
        memcpy(prev, cur, (lb + 1) * sizeof(size_t));
    }
    return prev[lb];
}

static int unknown_key(const char *path, char *err, size_t size)
{
    const Field *near = NULL;
    size_t best = 4;   /* hanya sarankan yang jaraknya <= 3 */

    for (size_t i = 0; i < N_FIELDS; i++) {
        const size_t d = edit_distance(path, fields[i].path);

        if (d < best) {
            best = d;
            near = &fields[i];
        }
    }

    if (near)
        set_err(err, size, "unknown key \"%s\" (did you mean \"%s\"?)", path, near->path);
    else
        set_err(err, size, "unknown key \"%s\"", path);
    return -EINVAL;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* "#rgb", "#rrggbb", "#rrggbbaa" */
static bool parse_color(const char *s, Color *out)
{
    if (s[0] != '#')
        return false;

    const size_t n = strlen(s + 1);
    int v[8];

    if (n != 3 && n != 6 && n != 8)
        return false;
    for (size_t i = 0; i < n; i++) {
        v[i] = hex_digit(s[1 + i]);
        if (v[i] < 0)
            return false;
    }

    double ch[4] = { 0, 0, 0, 1 };

    if (n == 3) {
        for (int i = 0; i < 3; i++)
            ch[i] = (v[i] * 17) / 255.0;
    } else {
        for (size_t i = 0; i < n / 2; i++)
            ch[i] = (v[2 * i] * 16 + v[2 * i + 1]) / 255.0;
    }
    *out = (Color){ .r = ch[0], .g = ch[1], .b = ch[2], .a = ch[3] };
    return true;
}

/* ------------------------------------------------------------ setter */

int config_set_number(Config *cfg, const char *path, double value, char *err, size_t err_size)
{
    const Field *f = find_field(path);
    char *base = (char *)cfg;

    if (!f)
        return unknown_key(path, err, err_size);

    switch (f->kind) {
    case F_NUMBER:
    case F_INT:
        if (!isfinite(value) || value < f->min || value > f->max) {
            set_err(err, err_size, "%s: must be between %g and %g (got %g)",
                    path, f->min, f->max, value);
            return -EINVAL;
        }
        if (f->kind == F_INT) {
            if (value != floor(value)) {
                set_err(err, err_size, "%s: must be a whole number (got %g)", path, value);
                return -EINVAL;
            }
            *(int *)(void *)(base + f->offset) = (int)value;
        } else {
            *(double *)(void *)(base + f->offset) = value;
        }
        return 0;

    case F_STRING:
    case F_FONT_FAMILY:
        set_err(err, err_size, "%s: expected a string, got a number", path);
        return -EINVAL;

    case F_COLOR:
        set_err(err, err_size, "%s: expected a color string like \"#rrggbb\", got a number", path);
        return -EINVAL;
    }
    return -EINVAL;
}

int config_set_string(Config *cfg, const char *path, const char *value, char *err, size_t err_size)
{
    const Field *f = find_field(path);
    char *base = (char *)cfg;

    if (!f)
        return unknown_key(path, err, err_size);

    switch (f->kind) {
    case F_STRING:
        if (strlen(value) >= f->cap) {
            set_err(err, err_size, "%s: too long (at most %zu characters)", path, f->cap - 1);
            return -EINVAL;
        }
        memcpy(base + f->offset, value, strlen(value) + 1);
        return 0;

    case F_FONT_FAMILY: {
        FontSpec *all[] = { &cfg->theme.font_header, &cfg->theme.font_title,
                            &cfg->theme.font_body, &cfg->theme.font_button };
        const size_t cap = sizeof(all[0]->family);

        if (value[0] == '\0' || strlen(value) >= cap) {
            set_err(err, err_size, "%s: must be 1 to %zu characters", path, cap - 1);
            return -EINVAL;
        }
        for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++)
            memcpy(all[i]->family, value, strlen(value) + 1);
        return 0;
    }

    case F_COLOR: {
        Color c;

        if (!parse_color(value, &c)) {
            set_err(err, err_size,
                    "%s: invalid color \"%s\" (use \"#rgb\", \"#rrggbb\" or \"#rrggbbaa\")",
                    path, value);
            return -EINVAL;
        }
        *(Color *)(void *)(base + f->offset) = c;
        return 0;
    }

    case F_NUMBER:
    case F_INT:
        set_err(err, err_size, "%s: expected a number, got a string", path);
        return -EINVAL;
    }
    return -EINVAL;
}

/* ------------------------------------------------------------ dump */

static int to_byte(double c)
{
    const long v = lround(c * 255.0);

    return (int)(v < 0 ? 0 : v > 255 ? 255 : v);
}

void config_dump(const Config *cfg, FILE *out)
{
    const char *base = (const char *)cfg;

    for (size_t i = 0; i < N_FIELDS; i++) {
        const Field *f = &fields[i];
        const void *p = base + f->offset;

        switch (f->kind) {
        case F_NUMBER:
            fprintf(out, "%s = %g\n", f->path, *(const double *)p);
            break;
        case F_INT:
            fprintf(out, "%s = %d\n", f->path, *(const int *)p);
            break;
        case F_STRING:
            fprintf(out, "%s = \"%s\"\n", f->path, (const char *)p);
            break;
        case F_FONT_FAMILY:
            fprintf(out, "%s = \"%s\"\n", f->path, cfg->theme.font_title.family);
            break;
        case F_COLOR: {
            const Color *c = p;

            if (c->a >= 0.9995)
                fprintf(out, "%s = \"#%02x%02x%02x\"\n", f->path,
                        to_byte(c->r), to_byte(c->g), to_byte(c->b));
            else
                fprintf(out, "%s = \"#%02x%02x%02x%02x\"\n", f->path,
                        to_byte(c->r), to_byte(c->g), to_byte(c->b), to_byte(c->a));
            break;
        }
        }
    }
}

int config_default_path(char *out, size_t size)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    const char *home = getenv("HOME");
    int n;

    if (xdg && xdg[0])
        n = snprintf(out, size, "%s/denotify/config.lua", xdg);
    else if (home && home[0])
        n = snprintf(out, size, "%s/.config/denotify/config.lua", home);
    else
        return -ENOENT;

    return (n < 0 || (size_t)n >= size) ? -ENAMETOOLONG : 0;
}
