#include "app.h"

#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <unistd.h>

#include "backend/wayland.h"
#include "config/config.h"
#include "config/config_lua.h"
#include "core/notification.h"
#include "core/store.h"
#include "dbus/server.h"
#include "presenter.h"
#include "ui/icon_lookup.h"
#include "ui/text.h"
#include "ui/theme.h"
#include "util/clock.h"
#include "util/deadline_timer.h"
#include "util/log.h"

struct App {
    DbusServer    *dbus;
    Store         *store;
    DeadlineTimer *timer;
    TextEngine    *text;
    Config         config;      /* hasil membaca file, satuan desain */
    Theme          theme;       /* config.theme setelah diskalakan; dipakai presenter */
    IconEnv        icon_env;
    char           config_path[512];
    WlBackend     *wl;
    Presenter     *presenter;
    int            signal_fd;   /* SIGINT/SIGTERM sebagai fd, tanpa variabel global */
};

static int32_t default_timeout_ms(const Config *cfg)
{
    return (int32_t)lround(cfg->default_timeout * 1000.0);
}

/* Turunkan Theme yang dipakai dari config, dan arahkan IconEnv ke nama tema ikonnya. */
static void apply_config(App *app)
{
    theme_scaled(&app->theme, &app->config.theme, app->config.scale);
    app->icon_env.theme = app->theme.icon_theme;   /* "" = tanpa preferensi */
}

/* Membaca config saat start. Mengembalikan 0, atau -ENOENT bila file wajib tapi tidak ada. */
static int load_config(App *app, const AppOptions *opts)
{
    int n_errors = 0;

    config_defaults(&app->config);

    if (opts && opts->config_path)
        snprintf(app->config_path, sizeof(app->config_path), "%s", opts->config_path);
    else if (config_default_path(app->config_path, sizeof(app->config_path)) < 0) {
        log_info("HOME is not set; using default settings");
        app->config_path[0] = '\0';
        return 0;
    }

    const int r = config_load_lua(app->config_path, &app->config, &n_errors);

    if (r == -ENOENT) {
        if (opts && opts->config_required) {
            log_error("config file %s not found", app->config_path);
            return -ENOENT;
        }
        log_info("no config file at %s; using default settings", app->config_path);
    } else if (r < 0) {
        log_error("cannot use %s; using default settings", app->config_path);
        config_defaults(&app->config);
    } else if (n_errors > 0) {
        log_warn("%d problem(s) in %s; those keys were ignored", n_errors, app->config_path);
    } else {
        log_info("loaded %s", app->config_path);
    }
    return 0;
}

/* SIGUSR1: muat ulang. Bila file tidak bisa dipakai, pengaturan yang berjalan dipertahankan. */
static void reload_config(App *app)
{
    Config next;
    int n_errors = 0;

    if (!app->config_path[0])
        return;

    config_defaults(&next);
    const int r = config_load_lua(app->config_path, &next, &n_errors);
    if (r < 0) {
        log_error("reload failed (%s); keeping the current settings",
                  r == -ENOENT ? "file not found" : "see the errors above");
        return;
    }

    app->config = next;
    apply_config(app);
    store_set_default_timeout(app->store, default_timeout_ms(&app->config));
    presenter_refresh(app->presenter);
    log_info("config reloaded%s", n_errors ? " (with problems, see above)" : "");
}

/* Sinkronkan timer dengan deadline terdekat. */
static void rearm_timer(App *app)
{
    int r = deadline_timer_arm(app->timer, store_next_deadline(app->store));

    if (r < 0)
        log_error("cannot arm timer: %s", strerror(-r));
}

/* Panggil setiap isi Store berubah. */
static void store_changed(App *app)
{
    presenter_sync(app->presenter);
    rearm_timer(app);
}

/* ------------------------------------------------------------ handlers D-Bus */

static uint32_t on_notify(Notification *n, void *userdata)
{
    App *app = userdata;
    uint32_t replaces = n->replaces_id;

    uint32_t id = store_add(app->store, n, clock_now_ms());   /* n milik Store sekarang */
    if (id == 0) {
        log_error("out of memory while storing notification");
        return 0;
    }

    const Notification *stored = store_get(app->store, id);
    log_info("notify #%u app=\"%s\" summary=\"%s\" body=\"%s\" urgency=%s "
             "timeout=%d replaces=%u (active: %zu)",
             id, stored->app_name, stored->summary, stored->body,
             urgency_name(stored->urgency), stored->expire_ms,
             replaces, store_count(app->store));
    for (size_t i = 0; i < stored->n_actions; i++)
        log_info("  action %s -> \"%s\"", stored->actions[i].key, stored->actions[i].label);

    store_changed(app);
    return id;
}

static void on_close(uint32_t id, void *userdata)
{
    App *app = userdata;

    if (!store_remove(app->store, id)) {
        log_debug("close requested for unknown #%u", id);
        return;
    }

    log_info("closed #%u (requested)", id);
    dbus_server_emit_closed(app->dbus, id, CLOSE_REASON_REQUESTED);
    store_changed(app);
}

/* Penutupan oleh pengguna: kirim NotificationClosed(reason 2) lalu segarkan layar. */
static void close_by_user(App *app, uint32_t id)
{
    if (!store_remove(app->store, id))
        return;

    log_info("closed #%u (dismissed)", id);
    dbus_server_emit_closed(app->dbus, id, CLOSE_REASON_DISMISSED);
    store_changed(app);
}

static const DbusHandlers dbus_handlers = {
    .on_notify = on_notify,
    .on_close  = on_close,
};

/* ------------------------------------------------------------ handler Wayland */

static void on_surface_closed(uint32_t id, void *userdata)
{
    App *app = userdata;

    if (!store_remove(app->store, id))
        return;

    log_info("closed #%u (surface closed by compositor)", id);
    dbus_server_emit_closed(app->dbus, id, CLOSE_REASON_UNDEFINED);
    store_changed(app);
}

/* Event pointer hanya diteruskan ke Presenter, yang menerjemahkannya menjadi maksud. */
static void on_pointer_motion(uint32_t id, double x, double y, void *userdata)
{
    App *app = userdata;

    if (app->presenter)
        presenter_pointer_motion(app->presenter, id, x, y);
}

static void on_pointer_leave(uint32_t id, void *userdata)
{
    App *app = userdata;

    if (app->presenter)
        presenter_pointer_leave(app->presenter, id);
}

static void on_pointer_button(uint32_t id, double x, double y, WlButton button,
                              bool pressed, void *userdata)
{
    App *app = userdata;

    if (app->presenter)
        presenter_pointer_button(app->presenter, id, x, y, button, pressed);
}

static const WlHandlers wl_handlers = {
    .on_surface_closed = on_surface_closed,
    .on_pointer_motion = on_pointer_motion,
    .on_pointer_leave  = on_pointer_leave,
    .on_pointer_button = on_pointer_button,
};

/* ------------------------------------------------------------ handler Presenter */

static void on_dismiss(uint32_t id, void *userdata)
{
    close_by_user(userdata, id);
}

/* Urutan sesuai spesifikasi: ActionInvoked dulu, lalu NotificationClosed. */
static void on_action(uint32_t id, const char *key, void *userdata)
{
    App *app = userdata;

    log_info("action \"%s\" invoked on #%u", key, id);
    dbus_server_emit_action(app->dbus, id, key);
    close_by_user(app, id);
}

static const PresenterHandlers presenter_handlers = {
    .on_dismiss = on_dismiss,
    .on_action  = on_action,
};

/* ------------------------------------------------------------ timer */

static void on_expired(uint32_t id, void *userdata)
{
    App *app = userdata;

    log_info("closed #%u (expired)", id);
    dbus_server_emit_closed(app->dbus, id, CLOSE_REASON_EXPIRED);
}

static void handle_timer(App *app)
{
    int r = deadline_timer_ack(app->timer);

    if (r < 0)
        log_error("timer: %s", strerror(-r));

    store_expire(app->store, clock_now_ms(), on_expired, app);
    store_changed(app);
}

/* ------------------------------------------------------------ lifecycle */

App *app_create(const AppOptions *opts)
{
    App *app = calloc(1, sizeof(*app));
    if (!app)
        return NULL;

    app->signal_fd = -1;
    icon_env_from_environ(&app->icon_env);
    if (load_config(app, opts) < 0)
        goto fail;
    apply_config(app);

    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGUSR1);
    sigprocmask(SIG_BLOCK, &mask, NULL);

    app->signal_fd = signalfd(-1, &mask, SFD_CLOEXEC);
    if (app->signal_fd < 0) {
        log_error("signalfd: %s", strerror(errno));
        goto fail;
    }

    app->store = store_create(default_timeout_ms(&app->config));
    if (!app->store) {
        log_error("cannot create store");
        goto fail;
    }

    app->timer = deadline_timer_create();
    if (!app->timer) {
        log_error("cannot create timer: %s", strerror(errno));
        goto fail;
    }

    app->text = text_engine_create();
    if (!app->text) {
        log_error("cannot create text engine");
        goto fail;
    }

    app->wl = wl_backend_create(&wl_handlers, app);
    if (!app->wl)
        goto fail;

    const PresenterDeps deps = {
        .wl = app->wl, .store = app->store, .te = app->text,
        .theme = &app->theme, .icon_env = &app->icon_env,
    };
    app->presenter = presenter_create(&deps, &presenter_handlers, app);
    if (!app->presenter) {
        log_error("cannot create presenter");
        goto fail;
    }

    /* Terakhir: dari sini D-Bus sudah bisa memanggil handler yang memakai semua di atas. */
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

    /* Kebalikan urutan pembuatan. */
    dbus_server_destroy(app->dbus);
    presenter_destroy(app->presenter);
    wl_backend_destroy(app->wl);
    text_engine_destroy(app->text);
    deadline_timer_destroy(app->timer);
    store_destroy(app->store);
    if (app->signal_fd >= 0)
        close(app->signal_fd);
    free(app);
}

/* ------------------------------------------------------------ event loop */

int app_run(App *app)
{
    enum { FD_DBUS, FD_TIMER, FD_SIGNAL, FD_WAYLAND, FD_COUNT };

    log_info("ready, waiting for notifications");

    for (;;) {
        int r = wl_backend_prepare_poll(app->wl);
        if (r < 0) {
            log_error("wayland: %s", strerror(-r));
            return r;
        }

        struct pollfd fds[FD_COUNT] = {
            [FD_DBUS]    = { .fd = dbus_server_fd(app->dbus),
                             .events = (short)dbus_server_events(app->dbus) },
            [FD_TIMER]   = { .fd = deadline_timer_fd(app->timer), .events = POLLIN },
            [FD_SIGNAL]  = { .fd = app->signal_fd, .events = POLLIN },
            [FD_WAYLAND] = { .fd = wl_backend_fd(app->wl),
                             .events = (short)wl_backend_events(app->wl) },
        };

        r = poll(fds, FD_COUNT, dbus_server_timeout_ms(app->dbus));
        const int poll_errno = (r < 0) ? errno : 0;

        /* Menyeimbangkan prepare_poll(), apa pun hasil poll(). */
        const int wl_r = wl_backend_dispatch(app->wl,
                                             poll_errno ? 0 : fds[FD_WAYLAND].revents);
        if (poll_errno) {
            if (poll_errno == EINTR)
                continue;
            log_error("poll: %s", strerror(poll_errno));
            return -poll_errno;
        }
        if (wl_r < 0) {
            log_error("wayland: %s", strerror(-wl_r));
            return wl_r;
        }

        if (fds[FD_SIGNAL].revents & POLLIN) {
            struct signalfd_siginfo si;

            if (read(app->signal_fd, &si, sizeof(si)) == (ssize_t)sizeof(si) &&
                si.ssi_signo == SIGUSR1) {
                reload_config(app);
            } else {
                log_info("shutting down");
                return 0;
            }
        }

        if (fds[FD_TIMER].revents & POLLIN)
            handle_timer(app);

        r = dbus_server_process(app->dbus);
        if (r < 0) {
            log_error("dbus: %s", strerror(-r));
            return r;
        }
    }
}
