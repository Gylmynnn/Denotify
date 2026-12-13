#ifndef NOTIFD_CONFIG_CONFIG_LUA_H
#define NOTIFD_CONFIG_CONFIG_LUA_H

#include "config/config.h"

/*
 * Menjalankan file Lua `path` (harus `return { ... }`) dan menerapkan isinya ke cfg.
 *
 * Mengembalikan:
 *    0       file terbaca. Key yang bermasalah dilaporkan lewat log_error, dilewati,
 *            dan dihitung di *n_errors; key lainnya tetap diterapkan.
 *   -ENOENT  file tidak ada (cfg tidak diubah).
 *   -EINVAL  file tidak bisa dipakai sama sekali: salah sintaks, error saat dijalankan,
 *            atau tidak mengembalikan tabel (cfg tidak diubah; pesan di log_error).
 */
int config_load_lua(const char *path, Config *cfg, int *n_errors);

#endif
