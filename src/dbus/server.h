#ifndef NOTIFD_DBUS_SERVER_H
#define NOTIFD_DBUS_SERVER_H

#include <stdint.h>

#include "core/notification.h"

/*
 * Lapisan D-Bus. Modul ini hanya menerjemahkan antara pesan D-Bus dan
 * struct Notification; ia tidak tahu apa pun soal UI atau penyimpanan.
 */
typedef struct DbusServer DbusServer;

/* Alasan penutupan, sesuai nilai di spesifikasi (sinyal NotificationClosed). */
typedef enum {
    CLOSE_REASON_EXPIRED   = 1,
    CLOSE_REASON_DISMISSED = 2,
    CLOSE_REASON_REQUESTED = 3,   /* lewat CloseNotification */
    CLOSE_REASON_UNDEFINED = 4,
} CloseReason;

typedef struct {
    /* Dipanggil untuk Notify(). Mengambil alih kepemilikan n, dan
     * mengembalikan id (> 0) yang dikirim balik ke client, atau 0 jika gagal. */
    uint32_t (*on_notify)(Notification *n, void *userdata);

    /* Dipanggil untuk CloseNotification(). */
    void (*on_close)(uint32_t id, void *userdata);
} DbusHandlers;

DbusServer *dbus_server_create(const DbusHandlers *handlers, void *userdata);
void        dbus_server_destroy(DbusServer *s);

/* Integrasi event loop: masukkan ke poll() bersama fd lain. */
int dbus_server_fd(DbusServer *s);
int dbus_server_events(DbusServer *s);       /* mask untuk pollfd.events */
int dbus_server_timeout_ms(DbusServer *s);   /* -1 = tanpa timeout */

/* Proses semua pesan yang tertunda. 0 = ok, <0 = -errno. */
int dbus_server_process(DbusServer *s);

/* Sinyal keluar. */
int dbus_server_emit_closed(DbusServer *s, uint32_t id, CloseReason reason);
int dbus_server_emit_action(DbusServer *s, uint32_t id, const char *key);

#endif
