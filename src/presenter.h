#ifndef NOTIFD_PRESENTER_H
#define NOTIFD_PRESENTER_H

#include <stdbool.h>

#include "backend/wayland.h"
#include "core/store.h"
#include "ui/icon_lookup.h"
#include "ui/text.h"
#include "ui/theme.h"

/*
 * Penghubung Store <-> layar. Ke arah layar: menghitung layout, menyusun
 * tumpukan (terbaru di atas), dan memerintahkan backend. Ke arah sebaliknya:
 * menerjemahkan event pointer mentah (gerak, klik) menjadi maksud pengguna
 * (tutup, picu aksi) lewat hit-test pada Layout yang sama dengan yang digambar.
 * Presenter tidak pernah mengubah Store; yang mengeksekusi maksud adalah pemanggil.
 */
typedef struct Presenter Presenter;

typedef struct {
    /* Pengguna menutup kartu: klik X, klik kanan, atau klik badan tanpa aksi "default". */
    void (*on_dismiss)(uint32_t id, void *userdata);

    /*
     * Pengguna memicu aksi `key`: klik tombol, atau klik badan -> "default".
     * `key` hanya valid selama callback; handler boleh menghapus notifikasinya
     * dan memanggil presenter_sync().
     */
    void (*on_action)(uint32_t id, const char *key, void *userdata);
} PresenterHandlers;

/* Semua pointer harus hidup lebih lama dari Presenter (IconEnv disalin, isinya tidak). */
typedef struct {
    WlBackend      *wl;
    const Store    *store;
    TextEngine     *te;
    const Theme    *theme;
    const IconEnv  *icon_env;
} PresenterDeps;

Presenter *presenter_create(const PresenterDeps *deps, const PresenterHandlers *handlers,
                            void *userdata);
void       presenter_destroy(Presenter *p);

/* Panggil setiap isi Store berubah (tambah, ganti, hapus, expire). Idempoten. */
void presenter_sync(Presenter *p);

/*
 * Panggil setelah Theme atau IconEnv berubah (mis. config dimuat ulang): semua
 * layout dihitung ulang dan ikon dimuat ulang pada ukuran baru.
 */
void presenter_refresh(Presenter *p);

/* Event pointer dari backend; koordinat relatif terhadap kartu `id`. */
void presenter_pointer_motion(Presenter *p, uint32_t id, double x, double y);
void presenter_pointer_leave(Presenter *p, uint32_t id);
void presenter_pointer_button(Presenter *p, uint32_t id, double x, double y,
                              WlButton button, bool pressed);

#endif
