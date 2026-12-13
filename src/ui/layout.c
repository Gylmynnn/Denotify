#include "ui/layout.h"

#include <math.h>
#include <string.h>

static Rect rect_make(double x, double y, double w, double h)
{
    return (Rect){ .x = x, .y = y, .w = w, .h = h };
}

static const char *str(const char *s)
{
    return s ? s : "";
}

bool rect_contains(Rect r, double x, double y)
{
    return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

/* Aksi "default" berarti klik pada badan notifikasi, bukan sebuah tombol. */
static bool is_button_action(const NotifAction *a)
{
    return strcmp(str(a->key), "default") != 0;
}

void layout_compute(Layout *out, TextEngine *te, const Theme *th, const Notification *n)
{
    memset(out, 0, sizeof(*out));

    const double w = th->width;
    out->width  = w;
    out->header = rect_make(0, 0, w, th->header_height);

    /* ---- header: nama app di kiri, tombol close di kanan ---- */
    const double cs = th->close_size;
    out->close = rect_make(w - th->pad_x - cs, (th->header_height - cs) / 2, cs, cs);

    double app_w = out->close.x - th->pad_x - th->text_gap;
    if (app_w < 1)
        app_w = 1;
    out->app_name_opts = (TextOpts){ .max_width = app_w, .max_lines = 1,
                                     .align = TEXT_ALIGN_LEFT };
    TextSize app = text_measure(te, &th->font_header, str(n->app_name),
                                &out->app_name_opts);
    out->app_name = rect_make(th->pad_x, (th->header_height - app.h) / 2, app.w, app.h);

    /* ---- konten: ikon di kiri, judul + isi di kanan ---- */
    const double content_y = th->header_height + th->header_gap;
    const double text_x    = th->pad_x + th->icon_size + th->text_gap;
    double text_w = w - text_x - th->pad_x;
    if (text_w < 1)
        text_w = 1;

    out->title_opts = (TextOpts){ .max_width = text_w, .max_lines = 1,
                                  .align = TEXT_ALIGN_LEFT };
    out->body_opts  = (TextOpts){ .max_width = text_w, .max_lines = th->body_max_lines,
                                  .align = TEXT_ALIGN_LEFT, .markup = true };

    TextSize title = { 0, 0 };
    TextSize body  = { 0, 0 };
    if (str(n->summary)[0])
        title = text_measure(te, &th->font_title, n->summary, &out->title_opts);
    if (str(n->body_markup)[0])
        body = text_measure(te, &th->font_body, n->body_markup, &out->body_opts);

    const double gap = (title.h > 0 && body.h > 0) ? th->line_gap : 0;
    const double text_h    = title.h + gap + body.h;
    const double content_h = fmax(th->icon_size, text_h);

    out->icon  = rect_make(th->pad_x, content_y + (content_h - th->icon_size) / 2,
                           th->icon_size, th->icon_size);
    const double text_y = content_y + (content_h - text_h) / 2;
    out->title = rect_make(text_x, text_y, text_w, title.h);
    out->body  = rect_make(text_x, text_y + title.h + gap, text_w, body.h);

    /* Lencana kecil di pojok kanan-bawah ikon. */
    const double r  = th->icon_size / 2;
    const double bd = th->icon_size * 0.42;
    const double bc = r * 1.68;   /* titik pusat lencana, dari pojok kiri-atas ikon */
    out->badge = rect_make(out->icon.x + bc - bd / 2, out->icon.y + bc - bd / 2, bd, bd);

    /* ---- baris tombol aksi ---- */
    double y = content_y + content_h;

    size_t shown = 0;
    for (size_t i = 0; i < n->n_actions && shown < LAYOUT_MAX_BUTTONS; i++) {
        if (is_button_action(&n->actions[i]))
            out->button_action[shown++] = i;
    }
    out->n_buttons = shown;

    if (shown > 0) {
        y += th->actions_gap;
        const double bw = (w - 2 * th->pad_x - (double)(shown - 1) * th->button_gap)
                          / (double)shown;
        for (size_t i = 0; i < shown; i++)
            out->buttons[i] = rect_make(th->pad_x + (double)i * (bw + th->button_gap),
                                        y, bw, th->button_height);
        y += th->button_height;
    }

    out->height = y + th->bottom_pad;
}

Hit layout_hit_test(const Layout *l, double x, double y)
{
    if (!rect_contains(rect_make(0, 0, l->width, l->height), x, y))
        return (Hit){ .kind = HIT_NONE };

    const double r = l->close.w / 2;
    if (hypot(x - (l->close.x + r), y - (l->close.y + r)) <= r)
        return (Hit){ .kind = HIT_CLOSE };

    for (size_t i = 0; i < l->n_buttons; i++) {
        if (rect_contains(l->buttons[i], x, y))
            return (Hit){ .kind = HIT_BUTTON, .index = i };
    }

    return (Hit){ .kind = HIT_CARD };
}
