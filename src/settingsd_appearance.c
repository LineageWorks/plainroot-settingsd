#include "settingsd_internal.h"

#include <string.h>

#define ERROR_INVALID_ARGUMENT "org.plainroot.Settingsd.Error.InvalidArgument"
#define ERROR_CONFLICT "org.plainroot.Settingsd.Error.Conflict"

static char* output_wallpaper_key(const char* output_name) {
  return g_strdup_printf("WallpaperOutput:%s", output_name);
}

static gboolean apply_appearance_values(Settingsd* settings,
                                        const char* active_theme,
                                        const char* gtk_theme,
                                        const char* color_scheme,
                                        const char* output_name,
                                        const char* wallpaper_path,
                                        GError** error) {
  char* previous_active = g_strdup(settings->active_theme);
  char* previous_gtk = g_strdup(settings->gtk_theme);
  char* previous_scheme = g_strdup(settings->color_scheme);
  char* wallpaper_key = NULL;
  gboolean compatibility_written = FALSE;
  int status;

  status = sqlite3_exec(settings->database, "BEGIN IMMEDIATE", NULL, NULL,
                        NULL);
  if (status != SQLITE_OK) {
    database_error(error, settings->database,
                   "Beginning appearance settings transaction");
    goto failed;
  }
  if (!database_save(settings, "ActiveTheme", active_theme, error) ||
      !database_save(settings, "GtkTheme", gtk_theme, error) ||
      !database_save(settings, "ColorScheme", color_scheme, error))
    goto rollback;
  if (output_name[0] != '\0') {
    wallpaper_key = output_wallpaper_key(output_name);
    if (!database_save(settings, wallpaper_key, wallpaper_path, error))
      goto rollback;
  }

  set_property_value(settings, "ActiveTheme", active_theme);
  set_property_value(settings, "GtkTheme", gtk_theme);
  set_property_value(settings, "ColorScheme", color_scheme);
  if (!write_compatibility_files(settings, error)) goto restore;
  compatibility_written = TRUE;

  status = sqlite3_exec(settings->database, "COMMIT", NULL, NULL, NULL);
  if (status != SQLITE_OK) {
    database_error(error, settings->database,
                   "Committing appearance settings transaction");
    goto restore;
  }
  update_gsettings(settings);
  g_free(previous_active);
  g_free(previous_gtk);
  g_free(previous_scheme);
  g_free(wallpaper_key);
  return TRUE;

restore:
  set_property_value(settings, "ActiveTheme", previous_active);
  set_property_value(settings, "GtkTheme", previous_gtk);
  set_property_value(settings, "ColorScheme", previous_scheme);
  if (compatibility_written) {
    GError* restore_error = NULL;
    if (!write_compatibility_files(settings, &restore_error)) {
      if (error != NULL && *error != NULL)
        g_prefix_error(error, "Compatibility rollback failed (%s); ",
                       restore_error->message);
      g_clear_error(&restore_error);
    }
  }
rollback:
  sqlite3_exec(settings->database, "ROLLBACK", NULL, NULL, NULL);
failed:
  g_free(previous_active);
  g_free(previous_gtk);
  g_free(previous_scheme);
  g_free(wallpaper_key);
  return FALSE;
}

static gboolean handle_snapshot(GDBusMethodInvocation* invocation,
                                GVariant* parameters, Settingsd* settings) {
  const char* output_name;
  char* wallpaper = NULL;
  GError* error = NULL;
  g_variant_get(parameters, "(&s)", &output_name);
  if (*output_name != '\0' && !valid_output_name(output_name)) {
    g_dbus_method_invocation_return_dbus_error(
        invocation, ERROR_INVALID_ARGUMENT, "Invalid output name");
    return TRUE;
  }
  if (*output_name != '\0') {
    char* key = output_wallpaper_key(output_name);
    if (!database_load_value(settings, key, &wallpaper, &error)) {
      g_free(key);
      return_settings_error(invocation, error);
      g_clear_error(&error);
      return TRUE;
    }
    g_free(key);
  }
  g_dbus_method_invocation_return_value(
      invocation, g_variant_new("(ssss)", settings->active_theme,
                                settings->gtk_theme, settings->color_scheme,
                                wallpaper == NULL ? "" : wallpaper));
  g_free(wallpaper);
  return TRUE;
}

static gboolean handle_apply(GDBusConnection* connection, const char* sender,
                             GVariant* parameters,
                             GDBusMethodInvocation* invocation,
                             Settingsd* settings) {
  const char* expected_active;
  const char* expected_gtk;
  const char* expected_scheme;
  const char* expected_wallpaper;
  const char* active;
  const char* gtk;
  const char* scheme;
  const char* output_name;
  const char* wallpaper_path;
  char* current_wallpaper = NULL;
  char* wallpaper_key = NULL;
  GError* error = NULL;

  g_variant_get(parameters, "(&s&s&s&s&s&s&s&s&s)",
                &expected_active, &expected_gtk, &expected_scheme,
                &expected_wallpaper, &active, &gtk, &scheme, &output_name,
                &wallpaper_path);
  if (!validate_value("ActiveTheme", active, &error) ||
      !validate_value("GtkTheme", gtk, &error) ||
      !validate_value("ColorScheme", scheme, &error) ||
      (*output_name != '\0' && !valid_output_name(output_name)) ||
      (*output_name == '\0' &&
       (*wallpaper_path != '\0' || *expected_wallpaper != '\0')) ||
      (*output_name != '\0' && *wallpaper_path != '\0' &&
       !g_path_is_absolute(wallpaper_path)) ||
      (*expected_wallpaper != '\0' &&
       !g_path_is_absolute(expected_wallpaper))) {
    if (error == NULL)
      g_set_error(&error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                  "Invalid wallpaper assignment");
    return_settings_error(invocation, error);
    g_clear_error(&error);
    return TRUE;
  }
  if (!authorize_write(connection, sender, &error)) {
    return_settings_error(invocation, error);
    g_clear_error(&error);
    return TRUE;
  }
  if (*output_name != '\0') {
    wallpaper_key = output_wallpaper_key(output_name);
    if (!database_load_value(settings, wallpaper_key, &current_wallpaper,
                             &error)) {
      g_free(wallpaper_key);
      return_settings_error(invocation, error);
      g_clear_error(&error);
      return TRUE;
    }
  }
  if (g_strcmp0(settings->active_theme, expected_active) != 0 ||
      g_strcmp0(settings->gtk_theme, expected_gtk) != 0 ||
      g_strcmp0(settings->color_scheme, expected_scheme) != 0 ||
      g_strcmp0(current_wallpaper == NULL ? "" : current_wallpaper,
                expected_wallpaper) != 0) {
    g_free(wallpaper_key);
    g_free(current_wallpaper);
    g_dbus_method_invocation_return_dbus_error(
        invocation, ERROR_CONFLICT,
        "Appearance changed while this apply was being prepared");
    return TRUE;
  }

  const gboolean active_changed =
      g_strcmp0(settings->active_theme, active) != 0;
  const gboolean gtk_changed = g_strcmp0(settings->gtk_theme, gtk) != 0;
  const gboolean scheme_changed =
      g_strcmp0(settings->color_scheme, scheme) != 0;
  const gboolean wallpaper_changed = *output_name != '\0' &&
      g_strcmp0(current_wallpaper == NULL ? "" : current_wallpaper,
                wallpaper_path) != 0;
  if (!apply_appearance_values(settings, active, gtk, scheme, output_name,
                               wallpaper_path, &error)) {
    g_free(wallpaper_key);
    g_free(current_wallpaper);
    return_settings_error(invocation, error);
    g_clear_error(&error);
    return TRUE;
  }
  if (active_changed)
    emit_property_changed(connection, "ActiveTheme", active);
  if (gtk_changed) emit_property_changed(connection, "GtkTheme", gtk);
  if (scheme_changed)
    emit_property_changed(connection, "ColorScheme", scheme);
  if (wallpaper_changed)
    emit_wallpaper_for_output_changed(connection, output_name, wallpaper_path);
  g_free(wallpaper_key);
  g_free(current_wallpaper);
  g_dbus_method_invocation_return_value(invocation, NULL);
  return TRUE;
}

gboolean settingsd_appearance_method_call(
    GDBusConnection* connection, const char* sender, const char* method_name,
    GVariant* parameters, GDBusMethodInvocation* invocation,
    Settingsd* settings) {
  if (g_strcmp0(method_name, "GetAppearanceSnapshot") == 0)
    return handle_snapshot(invocation, parameters, settings);
  if (g_strcmp0(method_name, "ApplyAppearance") == 0)
    return handle_apply(connection, sender, parameters, invocation, settings);
  return FALSE;
}
