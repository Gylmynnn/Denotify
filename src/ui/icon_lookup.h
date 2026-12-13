#ifndef NOTIFD_UI_ICON_LOOKUP_H
#define NOTIFD_UI_ICON_LOOKUP_H

/*
 * Mengubah nama ikon / path / URI file:// menjadi path file gambar.
 * Pencarian tema disederhanakan: tidak mem-parsing index.theme, cukup memindai
 * folder ukuran (48x48, scalable, ...) dan konteks (apps, actions, ...).
 */
typedef struct {
    const char *home;        /* $HOME */
    const char *data_home;   /* $XDG_DATA_HOME, default $HOME/.local/share */
    const char *data_dirs;   /* $XDG_DATA_DIRS, default /usr/local/share:/usr/share */
    const char *theme;       /* tema pilihan; NULL/"" = tanpa preferensi */
} IconEnv;

/* Mengisi dari environment proses; string menunjuk ke environ (hidup selama proses). */
void icon_env_from_environ(IconEnv *env);

/*
 * Mengembalikan path file ikon (free()), atau NULL jika tidak ketemu.
 * size_px = ukuran piksel yang diinginkan, untuk memilih folder ukuran terdekat
 * (SVG di "scalable" dianggap hampir sempurna).
 * Urutan tema: env->theme, "hicolor", lalu semua tema lain yang ada.
 */
char *icon_lookup_path(const IconEnv *env, const char *name, int size_px);

#endif
