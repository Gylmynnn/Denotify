#!/bin/sh
# Mengunduh protokol wlr-layer-shell yang dipakai wayland-scanner.
# (Alternatif: pasang paket "wlr-protocols"; meson akan menemukannya otomatis.)
set -eu
dir="$(dirname "$0")"
curl -fL -o "$dir/wlr-layer-shell-unstable-v1.xml" \
  "https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/raw/master/unstable/wlr-layer-shell-unstable-v1.xml"
echo "ok: $dir/wlr-layer-shell-unstable-v1.xml"
