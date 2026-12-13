#include "core/store.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Notification *notif;
    uint64_t      deadline_ms;   /* 0 = tidak pernah expire */
} Entry;

struct Store {
    Entry   *items;              /* urutan kedatangan */
    size_t   len;
    size_t   cap;
    uint32_t next_id;
    uint32_t revision;           /* penghitung untuk Notification.revision */
    int32_t  default_timeout_ms;
};

/* ------------------------------------------------------------ helpers */

static bool find_index(const Store *s, uint32_t id, size_t *out)
{
    for (size_t i = 0; i < s->len; i++) {
        if (s->items[i].notif->id == id) {
            *out = i;
            return true;
        }
    }
    return false;
}

static int reserve(Store *s, size_t want)
{
    if (want <= s->cap)
        return 0;

    size_t cap = s->cap ? s->cap * 2 : 8;
    while (cap < want)
        cap *= 2;

    Entry *grown = realloc(s->items, cap * sizeof(*grown));
    if (!grown)
        return -ENOMEM;

    s->items = grown;
    s->cap   = cap;
    return 0;
}

static uint32_t alloc_id(Store *s)
{
    uint32_t id;
    size_t unused;

    do {
        if (s->next_id == 0)     /* 0 dicadangkan sebagai "tidak ada id" */
            s->next_id = 1;
        id = s->next_id++;
    } while (find_index(s, id, &unused));

    return id;
}

static void remove_at(Store *s, size_t i)
{
    notification_destroy(s->items[i].notif);
    memmove(&s->items[i], &s->items[i + 1], (s->len - i - 1) * sizeof(Entry));
    s->len--;
}

/* Kebijakan timeout: -1 = default server, critical tidak expire sendiri. */
static uint64_t compute_deadline(const Store *s, const Notification *n, uint64_t now_ms)
{
    int32_t timeout = n->expire_ms;

    if (timeout < 0)
        timeout = (n->urgency == URGENCY_CRITICAL) ? 0 : s->default_timeout_ms;

    return timeout > 0 ? now_ms + (uint64_t)timeout : 0;
}

/* ------------------------------------------------------------ public API */

Store *store_create(int32_t default_timeout_ms)
{
    Store *s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;

    s->next_id            = 1;
    s->default_timeout_ms = default_timeout_ms;
    return s;
}

void store_set_default_timeout(Store *s, int32_t default_timeout_ms)
{
    s->default_timeout_ms = default_timeout_ms;
}

void store_destroy(Store *s)
{
    if (!s)
        return;

    for (size_t i = 0; i < s->len; i++)
        notification_destroy(s->items[i].notif);
    free(s->items);
    free(s);
}

uint32_t store_add(Store *s, Notification *n, uint64_t now_ms)
{
    uint64_t deadline = compute_deadline(s, n, now_ms);
    size_t i;

    if (n->replaces_id != 0 && find_index(s, n->replaces_id, &i)) {
        Entry *e = &s->items[i];

        n->id       = e->notif->id;
        n->revision = ++s->revision;
        notification_destroy(e->notif);
        e->notif       = n;
        e->deadline_ms = deadline;
        return n->id;
    }

    if (reserve(s, s->len + 1) < 0) {
        notification_destroy(n);
        return 0;
    }

    n->id       = alloc_id(s);
    n->revision = ++s->revision;
    s->items[s->len++] = (Entry){ .notif = n, .deadline_ms = deadline };
    return n->id;
}

bool store_remove(Store *s, uint32_t id)
{
    size_t i;

    if (!find_index(s, id, &i))
        return false;

    remove_at(s, i);
    return true;
}

const Notification *store_get(const Store *s, uint32_t id)
{
    size_t i;

    return find_index(s, id, &i) ? s->items[i].notif : NULL;
}

size_t store_count(const Store *s)
{
    return s->len;
}

const Notification *store_at(const Store *s, size_t index)
{
    return index < s->len ? s->items[index].notif : NULL;
}

uint64_t store_next_deadline(const Store *s)
{
    uint64_t best = 0;

    for (size_t i = 0; i < s->len; i++) {
        uint64_t d = s->items[i].deadline_ms;

        if (d != 0 && (best == 0 || d < best))
            best = d;
    }
    return best;
}

size_t store_expire(Store *s, uint64_t now_ms, StoreExpireFn cb, void *userdata)
{
    size_t count = 0;
    size_t i = 0;

    while (i < s->len) {
        uint64_t d = s->items[i].deadline_ms;

        if (d == 0 || d > now_ms) {
            i++;
            continue;
        }

        uint32_t id = s->items[i].notif->id;
        remove_at(s, i);          /* elemen berikutnya bergeser ke indeks i */
        count++;
        if (cb)
            cb(id, userdata);
    }
    return count;
}
