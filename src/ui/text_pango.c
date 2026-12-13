#include "ui/text.h"

#include <pango/pangocairo.h>
#include <stdlib.h>

struct TextEngine {
    PangoContext *ctx;
};

TextEngine *text_engine_create(void)
{
    TextEngine *te = calloc(1, sizeof(*te));
    if (!te)
        return NULL;

    /* Font map bawaan pangocairo dimiliki Pango: jangan di-unref. */
    te->ctx = pango_font_map_create_context(pango_cairo_font_map_get_default());
    if (!te->ctx) {
        free(te);
        return NULL;
    }
    return te;
}

void text_engine_destroy(TextEngine *te)
{
    if (!te)
        return;

    g_object_unref(te->ctx);
    free(te);
}

/* Markup yang tidak lolos parser Pango ditampilkan sebagai teks biasa, bukan hilang. */
static bool markup_parses(const char *s)
{
    GError *err = NULL;

    if (pango_parse_markup(s, -1, 0, NULL, NULL, NULL, &err))
        return true;
    g_error_free(err);
    return false;
}

static PangoLayout *make_layout(TextEngine *te, const FontSpec *font,
                                const char *utf8, const TextOpts *opts)
{
    PangoLayout *layout = pango_layout_new(te->ctx);
    PangoFontDescription *desc = pango_font_description_new();

    pango_font_description_set_family(desc, font->family);
    pango_font_description_set_absolute_size(desc, font->size * PANGO_SCALE);
    pango_font_description_set_weight(desc, (PangoWeight)font->weight);
    pango_layout_set_font_description(layout, desc);
    pango_font_description_free(desc);

    if (opts->markup && markup_parses(utf8))
        pango_layout_set_markup(layout, utf8, -1);
    else
        pango_layout_set_text(layout, utf8, -1);
    pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
    pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    pango_layout_set_alignment(layout, opts->align == TEXT_ALIGN_CENTER
                                           ? PANGO_ALIGN_CENTER
                                           : PANGO_ALIGN_LEFT);

    if (opts->max_width > 0)
        pango_layout_set_width(layout, (int)(opts->max_width * PANGO_SCALE));

    /* Tinggi negatif = jumlah baris maksimum; sisanya dipotong dengan "…". */
    pango_layout_set_height(layout, -(opts->max_lines > 0 ? opts->max_lines : 1));
    return layout;
}

TextSize text_measure(TextEngine *te, const FontSpec *font, const char *utf8,
                      const TextOpts *opts)
{
    PangoLayout *layout = make_layout(te, font, utf8, opts);
    PangoRectangle logical;

    pango_layout_get_extents(layout, NULL, &logical);
    g_object_unref(layout);

    return (TextSize){
        .w = (double)logical.width / PANGO_SCALE,
        .h = (double)logical.height / PANGO_SCALE,
    };
}

void text_draw(TextEngine *te, cairo_t *cr, const FontSpec *font, const char *utf8,
               double x, double y, const TextOpts *opts, Color color)
{
    PangoLayout *layout = make_layout(te, font, utf8, opts);

    pango_cairo_update_layout(cr, layout);
    cairo_set_source_rgba(cr, color.r, color.g, color.b, color.a);
    cairo_move_to(cr, x, y);
    pango_cairo_show_layout(cr, layout);
    g_object_unref(layout);
}
