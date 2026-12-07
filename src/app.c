#include "app.h"

#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <unistd.h>

#include "core/notification.h"
#include "dbus/server.h"
#include "util/log.h"

struct App {
    DbusServer *dbus;
    int         signal_fd;   /* SIGINT/SIGTERM sebagai fd, tanpa variabel global */
    uint32_t    next_id;     /* sementara; diganti Store di milestone 2 */
};

/* ------------------------------------------------------------ handlers */

static uint32_t on_notify(Notification *n, void *userdata)
{
    App *app = userdata;

    n->id = n->replaces_id ? n->replaces_id : app->next_id++;

    log_info("notify #%u app=\"%s\" summary=\"%s\" body=\"%s\" urgency=%s timeout=%d",
             n->id, n->app_name, n->summary, n->body,
             urgency_name(n->urgency), n->expire_ms);
    for (size_t i = 0; i < n->n_actions; i++)
        log_info("  action %s -> \"%s\"", n->actions[i].key, n->actions[i].label);

    uint32_t id = n->id;
    notification_destroy(n);   /* milestone 2: diserahkan ke Store */
    return id;
}

static void on_close(uint32_t id, void *userdata)
{
    App *app = userdata;

    log_info("close requested #%u", id);
    dbus_server_emit_closed(app->dbus, id, CLOSE_REASON_REQUESTED);
}

static const DbusHandlers dbus_handlers = {
    .on_notify = on_notify,
    .on_close  = on_close,
};

/* ------------------------------------------------------------ lifecycle */

App *app_create(void)
{
    App *app = calloc(1, sizeof(*app));
    if (!app)
        return NULL;

    app->next_id   = 1;
    app->signal_fd = -1;

    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    sigprocmask(SIG_BLOCK, &mask, NULL);

    app->signal_fd = signalfd(-1, &mask, SFD_CLOEXEC);
    if (app->signal_fd < 0) {
        log_error("signalfd: %s", strerror(errno));
        goto fail;
    }

    app->dbus = dbus_server_create(&dbus_handlers, app);
    if (!app->dbus)
        goto fail;

    return app;

fail:
    app_destroy(app);
    return NULL;
}

void app_destroy(App *app)
{
    if (!app)
        return;

    dbus_server_destroy(app->dbus);
    if (app->signal_fd >= 0)
        close(app->signal_fd);
    free(app);
}

/* ------------------------------------------------------------ event loop */

int app_run(App *app)
{
    log_info("ready, waiting for notifications");

    for (;;) {
        struct pollfd fds[2] = {
            { .fd = dbus_server_fd(app->dbus),
              .events = (short)dbus_server_events(app->dbus) },
            { .fd = app->signal_fd, .events = POLLIN },
        };

        int r = poll(fds, 2, dbus_server_timeout_ms(app->dbus));
        if (r < 0) {
            int err = errno;
            if (err == EINTR)
                continue;
            log_error("poll: %s", strerror(err));
            return -err;
        }

        if (fds[1].revents & POLLIN) {
            log_info("shutting down");
            return 0;
        }

        r = dbus_server_process(app->dbus);
        if (r < 0) {
            log_error("dbus: %s", strerror(-r));
            return r;
        }
    }
}
