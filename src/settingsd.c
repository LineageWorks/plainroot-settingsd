#include <gio/gio.h>
#include <glib/gstdio.h>
#include "settingsd_internal.h"
#include <errno.h>
#include <string.h>
#include <sqlite3.h>
#include <unistd.h>

#define BUS_NAME "org.plainroot.Settingsd"
#define OBJECT_PATH "/org/plainroot/Settingsd"
#define INTERFACE_NAME "org.plainroot.Settingsd"
#define ERROR_INVALID_ARGUMENT "org.plainroot.Settingsd.Error.InvalidArgument"
#define ERROR_PERMISSION_DENIED "org.plainroot.Settingsd.Error.PermissionDenied"
#define ERROR_STORAGE_FAILURE "org.plainroot.Settingsd.Error.StorageFailure"
#define ERROR_OPERATION_FAILED "org.plainroot.Settingsd.Error.OperationFailed"

static GQuark storage_error_quark(void) {
  return g_quark_from_static_string("plainroot-settings-storage-error");
}

static const char introspection_xml[] =
    "<node>"
    "  <interface name='org.plainroot.Settingsd'>"
    "    <property name='GtkTheme' type='s' access='readwrite'/>"
    "    <property name='IconTheme' type='s' access='readwrite'/>"
    "    <property name='ColorScheme' type='s' access='readwrite'/>"
    "    <property name='CursorTheme' type='s' access='readwrite'/>"
    "    <property name='Wallpaper' type='s' access='readwrite'/>"
    "    <property name='ActiveTheme' type='s' access='readwrite'/>"
    "    <property name='DefaultOutput' type='s' access='readwrite'/>"
    "    <method name='GetSelectionSnapshot'>"
    "      <arg name='active_theme' type='s' direction='out'/>"
    "      <arg name='color_scheme' type='s' direction='out'/>"
    "      <arg name='default_output' type='s' direction='out'/>"
    "    </method>"
    "    <method name='GetAppearanceSnapshot'>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='active_theme' type='s' direction='out'/>"
    "      <arg name='gtk_theme' type='s' direction='out'/>"
    "      <arg name='color_scheme' type='s' direction='out'/>"
    "      <arg name='wallpaper_path' type='s' direction='out'/>"
    "    </method>"
    "    <method name='GetAppearanceSnapshotV2'>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='active_theme' type='s' direction='out'/>"
    "      <arg name='gtk_theme' type='s' direction='out'/>"
    "      <arg name='color_scheme' type='s' direction='out'/>"
    "      <arg name='wallpaper_revision' type='t' direction='out'/>"
    "    </method>"
    "    <method name='ApplyAppearance'>"
    "      <arg name='expected_active_theme' type='s' direction='in'/>"
    "      <arg name='expected_gtk_theme' type='s' direction='in'/>"
    "      <arg name='expected_color_scheme' type='s' direction='in'/>"
    "      <arg name='expected_wallpaper_path' type='s' direction='in'/>"
    "      <arg name='active_theme' type='s' direction='in'/>"
    "      <arg name='gtk_theme' type='s' direction='in'/>"
    "      <arg name='color_scheme' type='s' direction='in'/>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='wallpaper_path' type='s' direction='in'/>"
    "    </method>"
    "    <method name='ApplyAppearanceV2'>"
    "      <arg name='expected_active_theme' type='s' direction='in'/>"
    "      <arg name='expected_gtk_theme' type='s' direction='in'/>"
    "      <arg name='expected_color_scheme' type='s' direction='in'/>"
    "      <arg name='expected_wallpaper_revision' type='t' direction='in'/>"
    "      <arg name='active_theme' type='s' direction='in'/>"
    "      <arg name='gtk_theme' type='s' direction='in'/>"
    "      <arg name='color_scheme' type='s' direction='in'/>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='wallpaper_path' type='s' direction='in'/>"
    "    </method>"
    "    <method name='GetWallpaperForOutput'>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='wallpaper_path' type='s' direction='out'/>"
    "    </method>"
    "    <method name='SetWallpaperForOutput'>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='wallpaper_path' type='s' direction='in'/>"
    "    </method>"
    "    <method name='GetWallpaperState'>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='revision' type='t' direction='out'/>"
    "      <arg name='assignment_kind' type='u' direction='out'/>"
    "      <arg name='audio_reactive_enabled' type='b' direction='out'/>"
    "      <arg name='audio_gain' type='d' direction='out'/>"
    "      <arg name='image_path' type='s' direction='out'/>"
    "      <arg name='solid_color' type='s' direction='out'/>"
    "    </method>"
    "    <method name='ApplyWallpaperState'>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='expected_revision' type='t' direction='in'/>"
    "      <arg name='assignment_kind' type='u' direction='in'/>"
    "      <arg name='audio_reactive_enabled' type='b' direction='in'/>"
    "      <arg name='audio_gain' type='d' direction='in'/>"
    "      <arg name='image_path' type='s' direction='in'/>"
    "      <arg name='solid_color' type='s' direction='in'/>"
    "      <arg name='revision' type='t' direction='out'/>"
    "    </method>"
    "    <signal name='WallpaperForOutputChanged'>"
    "      <arg name='output_name' type='s'/>"
    "      <arg name='wallpaper_path' type='s'/>"
    "    </signal>"
    "    <signal name='WallpaperStateChanged'>"
    "      <arg name='output_name' type='s'/>"
    "      <arg name='revision' type='t'/>"
    "    </signal>"
    "    <method name='GetVisualizerState'>"
    "      <arg name='revision' type='t' direction='out'/>"
    "      <arg name='enabled' type='b' direction='out'/>"
    "      <arg name='output_name' type='s' direction='out'/>"
    "      <arg name='source_kind' type='u' direction='out'/>"
    "      <arg name='source_node_name' type='s' direction='out'/>"
    "      <arg name='view' type='u' direction='out'/>"
    "      <arg name='gain' type='d' direction='out'/>"
    "      <arg name='accent_color' type='s' direction='out'/>"
    "      <arg name='bar_count' type='u' direction='out'/>"
    "    </method>"
    "    <method name='ApplyVisualizerState'>"
    "      <arg name='expected_revision' type='t' direction='in'/>"
    "      <arg name='field_mask' type='u' direction='in'/>"
    "      <arg name='enabled' type='b' direction='in'/>"
    "      <arg name='output_name' type='s' direction='in'/>"
    "      <arg name='source_kind' type='u' direction='in'/>"
    "      <arg name='source_node_name' type='s' direction='in'/>"
    "      <arg name='view' type='u' direction='in'/>"
    "      <arg name='gain' type='d' direction='in'/>"
    "      <arg name='accent_color' type='s' direction='in'/>"
    "      <arg name='bar_count' type='u' direction='in'/>"
    "      <arg name='revision' type='t' direction='out'/>"
    "    </method>"
    "    <signal name='VisualizerStateChanged'>"
    "      <arg name='revision' type='t'/>"
    "    </signal>"
    "    <method name='Reset'>"
    "      <arg name='key' type='s' direction='in'/>"
    "    </method>"
    "  </interface>"
    "</node>";

static const char* property_value(Settingsd* settings, const char* property) {
  if (g_strcmp0(property, "GtkTheme") == 0) return settings->gtk_theme;
  if (g_strcmp0(property, "IconTheme") == 0) return settings->icon_theme;
  if (g_strcmp0(property, "ColorScheme") == 0) return settings->color_scheme;
  if (g_strcmp0(property, "CursorTheme") == 0) return settings->cursor_theme;
  if (g_strcmp0(property, "Wallpaper") == 0) return settings->wallpaper;
  if (g_strcmp0(property, "ActiveTheme") == 0) return settings->active_theme;
  if (g_strcmp0(property, "DefaultOutput") == 0) return settings->default_output;
  return NULL;
}

static const char* property_default(const char* property) {
  if (g_strcmp0(property, "GtkTheme") == 0) return "Adwaita";
  if (g_strcmp0(property, "IconTheme") == 0) return "Adwaita";
  if (g_strcmp0(property, "ColorScheme") == 0) return "prefer-light";
  if (g_strcmp0(property, "CursorTheme") == 0) return "Adwaita";
  if (g_strcmp0(property, "Wallpaper") == 0) return "";
  if (g_strcmp0(property, "ActiveTheme") == 0) return "";
  if (g_strcmp0(property, "DefaultOutput") == 0) return "";
  return NULL;
}

void database_error(GError** error, sqlite3* database,
                    const char* operation) {
  g_set_error(error, storage_error_quark(), 1, "%s: %s", operation,
              sqlite3_errmsg(database));
}

static char* settings_error_name(const GError* error) {
  char* remote_name;
  if (error == NULL) return g_strdup(ERROR_OPERATION_FAILED);
  remote_name = g_dbus_error_get_remote_error(error);
  if (remote_name != NULL) return remote_name;
  if (error->domain == G_IO_ERROR) {
    if (error->code == G_IO_ERROR_INVALID_ARGUMENT)
      return g_strdup(ERROR_INVALID_ARGUMENT);
    if (error->code == G_IO_ERROR_PERMISSION_DENIED)
      return g_strdup(ERROR_PERMISSION_DENIED);
    if (error->code == G_IO_ERROR_TIMED_OUT)
      return g_strdup("org.freedesktop.DBus.Error.Timeout");
  }
  if (error->domain == G_FILE_ERROR ||
      error->domain == G_KEY_FILE_ERROR ||
      error->domain == storage_error_quark())
    return g_strdup(ERROR_STORAGE_FAILURE);
  return g_strdup(ERROR_OPERATION_FAILED);
}

void return_settings_error(GDBusMethodInvocation* invocation,
                           const GError* error) {
  char* error_name = settings_error_name(error);
  g_dbus_method_invocation_return_dbus_error(
      invocation, error_name,
      error != NULL ? error->message : "Settings operation failed");
  g_free(error_name);
}

static void normalize_settings_error(GError** error) {
  char* error_name;
  char* message;
  if (error == NULL || *error == NULL) return;
  error_name = settings_error_name(*error);
  message = g_strdup((*error)->message);
  g_clear_error(error);
  g_dbus_error_set_dbus_error(error, error_name, message, NULL);
  g_free(error_name);
  g_free(message);
}

static gboolean valid_theme_name(const char* value) {
  if (value == NULL || *value == '\0') return FALSE;
  for (const char* p = value; *p != '\0'; p++)
    if (!g_ascii_isalnum(*p) && *p != '-' && *p != '_' && *p != '.')
      return FALSE;
  return TRUE;
}

static gboolean valid_active_theme(const char* value) {
  if (value == NULL || *value == '\0') return TRUE;
  for (const char* p = value; *p != '\0'; p++)
    if (!g_ascii_isalnum(*p) && *p != '-' && *p != '_' && *p != '.' &&
        *p != ':')
      return FALSE;
  return TRUE;
}

gboolean valid_output_name(const char* value) {
  if (value == NULL || *value == '\0' || strlen(value) > 255) return FALSE;
  for (const char* p = value; *p != '\0'; p++)
    if (!g_ascii_isalnum(*p) && *p != '-' && *p != '_' && *p != '.' &&
        *p != ':')
      return FALSE;
  return TRUE;
}

gboolean validate_value(const char* property, const char* value,
                        GError** error) {
  gboolean valid = FALSE;
  if (g_strcmp0(property, "ColorScheme") == 0)
    valid = g_strcmp0(value, "prefer-light") == 0 ||
            g_strcmp0(value, "prefer-dark") == 0 ||
            g_strcmp0(value, "default") == 0;
  else if (g_strcmp0(property, "GtkTheme") == 0 ||
           g_strcmp0(property, "IconTheme") == 0 ||
           g_strcmp0(property, "CursorTheme") == 0)
    valid = valid_theme_name(value);
  else if (g_strcmp0(property, "Wallpaper") == 0)
    valid = *value == '\0' || g_path_is_absolute(value);
  else if (g_strcmp0(property, "ActiveTheme") == 0)
    valid = valid_active_theme(value);
  else if (g_strcmp0(property, "DefaultOutput") == 0)
    valid = value != NULL && (*value == '\0' || valid_output_name(value));
  if (!valid)
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                "Invalid value for %s", property);
  return valid;
}

gboolean authorize_write(GDBusConnection* connection, const char* sender,
                         GError** error) {
  GVariant* reply;
  guint32 uid;
  reply = g_dbus_connection_call_sync(
      connection, "org.freedesktop.DBus", "/org/freedesktop/DBus",
      "org.freedesktop.DBus", "GetConnectionUnixUser",
      g_variant_new("(s)", sender), G_VARIANT_TYPE("(u)"),
      G_DBUS_CALL_FLAGS_NONE, 1000, NULL, error);
  if (reply == NULL) return FALSE;
  g_variant_get(reply, "(u)", &uid);
  g_variant_unref(reply);
  if (uid != (guint32)geteuid()) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED,
                "Only the active local user may change settings");
    return FALSE;
  }
  return TRUE;
}

typedef struct {
  char* path;
  char* previous;
  gsize previous_length;
  char* contents;
  gboolean existed;
} CompatibilityFile;

static void compatibility_file_clear(CompatibilityFile* file) {
  g_free(file->path);
  g_free(file->previous);
  g_free(file->contents);
}

static gboolean snapshot_file(CompatibilityFile* file, const char* relative,
                              GError** error) {
  GError* local = NULL;
  file->path = g_build_filename(g_get_user_config_dir(), relative, NULL);
  if (g_file_get_contents(file->path, &file->previous,
                          &file->previous_length, &local)) {
    file->existed = TRUE;
    return TRUE;
  }
  if (g_error_matches(local, G_FILE_ERROR, G_FILE_ERROR_NOENT)) {
    g_clear_error(&local);
    return TRUE;
  }
  g_propagate_error(error, local);
  return FALSE;
}

static gboolean render_keyfile(CompatibilityFile* file, Settingsd* settings,
                               gboolean backend, GError** error) {
  GKeyFile* keyfile = g_key_file_new();
  if (file->existed &&
      !g_key_file_load_from_data(keyfile, file->previous, file->previous_length,
                                G_KEY_FILE_KEEP_COMMENTS |
                                G_KEY_FILE_KEEP_TRANSLATIONS, error)) {
    g_key_file_unref(keyfile);
    return FALSE;
  }
  if (backend) {
    const char* group = "org/gnome/desktop/interface";
    const char* keys[] = {"gtk-theme", "icon-theme", "cursor-theme", "color-scheme"};
    const char* values[] = {settings->gtk_theme, settings->icon_theme,
                            settings->cursor_theme, settings->color_scheme};
    for (guint i = 0; i < G_N_ELEMENTS(keys); i++) {
      /* The GSettings keyfile backend stores GVariant text, including string
       * quotes; ordinary INI strings are not valid backend values. */
      GVariant* value = g_variant_ref_sink(g_variant_new_string(values[i]));
      char* serialized = g_variant_print(value, TRUE);
      g_key_file_set_value(keyfile, group, keys[i], serialized);
      g_free(serialized);
      g_variant_unref(value);
    }
  } else {
    g_key_file_set_string(keyfile, "Settings", "gtk-theme-name", settings->gtk_theme);
    g_key_file_set_string(keyfile, "Settings", "gtk-icon-theme-name", settings->icon_theme);
    g_key_file_set_string(keyfile, "Settings", "gtk-cursor-theme-name", settings->cursor_theme);
    g_key_file_set_boolean(keyfile, "Settings", "gtk-application-prefer-dark-theme",
                           g_strcmp0(settings->color_scheme, "prefer-dark") == 0);
  }
  file->contents = g_key_file_to_data(keyfile, NULL, error);
  g_key_file_unref(keyfile);
  return file->contents != NULL;
}

static void render_xsettings(CompatibilityFile* file, Settingsd* settings) {
  GString* output = g_string_new(NULL);
  char** lines = g_strsplit(file->previous != NULL ? file->previous : "", "\n", -1);
  const char* keys[] = {"Net/ThemeName", "Net/IconThemeName", "Gtk/CursorThemeName"};
  for (guint i = 0; lines[i] != NULL; i++) {
    const char* start = lines[i];
    gboolean owned = FALSE;
    while (g_ascii_isspace(*start)) start++;
    for (guint j = 0; j < G_N_ELEMENTS(keys); j++) {
      gsize length = strlen(keys[j]);
      if (g_str_has_prefix(start, keys[j]) &&
          (start[length] == '\0' || g_ascii_isspace(start[length])))
        owned = TRUE;
    }
    if (!owned) {
      g_string_append(output, lines[i]);
      if (lines[i + 1] != NULL) g_string_append_c(output, '\n');
    }
  }
  g_strfreev(lines);
  if (output->len > 0 && output->str[output->len - 1] != '\n')
    g_string_append_c(output, '\n');
  g_string_append_printf(output,
      "Net/ThemeName \"%s\"\nNet/IconThemeName \"%s\"\nGtk/CursorThemeName \"%s\"\n",
      settings->gtk_theme, settings->icon_theme, settings->cursor_theme);
  file->contents = g_string_free(output, FALSE);
}

static gboolean write_compatibility_file(const char* path, const char* contents,
                                         gsize length, GError** error) {
  char* directory = g_path_get_dirname(path);
  if (g_mkdir_with_parents(directory, 0700) != 0) {
    int saved_errno = errno;
    g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(saved_errno),
                 "Creating %s: %s", directory, g_strerror(saved_errno));
    g_free(directory);
    return FALSE;
  }
  g_free(directory);
  return g_file_set_contents(path, contents, length, error);
}

/* Prepare every output before changing any file. On a write failure, restore
 * each successful write, including removing files that did not exist before.
 * This handles ordinary I/O failures, not a process/power failure mid-update. */
gboolean write_compatibility_files(Settingsd* settings, GError** error) {
  CompatibilityFile files[4] = {0};
  const char* paths[] = {"gtk-3.0/settings.ini", "gtk-4.0/settings.ini",
                         "xsettingsd/xsettingsd.conf", "glib-2.0/settings/keyfile"};
  gboolean result = FALSE;
  for (guint i = 0; i < G_N_ELEMENTS(files); i++) {
    if (!snapshot_file(&files[i], paths[i], error)) goto done;
    if (i == 2)
      render_xsettings(&files[i], settings);
    else if (!render_keyfile(&files[i], settings, i == 3, error))
      goto done;
  }
  for (guint i = 0; i < G_N_ELEMENTS(files); i++) {
    if (!write_compatibility_file(files[i].path, files[i].contents,
                                  strlen(files[i].contents), error)) {
      for (guint j = 0; j < i; j++) {
        GError* rollback_error = NULL;
        gboolean restored;
        if (files[j].existed)
          restored = g_file_set_contents(files[j].path, files[j].previous,
                                         files[j].previous_length, &rollback_error);
        else {
          restored = g_unlink(files[j].path) == 0 || errno == ENOENT;
          if (!restored)
            g_set_error(&rollback_error, G_FILE_ERROR, g_file_error_from_errno(errno),
                         "Removing %s: %s", files[j].path, g_strerror(errno));
        }
        if (!restored) {
          if (error != NULL && *error != NULL)
            g_prefix_error(error, "Rollback of %s failed (%s); original error: ",
                            files[j].path, rollback_error->message);
          g_clear_error(&rollback_error);
        }
      }
      goto done;
    }
  }
  result = TRUE;
done:
  for (guint i = 0; i < G_N_ELEMENTS(files); i++)
    compatibility_file_clear(&files[i]);
  return result;
}

void update_gsettings(Settingsd* settings) {
  GSettingsSchemaSource* source = g_settings_schema_source_get_default();
  GSettingsSchema* schema;
  GSettings* gsettings;
  if (source == NULL) return;
  schema = g_settings_schema_source_lookup(source,
                                           "org.gnome.desktop.interface", TRUE);
  if (schema == NULL) return;
  gsettings = g_settings_new_full(schema, NULL, NULL);
  if (g_settings_schema_has_key(schema, "gtk-theme"))
    g_settings_set_string(gsettings, "gtk-theme", settings->gtk_theme);
  if (g_settings_schema_has_key(schema, "icon-theme"))
    g_settings_set_string(gsettings, "icon-theme", settings->icon_theme);
  if (g_settings_schema_has_key(schema, "cursor-theme"))
    g_settings_set_string(gsettings, "cursor-theme", settings->cursor_theme);
  if (g_settings_schema_has_key(schema, "color-scheme"))
    g_settings_set_string(gsettings, "color-scheme", settings->color_scheme);
  g_object_unref(gsettings);
  g_settings_schema_unref(schema);
}

static gboolean sync_compatibility(Settingsd* settings, GError** error) {
  if (!write_compatibility_files(settings, error)) return FALSE;
  update_gsettings(settings);
  return TRUE;
}

gboolean database_save(Settingsd* settings, const char* property,
                       const char* value, GError** error);
gboolean set_property_value(Settingsd* settings, const char* property,
                            const char* value);
static gboolean apply_property(Settingsd* settings, const char* property,
                               const char* value, GError** error);
void emit_property_changed(GDBusConnection* connection,
                           const char* property, const char* value);

static void gsettings_changed(GSettings* gsettings, const char* key,
                              gpointer user_data) {
  Settingsd* settings = user_data;
  const char* property = NULL;
  const char* current;
  char* value;
  GError* error = NULL;

  if (g_strcmp0(key, "gtk-theme") == 0)
    property = "GtkTheme";
  else if (g_strcmp0(key, "icon-theme") == 0)
    property = "IconTheme";
  else if (g_strcmp0(key, "cursor-theme") == 0)
    property = "CursorTheme";
  else if (g_strcmp0(key, "color-scheme") == 0)
    property = "ColorScheme";
  if (property == NULL) return;

  value = g_settings_get_string(gsettings, key);
  current = property_value(settings, property);
  if (!validate_value(property, value, &error)) {
    g_warning("Ignoring invalid GSettings value for %s: %s", key,
              error->message);
    g_clear_error(&error);
    g_free(value);
    return;
  }
  if (g_strcmp0(current, value) == 0) {
    g_free(value);
    return;
  }
  /* GtkTheme is owned by settingsd. GSettings is a compatibility output,
   * not an alternate authority: older applications may publish a previously
   * selected theme when a window opens or closes. Protect every selection,
   * not just against Adwaita. Explicit D-Bus Set/Reset remains supported. */
  if (g_strcmp0(property, "GtkTheme") == 0) {
    g_message("Restoring GTK theme %s after external GSettings value %s",
               current, value);
    if (!sync_compatibility(settings, &error))
      g_warning("Unable to restore authoritative GTK theme: %s",
                error != NULL ? error->message : "unknown error");
    g_clear_error(&error);
    g_free(value);
    return;
  }
  if (!apply_property(settings, property, value, &error)) {
    g_warning("Unable to import GSettings change for %s: %s", key,
              error != NULL ? error->message : "unknown error");
    g_clear_error(&error);
    g_free(value);
    return;
  }
  if (settings->connection != NULL)
    emit_property_changed(settings->connection, property, value);
  g_free(value);
}

gboolean database_save(Settingsd* settings, const char* property,
                       const char* value, GError** error) {
  sqlite3_stmt* statement = NULL;
  int status = sqlite3_prepare_v2(
      settings->database,
      "INSERT INTO settings (key, value) VALUES (?, ?) "
      "ON CONFLICT(key) DO UPDATE SET value = excluded.value",
      -1, &statement, NULL);
  if (status != SQLITE_OK) {
    database_error(error, settings->database, "Preparing settings update");
    return FALSE;
  }
  sqlite3_bind_text(statement, 1, property, -1, SQLITE_TRANSIENT);
  sqlite3_bind_text(statement, 2, value, -1, SQLITE_TRANSIENT);
  status = sqlite3_step(statement);
  sqlite3_finalize(statement);
  if (status != SQLITE_DONE) {
    database_error(error, settings->database, "Saving setting");
    return FALSE;
  }
  return TRUE;
}

gboolean database_load_value(Settingsd* settings, const char* property,
                             char** value, GError** error) {
  sqlite3_stmt* statement = NULL;
  int status = sqlite3_prepare_v2(settings->database,
                                  "SELECT value FROM settings WHERE key = ?",
                                  -1, &statement, NULL);
  if (status != SQLITE_OK) {
    database_error(error, settings->database, "Preparing settings read");
    return FALSE;
  }
  sqlite3_bind_text(statement, 1, property, -1, SQLITE_TRANSIENT);
  status = sqlite3_step(statement);
  if (status == SQLITE_ROW)
    *value = g_strdup((const char*)sqlite3_column_text(statement, 0));
  else if (status != SQLITE_DONE)
    database_error(error, settings->database, "Reading setting");
  sqlite3_finalize(statement);
  return status == SQLITE_ROW || status == SQLITE_DONE;
}

static gboolean database_open(Settingsd* settings, GError** error) {
  char* directory =
      g_build_filename(g_get_user_data_dir(), "plainroot", "settingsd", NULL);
  int status;

  if (g_mkdir_with_parents(directory, 0700) != 0) {
    g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_ACCES,
                "Unable to create settings database directory: %s", directory);
    g_free(directory);
    return FALSE;
  }
  settings->database_path = g_build_filename(directory, "settings.db", NULL);
  g_free(directory);
  status = sqlite3_open_v2(settings->database_path, &settings->database,
                           SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, NULL);
  if (status != SQLITE_OK) {
    database_error(error, settings->database, "Opening settings database");
    return FALSE;
  }
  status = sqlite3_exec(settings->database,
                        "CREATE TABLE IF NOT EXISTS settings ("
                        "key TEXT PRIMARY KEY NOT NULL, "
                        "value TEXT NOT NULL)",
                        NULL, NULL, NULL);
  if (status != SQLITE_OK) {
    database_error(error, settings->database, "Creating settings table");
    return FALSE;
  }
  status = sqlite3_exec(settings->database,
                        "CREATE TABLE IF NOT EXISTS metadata ("
                        "key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL);"
                        "INSERT OR IGNORE INTO metadata(key, value) "
                        "VALUES ('schema_version', '1')",
                        NULL, NULL, NULL);
  if (status != SQLITE_OK) {
    database_error(error, settings->database, "Creating metadata table");
    return FALSE;
  }
  settings->schema_version = 1;
  return TRUE;
}

static gboolean database_load(Settingsd* settings, GError** error) {
  const char* properties[] = {"GtkTheme", "IconTheme", "ColorScheme",
                              "CursorTheme", "Wallpaper", "ActiveTheme",
                              "DefaultOutput"};
  char** targets[] = {&settings->gtk_theme, &settings->icon_theme,
                      &settings->color_scheme, &settings->cursor_theme,
                      &settings->wallpaper, &settings->active_theme,
                      &settings->default_output};

  for (guint i = 0; i < G_N_ELEMENTS(properties); i++) {
    char* value = NULL;
    if (!database_load_value(settings, properties[i], &value, error))
      return FALSE;
    if (value != NULL) {
      if (!validate_value(properties[i], value, NULL)) {
        g_free(value);
        continue;
      }
      g_free(*targets[i]);
      *targets[i] = value;
    }
  }
  return TRUE;
}

gboolean set_property_value(Settingsd* settings, const char* property,
                            const char* value) {
  char** target = NULL;

  if (g_strcmp0(property, "GtkTheme") == 0)
    target = &settings->gtk_theme;
  else if (g_strcmp0(property, "IconTheme") == 0)
    target = &settings->icon_theme;
  else if (g_strcmp0(property, "ColorScheme") == 0)
    target = &settings->color_scheme;
  else if (g_strcmp0(property, "CursorTheme") == 0)
    target = &settings->cursor_theme;
  else if (g_strcmp0(property, "Wallpaper") == 0)
    target = &settings->wallpaper;
  else if (g_strcmp0(property, "ActiveTheme") == 0)
    target = &settings->active_theme;
  else if (g_strcmp0(property, "DefaultOutput") == 0)
    target = &settings->default_output;
  if (target == NULL) return FALSE;

  if (g_strcmp0(*target, value) == 0) return FALSE;
  g_free(*target);
  *target = g_strdup(value);
  return TRUE;
}

static gboolean apply_property(Settingsd* settings, const char* property,
                               const char* value, GError** error) {
  const char* current = property_value(settings, property);
  const gboolean sync_legacy = g_strcmp0(property, "ActiveTheme") != 0 &&
                               g_strcmp0(property, "DefaultOutput") != 0;
  char* previous;

  if (current == NULL) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                "Unknown property: %s", property);
    return FALSE;
  }
  if (g_strcmp0(current, value) == 0)
    return !sync_legacy || sync_compatibility(settings, error);
  previous = g_strdup(current);
  if (!database_save(settings, property, value, error) ||
      !set_property_value(settings, property, value) ||
      (sync_legacy && !sync_compatibility(settings, error))) {
    /* Keep the daemon's in-memory and database state aligned when a
     * compatibility backend fails. The file writes are individually atomic;
     * this rollback prevents the failed request from being advertised as
     * active state. */
    set_property_value(settings, property, previous);
    GError* rollback_error = NULL;
    if (!database_save(settings, property, previous, &rollback_error)) {
      if (error != NULL && *error != NULL)
        g_prefix_error(error, "Database rollback failed (%s); original error: ",
                        rollback_error->message);
      g_clear_error(&rollback_error);
    }
    g_free(previous);
    return FALSE;
  }
  g_free(previous);
  return TRUE;
}

void emit_property_changed(GDBusConnection* connection,
                           const char* property, const char* value) {
  GVariantBuilder changed;
  GVariantBuilder invalidated;

  g_variant_builder_init(&changed, G_VARIANT_TYPE("a{sv}"));
  g_variant_builder_add(&changed, "{sv}", property,
                        g_variant_new_string(value));
  g_variant_builder_init(&invalidated, G_VARIANT_TYPE("as"));
  g_dbus_connection_emit_signal(
      connection, NULL, OBJECT_PATH, "org.freedesktop.DBus.Properties",
      "PropertiesChanged",
      g_variant_new("(s@a{sv}@as)", INTERFACE_NAME,
                    g_variant_builder_end(&changed),
                    g_variant_builder_end(&invalidated)),
      NULL);
}

void emit_wallpaper_for_output_changed(GDBusConnection* connection,
                                       const char* output_name,
                                       const char* wallpaper_path) {
  g_dbus_connection_emit_signal(
      connection, NULL, OBJECT_PATH, INTERFACE_NAME,
      "WallpaperForOutputChanged",
      g_variant_new("(ss)", output_name, wallpaper_path), NULL);
}

static void method_call(GDBusConnection* connection, const char* sender,
                        const char* object_path, const char* interface_name,
                        const char* method_name, GVariant* parameters,
                        GDBusMethodInvocation* invocation, gpointer user_data) {
  Settingsd* settings = user_data;

  (void)object_path;
  (void)interface_name;
  if (settingsd_appearance_method_call(connection, sender, method_name,
                                       parameters, invocation, settings))
    return;
  if (settingsd_wallpaper_method_call(connection, sender, method_name,
                                      parameters, invocation, settings))
    return;
  if (settingsd_visualizer_method_call(connection, sender, method_name,
                                       parameters, invocation, settings))
    return;
  if (g_strcmp0(method_name, "GetSelectionSnapshot") == 0) {
    g_dbus_method_invocation_return_value(
        invocation,
        g_variant_new("(sss)", settings->active_theme,
                      settings->color_scheme, settings->default_output));
    return;
  }
  if (g_strcmp0(method_name, "Reset") == 0) {
    const char* property;
    GError* error = NULL;
    g_variant_get(parameters, "(&s)", &property);
    if (!authorize_write(connection, sender, &error)) {
      return_settings_error(invocation, error);
      g_clear_error(&error);
      return;
    }
    if (property_value(settings, property) == NULL) {
      char* message = g_strdup_printf("Unknown property: %s", property);
      g_dbus_method_invocation_return_dbus_error(
          invocation, ERROR_INVALID_ARGUMENT, message);
      g_free(message);
      return;
    }
    const char* value = property_default(property);
    if (!apply_property(settings, property, value, &error)) {
      return_settings_error(invocation, error);
      g_clear_error(&error);
      return;
    }
    emit_property_changed(connection, property, value);
    g_dbus_method_invocation_return_value(invocation, NULL);
    return;
  }
  char* message = g_strdup_printf("Unsupported method: %s", method_name);
  g_dbus_method_invocation_return_dbus_error(
      invocation, ERROR_OPERATION_FAILED, message);
  g_free(message);
}

static GVariant* get_property(GDBusConnection* connection, const char* sender,
                              const char* object_path,
                              const char* interface_name,
                              const char* property_name, GError** error,
                              gpointer user_data) {
  Settingsd* settings = user_data;
  const char* value = property_value(settings, property_name);

  (void)connection;
  (void)sender;
  (void)object_path;
  (void)interface_name;
  if (value == NULL) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                "Unknown property: %s", property_name);
    normalize_settings_error(error);
    return NULL;
  }
  return g_variant_new_string(value);
}

static gboolean set_property(GDBusConnection* connection, const char* sender,
                             const char* object_path,
                             const char* interface_name,
                             const char* property_name, GVariant* value,
                             GError** error, gpointer user_data) {
  Settingsd* settings = user_data;
  const char* text;

  (void)sender;
  (void)object_path;
  (void)interface_name;
  if (!g_variant_is_of_type(value, G_VARIANT_TYPE_STRING)) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                "Setting values must be strings");
    normalize_settings_error(error);
    return FALSE;
  }
  text = g_variant_get_string(value, NULL);
  if (property_value(settings, property_name) == NULL) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                "Unknown property: %s", property_name);
    normalize_settings_error(error);
    return FALSE;
  }
  if (!authorize_write(connection, sender, error) ||
      !validate_value(property_name, text, error)) {
    normalize_settings_error(error);
    return FALSE;
  }
  gboolean changed = g_strcmp0(property_value(settings, property_name), text) != 0;
  if (!apply_property(settings, property_name, text, error)) {
    normalize_settings_error(error);
    return FALSE;
  }
  if (changed)
    emit_property_changed(connection, property_name, text);
  return TRUE;
}

static const GDBusInterfaceVTable interface_vtable = {
    .method_call = method_call,
    .get_property = get_property,
    .set_property = set_property,
};

static void bus_acquired(GDBusConnection* connection, const char* name,
                         gpointer user_data) {
  Settingsd* settings = user_data;
  GDBusInterfaceInfo* interface_info = g_dbus_node_info_lookup_interface(
      settings->introspection, INTERFACE_NAME);
  GError* error = NULL;

  (void)name;
  settings->connection = g_object_ref(connection);
  g_dbus_connection_register_object(connection, OBJECT_PATH, interface_info,
                                    &interface_vtable, settings, NULL, &error);
  if (error != NULL) {
    g_printerr("Unable to register settings interface: %s\n", error->message);
    g_clear_error(&error);
    g_clear_object(&settings->connection);
    g_main_loop_quit(settings->loop);
  }
}

static void name_lost(GDBusConnection* connection, const char* name,
                      gpointer user_data) {
  (void)connection;
  g_printerr("Unable to own D-Bus name %s\n", name);
  g_main_loop_quit(((Settingsd*)user_data)->loop);
}

int main(void) {
  GError* error = NULL;
  Settingsd settings = {
      .loop = g_main_loop_new(NULL, FALSE),
      .introspection = g_dbus_node_info_new_for_xml(introspection_xml, NULL),
      .gtk_theme = g_strdup("Adwaita"),
      .icon_theme = g_strdup("Adwaita"),
      .color_scheme = g_strdup("prefer-light"),
      .cursor_theme = g_strdup("Adwaita"),
      .wallpaper = g_strdup(""),
      .active_theme = g_strdup(""),
      .default_output = g_strdup(""),
  };
  if (!database_open(&settings, &error) || !database_load(&settings, &error)) {
    g_printerr("Unable to initialize settings database: %s\n",
               error != NULL ? error->message : "unknown error");
    g_clear_error(&error);
    if (settings.database != NULL) sqlite3_close(settings.database);
    g_free(settings.database_path);
    g_dbus_node_info_unref(settings.introspection);
    g_main_loop_unref(settings.loop);
    g_free(settings.gtk_theme);
    g_free(settings.icon_theme);
    g_free(settings.color_scheme);
    g_free(settings.cursor_theme);
    g_free(settings.wallpaper);
    g_free(settings.active_theme);
    g_free(settings.default_output);
    return 1;
  }
  if (!sync_compatibility(&settings, &error)) {
    g_printerr("Unable to initialize GTK compatibility bridge: %s\n",
               error->message);
    g_clear_error(&error);
    sqlite3_close(settings.database);
    g_free(settings.database_path);
    g_dbus_node_info_unref(settings.introspection);
    g_main_loop_unref(settings.loop);
    g_free(settings.gtk_theme);
    g_free(settings.icon_theme);
    g_free(settings.cursor_theme);
    g_free(settings.wallpaper);
    g_free(settings.active_theme);
    g_free(settings.default_output);
    return 1;
  }
  {
    GSettingsSchemaSource* source = g_settings_schema_source_get_default();
    GSettingsSchema* schema =
        source != NULL ? g_settings_schema_source_lookup(
                             source, "org.gnome.desktop.interface", TRUE)
                       : NULL;
    if (schema != NULL) {
      settings.interface_settings = g_settings_new_full(schema, NULL, NULL);
      if (g_settings_schema_has_key(schema, "gtk-theme"))
        g_signal_connect(settings.interface_settings, "changed::gtk-theme",
                         G_CALLBACK(gsettings_changed), &settings);
      if (g_settings_schema_has_key(schema, "icon-theme"))
        g_signal_connect(settings.interface_settings, "changed::icon-theme",
                         G_CALLBACK(gsettings_changed), &settings);
      if (g_settings_schema_has_key(schema, "cursor-theme"))
        g_signal_connect(settings.interface_settings, "changed::cursor-theme",
                         G_CALLBACK(gsettings_changed), &settings);
      if (g_settings_schema_has_key(schema, "color-scheme"))
        g_signal_connect(settings.interface_settings, "changed::color-scheme",
                         G_CALLBACK(gsettings_changed), &settings);
      /* Arm notifications on this watcher, independently of temporary
       * GSettings objects used by startup compatibility synchronization. */
      const char* watched_keys[] = {"gtk-theme", "icon-theme", "cursor-theme", "color-scheme"};
      for (guint i = 0; i < G_N_ELEMENTS(watched_keys); i++) {
        if (g_settings_schema_has_key(schema, watched_keys[i])) {
          GVariant* initial = g_settings_get_value(settings.interface_settings, watched_keys[i]);
          g_variant_unref(initial);
        }
      }
      g_settings_schema_unref(schema);
    }
  }
  guint owner_id =
      g_bus_own_name(G_BUS_TYPE_SESSION, BUS_NAME, G_BUS_NAME_OWNER_FLAGS_NONE,
                     bus_acquired, NULL, name_lost, &settings, NULL);

  g_main_loop_run(settings.loop);
  g_bus_unown_name(owner_id);
  g_clear_object(&settings.interface_settings);
  g_clear_object(&settings.connection);
  g_dbus_node_info_unref(settings.introspection);
  g_main_loop_unref(settings.loop);
  sqlite3_close(settings.database);
  g_free(settings.database_path);
  g_free(settings.gtk_theme);
  g_free(settings.icon_theme);
  g_free(settings.color_scheme);
  g_free(settings.cursor_theme);
  g_free(settings.wallpaper);
  g_free(settings.active_theme);
  g_free(settings.default_output);
  return 0;
}
