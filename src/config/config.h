#ifndef NOTIFD_CONFIG_CONFIG_H
#define NOTIFD_CONFIG_CONFIG_H

#include <stdio.h>

#include "ui/theme.h"

/*
 * Semua pengaturan yang bisa diubah pengguna. Nilai di `theme` dalam satuan
 * "desain" (skala 1); pemanggil menerapkan `scale` lewat theme_scaled().
 */
typedef struct {
    double scale;             /* pengali ukuran seluruh kartu, mis. 1.0 atau 1.75 */
    double default_timeout;   /* detik, untuk notifikasi tanpa timeout dari client; 0 = tidak pernah */
    Theme  theme;
} Config;

void config_defaults(Config *cfg);

/*
 * Mengatur satu nilai berdasarkan path bertitik ("theme.colors.bg", "scale", ...).
 * Daftar key ada di tabel field config.c, dan nama di theme.h/config.example.lua
 * mengikutinya. Mengembalikan 0, atau -EINVAL dengan pesan yang bisa langsung
 * ditampilkan di `err` (key tidak dikenal, tipe salah, di luar rentang).
 */
int config_set_number(Config *cfg, const char *path, double value, char *err, size_t err_size);
int config_set_string(Config *cfg, const char *path, const char *value, char *err, size_t err_size);

/* Menulis seluruh pengaturan efektif sebagai baris `path = nilai`. */
void config_dump(const Config *cfg, FILE *out);

/* $XDG_CONFIG_HOME/notifd/config.lua, atau $HOME/.config/notifd/config.lua. 0 atau -ENOENT. */
int config_default_path(char *out, size_t size);

#endif
