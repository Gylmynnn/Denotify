#ifndef NOTIFD_CORE_STORE_H
#define NOTIFD_CORE_STORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/notification.h"

/*
 * Daftar notifikasi aktif: alokasi id, replaces_id, dan deadline expire.
 * Modul ini murni logika: tidak ada fd, tidak ada D-Bus, dan waktu selalu
 * dikirim dari luar (now_ms), sehingga mudah dites.
 */
typedef struct Store Store;

/* Dipanggil untuk tiap notifikasi yang expire. Jangan ubah Store dari sini. */
typedef void (*StoreExpireFn)(uint32_t id, void *userdata);

/* default_timeout_ms: dipakai saat client mengirim expire_timeout = -1. */
Store *store_create(int32_t default_timeout_ms);
void   store_destroy(Store *s);

/* Hanya berlaku untuk notifikasi yang ditambahkan sesudahnya. */
void store_set_default_timeout(Store *s, int32_t default_timeout_ms);

/*
 * Mengambil alih kepemilikan n (juga saat gagal) dan menetapkan n->id.
 *  - replaces_id cocok dengan notifikasi aktif: isinya diganti di tempat,
 *    id dan posisinya tetap, deadline dihitung ulang.
 *  - selain itu: notifikasi baru dengan id baru (> 0).
 * Mengembalikan id, atau 0 jika gagal (kehabisan memori).
 */
uint32_t store_add(Store *s, Notification *n, uint64_t now_ms);

/* true jika notifikasi ada dan sudah dihapus. */
bool store_remove(Store *s, uint32_t id);

const Notification *store_get(const Store *s, uint32_t id);
size_t              store_count(const Store *s);

/* Notifikasi ke-index dalam urutan kedatangan (0 = tertua), NULL jika di luar jangkauan. */
const Notification *store_at(const Store *s, size_t index);

/* Deadline terdekat (ms absolut), atau 0 jika tidak ada yang akan expire. */
uint64_t store_next_deadline(const Store *s);

/* Hapus semua yang deadline-nya <= now_ms. Mengembalikan jumlahnya. */
size_t store_expire(Store *s, uint64_t now_ms, StoreExpireFn cb, void *userdata);

#endif
