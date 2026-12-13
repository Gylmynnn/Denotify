#ifndef NOTIFD_BACKEND_SHM_H
#define NOTIFD_BACKEND_SHM_H

#include <stdbool.h>
#include <stddef.h>

#include <wayland-client.h>

/* Satu wl_buffer ARGB8888 di atas memori bersama (memfd), siap dibungkus cairo. */
typedef struct ShmBuffer {
    struct wl_buffer *buffer;
    void   *data;
    size_t  size;
    int     width, height, stride;   /* piksel perangkat */
    bool    busy;                    /* sejak di-commit sampai compositor melepasnya */

    void  (*on_release)(void *userdata);
    void   *release_userdata;
} ShmBuffer;

ShmBuffer *shm_buffer_create(struct wl_shm *shm, int width, int height);
void       shm_buffer_destroy(ShmBuffer *b);   /* NULL aman */
void       shm_buffer_on_release(ShmBuffer *b, void (*cb)(void *), void *userdata);

#endif
