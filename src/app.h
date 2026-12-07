#ifndef NOTIFD_APP_H
#define NOTIFD_APP_H

/* Konteks aplikasi: memiliki semua modul dan menjalankan event loop. */
typedef struct App App;

App *app_create(void);
int  app_run(App *app);          /* 0 = keluar normal, <0 = -errno */
void app_destroy(App *app);

#endif
