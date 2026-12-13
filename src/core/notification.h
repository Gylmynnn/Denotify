#ifndef NOTIFD_CORE_NOTIFICATION_H
#define NOTIFD_CORE_NOTIFICATION_H

#include <stdbool.h>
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

/* Piksel mentah dari hint image-data: 8 bit per kanal, RGB atau RGBA. */
typedef struct {
    int      width, height;
    int      rowstride;   /* byte per baris, termasuk padding */
    int      channels;    /* 3 atau 4 */
    bool     has_alpha;
    uint8_t *data;        /* milik struct ini, kecuali dibuat sementara oleh pemanggil */
    size_t   len;
} NotifImage;

#define NOTIF_IMAGE_MAX_DIM   4096
#define NOTIF_IMAGE_MAX_BYTES (64u << 20)

typedef struct {
    uint32_t id;
    uint32_t replaces_id;   /* 0 = notifikasi baru */
    uint32_t revision;      /* naik tiap Store menambah/mengganti; untuk cache tampilan */

    char *app_name;
    char *app_icon;         /* nama ikon, path, atau URI file:// */
    char *summary;
    char *body;             /* teks apa adanya dari client */
    char *body_markup;      /* body versi markup Pango yang aman (lihat core/markup.h) */

    NotifImage *image;      /* hint image-data, NULL bila tidak ada */
    char       *image_path; /* hint image-path, NULL bila tidak ada */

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

/*
 * Menyalin piksel image-data setelah memvalidasi (8 bit, 3/4 kanal sesuai
 * has_alpha, ukuran 1..NOTIF_IMAGE_MAX_DIM, rowstride dan panjang data cukup).
 * -EINVAL bila tidak valid (data client yang rusak: abaikan saja), -ENOMEM bila gagal alokasi.
 */
int notification_set_image(Notification *n, int width, int height, int rowstride,
                           bool has_alpha, int bits_per_sample, int channels,
                           const void *data, size_t len);
int notification_set_image_path(Notification *n, const char *path);

const char *urgency_name(Urgency u);

#endif
