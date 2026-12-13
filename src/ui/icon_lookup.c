#define _GNU_SOURCE   /* vasprintf */

#include "ui/icon_lookup.h"

#include <ctype.h>
#include <dirent.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define SIZE_SCALABLE (-1)

void icon_env_from_environ(IconEnv *env)
{
    env->home      = getenv("HOME");
    env->data_home = getenv("XDG_DATA_HOME");
    env->data_dirs = getenv("XDG_DATA_DIRS");
    env->theme     = NULL;
}

/* ------------------------------------------------------------ util */

static char *fmt(const char *format, ...)
{
    va_list ap;
    char *out = NULL;

    va_start(ap, format);
    if (vasprintf(&out, format, ap) < 0)
        out = NULL;
    va_end(ap);
    return out;
}

static bool is_file(const char *path)
{
    struct stat st;

    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static bool nonempty(const char *s)
{
    return s && s[0];
}

/* "file:///a%20b/c.png" -> "/a b/c.png"; hanya host kosong yang didukung. */
static char *uri_to_path(const char *uri)
{
    if (strncmp(uri, "file://", 7) != 0 || uri[7] != '/')
        return NULL;

    const char *p = uri + 7;
    char *out = malloc(strlen(p) + 1);
    size_t n = 0;

    if (!out)
        return NULL;
    while (*p) {
        if (p[0] == '%' && isxdigit((unsigned char)p[1]) && isxdigit((unsigned char)p[2])) {
            const char hex[3] = { p[1], p[2], '\0' };

            out[n++] = (char)strtol(hex, NULL, 16);
            p += 3;
        } else {
            out[n++] = *p++;
        }
    }
    out[n] = '\0';
    return out;
}

/* ------------------------------------------------------------ pencarian dalam satu tema */

typedef struct {
    char *path;
    int   score;    /* makin kecil makin baik */
} Best;

/* "48x48" / "48" -> 48, "scalable" -> SIZE_SCALABLE, selain itu 0 (bukan folder ukuran). */
static int parse_size(const char *dirname)
{
    if (strcmp(dirname, "scalable") == 0)
        return SIZE_SCALABLE;
    if (isdigit((unsigned char)dirname[0]))
        return atoi(dirname);   /* berhenti di 'x' */
    return 0;
}

static void consider(const char *leaf_dir, const char *name, int size, int want, Best *best)
{
    static const char *const exts[] = { ".png", ".svg" };

    for (size_t i = 0; i < sizeof(exts) / sizeof(exts[0]); i++) {
        char *path = fmt("%s/%s%s", leaf_dir, name, exts[i]);
        if (!path)
            continue;

        if (!is_file(path)) {
            free(path);
            continue;
        }

        int score;
        if (size == SIZE_SCALABLE) {
            score = (i == 1) ? 1 : 1000;                 /* SVG skalabel: hampir sempurna */
        } else {
            const int diff = size > want ? size - want : want - size;
            score = diff * 2 + (size < want ? 1 : 0);    /* seri: pilih yang lebih besar */
        }

        if (!best->path || score < best->score) {
            free(best->path);
            best->path  = path;
            best->score = score;
        } else {
            free(path);
        }
    }
}

/*
 * Mendukung dua susunan umum: <tema>/<ukuran>/<konteks>/nama.ext (hicolor,
 * Adwaita) dan <tema>/<konteks>/<ukuran>/nama.ext (Breeze).
 */
static void search_theme(const char *theme_dir, const char *name, int want, Best *best)
{
    DIR *d1 = opendir(theme_dir);
    if (!d1)
        return;

    struct dirent *e1;
    while ((e1 = readdir(d1))) {
        if (e1->d_name[0] == '.')
            continue;

        char *p1 = fmt("%s/%s", theme_dir, e1->d_name);
        DIR *d2 = p1 ? opendir(p1) : NULL;

        if (d2) {
            struct dirent *e2;

            while ((e2 = readdir(d2))) {
                if (e2->d_name[0] == '.')
                    continue;

                int size = parse_size(e1->d_name);
                if (size == 0)
                    size = parse_size(e2->d_name);
                if (size == 0)
                    continue;

                char *leaf = fmt("%s/%s", p1, e2->d_name);
                if (leaf) {
                    consider(leaf, name, size, want, best);
                    free(leaf);
                }
            }
            closedir(d2);
        }
        free(p1);
    }
    closedir(d1);
}

/* ------------------------------------------------------------ daftar folder dasar */

#define MAX_BASES 32

typedef struct {
    char *dirs[MAX_BASES];   /* folder "icons" */
    char *pix[MAX_BASES];    /* folder "pixmaps" */
    int   n_dirs, n_pix;
} Bases;

static void add_base(char **list, int *n, char *path)
{
    if (path && *n < MAX_BASES)
        list[(*n)++] = path;
    else
        free(path);
}

static void bases_build(Bases *b, const IconEnv *env)
{
    char *data_home = NULL;

    memset(b, 0, sizeof(*b));

    if (nonempty(env->data_home))
        data_home = strdup(env->data_home);
    else if (nonempty(env->home))
        data_home = fmt("%s/.local/share", env->home);

    if (data_home)
        add_base(b->dirs, &b->n_dirs, fmt("%s/icons", data_home));
    if (nonempty(env->home))
        add_base(b->dirs, &b->n_dirs, fmt("%s/.icons", env->home));
    free(data_home);

    char *dirs = strdup(nonempty(env->data_dirs) ? env->data_dirs
                                                 : "/usr/local/share:/usr/share");
    if (dirs) {
        char *save = NULL;

        for (char *d = strtok_r(dirs, ":", &save); d; d = strtok_r(NULL, ":", &save)) {
            add_base(b->dirs, &b->n_dirs, fmt("%s/icons", d));
            add_base(b->pix, &b->n_pix, fmt("%s/pixmaps", d));
        }
        free(dirs);
    }
}

static void bases_free(Bases *b)
{
    for (int i = 0; i < b->n_dirs; i++)
        free(b->dirs[i]);
    for (int i = 0; i < b->n_pix; i++)
        free(b->pix[i]);
}

/* ------------------------------------------------------------ lookup */

/* Cari `name` di tema bernama `theme` pada semua folder dasar. */
static char *find_in_theme(const Bases *b, const char *theme, const char *name, int want)
{
    Best best = { NULL, 0 };

    for (int i = 0; i < b->n_dirs; i++) {
        char *dir = fmt("%s/%s", b->dirs[i], theme);

        if (dir) {
            search_theme(dir, name, want, &best);
            free(dir);
        }
    }
    return best.path;
}

static bool already_tried(const char *theme, const char *a, const char *b)
{
    return (nonempty(a) && strcmp(theme, a) == 0) || (nonempty(b) && strcmp(theme, b) == 0);
}

static char *find_in_other_themes(const Bases *b, const IconEnv *env, const char *name, int want)
{
    for (int i = 0; i < b->n_dirs; i++) {
        DIR *d = opendir(b->dirs[i]);
        if (!d)
            continue;

        struct dirent *e;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.' || already_tried(e->d_name, env->theme, "hicolor"))
                continue;

            char *found = find_in_theme(b, e->d_name, name, want);
            if (found) {
                closedir(d);
                return found;
            }
        }
        closedir(d);
    }
    return NULL;
}

static char *find_in_pixmaps(const Bases *b, const char *name)
{
    static const char *const exts[] = { ".png", ".svg" };

    for (int i = 0; i < b->n_pix; i++) {
        for (size_t k = 0; k < sizeof(exts) / sizeof(exts[0]); k++) {
            char *path = fmt("%s/%s%s", b->pix[i], name, exts[k]);

            if (path && is_file(path))
                return path;
            free(path);
        }
    }
    return NULL;
}

/* "foo.png" -> "foo"; nama tanpa ekstensi dikembalikan apa adanya. */
static char *strip_ext(const char *name)
{
    char *copy = strdup(name);
    size_t n = copy ? strlen(copy) : 0;

    if (n > 4 && (strcmp(copy + n - 4, ".png") == 0 || strcmp(copy + n - 4, ".svg") == 0))
        copy[n - 4] = '\0';
    return copy;
}

char *icon_lookup_path(const IconEnv *env, const char *name, int size_px)
{
    if (!nonempty(name))
        return NULL;

    if (strncmp(name, "file://", 7) == 0) {
        char *path = uri_to_path(name);

        if (path && is_file(path))
            return path;
        free(path);
        return NULL;
    }
    if (name[0] == '/')
        return is_file(name) ? strdup(name) : NULL;
    if (strchr(name, '/'))
        return NULL;   /* path relatif tidak didukung */

    char *bare = strip_ext(name);
    if (!bare)
        return NULL;

    Bases bases;
    bases_build(&bases, env);

    char *found = NULL;
    if (nonempty(env->theme))
        found = find_in_theme(&bases, env->theme, bare, size_px);
    if (!found)
        found = find_in_theme(&bases, "hicolor", bare, size_px);
    if (!found)
        found = find_in_other_themes(&bases, env, bare, size_px);
    if (!found)
        found = find_in_pixmaps(&bases, bare);

    bases_free(&bases);
    free(bare);
    return found;
}
