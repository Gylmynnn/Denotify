#!/bin/sh
# Install denotify: build the binary, copy it into a bin directory,
# then copy the config into ~/.config/denotify.
#
# Examples:
#   ./install.sh                     # ~/.local/bin + ~/.config/denotify
#   ./install.sh --prefix /usr/local # /usr/local/bin + ~/.config/denotify
#   ./install.sh --no-build          # reuse the existing build output
set -eu

prog="$(basename "$0")"
src_dir="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"

config_home="${XDG_CONFIG_HOME:-${HOME:?HOME is not set}/.config}"
bindir="${XDG_BIN_HOME:-${HOME}/.local/bin}"
config_dir="$config_home/denotify"
build_dir="$src_dir/build"
force_config=0
do_build=1
do_uninstall=0

die() {
    printf '%s: %s\n' "$prog" "$*" >&2
    exit 1
}

usage() {
    cat <<EOF
usage: $prog [options]

Install denotify (binary + config).

  -p, --prefix DIR      install the binary in DIR/bin (default: ~/.local)
  -b, --bindir DIR      binary destination directory (default: ~/.local/bin)
  -c, --config-dir DIR  config destination directory (default: ~/.config/denotify)
  -B, --build-dir DIR   meson build directory (default: ./build)
      --no-build        skip the build step and use the existing binary
  -f, --force           overwrite an existing config
      --uninstall       remove the installed binary (config is kept)
  -h, --help            show this help

The XDG_CONFIG_HOME and XDG_BIN_HOME environment variables are honored.
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
    -p|--prefix)
        [ $# -ge 2 ] || die "$1 requires an argument"
        bindir="$2/bin"
        shift 2
        ;;
    -b|--bindir)
        [ $# -ge 2 ] || die "$1 requires an argument"
        bindir="$2"
        shift 2
        ;;
    -c|--config-dir)
        [ $# -ge 2 ] || die "$1 requires an argument"
        config_dir="$2"
        shift 2
        ;;
    -B|--build-dir)
        [ $# -ge 2 ] || die "$1 requires an argument"
        build_dir="$2"
        shift 2
        ;;
    --no-build)  do_build=0; shift ;;
    -f|--force)  force_config=1; shift ;;
    --uninstall) do_uninstall=1; shift ;;
    -h|--help)   usage; exit 0 ;;
    *)           usage >&2; die "unknown option: $1" ;;
    esac
done

if [ "$do_uninstall" -eq 1 ]; then
    rm -f "$bindir/denotify"
    printf 'removed  %s\n' "$bindir/denotify"
    if [ -d "$config_dir" ]; then
        printf 'config kept at %s\n' "$config_dir"
    fi
    exit 0
fi

# ---------------------------------------------------------------- build
if [ "$do_build" -eq 1 ]; then
    command -v meson >/dev/null 2>&1 || die "meson not found; please install it first"
    command -v ninja >/dev/null 2>&1 || die "ninja not found; please install it first"

    if [ -f "$build_dir/build.ninja" ]; then
        meson setup --reconfigure "$build_dir" "$src_dir"
    else
        meson setup "$build_dir" "$src_dir" --buildtype=release
    fi
    ninja -C "$build_dir" denotify
fi

binary="$build_dir/denotify"
[ -x "$binary" ] || die "binary not found at $binary (run without --no-build?)"

# ---------------------------------------------------------------- binary
mkdir -p "$bindir"
install -m 0755 "$binary" "$bindir/denotify"
printf 'binary   %s\n' "$bindir/denotify"

# ---------------------------------------------------------------- config
install_config() {
    src="$1"
    dst="$2"
    if [ -e "$dst" ] && [ "$force_config" -eq 0 ]; then
        printf 'skipped  %s (already exists; use --force to overwrite)\n' "$dst"
        return 0
    fi
    mkdir -p "$(dirname "$dst")"
    install -m 0644 "$src" "$dst"
    printf 'config   %s\n' "$dst"
}

install_config "$src_dir/config/config.lua"       "$config_dir/config.lua"
install_config "$src_dir/config/types/config.lua" "$config_dir/types/config.lua"

# ---------------------------------------------------------------- check
"$bindir/denotify" --check-config

case ":$PATH:" in
*":$bindir:"*) ;;
*)
    printf '\nnote: %s is not in PATH. Add this line to your shell rc:\n' "$bindir"
    printf '  export PATH="%s:$PATH"\n' "$bindir"
    ;;
esac
