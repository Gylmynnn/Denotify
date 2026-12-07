#include "dbus/server.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <systemd/sd-bus.h>

#include "util/log.h"

#define BUS_NAME  "org.freedesktop.Notifications"
#define BUS_PATH  "/org/freedesktop/Notifications"
#define BUS_IFACE "org.freedesktop.Notifications"

struct DbusServer {
    sd_bus      *bus;
    sd_bus_slot *slot;
    DbusHandlers handlers;
    void        *userdata;
};

/* ------------------------------------------------------------ parsing */

/* "as": daftar berpasangan key, label, key, label, ... */
static int parse_actions(sd_bus_message *m, Notification *n)
{
    int r = sd_bus_message_enter_container(m, 'a', "s");
    if (r < 0)
        return r;

    for (;;) {
        const char *key = NULL, *label = NULL;

        r = sd_bus_message_read_basic(m, 's', &key);
        if (r < 0)
            return r;
        if (r == 0)
            break;                              /* akhir array */

        r = sd_bus_message_read_basic(m, 's', &label);
        if (r <= 0)
            return r < 0 ? r : -EBADMSG;        /* jumlah elemen ganjil */

        r = notification_add_action(n, key, label);
        if (r < 0)
            return r;
    }

    return sd_bus_message_exit_container(m);
}

/* "a{sv}": untuk sekarang hanya "urgency" yang dibaca, sisanya dilewati. */
static int parse_hints(sd_bus_message *m, Notification *n)
{
    int r = sd_bus_message_enter_container(m, 'a', "{sv}");
    if (r < 0)
        return r;

    while ((r = sd_bus_message_enter_container(m, 'e', "sv")) > 0) {
        const char *key = NULL;

        r = sd_bus_message_read_basic(m, 's', &key);
        if (r < 0)
            return r;

        if (strcmp(key, "urgency") == 0) {
            uint8_t u = URGENCY_NORMAL;

            r = sd_bus_message_read(m, "v", "y", &u);
            if (r < 0)
                return r;
            n->urgency = (u <= URGENCY_CRITICAL) ? (Urgency)u : URGENCY_NORMAL;
        } else {
            r = sd_bus_message_skip(m, "v");
            if (r < 0)
                return r;
        }

        r = sd_bus_message_exit_container(m);
        if (r < 0)
            return r;
    }
    if (r < 0)
        return r;

    return sd_bus_message_exit_container(m);
}

/* ------------------------------------------------------------ methods */

/* Notify(susssasa{sv}i) -> u */
static int method_notify(sd_bus_message *m, void *userdata, sd_bus_error *error)
{
    DbusServer *s = userdata;
    const char *app_name, *app_icon, *summary, *body;
    uint32_t replaces_id;
    int32_t expire_ms;
    int r;

    (void)error;

    Notification *n = notification_new();
    if (!n)
        return -ENOMEM;

    r = sd_bus_message_read(m, "susss",
                            &app_name, &replaces_id, &app_icon, &summary, &body);
    if (r < 0)
        goto fail;

    r = notification_set_text(n, app_name, app_icon, summary, body);
    if (r < 0)
        goto fail;

    if ((r = parse_actions(m, n)) < 0)
        goto fail;
    if ((r = parse_hints(m, n)) < 0)
        goto fail;
    if ((r = sd_bus_message_read(m, "i", &expire_ms)) < 0)
        goto fail;

    n->replaces_id = replaces_id;
    n->expire_ms   = expire_ms;

    uint32_t id = s->handlers.on_notify(n, s->userdata);   /* n bukan milik kita lagi */
    return sd_bus_reply_method_return(m, "u", id);

fail:
    notification_destroy(n);
    return r;   /* errno negatif -> sd-bus mengirim error reply */
}

/* CloseNotification(u) */
static int method_close(sd_bus_message *m, void *userdata, sd_bus_error *error)
{
    DbusServer *s = userdata;
    uint32_t id;
    int r;

    (void)error;

    r = sd_bus_message_read(m, "u", &id);
    if (r < 0)
        return r;

    s->handlers.on_close(id, s->userdata);
    return sd_bus_reply_method_return(m, NULL);
}

/* GetCapabilities() -> as */
static int method_get_capabilities(sd_bus_message *m, void *userdata, sd_bus_error *error)
{
    (void)userdata;
    (void)error;

    /* Tambahkan "icon-static", "body-markup" dst. saat fiturnya sudah ada. */
    return sd_bus_reply_method_return(m, "as", 2, "body", "actions");
}

/* GetServerInformation() -> ssss (name, vendor, version, spec_version) */
static int method_get_server_info(sd_bus_message *m, void *userdata, sd_bus_error *error)
{
    (void)userdata;
    (void)error;

    return sd_bus_reply_method_return(m, "ssss",
                                      "notifd", "local", ENOTIFY_VERSION, "1.2");
}

static const sd_bus_vtable notifications_vtable[] = {
    SD_BUS_VTABLE_START(0),
    SD_BUS_METHOD("Notify", "susssasa{sv}i", "u",
                  method_notify, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("CloseNotification", "u", "",
                  method_close, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetCapabilities", "", "as",
                  method_get_capabilities, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_METHOD("GetServerInformation", "", "ssss",
                  method_get_server_info, SD_BUS_VTABLE_UNPRIVILEGED),
    SD_BUS_SIGNAL("NotificationClosed", "uu", 0),
    SD_BUS_SIGNAL("ActionInvoked", "us", 0),
    SD_BUS_VTABLE_END
};

/* ------------------------------------------------------------ lifecycle */

DbusServer *dbus_server_create(const DbusHandlers *handlers, void *userdata)
{
    DbusServer *s = calloc(1, sizeof(*s));
    if (!s)
        return NULL;

    s->handlers = *handlers;
    s->userdata = userdata;

    int r = sd_bus_open_user(&s->bus);
    if (r < 0) {
        log_error("cannot connect to session bus: %s", strerror(-r));
        goto fail;
    }

    r = sd_bus_add_object_vtable(s->bus, &s->slot, BUS_PATH, BUS_IFACE,
                                 notifications_vtable, s);
    if (r < 0) {
        log_error("cannot register D-Bus object: %s", strerror(-r));
        goto fail;
    }

    r = sd_bus_request_name(s->bus, BUS_NAME, 0);
    if (r < 0) {
        if (r == -EEXIST)
            log_error("%s is already owned by another notification daemon "
                      "(dunst, mako, swaync, ...)", BUS_NAME);
        else
            log_error("cannot acquire %s: %s", BUS_NAME, strerror(-r));
        goto fail;
    }

    return s;

fail:
    dbus_server_destroy(s);
    return NULL;
}

void dbus_server_destroy(DbusServer *s)
{
    if (!s)
        return;

    sd_bus_slot_unref(s->slot);
    if (s->bus) {
        sd_bus_close(s->bus);
        sd_bus_unref(s->bus);
    }
    free(s);
}

/* ------------------------------------------------------------ event loop */

static uint64_t now_usec(void)
{
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

int dbus_server_fd(DbusServer *s)
{
    return sd_bus_get_fd(s->bus);
}

int dbus_server_events(DbusServer *s)
{
    return sd_bus_get_events(s->bus);
}

int dbus_server_timeout_ms(DbusServer *s)
{
    uint64_t at;

    if (sd_bus_get_timeout(s->bus, &at) < 0 || at == UINT64_MAX)
        return -1;

    uint64_t now = now_usec();
    if (at <= now)
        return 0;

    return (int)((at - now + 999) / 1000);
}

int dbus_server_process(DbusServer *s)
{
    int r;

    do {
        r = sd_bus_process(s->bus, NULL);
    } while (r > 0);

    return r;   /* 0 = idle, <0 = error */
}

/* ------------------------------------------------------------ signals */

int dbus_server_emit_closed(DbusServer *s, uint32_t id, CloseReason reason)
{
    return sd_bus_emit_signal(s->bus, BUS_PATH, BUS_IFACE, "NotificationClosed",
                              "uu", id, (uint32_t)reason);
}
