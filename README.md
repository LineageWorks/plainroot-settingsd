# plainroot-settingsd

Session settings service for PlainrootDE on PlainrootOS. It is a
background service, not a toolkit application.

## Service identity

- D-Bus name and interface: `org.plainroot.Settingsd`
- Object path: `/org/plainroot/Settingsd`
- User unit: `plainroot-settingsd.service`
- Database: `$XDG_DATA_HOME/plainroot/settingsd/settings.db`

Applications should use the typed `plainroot-settings-client` API rather than
implementing D-Bus calls directly. The service executable is
`plainroot-settingsd`.

## Settings and compatibility outputs

The service exposes string properties for `GtkTheme`, `IconTheme`,
`ColorScheme`, `CursorTheme`, `Wallpaper`, `ActiveTheme`, and `DefaultOutput`.
`DefaultOutput` stores a stable Wayland output name; an empty value means no
explicit preference. Properties are
read/write and emit standard
`org.freedesktop.DBus.Properties::PropertiesChanged` signals. The `Reset`
method restores the selected property to its default.

`GetSelectionSnapshot` returns `ActiveTheme`, `ColorScheme`, and
`DefaultOutput` together in one service dispatch. It backs
`plainroot-ctl settings list --values`; per-output wallpaper assignments are
intentionally not part of this snapshot. It is a coherent read at one point in
the service event loop; it does not make separate property writes transactional.

`GetAppearanceSnapshot` captures the active theme, GTK theme, color scheme,
and optional wallpaper assignment for one output. `ApplyAppearance` compares
those captured values and updates the generated-theme ID, GTK theme, color
scheme, and optional output wallpaper in one SQLite transaction. A stale
snapshot returns `org.plainroot.Settingsd.Error.Conflict`. Property and
wallpaper notifications are emitted only after commit. GTK compatibility files
are written before commit; restoration is attempted and reported if the
database commit fails. They cannot participate in a crash-atomic transaction
with SQLite.

The v2 methods, `GetAppearanceSnapshotV2` and `ApplyAppearanceV2`, compare the
output's wallpaper state revision. This covers
solid-color assignments, clearing a wallpaper, and effect changes. Revise the
request and capture a fresh snapshot after a conflict. Calls with an empty
output name use revision zero and update only the theme settings.

`GetWallpaperForOutput` and `SetWallpaperForOutput` remain compatible
path-only operations keyed by stable Wayland output names. They infer legacy
image assignments and continue to emit `WallpaperForOutputChanged` when the
image path changes.

The typed `GetWallpaperState` and `ApplyWallpaperState` methods distinguish an
unassigned output, an image path, and an explicit solid color. The snapshot
also carries the wallpaper brightness-reactivity flag, gain, and a per-output
revision. Apply compares that revision and writes the complete state in one
SQLite transaction. A successful change emits `WallpaperStateChanged` after
commit, including when only an effect preference changes. Settingsd stores
these low-rate preferences; it does not carry audio samples, analysis data, or
render commands. The legacy global `Wallpaper` property is not a fallback for
the typed per-output state. Consumers should use `plainroot-settings-client`
rather than issuing D-Bus calls directly.

`GetVisualizerState` and `ApplyVisualizerState` expose one session-global
visualizer overlay preference set: enabled state, target output, source kind
and stable PipeWire node name, built-in view, gain, theme-following or explicit
accent color, and bar count. Apply takes an expected revision and a field mask;
it persists all fields in one SQLite transaction and emits
`VisualizerStateChanged` after a changed state commits. Empty output follows
`DefaultOutput`; empty accent follows the active theme. The overlay process
reads back the snapshot after notifications. Audio frames and rendering stay
outside settingsd.

`ActiveTheme` stores the selected generated-theme ID. Theme bundles remain
owned by `plainroot-appearance`; the settings daemon persists only the active
ID. `ColorScheme` continues to update the compatible GTK color preference.

Values are persisted in SQLite. The service validates theme names,
color-scheme values, output names, and absolute wallpaper paths, and only
permits the Unix user owning the session to change settings.

Service failures use stable D-Bus error names under
`org.plainroot.Settingsd.Error`: `InvalidArgument`, `PermissionDenied`,
`StorageFailure`, `OperationFailed`, and `Conflict`. The settings client maps
these names to typed result values; callers should not infer categories from
error text.

As a compatibility bridge, each update writes GTK3 and GTK4
`settings.ini` files under `$XDG_CONFIG_HOME`. If the GNOME interface schema
is installed, it also updates the corresponding GSettings keys so compatible
running applications can observe the change immediately. Applications that
only read `settings.ini` will observe the new values on their next launch.
`GtkTheme` is authoritative in settingsd: change it through D-Bus `Set` or
`Reset`. GSettings mirrors this property; an external write
of an older theme is restored to the saved selection rather than imported.
This prevents another application's startup/shutdown from replacing the theme.
External GSettings changes to icon theme, cursor theme, and color scheme are
still imported, persisted, emitted over D-Bus, and written to compatibility files.
For sessions that use the optional `xsettingsd` server, a matching
`xsettingsd.conf` is written under `$XDG_CONFIG_HOME/xsettingsd` for its
normal reload/start workflow.

For GTK4/libadwaita applications, an optional bridge provides live CSS and
icon-theme updates. Build it with `-Dbuild_gtk_bridge=true`:

```c
#include <plainroot/gtk-bridge.h>

plainroot_gtk_bridge_watch(GTK_WIDGET(window), &error);
GtkWidget *sun = plainroot_gtk_bridge_new_icon("weather-clear-symbolic", 24);
```

The library loads shared GTK4 CSS and listens for `plainroot-settingsd`
property changes. Its icon helper resolves icons from the settingsd-selected
theme without changing the process-wide GTK icon-theme singleton. This application-side
step is required because GTK4/libadwaita does not provide a supported way for
an external daemon to inject CSS or replace icon themes in arbitrary
already-running processes.

The daemon itself does not depend on GTK4. The bridge is a separate optional
target and can be omitted by toolkit-native installations.

## Build and run

```sh
meson setup builddir --prefix=/usr
meson compile -C builddir
./builddir/plainroot-settingsd
```

To build the GTK bridge as well:

```sh
meson configure builddir -Dbuild_gtk_bridge=true
meson compile -C builddir
```

The service is designed for a user session bus and does not require GNOME or
dconf.

Meson installs the systemd user unit and session D-Bus activation service,
with executable paths derived from the configured prefix. D-Bus clients can
start the service automatically when the installed data directory is on the
session bus's service search path.

Compatibility updates preserve unrelated GTK, XSettings, and GSettings keys,
including user-selected cursor sizes. Malformed existing INI files cause the
update to fail without replacing them. All files are prepared before writing;
if a later write fails, earlier files are restored and the settings change is
rolled back. This is recovery from ordinary I/O failures, not a crash-atomic
transaction spanning SQLite and the filesystem. Rollback failures are reported.

The GTK bridge's CSS provider and subscription live until the supplied widget
is finalized. Calling `apply` or `watch` again on that widget replaces the
previous attachment. Icons returned by the icon helper are snapshots of the
selected icon theme at creation time.

## Tests

```sh
meson test -C builddir --print-errorlogs
```

Tests use temporary settings directories. They cover preference preservation,
malformed configuration, injected write failures, SQLite rollback, and installed
D-Bus activation. A real keyfile-backend test also covers external theme writes,
short-lived clients, unrelated cursor updates, and daemon restart. With `Xvfb` and `dbus-run-session` installed, a private display
and session bus test bridge cleanup and repeated attachment. No test changes
the running desktop's settings.

## License

Copyright © 2026 Alexei Nasra. This project is licensed under the GNU General Public License, version 3 or any later version. See [LICENSE](LICENSE).
