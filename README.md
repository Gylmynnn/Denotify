# Denotify

<img width="505" height="171" alt="image" src="https://github.com/user-attachments/assets/2429a5b0-97ce-435d-baaf-5ee9df2fc3e9" />

A lightweight notification daemon for Wayland, written in C. It implements the
`org.freedesktop.Notifications` D-Bus interface and draws notifications with
cairo/Pango on a `wlr-layer-shell` surface, so it works on compositors such as
Hyprland, Sway, and River.

## Features

- Standard freedesktop notification daemon over D-Bus
- Layer-shell overlay with configurable margins, width, colors, fonts, and icons
- Lua configuration with live reload (`SIGUSR1`)
- FIFO queue with a configurable number of visible notifications
- Action buttons, body markup, icons from the icon theme, and timeouts
- `render_png` helper to preview a notification without a compositor

## Dependencies

Build tools:

- meson, ninja, a C compiler, python3, wayland-scanner

Libraries (via pkg-config):

- libsystemd or libelogind
- cairo, pangocairo, gdk-pixbuf-2.0
- wayland-client, wayland-cursor, wayland-protocols
- Lua 5.1–5.4 or LuaJIT

`wlr-layer-shell-unstable-v1.xml` is needed by `wayland-scanner`. Either keep a
copy in `protocols/` (run `./protocols/fetch.sh`) or install the `wlr-protocols`
package; meson finds it automatically.

## Build

```sh
meson setup build
ninja -C build
```

## Install

```sh
./install.sh
```

The script builds the daemon, installs the binary to `~/.local/bin`, and copies
the example config to `~/.config/denotify`. See `./install.sh --help` for custom
prefixes, `--no-build`, `--force`, and `--uninstall`.

To install with meson instead:

```sh
meson setup build --prefix=/usr/local
ninja -C build install
```

## Usage

```sh
denotify                 # run the daemon (takes over the notification bus name)
denotify --check-config  # validate the config and exit
denotify --print-config  # print the effective settings and exit
denotify -c FILE         # use a specific config file
denotify -V              # print the version
```

Make sure no other notification daemon is running, since only one process can
own `org.freedesktop.Notifications`.

## Configuration

Config lives at `$XDG_CONFIG_HOME/denotify/config.lua`, or
`~/.config/denotify/config.lua` when `XDG_CONFIG_HOME` is unset. The example in
[`config/config.lua`](config/config.lua) documents the available keys:

- `scale`, `default_timeout`
- `layout.margin_top`, `margin_right`, `gap`, `max_visible`
- `theme.width`, `radius`, `border_width`, `icon_size`, colors, and font sizes

Reload the config without restarting:

```sh
pkill -USR1 denotify
```

If the new config is invalid, the daemon keeps the settings that are already
running.

## Tests

```sh
meson test -C build
```

## Preview

```sh
./build/render_png preview.png
```

## License

MIT
