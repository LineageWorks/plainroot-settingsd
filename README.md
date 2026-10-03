# lattice-settingsd

Session settings service for Lattice Desktop on PraxionLinux. This project is
the in-family successor to ForgeDE's `settingsd`; it is a background service,
not a toolkit application.

## Compatibility identity

- D-Bus name: `com.github.ForgeDE.settingsd` (retained during migration)
- Object path: `/com/github/ForgeDE/settingsd`
- Interface: `com.github.ForgeDE.Settingsd`
- Database: `$XDG_DATA_HOME/ForgeDE/settingsd/settings.db`

The legacy D-Bus and storage names are compatibility contracts for existing
clients and data. New Lattice applications should use the planned typed
`lattice-settings-client` API rather than implementing this protocol directly.
The service executable is `lattice-settingsd`. The systemd user unit keeps
the legacy `settingsd.service` filename while its `ExecStart` launches the
Lattice executable. This lets existing user service enablement migrate in
place without creating a second unit for the same D-Bus name.

## Settings and compatibility outputs

The service exposes string properties for `GtkTheme`, `IconTheme`,
`ColorScheme`, `CursorTheme`, `Wallpaper`, and `ActiveTheme`. Properties are
read/write and emit standard
`org.freedesktop.DBus.Properties::PropertiesChanged` signals. The `Reset`
method restores the selected property to its default.

`GetWallpaperForOutput` and `SetWallpaperForOutput` read and persist wallpaper
assignments keyed by stable Wayland output names. Updates emit
`WallpaperForOutputChanged`; `lattice-wallpaperd` applies them to matching
outputs while it is running. These assignments are separate from the legacy
global `Wallpaper` property. New clients should use `lattice-settings-client`
for both APIs.

`ActiveTheme` stores the selected generated-theme ID. Theme bundles remain
owned by `lattice-appearance`; the settings daemon persists only the active
ID. `ColorScheme` continues to update the compatible GTK color preference.

Values are persisted in SQLite. The service validates theme names,
color-scheme values, and absolute wallpaper paths, and only permits the Unix
user owning the session to change settings.

As a compatibility bridge, each update writes GTK3 and GTK4
`settings.ini` files under `$XDG_CONFIG_HOME`. If the GNOME interface schema
is installed, it also updates the corresponding GSettings keys so compatible
running applications can observe the change immediately. Applications that
only read `settings.ini` will observe the new values on their next launch.
`GtkTheme` is authoritative in settingsd: change it through D-Bus `Set` or
`Reset` (as looknfeel does). GSettings mirrors this property; an external write
of an older theme is restored to the saved selection rather than imported.
This prevents another application's startup/shutdown from replacing the theme.
External GSettings changes to icon theme, cursor theme, and color scheme are
still imported, persisted, emitted over D-Bus, and written to compatibility files.
For sessions that use the optional `xsettingsd` server, a matching
`xsettingsd.conf` is written under `$XDG_CONFIG_HOME/xsettingsd` for its
normal reload/start workflow.

For GTK4/libadwaita applications, an optional compatibility bridge provides
live CSS and icon-theme updates. Build it with `-Dbuild_gtk_bridge=true`.
Its existing library and header names remain available to old consumers:

```c
#include <forge-gtk-bridge/forge-gtk-bridge.h>

forge_gtk_bridge_watch(GTK_WIDGET(window), &error);
GtkWidget *sun = forge_gtk_bridge_new_icon("weather-clear-symbolic", 24);
```

The library loads shared GTK4 CSS and listens for `lattice-settingsd`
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
./builddir/lattice-settingsd
```

To build the GTK compatibility bridge as well:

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
