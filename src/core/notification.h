#ifndef NOTIFD_CORE_NOTIFICATION_H
#define NOTIFD_CORE_NOTIFICATION_H

#include <stddef.h>
#include <stdint.h>

/* Nilai hint "urgency" menurut spesifikasi freedesktop. */
typedef enum {
    URGENCY_LOW      = 0,
    URGENCY_NORMAL   = 1,
    URGENCY_CRITICAL = 2,
} Urgency;

/* Satu tombol aksi, mis. key="open", label="Open". */
typedef struct {
    char *key;
    char *label;
} NotifAction;

typedef struct {
    uint32_t id;
    uint32_t replaces_id;   /* 0 = notifikasi baru */

    char *app_name;
    char *app_icon;
    char *summary;
    char *body;

    NotifAction *actions;
    size_t       n_actions;

    Urgency urgency;
    int32_t expire_ms;      /* -1 = default server, 0 = tidak pernah expire */
} Notification;

Notification *notification_new(void);
void          notification_destroy(Notification *n);

/* Mengembalikan 0, atau -errno. String disalin (NULL dianggap ""). */
int notification_set_text(Notification *n,
                          const char *app_name, const char *app_icon,
                          const char *summary,  const char *body);
int notification_add_action(Notification *n, const char *key, const char *label);

const char *urgency_name(Urgency u);

#endif
