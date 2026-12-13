#ifndef NOTIFD_APP_H
#define NOTIFD_APP_H

#include <stdbool.h>

/* Konteks aplikasi: memiliki semua modul dan menjalankan event loop. */
typedef struct App App;

typedef struct {
    const char *config_path;      /* NULL = $XDG_CONFIG_HOME/notifd/config.lua */
    bool        config_required;  /* true: gagal start bila file config tidak ada */
} AppOptions;

App *app_create(const AppOptions *opts);
int  app_run(App *app);          /* 0 = keluar normal, <0 = -errno */
void app_destroy(App *app);

#endif
