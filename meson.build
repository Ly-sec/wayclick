project('wayclick', 'c',
  version: '0.1.0',
  license: 'MIT',
  default_options: [
    'c_std=c11',
    'warning_level=2',
    'buildtype=release',
  ],
)

add_project_arguments('-D_POSIX_C_SOURCE=200809L', language: 'c')

cc = meson.get_compiler('c')

gtk_dep = dependency('gtk4', version: '>=4.8')
wayland_dep = dependency('wayland-client', version: '>=1.20')
wayland_cursor_dep = dependency('wayland-cursor', version: '>=1.20')
wayland_protos = dependency('wayland-protocols', version: '>=1.32')
threads_dep = dependency('threads')

wl_scanner = find_program('wayland-scanner')
wl_proto_dir = wayland_protos.get_variable('pkgdatadir')

protocol_defs = {
  'viewporter': wl_proto_dir / 'stable' / 'viewporter' / 'viewporter.xml',
  'single-pixel-buffer-v1': wl_proto_dir / 'staging' / 'single-pixel-buffer' / 'single-pixel-buffer-v1.xml',
  'xdg-shell': wl_proto_dir / 'stable' / 'xdg-shell' / 'xdg-shell.xml',
}

# Vendored wlroots protocols in protocols/.
protocol_defs += {
  'wlr-layer-shell-unstable-v1': meson.project_source_root() / 'protocols' / 'wlr-layer-shell-unstable-v1.xml',
  'wlr-virtual-pointer-unstable-v1': meson.project_source_root() / 'protocols' / 'wlr-virtual-pointer-unstable-v1.xml',
}

wl_generated = []
wl_sources = []
foreach name, xml : protocol_defs
  wl_client_header = custom_target(
    name + '_client_h',
    input: xml,
    output: name + '-client.h',
    command: [wl_scanner, 'client-header', '@INPUT@', '@OUTPUT@'],
  )
  wl_private_code = custom_target(
    name + '_private_c',
    input: xml,
    output: name + '-protocol.c',
    command: [wl_scanner, 'private-code', '@INPUT@', '@OUTPUT@'],
  )
  wl_generated += wl_client_header
  wl_sources += wl_private_code
endforeach

inc = include_directories('src', 'src/wl', '.')

src = files(
  'src/main.c',
  'src/config.c',
  'src/uinput.c',
  'src/clicker.c',
  'src/daemon.c',
  'src/log.c',
  'src/gui.c',
  'src/wl/wayclick_wl.c',
) + wl_sources

app_id = 'io.github.lysec.wayclick'

install_data(
  'data/' + app_id + '.desktop',
  install_dir: get_option('datadir') / 'applications',
)
install_data(
  'data/' + app_id + '.metainfo.xml',
  install_dir: get_option('datadir') / 'metainfo',
)
install_subdir(
  'data/icons/hicolor',
  install_dir: get_option('datadir') / 'icons',
)

executable(
  'wayclick',
  src + wl_generated,
  include_directories: inc,
  dependencies: [gtk_dep, wayland_dep, wayland_cursor_dep, threads_dep],
  install: true,
)
