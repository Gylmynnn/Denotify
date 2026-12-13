#include "ui/theme.h"

#include <math.h>
#include <stdio.h>

/* Palet Everblush */
enum {
    EB_BG       = 0x141b1e,
    EB_FG       = 0xdadada,
    EB_COLOR0   = 0x232a2d,   /* black */
    EB_COLOR8   = 0x2d3437,   /* bright black */
    EB_RED      = 0xe57474,
    EB_BLUE     = 0x67b0e8,
    EB_COLOR7   = 0xb3b9b8,   /* white */
    EB_HEADER   = 0x1a2124,   /* di antara BG dan COLOR0 */
};

Color color_rgb(uint32_t rgb)
{
    return (Color){
        .r = ((rgb >> 16) & 0xff) / 255.0,
        .g = ((rgb >> 8) & 0xff) / 255.0,
        .b = (rgb & 0xff) / 255.0,
        .a = 1.0,
    };
}

Color color_with_alpha(Color c, double a)
{
    c.a = a;
    return c;
}

static FontSpec font(const char *family, double size, int weight)
{
    FontSpec f = { .size = size, .weight = weight };

    snprintf(f.family, sizeof(f.family), "%s", family);
    return f;
}

void theme_default(Theme *t)
{
    static const char *const family = "Inter, Noto Sans, Sans";

    *t = (Theme){
        .scale          = 1,

        .width          = 330,
        .radius         = 14,
        .border_width   = 1,
        .pad_x          = 15,
        .header_height  = 34,
        .header_gap     = 15,
        .actions_gap    = 10,
        .bottom_pad     = 14,
        .icon_size      = 45,
        .icon_ring      = 3,
        .text_gap       = 12,
        .line_gap       = 3,
        .close_size     = 24,
        .close_ring     = 3,
        .button_height  = 24,
        .button_gap     = 3,
        .button_radius  = 7,
        .body_max_lines = 1,

        .margin_top     = 14,
        .margin_right   = 14,
        .stack_gap      = 10,
        .max_visible    = 5,

        /* Ukuran dicocokkan dari lebar teks di gambar referensi (huruf Inter). */
        .font_header = font(family, 14, 600),
        .font_title  = font(family, 13, 700),
        .font_body   = font(family, 13, 400),
        .font_button = font(family, 12, 500),

        .bg              = color_rgb(EB_BG),
        .header_bg       = color_rgb(EB_HEADER),
        .border          = color_rgb(EB_COLOR0),
        .text            = color_rgb(EB_FG),
        .text_dim        = color_rgb(EB_COLOR7),
        .button_bg       = color_rgb(EB_COLOR0),
        .button_hover_bg = color_rgb(EB_COLOR8),
        .accent_low      = color_rgb(EB_COLOR7),
        .accent_normal   = color_rgb(EB_BLUE),
        .accent_critical = color_rgb(EB_RED),
    };
}

/* Panjang dalam piksel: bulat, dan tidak hilang jadi 0 bila aslinya positif. */
static double scale_px(double v, double factor)
{
    if (v <= 0)
        return 0;

    const double r = floor(v * factor + 0.5);
    return r < 1 ? 1 : r;
}

void theme_scaled(Theme *out, const Theme *base, double factor)
{
    *out = *base;
    out->scale = base->scale * factor;

#define PX(field) out->field = scale_px(base->field, factor)
    PX(width);        PX(radius);        PX(border_width);  PX(pad_x);
    PX(header_height); PX(header_gap);   PX(actions_gap);   PX(bottom_pad);
    PX(icon_size);    PX(icon_ring);     PX(text_gap);      PX(line_gap);
    PX(close_size);   PX(close_ring);    PX(button_height); PX(button_gap);
    PX(button_radius);
    PX(margin_top);   PX(margin_right);  PX(stack_gap);
#undef PX

    out->font_header.size *= factor;
    out->font_title.size  *= factor;
    out->font_body.size   *= factor;
    out->font_button.size *= factor;
}
