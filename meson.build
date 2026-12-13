project('denotify', 'c',
  version: '0.3.0',
  license: 'MIT',
  default_options: [
    'c_std=gnu11',
    'warning_level=2',
    'werror=true',
  ],
)

fs = import('fs')

add_project_arguments('-DENOTIFY_VERSION="@0@"'.format(meson.project_version()),
                      language: 'c')

inc = include_directories('src')

cc         = meson.get_compiler('c')
m_dep      = cc.find_library('m', required: false)
sdbus      = dependency(['libsystemd', 'libelogind'])
cairo      = dependency('cairo')
pangocairo = dependency('pangocairo')
gdk_pixbuf = dependency('gdk-pixbuf-2.0')
lua_dep    = dependency(['lua5.4', 'lua-5.4', 'lua5.3', 'lua-5.3', 'luajit', 'lua5.1', 'lua'])
python     = find_program('python3')

# ---------------------------------------------------------------- protokol Wayland
wayland_client  = dependency('wayland-client')
wayland_cursor  = dependency('wayland-cursor')
wayland_scanner = find_program('wayland-scanner')
wl_protocols    = dependency('wayland-protocols')   # xdg-shell (dipakai layer-shell)

# wlr-layer-shell: salinan di protocols/ (lihat protocols/fetch.sh) atau paket wlr-protocols.
if fs.exists('protocols/wlr-layer-shell-unstable-v1.xml')
  wlr_layer_shell_xml = meson.current_source_dir() / 'protocols/wlr-layer-shell-unstable-v1.xml'
else
  wlr_protocols = dependency('wlr-protocols', required: false)
  if wlr_protocols.found()
    wlr_layer_shell_xml = wlr_protocols.get_variable('pkgdatadir') / 'unstable/wlr-layer-shell-unstable-v1.xml'
  else
    error('wlr-layer-shell-unstable-v1.xml tidak ditemukan. Jalankan protocols/fetch.sh atau pasang paket wlr-protocols.')
  endif
endif

protocol_xmls = {
  'xdg-shell': wl_protocols.get_variable('pkgdatadir') / 'stable/xdg-shell/xdg-shell.xml',
  'wlr-layer-shell-unstable-v1': wlr_layer_shell_xml,
}

wl_proto_headers = []
wl_proto_sources = []
foreach name, xml : protocol_xmls
  wl_proto_headers += custom_target(name + '-client-header',
    input: xml,
    output: name + '-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  wl_proto_sources += custom_target(name + '-protocol-code',
    input: xml,
    output: name + '-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )
endforeach

# Kode hasil generate tidak perlu lolos -Werror.
wl_proto_lib = static_library('wl_protocols',
  wl_proto_sources + wl_proto_headers,
  dependencies: wayland_client,
  override_options: ['werror=false', 'warning_level=0'],
)
wl_proto_dep = declare_dependency(
  link_with: wl_proto_lib,
  sources: wl_proto_headers,
  include_directories: include_directories('.'),
)

# ---------------------------------------------------------------- sumber
# Logika inti: tanpa dependensi eksternal, jadi bisa dites sendiri.
core_sources = files(
  'src/core/notification.c',
  'src/core/store.c',
  'src/core/markup.c',
)

# Config: skema key + pemuat Lua. flatten.lua disematkan ke C saat build.
config_sources = files('src/config/config.c')
flatten_header = custom_target('flatten_lua_header',
  input: 'src/config/flatten.lua',
  output: 'flatten_lua.h',
  command: [python, files('tools/embed.py'), '@INPUT@', '@OUTPUT@', 'flatten_lua_source'],
)
config_lua_sources = files('src/config/config_lua.c')

# UI tanpa backend teks: theme, layout, render. Hanya butuh cairo.
ui_sources = files(
  'src/ui/theme.c',
  'src/ui/layout.c',
  'src/ui/render.c',
)

# Ikon: konversi piksel, pencarian di tema, orkestrasi. Pemuat file dipilih saat link
# (gdk-pixbuf untuk produksi, PNG via cairo untuk tes).
icon_sources = files(
  'src/ui/icon.c',
  'src/ui/icon_lookup.c',
)
icon_file_gdk = files('src/ui/icon_file_gdk.c')

backend_sources = files(
  'src/backend/wayland.c',
  'src/backend/shm.c',
)

notifd_sources = files(
  'src/main.c',
  'src/app.c',
  'src/presenter.c',
  'src/dbus/server.c',
  'src/util/clock.c',
  'src/util/deadline_timer.c',
  'src/util/log.c',
)

notifd_exe = executable('denotify',
  [notifd_sources, core_sources, ui_sources, icon_sources, icon_file_gdk, backend_sources,
   config_sources, config_lua_sources, flatten_header, files('src/ui/text_pango.c')],
  include_directories: [inc, include_directories('.')],
  dependencies: [sdbus, cairo, pangocairo, gdk_pixbuf, wayland_client, wayland_cursor,
                 lua_dep, wl_proto_dep, m_dep],
  install: true,
)

# Alat bantu: render satu notifikasi ke PNG untuk menyetel tampilan.
executable('render_png',
  [files('tools/render_png.c', 'src/ui/text_pango.c'), ui_sources, core_sources],
  include_directories: inc,
  dependencies: [cairo, pangocairo, m_dep],
)

# ---------------------------------------------------------------- tes
test_inc = include_directories('src', 'tests')

# Skema config (tanpa Lua) dan perilaku skala Theme.
test_config = executable('test_config',
  [files('tests/test_config.c', 'src/ui/theme.c'), config_sources],
  include_directories: inc,
  dependencies: [m_dep],
)
test('config', test_config)

# Logika perataan tabel config, dites di interpreter Lua bila ada.
lua_bin = find_program(['lua5.4', 'lua5.3', 'lua', 'luajit', 'lua5.1'], required: false)
if lua_bin.found()
  test('config-flatten', lua_bin,
    args: [files('tests/lua/test_flatten.lua'), files('src/config/flatten.lua')])
endif

# Contoh config harus selalu valid terhadap skema (memakai daemon yang sama).
test('example-config', notifd_exe,
  args: ['--check-config', '-c', files('config/config.lua')])

test_markup = executable('test_markup',
  [files('tests/test_markup.c'), core_sources],
  include_directories: inc,
)
test('markup', test_markup)

test_store = executable('test_store',
  [files('tests/test_store.c'), core_sources],
  include_directories: inc,
)
test('store', test_store)

# Layout dan presenter dites dengan engine teks "toy" (tanpa Pango) dan backend palsu.
toy_text = files('tests/support/text_toy.c')

test_layout = executable('test_layout',
  [files('tests/test_layout.c'), toy_text,
   files('src/ui/theme.c', 'src/ui/layout.c'), core_sources],
  include_directories: inc,
  dependencies: [cairo, m_dep],
)
test('layout', test_layout)

png_loader = files('tests/support/icon_file_png.c')

test_icon = executable('test_icon',
  [files('tests/test_icon.c', 'src/util/log.c'), png_loader, icon_sources, core_sources],
  include_directories: test_inc,
  dependencies: [cairo, m_dep],
)
test('icon', test_icon)

test_presenter = executable('test_presenter',
  [files('tests/test_presenter.c', 'tests/support/fake_wayland.c', 'src/presenter.c',
         'src/util/log.c'),
   toy_text, png_loader, ui_sources, icon_sources, core_sources],
  include_directories: test_inc,
  dependencies: [cairo, m_dep],
)
test('presenter', test_presenter)
