#include "core/notification.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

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
    return set_str(&n->body, body);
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

const char *urgency_name(Urgency u)
{
    switch (u) {
    case URGENCY_LOW:      return "low";
    case URGENCY_NORMAL:   return "normal";
    case URGENCY_CRITICAL: return "critical";
    }
    return "unknown";
}
