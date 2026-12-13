#include "ui/render.h"

#include <ctype.h>
#include <math.h>
#include <string.h>

/* Konstanta di bawah dalam piksel pada skala 1; dikali Theme.scale saat dipakai. */
#define BUTTON_LABEL_PAD 8.0
#define ICON_INNER_GAP   2.0
#define CLOSE_X_WIDTH    1.6
#define BADGE_OUTLINE    2.0
#define BADGE_INSET      1.5

void render_state_init(RenderState *st)
{
    *st = (RenderState){ .progress = -1, .hover_button = -1 };
}

/* ------------------------------------------------------------ primitif */

static void set_color(cairo_t *cr, Color c)
{
    cairo_set_source_rgba(cr, c.r, c.g, c.b, c.a);
}

static void rounded_rect_path(cairo_t *cr, double x, double y, double w, double h, double r)
{
    r = fmin(r, fmin(w, h) / 2);

    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r,     r, -M_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0,          M_PI / 2);
    cairo_arc(cr, x + r,     y + h - r, r, M_PI / 2,   M_PI);
    cairo_arc(cr, x + r,     y + r,     r, M_PI,       3 * M_PI / 2);
    cairo_close_path(cr);
}

static void circle_path(cairo_t *cr, double cx, double cy, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, cx, cy, r, 0, 2 * M_PI);
}

static void draw_text_centered(cairo_t *cr, TextEngine *te, const FontSpec *font,
                               const char *s, double x, double y, double w, double h,
                               Color color)
{
    TextOpts o = { .max_width = w, .max_lines = 1, .align = TEXT_ALIGN_CENTER };
    TextSize sz = text_measure(te, font, s, &o);

    text_draw(te, cr, font, s, x, y + (h - sz.h) / 2, &o, color);
}

static void paint_surface_in_circle(cairo_t *cr, cairo_surface_t *surf,
                                    double cx, double cy, double r)
{
    const double sw = cairo_image_surface_get_width(surf);
    const double sh = cairo_image_surface_get_height(surf);

    if (sw <= 0 || sh <= 0)
        return;

    /* Muat utuh (tidak gepeng) dan di tengah lingkaran. */
    const double scale = 2 * r / fmax(sw, sh);

    cairo_save(cr);
    circle_path(cr, cx, cy, r);
    cairo_clip(cr);
    cairo_translate(cr, cx - sw * scale / 2, cy - sh * scale / 2);
    cairo_scale(cr, scale, scale);
    cairo_set_source_surface(cr, surf, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_GOOD);
    cairo_paint(cr);
    cairo_restore(cr);
}

static Color accent_for(const Theme *th, Urgency u)
{
    switch (u) {
    case URGENCY_LOW:      return th->accent_low;
    case URGENCY_CRITICAL: return th->accent_critical;
    case URGENCY_NORMAL:   break;
    }
    return th->accent_normal;
}

/* Salin satu karakter UTF-8 pertama (huruf besar bila ASCII) ke out. */
static void first_glyph(const char *s, char out[8])
{
    unsigned char c = (unsigned char)(s ? s[0] : '?');
    size_t len = 1;

    if ((c & 0xE0) == 0xC0)      len = 2;
    else if ((c & 0xF0) == 0xE0) len = 3;
    else if ((c & 0xF8) == 0xF0) len = 4;

    if (!s || !s[0]) {
        out[0] = '?';
        out[1] = '\0';
        return;
    }

    memcpy(out, s, len);
    out[len] = '\0';
    if (len == 1)
        out[0] = (char)toupper(c);
}

/* ------------------------------------------------------------ bagian kartu */

static void draw_card(cairo_t *cr, const Theme *th, const Layout *l)
{
    const double bw = th->border_width;

    cairo_save(cr);
    rounded_rect_path(cr, 0, 0, l->width, l->height, th->radius);
    cairo_clip(cr);
    set_color(cr, th->bg);
    cairo_paint(cr);
    set_color(cr, th->header_bg);
    cairo_rectangle(cr, l->header.x, l->header.y, l->header.w, l->header.h);
    cairo_fill(cr);
    cairo_restore(cr);

    if (bw > 0) {
        rounded_rect_path(cr, bw / 2, bw / 2, l->width - bw, l->height - bw,
                          th->radius - bw / 2);
        set_color(cr, th->border);
        cairo_set_line_width(cr, bw);
        cairo_stroke(cr);
    }
}

static void draw_close(cairo_t *cr, const Theme *th, const Layout *l,
                       const RenderState *st, Color accent)
{
    const double r  = l->close.w / 2;
    const double cx = l->close.x + r;
    const double cy = l->close.y + r;
    const double ring_r = r - th->close_ring / 2;

    circle_path(cr, cx, cy, r);
    set_color(cr, st->hover_close ? th->button_hover_bg : th->bg);
    cairo_fill(cr);

    /* jalur ring + busur sisa waktu (mulai dari atas, searah jarum jam) */
    cairo_set_line_width(cr, th->close_ring);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    set_color(cr, color_with_alpha(accent, 0.25));
    circle_path(cr, cx, cy, ring_r);
    cairo_stroke(cr);

    if (st->progress > 0) {
        const double p = fmin(st->progress, 1.0);

        set_color(cr, accent);
        cairo_new_sub_path(cr);
        cairo_arc(cr, cx, cy, ring_r, -M_PI / 2, -M_PI / 2 + p * 2 * M_PI);
        cairo_stroke(cr);
    }

    /* tanda X */
    const double d = r * 0.36;
    set_color(cr, th->text);
    cairo_set_line_width(cr, CLOSE_X_WIDTH * th->scale);
    cairo_move_to(cr, cx - d, cy - d);
    cairo_line_to(cr, cx + d, cy + d);
    cairo_move_to(cr, cx + d, cy - d);
    cairo_line_to(cr, cx - d, cy + d);
    cairo_stroke(cr);
}

static void draw_icon(cairo_t *cr, TextEngine *te, const Theme *th, const Layout *l,
                      const Notification *n, const RenderState *st, Color accent)
{
    const double r  = l->icon.w / 2;
    const double cx = l->icon.x + r;
    const double cy = l->icon.y + r;
    const double inner = r - th->icon_ring - ICON_INNER_GAP * th->scale;

    set_color(cr, accent);
    cairo_set_line_width(cr, th->icon_ring);
    circle_path(cr, cx, cy, r - th->icon_ring / 2);
    cairo_stroke(cr);

    if (st->icon) {
        paint_surface_in_circle(cr, st->icon, cx, cy, inner);
    } else {
        char glyph[8];

        circle_path(cr, cx, cy, inner);
        set_color(cr, th->button_bg);
        cairo_fill(cr);
        first_glyph(n->app_name, glyph);
        draw_text_centered(cr, te, &th->font_title, glyph,
                           cx - inner, cy - inner, 2 * inner, 2 * inner, th->text);
    }

    if (st->badge) {
        const double br = l->badge.w / 2;
        const double bx = l->badge.x + br;
        const double by = l->badge.y + br;

        circle_path(cr, bx, by, br + BADGE_OUTLINE * th->scale);   /* tepi pemisah warna latar */
        set_color(cr, th->bg);
        cairo_fill(cr);
        circle_path(cr, bx, by, br);
        set_color(cr, accent);
        cairo_fill(cr);
        paint_surface_in_circle(cr, st->badge, bx, by, br - BADGE_INSET * th->scale);
    }
}

static void draw_buttons(cairo_t *cr, TextEngine *te, const Theme *th, const Layout *l,
                         const Notification *n, const RenderState *st)
{
    for (size_t i = 0; i < l->n_buttons; i++) {
        const Rect b = l->buttons[i];
        const char *label = n->actions[l->button_action[i]].label;

        rounded_rect_path(cr, b.x, b.y, b.w, b.h, th->button_radius);
        set_color(cr, st->hover_button == (int)i ? th->button_hover_bg : th->button_bg);
        cairo_fill(cr);

        draw_text_centered(cr, te, &th->font_button, label ? label : "",
                           b.x + BUTTON_LABEL_PAD * th->scale, b.y,
                           b.w - 2 * BUTTON_LABEL_PAD * th->scale, b.h,
                           th->text);
    }
}

/* ------------------------------------------------------------ entry point */

void render_notification(cairo_t *cr, TextEngine *te, const Theme *th,
                         const Layout *l, const Notification *n, const RenderState *st)
{
    const Color accent = accent_for(th, n->urgency);

    draw_card(cr, th, l);

    text_draw(te, cr, &th->font_header, n->app_name ? n->app_name : "",
              l->app_name.x, l->app_name.y, &l->app_name_opts, th->text);
    draw_close(cr, th, l, st, accent);

    draw_icon(cr, te, th, l, n, st, accent);

    if (l->title.h > 0)
        text_draw(te, cr, &th->font_title, n->summary, l->title.x, l->title.y,
                  &l->title_opts, th->text);
    if (l->body.h > 0)
        text_draw(te, cr, &th->font_body, n->body_markup, l->body.x, l->body.y,
                  &l->body_opts, th->text_dim);

    draw_buttons(cr, te, th, l, n, st);
}
