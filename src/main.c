#include <errno.h>
#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "config/config.h"
#include "config/config_lua.h"

#ifndef NOTIFD_VERSION
#define NOTIFD_VERSION "dev"
#endif

static void usage(FILE *out, const char *argv0)
{
    fprintf(out,
            "usage: %s [options]\n"
            "\n"
            "  -c, --config FILE   pakai FILE, bukan ~/.config/notifd/config.lua\n"
            "      --check-config  periksa config lalu keluar (0 = tanpa masalah)\n"
            "      --print-config  tampilkan pengaturan yang berlaku lalu keluar\n"
            "  -V, --version\n"
            "  -h, --help\n"
            "\n"
            "Saat berjalan, SIGUSR1 memuat ulang config.\n",
            argv0);
}

/* --check-config / --print-config: tanpa Wayland, tanpa D-Bus. */
static int config_command(const AppOptions *opts, bool print)
{
    char path[512];
    Config cfg;
    int n_errors = 0;

    if (opts->config_path) {
        snprintf(path, sizeof(path), "%s", opts->config_path);
    } else if (config_default_path(path, sizeof(path)) < 0) {
        fprintf(stderr, "cannot locate the config file: HOME is not set\n");
        return 1;
    }

    config_defaults(&cfg);
    const int r = config_load_lua(path, &cfg, &n_errors);

    if (r == -ENOENT) {
        if (opts->config_required) {
            fprintf(stderr, "%s: file not found\n", path);
            return 1;
        }
        fprintf(stderr, "no config file at %s (defaults apply)\n", path);
    } else if (r < 0) {
        return 1;
    }

    if (print)
        config_dump(&cfg, stdout);
    else if (n_errors == 0)
        printf("%s: ok\n", path);

    return n_errors > 0 ? 1 : 0;
}

int main(int argc, char **argv)
{
    static const struct option longopts[] = {
        { "config",       required_argument, NULL, 'c' },
        { "check-config", no_argument,       NULL, 'k' },
        { "print-config", no_argument,       NULL, 'p' },
        { "version",      no_argument,       NULL, 'V' },
        { "help",         no_argument,       NULL, 'h' },
        { NULL, 0, NULL, 0 },
    };

    AppOptions opts = { 0 };
    bool check = false, print = false;
    int c;

    while ((c = getopt_long(argc, argv, "c:Vh", longopts, NULL)) != -1) {
        switch (c) {
        case 'c': opts.config_path = optarg; opts.config_required = true; break;
        case 'k': check = true; break;
        case 'p': print = true; break;
        case 'V': printf("notifd %s\n", NOTIFD_VERSION); return EXIT_SUCCESS;
        case 'h': usage(stdout, argv[0]); return EXIT_SUCCESS;
        default:  usage(stderr, argv[0]); return 2;
        }
    }
    if (optind < argc) {
        usage(stderr, argv[0]);
        return 2;
    }

    if (check || print)
        return config_command(&opts, print);

    App *app = app_create(&opts);
    if (!app)
        return EXIT_FAILURE;

    int r = app_run(app);
    app_destroy(app);

    return r < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}
