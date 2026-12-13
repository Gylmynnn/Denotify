/*
 * Implementasi ui/text.h memakai "toy API" Cairo, tanpa Pango. Hanya untuk
 * tes layout dan preview cepat di mesin yang belum punya Pango. Tidak ada
 * wrapping (max_lines > 1 diperlakukan satu baris) dan kerning sederhana,
 * jadi hasil teks TIDAK sama dengan backend Pango.
 */
#include "ui/text.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

struct TextEngine {
    cairo_surface_t *surface;
    cairo_t         *cr;
};

TextEngine *text_engine_create(void)
{
    TextEngine *te = calloc(1, sizeof(*te));
    if (!te)
        return NULL;

    te->surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    te->cr      = cairo_create(te->surface);
    return te;
}

void text_engine_destroy(TextEngine *te)
{
    if (!te)
        return;

    cairo_destroy(te->cr);
    cairo_surface_destroy(te->surface);
    free(te);
}

static void apply_font(cairo_t *cr, const FontSpec *f)
{
    char family[64];
    size_t n = strcspn(f->family, ",");

    if (n >= sizeof(family))
        n = sizeof(family) - 1;
    memcpy(family, f->family, n);
    family[n] = '\0';

    cairo_select_font_face(cr, family, CAIRO_FONT_SLANT_NORMAL,
                           f->weight >= 600 ? CAIRO_FONT_WEIGHT_BOLD
                                            : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, f->size);
}

/* Buang tag dan urai entitas dasar: cukup untuk mengukur teks pada tes. */
static char *strip_markup(const char *s)
{
    char *out = malloc(strlen(s) + 1);
    size_t n = 0;

    if (!out)
        return NULL;
    for (size_t i = 0; s[i];) {
        if (s[i] == '<') {
            const char *e = strchr(s + i, '>');
            i = e ? (size_t)(e - s) + 1 : i + 1;
        } else if (s[i] == '&') {
            static const struct { const char *ent; char ch; } t[] = {
                { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' },
                { "&quot;", '"' }, { "&apos;", '\'' },
            };
            bool done = false;

            for (size_t k = 0; k < sizeof(t) / sizeof(t[0]) && !done; k++) {
                const size_t len = strlen(t[k].ent);
                if (strncmp(s + i, t[k].ent, len) == 0) {
                    out[n++] = t[k].ch;
                    i += len;
                    done = true;
                }
            }
            if (!done)
                out[n++] = s[i++];
        } else {
            out[n++] = s[i++];
        }
    }
    out[n] = '\0';
    return out;
}

/* Salinan teks yang dipotong + "…" agar muat dalam max_w. Caller free(). */
static char *fit_text(cairo_t *cr, const char *s, double max_w)
{
    cairo_text_extents_t ext;
    size_t len = strlen(s);
    char *buf = malloc(len + 4);

    if (!buf)
        return NULL;
    memcpy(buf, s, len + 1);

    cairo_text_extents(cr, buf, &ext);
    if (max_w <= 0 || ext.x_advance <= max_w)
        return buf;

    while (len > 0) {
        do {
            len--;
        } while (len > 0 && (buf[len] & 0xC0) == 0x80);   /* mundur ke batas karakter */

        memcpy(buf + len, "\xE2\x80\xA6", 4);              /* "…" + NUL */
        cairo_text_extents(cr, buf, &ext);
        if (ext.x_advance <= max_w)
            break;
    }
    return buf;
}

TextSize text_measure(TextEngine *te, const FontSpec *font, const char *utf8,
                      const TextOpts *opts)
{
    cairo_text_extents_t ext;
    cairo_font_extents_t fe;

    apply_font(te->cr, font);
    char *plain = opts->markup ? strip_markup(utf8) : strdup(utf8);
    char *fit = plain ? fit_text(te->cr, plain, opts->max_width) : NULL;
    free(plain);

    cairo_text_extents(te->cr, fit ? fit : "", &ext);
    cairo_font_extents(te->cr, &fe);
    free(fit);

    return (TextSize){ .w = ext.x_advance, .h = fe.height };
}

void text_draw(TextEngine *te, cairo_t *cr, const FontSpec *font, const char *utf8,
               double x, double y, const TextOpts *opts, Color color)
{
    cairo_text_extents_t ext;
    cairo_font_extents_t fe;

    (void)te;
    apply_font(cr, font);
    char *plain = opts->markup ? strip_markup(utf8) : strdup(utf8);
    char *fit = plain ? fit_text(cr, plain, opts->max_width) : NULL;
    free(plain);
    if (!fit)
        return;

    cairo_text_extents(cr, fit, &ext);
    cairo_font_extents(cr, &fe);

    if (opts->align == TEXT_ALIGN_CENTER && opts->max_width > 0)
        x += (opts->max_width - ext.x_advance) / 2;

    cairo_set_source_rgba(cr, color.r, color.g, color.b, color.a);
    cairo_move_to(cr, x, y + fe.ascent);
    cairo_show_text(cr, fit);
    free(fit);
}
