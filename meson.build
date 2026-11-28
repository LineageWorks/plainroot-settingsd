project(
  'plainroot-settingsd',
  'c',
  version: '0.1.0',
  license: 'GPL-3.0-or-later',
  meson_version: '>= 0.62.0',
  default_options: [
    'warning_level=3',
    'c_std=c11',
  ],
)

glib = dependency('gio-2.0', version: '>= 2.66')
sqlite = dependency('sqlite3', version: '>= 3.24')

integration_dependencies = []
if get_option('build_gtk_bridge')
  gtk4 = dependency('gtk4', version: '>= 4.0')
  plainroot_gtk_bridge = shared_library(
    'plainroot-gtk-bridge',
    'src/plainroot-gtk-bridge.c',
    include_directories: include_directories('include'),
    dependencies: [gtk4, glib],
    install: true,
  )
  install_headers('include/plainroot/gtk-bridge.h', subdir: 'plainroot')
  integration_dependencies += [plainroot_gtk_bridge]

  if find_program('Xvfb', required: false).found() and \
     find_program('dbus-run-session', required: false).found()
    bridge_test = executable('test-bridge', 'tests/test-bridge.c',
      include_directories: include_directories('include'),
      dependencies: [gtk4, glib],
      build_by_default: get_option('build_tests'))
    test('bridge lifetime', find_program('python3'),
      args: [files('tests/run-isolated.py'), '--display',
             find_program('Xvfb').full_path(),
             find_program('dbus-run-session').full_path(), bridge_test])
  endif
endif

settingsd_executable = executable(
  'plainroot-settingsd',
  ['src/settingsd.c', 'src/settingsd_appearance.c',
   'src/settingsd_wallpaper.c', 'src/settingsd_visualizer.c'],
  dependencies: [glib, sqlite],
  install: true,
)

service_config = configuration_data()
service_config.set('BINDIR', join_paths(get_option('prefix'), get_option('bindir')))
settingsd_service = configure_file(
  input: 'data/plainroot-settingsd.service.in',
  output: 'plainroot-settingsd.service',
  configuration: service_config,
)

install_data(
  settingsd_service,
  install_dir: join_paths(get_option('datadir'), 'systemd', 'user'),
)

dbus_service = configure_file(
  input: 'data/org.plainroot.Settingsd.service.in',
  output: 'org.plainroot.Settingsd.service',
  configuration: service_config,
)
install_data(dbus_service,
  install_dir: get_option('datadir') / 'dbus-1/services')

python = find_program('python3')
settings_test = executable('test-settings',
  ['tests/test-settings.c', 'src/settingsd_appearance.c',
   'src/settingsd_wallpaper.c', 'src/settingsd_visualizer.c'],
  dependencies: [glib, sqlite],
  build_by_default: get_option('build_tests'))
test('settings preservation and rollback', python,
  args: [files('tests/run-isolated.py'), settings_test])
dbus_run_session = find_program('dbus-run-session', required: false)

if dbus_run_session.found()
  test('installed D-Bus activation', python,
    args: [files('tests/test-activation.py'), meson.project_build_root(),
           get_option('prefix') / get_option('datadir'),
           get_option('prefix') / get_option('bindir'), dbus_run_session.full_path()],
    depends: [settingsd_executable] + integration_dependencies)
endif

if dbus_run_session.found()
  stale_client = executable('stale-settings-client', 'tests/stale-settings-client.c',
    dependencies: glib,
    build_by_default: get_option('build_tests'))
  test('GSettings persistence', python,
    args: [files('tests/test-gsettings.py'), settingsd_executable,
           dbus_run_session.full_path(), stale_client])
endif
