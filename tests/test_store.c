#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/store.h"

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n",                     \
                    __FILE__, __LINE__, #cond);                              \
            exit(1);                                                         \
        }                                                                    \
    } while (0)

#define DEFAULT_TIMEOUT 5000

typedef struct {
    uint32_t ids[8];
    size_t   n;
} IdList;

static void collect(uint32_t id, void *userdata)
{
    IdList *l = userdata;

    CHECK(l->n < 8);
    l->ids[l->n++] = id;
}

static Notification *make(uint32_t replaces_id, int32_t expire_ms,
                          Urgency urgency, const char *summary)
{
    Notification *n = notification_new();

    CHECK(n != NULL);
    CHECK(notification_set_text(n, "test", "", summary, "") == 0);
    n->replaces_id = replaces_id;
    n->expire_ms   = expire_ms;
    n->urgency     = urgency;
    return n;
}

static void test_ids_replace_remove(void)
{
    Store *s = store_create(DEFAULT_TIMEOUT);

    uint32_t a = store_add(s, make(0, -1, URGENCY_NORMAL, "a"), 1000);
    uint32_t b = store_add(s, make(0, -1, URGENCY_NORMAL, "b"), 1000);
    CHECK(a == 1 && b == 2);
    CHECK(store_count(s) == 2);

    /* replaces_id yang cocok: id sama, isi baru, jumlah tetap */
    uint32_t a2 = store_add(s, make(a, -1, URGENCY_NORMAL, "a-new"), 2000);
    CHECK(a2 == a);
    CHECK(store_count(s) == 2);
    CHECK(strcmp(store_get(s, a)->summary, "a-new") == 0);

    /* replaces_id yang tidak ada: dianggap notifikasi baru, id baru */
    uint32_t c = store_add(s, make(999, -1, URGENCY_NORMAL, "c"), 2000);
    CHECK(c == 3);
    CHECK(store_count(s) == 3);

    CHECK(store_remove(s, b));
    CHECK(!store_remove(s, b));
    CHECK(store_get(s, b) == NULL);
    CHECK(store_count(s) == 2);

    store_destroy(s);
}

static void test_timeouts_and_expire(void)
{
    Store *s = store_create(DEFAULT_TIMEOUT);
    IdList l = { .n = 0 };

    uint32_t normal   = store_add(s, make(0, -1,   URGENCY_NORMAL,   "normal"),   1000);
    uint32_t critical = store_add(s, make(0, -1,   URGENCY_CRITICAL, "critical"), 1000);
    uint32_t never    = store_add(s, make(0, 0,    URGENCY_NORMAL,   "never"),    1000);
    uint32_t custom   = store_add(s, make(0, 2000, URGENCY_NORMAL,   "custom"),   1000);

    CHECK(store_next_deadline(s) == 3000);                 /* custom: 1000 + 2000 */

    CHECK(store_expire(s, 2999, collect, &l) == 0);        /* belum ada */
    CHECK(l.n == 0);

    CHECK(store_expire(s, 3000, collect, &l) == 1);
    CHECK(l.n == 1 && l.ids[0] == custom);
    CHECK(store_next_deadline(s) == 6000);                 /* normal: 1000 + 5000 */

    CHECK(store_expire(s, 6000, collect, &l) == 1);
    CHECK(l.n == 2 && l.ids[1] == normal);

    /* critical (-1) dan never (0) tidak pernah expire sendiri */
    CHECK(store_count(s) == 2);
    CHECK(store_get(s, critical) != NULL);
    CHECK(store_get(s, never) != NULL);
    CHECK(store_next_deadline(s) == 0);

    store_destroy(s);
}

static void test_replace_resets_deadline(void)
{
    Store *s = store_create(DEFAULT_TIMEOUT);
    IdList l = { .n = 0 };

    uint32_t id = store_add(s, make(0, -1, URGENCY_NORMAL, "v1"), 1000);
    CHECK(store_next_deadline(s) == 6000);

    CHECK(store_add(s, make(id, -1, URGENCY_NORMAL, "v2"), 4000) == id);
    CHECK(store_next_deadline(s) == 9000);

    CHECK(store_expire(s, 6000, collect, &l) == 0);        /* deadline lama tidak berlaku */
    CHECK(store_expire(s, 9000, collect, &l) == 1);
    CHECK(l.n == 1 && l.ids[0] == id);

    store_destroy(s);
}

static void test_default_timeout_can_change(void)
{
    Store *s = store_create(5000);

    uint32_t a = store_add(s, make(0, -1, URGENCY_NORMAL, "a"), 1000);
    CHECK(store_next_deadline(s) == 6000);

    store_set_default_timeout(s, 2000);          /* hanya untuk yang ditambahkan sesudahnya */
    uint32_t b = store_add(s, make(0, -1, URGENCY_NORMAL, "b"), 1000);
    CHECK(store_next_deadline(s) == 3000);
    CHECK(store_get(s, a) && store_get(s, b));

    store_set_default_timeout(s, 0);             /* 0 = tidak pernah expire sendiri */
    store_add(s, make(0, -1, URGENCY_NORMAL, "c"), 1000);
    CHECK(store_count(s) == 3);
    IdList l = { .n = 0 };
    CHECK(store_expire(s, 100000, collect, &l) == 2);   /* c tidak ikut */
    CHECK(store_count(s) == 1);

    store_destroy(s);
}

static void test_store_at(void)
{
    Store *s = store_create(DEFAULT_TIMEOUT);

    uint32_t a = store_add(s, make(0, -1, URGENCY_NORMAL, "a"), 1000);
    uint32_t b = store_add(s, make(0, -1, URGENCY_NORMAL, "b"), 1000);
    uint32_t c = store_add(s, make(0, -1, URGENCY_NORMAL, "c"), 1000);

    CHECK(store_at(s, 0)->id == a && store_at(s, 1)->id == b && store_at(s, 2)->id == c);
    CHECK(store_at(s, 3) == NULL);

    CHECK(store_remove(s, b));                       /* urutan kedatangan tetap */
    CHECK(store_at(s, 0)->id == a && store_at(s, 1)->id == c);
    CHECK(store_at(s, 2) == NULL);

    store_destroy(s);
}

int main(void)
{
    test_store_at();
    test_default_timeout_can_change();
    test_ids_replace_remove();
    test_timeouts_and_expire();
    test_replace_resets_deadline();

    puts("store: all tests passed");
    return 0;
}
