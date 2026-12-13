#include "core/notification.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "core/markup.h"

static int set_str(char **dst, const char *src)
{
    char *copy = strdup(src ? src : "");
    if (!copy)
        return -ENOMEM;

    free(*dst);
    *dst = copy;
    return 0;
}

Notification *notification_new(void)
{
    Notification *n = calloc(1, sizeof(*n));
    if (!n)
        return NULL;

    n->urgency   = URGENCY_NORMAL;
    n->expire_ms = -1;
    return n;
}

void notification_destroy(Notification *n)
{
    if (!n)
        return;

    free(n->app_name);
    free(n->app_icon);
    free(n->summary);
    free(n->body);
    free(n->body_markup);
    free(n->image_path);
    if (n->image) {
        free(n->image->data);
        free(n->image);
    }

    for (size_t i = 0; i < n->n_actions; i++) {
        free(n->actions[i].key);
        free(n->actions[i].label);
    }
    free(n->actions);
    free(n);
}

int notification_set_text(Notification *n,
                          const char *app_name, const char *app_icon,
                          const char *summary,  const char *body)
{
    int r;

    if ((r = set_str(&n->app_name, app_name)) < 0) return r;
    if ((r = set_str(&n->app_icon, app_icon)) < 0) return r;
    if ((r = set_str(&n->summary,  summary))  < 0) return r;
    if ((r = set_str(&n->body,     body))     < 0) return r;

    char *markup = markup_sanitize(body);
    if (!markup)
        return -ENOMEM;
    free(n->body_markup);
    n->body_markup = markup;
    return 0;
}

int notification_add_action(Notification *n, const char *key, const char *label)
{
    NotifAction *grown = realloc(n->actions, (n->n_actions + 1) * sizeof(*grown));
    if (!grown)
        return -ENOMEM;
    n->actions = grown;

    char *k = strdup(key);
    char *l = strdup(label);
    if (!k || !l) {
        free(k);
        free(l);
        return -ENOMEM;
    }

    n->actions[n->n_actions++] = (NotifAction){ .key = k, .label = l };
    return 0;
}

int notification_set_image(Notification *n, int width, int height, int rowstride,
                           bool has_alpha, int bits_per_sample, int channels,
                           const void *data, size_t len)
{
    if (!data || bits_per_sample != 8)
        return -EINVAL;
    if (channels != (has_alpha ? 4 : 3))
        return -EINVAL;
    if (width < 1 || height < 1 ||
        width > NOTIF_IMAGE_MAX_DIM || height > NOTIF_IMAGE_MAX_DIM)
        return -EINVAL;
    if (rowstride < width * channels)
        return -EINVAL;

    /* Baris terakhir boleh tanpa padding. */
    const size_t needed = (size_t)rowstride * (size_t)(height - 1)
                          + (size_t)width * (size_t)channels;
    if (len < needed || needed > NOTIF_IMAGE_MAX_BYTES)
        return -EINVAL;

    NotifImage *img = calloc(1, sizeof(*img));
    uint8_t *copy = malloc(needed);
    if (!img || !copy) {
        free(img);
        free(copy);
        return -ENOMEM;
    }
    memcpy(copy, data, needed);

    *img = (NotifImage){
        .width = width, .height = height, .rowstride = rowstride,
        .channels = channels, .has_alpha = has_alpha,
        .data = copy, .len = needed,
    };

    if (n->image) {
        free(n->image->data);
        free(n->image);
    }
    n->image = img;
    return 0;
}

int notification_set_image_path(Notification *n, const char *path)
{
    return set_str(&n->image_path, path);
}

const char *urgency_name(Urgency u)
{
    switch (u) {
    case URGENCY_LOW:      return "low";
    case URGENCY_NORMAL:   return "normal";
    case URGENCY_CRITICAL: return "critical";
    }
    return "unknown";
}
