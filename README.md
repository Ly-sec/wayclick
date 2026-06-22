<p align="center">
  <img src="data/icons/hicolor/scalable/apps/io.github.lysec.wayclick.svg" alt="wayclick logo" width="128">
</p>

# wayclick

Auto clicker for Wayland with a GTK4 GUI. Clicks are injected via `/dev/uinput`, which works on any compositor when your user is in the `input` group.

Screen layout and cursor position use Wayland protocols directly:

- **Monitors / desktop size** - core `wl_output`
- **Cursor position ("Get")** - fullscreen `zwlr_layer_shell_v1` overlay + pointer enter (same technique as [wl-find-cursor](https://github.com/cjacker/wl-find-cursor)); falls back to a tiny uinput nudge when `zwlr_virtual_pointer_manager_v1` is unavailable

Global hotkeys are not available on Wayland; use the CLI instead:

```bash
wayclick --start          # start with saved or flag config
wayclick --stop
wayclick --toggle
wayclick --status
wayclick --get-pos        # print x,y
wayclick --outputs        # list monitors
```

## Build

Uses [just](https://github.com/casey/just) for common tasks:

```bash
just build              # configure and compile
just run                # build, then run the binary
sudo just install       # build, then install to $prefix (usually /usr/local)
```

### Nix

```bash
nix develop
just build
just run
```

### Other distros

Dependencies: `gtk4`, `wayland`, `wayland-protocols`, `meson`, `ninja`, `pkg-config`, `gcc`, `just`.

```bash
just build
sudo just install
```

Without `just`:

```bash
meson setup build
meson compile -C build
sudo meson install -C build
```

## Flatpak

Every [GitHub release](https://github.com/Ly-sec/wayclick/releases) includes an
`io.github.lysec.wayclick.flatpak` bundle built automatically by CI.

```bash
flatpak install --user io.github.lysec.wayclick.flatpak
flatpak run io.github.lysec.wayclick
```

The sandbox needs access to `/dev/uinput`; your host user must still be in the
`input` group (see Permissions above).

To build locally:

```bash
flatpak-builder --user --install --force-clean flatpak-build \
  flatpak/io.github.lysec.wayclick.yml --install-deps-from=flathub
```

## Permissions

```bash
sudo usermod -aG input $USER   # then log out/in
```

## Limitations

- **GNOME** does not implement layer-shell; cursor "Get" and `--get-pos` will not work there.
- **Cursor query** needs `zwlr_layer_shell_v1` (wlroots compositors, KDE Plasma).
- Clicks at the **current cursor** work everywhere uinput works; only **custom X/Y** needs monitor geometry from `wl_output`.
