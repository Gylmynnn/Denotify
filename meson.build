project('denotify', 'c',
  version: '0.1.0',
  license: 'MIT',
  default_options: [
    'c_std=gnu11',
    'warning_level=2',
    'werror=true',
  ],
)

add_project_arguments('-DENOTIFY_VERSION="@0@"'.format(meson.project_version()),
                      language: 'c')

# sd-bus: libsystemd (systemd) atau libelogind (sistem non-systemd)
sdbus = dependency(['libsystemd', 'libelogind'])

notifd_sources = files(
  'src/main.c',
  'src/app.c',
  'src/core/notification.c',
  'src/dbus/server.c',
  'src/util/log.c',
)

executable('denotify',
  notifd_sources,
  include_directories: include_directories('src'),
  dependencies: [sdbus],
  install: true,
)
