#define _GNU_SOURCE   /* memfd_create */

#include "backend/shm.h"

#include <cairo.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <unistd.h>

#include "util/macros.h"

static void buffer_release(void *data, struct wl_buffer *buffer UNUSED)
{
    ShmBuffer *b = data;

    b->busy = false;
    if (b->on_release)
        b->on_release(b->release_userdata);
}

static const struct wl_buffer_listener buffer_listener = {
    .release = buffer_release,
};

ShmBuffer *shm_buffer_create(struct wl_shm *shm, int width, int height)
{
    ShmBuffer *b = calloc(1, sizeof(*b));
    if (!b)
        return NULL;

    b->width  = width;
    b->height = height;
    b->stride = cairo_format_stride_for_width(CAIRO_FORMAT_ARGB32, width);
    b->size   = (size_t)b->stride * (size_t)height;

    int fd = memfd_create("notifd-shm", MFD_CLOEXEC);
    if (fd < 0)
        goto fail;
    if (ftruncate(fd, (off_t)b->size) < 0) {
        close(fd);
        goto fail;
    }

    b->data = mmap(NULL, b->size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (b->data == MAP_FAILED) {
        b->data = NULL;
        close(fd);
        goto fail;
    }

    struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, (int32_t)b->size);
    close(fd);   /* compositor sudah menerima salinannya */
    if (!pool)
        goto fail;

    b->buffer = wl_shm_pool_create_buffer(pool, 0, width, height, b->stride,
                                          WL_SHM_FORMAT_ARGB8888);
    wl_shm_pool_destroy(pool);   /* buffer tetap valid setelah pool dibuang */
    if (!b->buffer)
        goto fail;

    wl_buffer_add_listener(b->buffer, &buffer_listener, b);
    return b;

fail:
    shm_buffer_destroy(b);
    return NULL;
}

void shm_buffer_destroy(ShmBuffer *b)
{
    if (!b)
        return;

    if (b->buffer)
        wl_buffer_destroy(b->buffer);
    if (b->data)
        munmap(b->data, b->size);
    free(b);
}

void shm_buffer_on_release(ShmBuffer *b, void (*cb)(void *), void *userdata)
{
    b->on_release       = cb;
    b->release_userdata = userdata;
}
