#include "presenter.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ui/icon.h"
#include "ui/layout.h"
#include "ui/render.h"
#include "util/log.h"

typedef struct {
    uint32_t id;
    uint32_t revision;       /* versi notifikasi saat ikon dimuat */
    Layout   layout;

    cairo_surface_t *icon;   /* gambar utama dan lencana, di-cache selama revisi sama */
    cairo_surface_t *badge;

    Hit      hover;          /* elemen di bawah pointer (HIT_NONE = pointer di luar) */
    bool     pressing;       /* tombol sedang ditekan di kartu ini */
    Hit      press;          /* elemen saat tombol ditekan */
    WlButton press_button;
} Card;

struct Presenter {
    WlBackend   *wl;
    const Store *store;
    TextEngine  *te;
    const Theme *theme;

    PresenterHandlers handlers;
    void             *userdata;
    IconEnv           icon_env;

    Card   *cards;     /* yang sedang tampil, urut dari atas ke bawah */
    size_t  n_cards;
};

static Card *find_card(const Presenter *p, uint32_t id)
{
    for (size_t i = 0; i < p->n_cards; i++) {
        if (p->cards[i].id == id)
            return &p->cards[i];
    }
    return NULL;
}

/* Bagian dari state hover yang mengubah gambar: tombol close, atau nomor tombol aksi. */
static int hover_key(Hit h)
{
    switch (h.kind) {
    case HIT_CLOSE:  return -2;
    case HIT_BUTTON: return (int)h.index;
    default:         return -1;
    }
}

static bool same_hit(Hit a, Hit b)
{
    return a.kind == b.kind && a.index == b.index;
}

/* Dipanggil backend setiap kartu perlu digambar (juga saat skala berubah). */
static void draw_card(cairo_t *cr, uint32_t id, void *userdata)
{
    const Presenter *p = userdata;
    const Card *card = find_card(p, id);
    const Notification *n = store_get(p->store, id);
    RenderState st;

    if (!card || !n)
        return;

    render_state_init(&st);
    st.icon         = card->icon;
    st.badge        = card->badge;
    st.hover_close  = card->hover.kind == HIT_CLOSE;
    st.hover_button = card->hover.kind == HIT_BUTTON ? (int)card->hover.index : -1;
    render_notification(cr, p->te, p->theme, &card->layout, n, &st);
}

Presenter *presenter_create(const PresenterDeps *deps, const PresenterHandlers *handlers,
                            void *userdata)
{
    Presenter *p = calloc(1, sizeof(*p));
    if (!p)
        return NULL;

    p->wl       = deps->wl;
    p->store    = deps->store;
    p->te       = deps->te;
    p->theme    = deps->theme;
    p->userdata = userdata;
    if (deps->icon_env)
        p->icon_env = *deps->icon_env;
    if (handlers)
        p->handlers = *handlers;
    return p;
}

static void card_release_icons(Card *c)
{
    cairo_surface_destroy(c->icon);     /* NULL aman */
    cairo_surface_destroy(c->badge);
    c->icon = c->badge = NULL;
}

void presenter_destroy(Presenter *p)
{
    if (!p)
        return;

    for (size_t i = 0; i < p->n_cards; i++) {
        wl_backend_hide(p->wl, p->cards[i].id);
        card_release_icons(&p->cards[i]);
    }
    free(p->cards);
    free(p);
}

/* ------------------------------------------------------------ tumpukan */

void presenter_sync(Presenter *p)
{
    const Theme *th = p->theme;
    const size_t count = store_count(p->store);
    size_t visible = count;

    if (th->max_visible > 0 && visible > (size_t)th->max_visible)
        visible = (size_t)th->max_visible;

    Card *next = visible ? calloc(visible, sizeof(*next)) : NULL;
    if (visible && !next) {
        log_error("out of memory while laying out notifications");
        return;
    }

    /* Terbaru di atas: Store menyimpan urutan kedatangan, jadi dibaca dari belakang. */
    for (size_t k = 0; k < visible; k++) {
        const Notification *n = store_at(p->store, count - 1 - k);
        Card *prev = find_card(p, n->id);   /* p->cards masih daftar lama */

        next[k].id       = n->id;
        next[k].revision = n->revision;
        layout_compute(&next[k].layout, p->te, th, n);

        /* Ikon hanya dimuat ulang bila notifikasinya baru atau diganti. */
        if (prev && prev->revision == n->revision) {
            next[k].icon  = prev->icon;
            next[k].badge = prev->badge;
            prev->icon = prev->badge = NULL;          /* kepemilikan pindah */
        } else {
            const NotifIcons ic = icons_load(&p->icon_env, n,
                                             (int)lround(th->icon_size * 2),
                                             (int)lround(next[k].layout.badge.w * 2));
            next[k].icon  = ic.main;
            next[k].badge = ic.badge;
        }

        /* State pointer ikut pindah, supaya hover/klik yang sedang berjalan tidak hilang. */
        if (prev) {
            next[k].hover         = prev->hover;
            next[k].pressing      = prev->pressing;
            next[k].press         = prev->press;
            next[k].press_button  = prev->press_button;
        }
    }

    /* Tukar daftar lebih dulu: draw_card() membaca p->cards, dan backend bisa
     * menggambar seketika di dalam wl_backend_show(). */
    Card *old = p->cards;
    const size_t n_old = p->n_cards;
    p->cards   = next;
    p->n_cards = visible;

    for (size_t i = 0; i < n_old; i++) {
        if (!find_card(p, old[i].id))
            wl_backend_hide(p->wl, old[i].id);
        card_release_icons(&old[i]);       /* yang dipindahkan sudah NULL */
    }
    free(old);

    double y = th->margin_top;
    for (size_t k = 0; k < visible; k++) {
        const Layout *l = &next[k].layout;
        const WlCardGeometry geo = {
            .width        = (int)ceil(l->width),
            .height       = (int)ceil(l->height),
            .margin_top   = (int)lround(y),
            .margin_right = (int)lround(th->margin_right),
        };

        if (wl_backend_show(p->wl, next[k].id, &geo, draw_card, p) < 0)
            log_warn("cannot show notification #%u", next[k].id);
        y += geo.height + th->stack_gap;
    }
}

void presenter_refresh(Presenter *p)
{
    for (size_t i = 0; i < p->n_cards; i++)
        p->cards[i].revision = 0;       /* Store memulai revisi dari 1: pasti dianggap usang */
    presenter_sync(p);
}

/* ------------------------------------------------------------ pointer */

static void update_hover(Presenter *p, Card *card, Hit hit)
{
    const int before = hover_key(card->hover);

    card->hover = hit;
    if (hover_key(hit) == before)
        return;

    wl_backend_set_cursor(p->wl, hover_key(hit) != -1 ? WLB_CURSOR_POINTER
                                                       : WLB_CURSOR_DEFAULT);
    wl_backend_redraw(p->wl, card->id);
}

void presenter_pointer_motion(Presenter *p, uint32_t id, double x, double y)
{
    Card *card = find_card(p, id);

    if (card)
        update_hover(p, card, layout_hit_test(&card->layout, x, y));
}

void presenter_pointer_leave(Presenter *p, uint32_t id)
{
    Card *card = find_card(p, id);

    if (!card)
        return;

    card->pressing = false;               /* menekan lalu keluar kartu = batal */
    update_hover(p, card, (Hit){ .kind = HIT_NONE });
    wl_backend_set_cursor(p->wl, WLB_CURSOR_DEFAULT);
}

static const char *default_action_key(const Notification *n)
{
    for (size_t i = 0; i < n->n_actions; i++) {
        if (n->actions[i].key && strcmp(n->actions[i].key, "default") == 0)
            return n->actions[i].key;
    }
    return NULL;
}

/*
 * Klik = tombol ditekan dan dilepas pada elemen yang sama.
 *   X                     -> dismiss
 *   tombol aksi           -> action(key)
 *   badan kartu           -> action("default") bila ada, selain itu dismiss
 *   klik kanan di mana saja pada kartu -> dismiss
 * Handler dipanggil paling akhir: ia boleh membuang kartu ini (via Store + sync),
 * jadi `card` tidak boleh disentuh sesudahnya.
 */
void presenter_pointer_button(Presenter *p, uint32_t id, double x, double y,
                              WlButton button, bool pressed)
{
    Card *card = find_card(p, id);
    if (!card)
        return;

    const Hit hit = layout_hit_test(&card->layout, x, y);

    if (pressed) {
        card->pressing     = true;
        card->press        = hit;
        card->press_button = button;
        return;
    }

    if (!card->pressing || card->press_button != button)
        return;
    card->pressing = false;

    const Notification *n = store_get(p->store, id);
    if (!n || hit.kind == HIT_NONE)
        return;

    if (button == WLB_BUTTON_RIGHT) {
        if (p->handlers.on_dismiss)
            p->handlers.on_dismiss(id, p->userdata);
        return;
    }

    if (button != WLB_BUTTON_LEFT || !same_hit(hit, card->press))
        return;

    switch (hit.kind) {
    case HIT_CLOSE:
        if (p->handlers.on_dismiss)
            p->handlers.on_dismiss(id, p->userdata);
        break;

    case HIT_BUTTON: {
        const char *key = n->actions[card->layout.button_action[hit.index]].key;

        if (p->handlers.on_action)
            p->handlers.on_action(id, key ? key : "", p->userdata);
        break;
    }

    case HIT_CARD: {
        const char *key = default_action_key(n);

        if (key && p->handlers.on_action)
            p->handlers.on_action(id, key, p->userdata);
        else if (p->handlers.on_dismiss)
            p->handlers.on_dismiss(id, p->userdata);
        break;
    }

    case HIT_NONE:
        break;
    }
}
