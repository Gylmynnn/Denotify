# protocols/

`wlr-layer-shell-unstable-v1.xml` dibutuhkan oleh `wayland-scanner`.
Dapatkan dengan salah satu cara:

    ./protocols/fetch.sh              # unduh ke folder ini
    # atau pasang paket "wlr-protocols" (meson menemukannya lewat pkg-config)

`xdg-shell.xml` diambil otomatis dari paket `wayland-protocols`.
