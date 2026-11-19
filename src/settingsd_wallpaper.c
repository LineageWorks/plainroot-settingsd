#include "settingsd_internal.h"

#include <errno.h>
#include <math.h>
#include <string.h>

#define ERROR_INVALID_ARGUMENT "org.plainroot.Settingsd.Error.InvalidArgument"
#define ERROR_CONFLICT "org.plainroot.Settingsd.Error.Conflict"

static char* output_key(const char* prefix, const char* output_name) {
  return g_strdup_printf("%s:%s", prefix, output_name);
}

static gboolean load_key(Settingsd* settings, const char* key,
                         const char* fallback, char** value,
                         GError** error) {
  if (!database_load_value(settings, key, value, error)) return FALSE;
  if (*value == NULL) *value = g_strdup(fallback);
  return *value != NULL;
}

static gboolean valid_color(const char* color) {
  if (color == NULL || strlen(color) != 7 || color[0] != '#') return FALSE;
  for (guint index = 1; index < 7; ++index)
    if (!g_ascii_isxdigit(color[index])) return FALSE;
  return TRUE;
}

static gboolean parse_boolean(const char* value, gboolean* result) {
  if (g_strcmp0(value, "true") == 0 || g_strcmp0(value, "1") == 0) {
    *result = TRUE;
    return TRUE;
  }
  if (g_strcmp0(value, "false") == 0 || g_strcmp0(value, "0") == 0) {
    *result = FALSE;
    return TRUE;
  }
  return FALSE;
}

static gboolean parse_revision(const char* value, guint64* revision) {
  char* end = NULL;
  guint64 parsed;
  errno = 0;
  parsed = g_ascii_strtoull(value, &end, 10);
  if (errno != 0 || end == value || *end != '\0') return FALSE;
  *revision = parsed;
  return TRUE;
}

static gboolean parse_gain(const char* value, double* gain) {
  char* end = NULL;
  double parsed;
  errno = 0;
  parsed = g_ascii_strtod(value, &end);
  if (errno != 0 || end == value || *end != '\0' || !isfinite(parsed) ||
      parsed < 0.0 || parsed > 10.0)
    return FALSE;
  *gain = parsed;
  return TRUE;
}

static gboolean stored_state_error(GError** error, const char* field) {
  g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
              "Stored wallpaper state has an invalid %s", field);
  return FALSE;
}

void settingsd_wallpaper_state_clear(SettingsdWallpaperState* state) {
  if (state == NULL) return;
  g_free(state->image_path);
  g_free(state->solid_color);
  memset(state, 0, sizeof(*state));
}

gboolean settingsd_wallpaper_state_load(Settingsd* settings,
                                        const char* output_name,
                                        SettingsdWallpaperState* state,
                                        GError** error) {
  char* path_key = NULL;
  char* kind_key = NULL;
  char* color_key = NULL;
  char* enabled_key = NULL;
  char* gain_key = NULL;
  char* revision_key = NULL;
  char* kind = NULL;
  char* enabled = NULL;
  char* gain = NULL;
  char* revision = NULL;
  gboolean ok = FALSE;

  if (settings == NULL || output_name == NULL || state == NULL ||
      !valid_output_name(output_name)) {
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                        "Invalid wallpaper state request");
    return FALSE;
  }
  memset(state, 0, sizeof(*state));
  state->audio_gain = 1.0;
  path_key = output_key("WallpaperOutput", output_name);
  kind_key = output_key("WallpaperOutputKind", output_name);
  color_key = output_key("WallpaperOutputColor", output_name);
  enabled_key = output_key("WallpaperOutputAudioReactive", output_name);
  gain_key = output_key("WallpaperOutputAudioGain", output_name);
  revision_key = output_key("WallpaperOutputRevision", output_name);
  if (path_key == NULL || kind_key == NULL || color_key == NULL ||
      enabled_key == NULL || gain_key == NULL || revision_key == NULL) {
    g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_NOMEM,
                        "Unable to allocate wallpaper state keys");
    goto done;
  }
  if (!load_key(settings, path_key, "", &state->image_path, error) ||
      !load_key(settings, color_key, "", &state->solid_color, error) ||
      !load_key(settings, enabled_key, "false", &enabled, error) ||
      !load_key(settings, gain_key, "1", &gain, error) ||
      !load_key(settings, revision_key, "0", &revision, error) ||
      !database_load_value(settings, kind_key, &kind, error))
    goto done;

  if (kind == NULL) {
    state->assignment_kind = state->image_path[0] != '\0'
        ? SETTINGSD_WALLPAPER_IMAGE : SETTINGSD_WALLPAPER_NONE;
  } else if (g_strcmp0(kind, "none") == 0) {
    state->assignment_kind = SETTINGSD_WALLPAPER_NONE;
  } else if (g_strcmp0(kind, "image") == 0) {
    state->assignment_kind = SETTINGSD_WALLPAPER_IMAGE;
  } else if (g_strcmp0(kind, "solid") == 0) {
    state->assignment_kind = SETTINGSD_WALLPAPER_SOLID;
  } else {
    stored_state_error(error, "assignment kind");
    goto done;
  }
  if (state->assignment_kind == SETTINGSD_WALLPAPER_NONE &&
      (state->image_path[0] != '\0' || state->solid_color[0] != '\0')) {
    stored_state_error(error, "none assignment");
    goto done;
  }
  if (state->assignment_kind == SETTINGSD_WALLPAPER_IMAGE &&
      (state->image_path[0] == '\0' || !g_path_is_absolute(state->image_path) ||
       state->solid_color[0] != '\0')) {
    stored_state_error(error, "image assignment");
    goto done;
  }
  if (state->assignment_kind == SETTINGSD_WALLPAPER_SOLID &&
      (state->image_path[0] != '\0' || !valid_color(state->solid_color))) {
    stored_state_error(error, "solid-color assignment");
    goto done;
  }
  if (!parse_boolean(enabled, &state->audio_reactive_enabled)) {
    stored_state_error(error, "audio-reactive flag");
    goto done;
  }
  if (!parse_gain(gain, &state->audio_gain)) {
    stored_state_error(error, "audio gain");
    goto done;
  }
  if (!parse_revision(revision, &state->revision)) {
    stored_state_error(error, "revision");
    goto done;
  }
  ok = TRUE;

done:
  g_free(path_key);
  g_free(kind_key);
  g_free(color_key);
  g_free(enabled_key);
  g_free(gain_key);
  g_free(revision_key);
  g_free(kind);
  g_free(enabled);
  g_free(gain);
  g_free(revision);
  if (!ok) settingsd_wallpaper_state_clear(state);
  return ok;
}

static gboolean state_equal(const SettingsdWallpaperState* left,
                            const SettingsdWallpaperState* right) {
  return left->assignment_kind == right->assignment_kind &&
         left->audio_reactive_enabled == right->audio_reactive_enabled &&
         left->audio_gain == right->audio_gain &&
         g_strcmp0(left->image_path, right->image_path) == 0 &&
         g_strcmp0(left->solid_color, right->solid_color) == 0;
}

gboolean settingsd_wallpaper_state_store_in_transaction(
    Settingsd* settings, const char* output_name,
    const SettingsdWallpaperState* current, SettingsdWallpaperState* next,
    gboolean* changed, GError** error) {
  char* keys[6] = {NULL};
  char gain_text[G_ASCII_DTOSTR_BUF_SIZE];
  char* revision_text = NULL;
  const char* kind_text;
  const char* enabled_text;
  guint64 revision;
  gboolean ok = FALSE;

  if (changed != NULL) *changed = FALSE;
  if (settings == NULL || !valid_output_name(output_name) ||
      current == NULL || next == NULL || next->image_path == NULL ||
      next->solid_color == NULL || next->assignment_kind >
          SETTINGSD_WALLPAPER_SOLID || !isfinite(next->audio_gain) ||
      next->audio_gain < 0.0 || next->audio_gain > 10.0) {
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                        "Invalid wallpaper state update");
    return FALSE;
  }
  if (state_equal(current, next)) {
    next->revision = current->revision;
    return TRUE;
  }
  if (current->revision == G_MAXUINT64) {
    g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
                        "Wallpaper state revision is exhausted");
    return FALSE;
  }
  if ((next->assignment_kind == SETTINGSD_WALLPAPER_NONE &&
       (next->image_path[0] != '\0' || next->solid_color[0] != '\0')) ||
      (next->assignment_kind == SETTINGSD_WALLPAPER_IMAGE &&
       (next->image_path[0] == '\0' ||
        !g_path_is_absolute(next->image_path) || next->solid_color[0] != '\0')) ||
      (next->assignment_kind == SETTINGSD_WALLPAPER_SOLID &&
       (next->image_path[0] != '\0' || !valid_color(next->solid_color)))) {
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                        "Wallpaper assignment fields are inconsistent");
    return FALSE;
  }

  revision = current->revision + 1;
  kind_text = next->assignment_kind == SETTINGSD_WALLPAPER_NONE ? "none" :
      next->assignment_kind == SETTINGSD_WALLPAPER_IMAGE ? "image" : "solid";
  enabled_text = next->audio_reactive_enabled ? "true" : "false";
  g_ascii_dtostr(gain_text, sizeof(gain_text), next->audio_gain);
  revision_text = g_strdup_printf("%" G_GUINT64_FORMAT, revision);
  keys[0] = output_key("WallpaperOutput", output_name);
  keys[1] = output_key("WallpaperOutputKind", output_name);
  keys[2] = output_key("WallpaperOutputColor", output_name);
  keys[3] = output_key("WallpaperOutputAudioReactive", output_name);
  keys[4] = output_key("WallpaperOutputAudioGain", output_name);
  keys[5] = output_key("WallpaperOutputRevision", output_name);
  for (guint index = 0; index < G_N_ELEMENTS(keys); ++index) {
    if (keys[index] == NULL) {
      g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_NOMEM,
                          "Unable to allocate wallpaper state keys");
      goto done;
    }
  }
  if (!database_save(settings, keys[0], next->image_path, error) ||
      !database_save(settings, keys[1], kind_text, error) ||
      !database_save(settings, keys[2], next->solid_color, error) ||
      !database_save(settings, keys[3], enabled_text, error) ||
      !database_save(settings, keys[4], gain_text, error) ||
      !database_save(settings, keys[5], revision_text, error))
    goto done;
  next->revision = revision;
  if (changed != NULL) *changed = TRUE;
  ok = TRUE;

done:
  for (guint index = 0; index < G_N_ELEMENTS(keys); ++index)
    g_free(keys[index]);
  g_free(revision_text);
  return ok;
}

void emit_wallpaper_state_changed(GDBusConnection* connection,
                                  const char* output_name,
                                  guint64 revision) {
  g_dbus_connection_emit_signal(
      connection, NULL, "/org/plainroot/Settingsd", "org.plainroot.Settingsd",
      "WallpaperStateChanged", g_variant_new("(st)", output_name, revision),
      NULL);
}

static void return_dbus_error(GDBusMethodInvocation* invocation,
                              const char* name, const char* message) {
  g_dbus_method_invocation_return_dbus_error(invocation, name, message);
}

static gboolean db_begin(Settingsd* settings, GDBusMethodInvocation* invocation) {
  if (sqlite3_exec(settings->database, "BEGIN IMMEDIATE", NULL, NULL, NULL) ==
      SQLITE_OK)
    return TRUE;
  GError* error = NULL;
  database_error(&error, settings->database,
                 "Beginning wallpaper state transaction");
  return_settings_error(invocation, error);
  g_clear_error(&error);
  return FALSE;
}

static gboolean db_commit(Settingsd* settings,
                          GDBusMethodInvocation* invocation) {
  if (sqlite3_exec(settings->database, "COMMIT", NULL, NULL, NULL) ==
      SQLITE_OK)
    return TRUE;
  GError* error = NULL;
  database_error(&error, settings->database,
                 "Committing wallpaper state transaction");
  sqlite3_exec(settings->database, "ROLLBACK", NULL, NULL, NULL);
  return_settings_error(invocation, error);
  g_clear_error(&error);
  return FALSE;
}

static gboolean authorize_method(GDBusConnection* connection,
                                 const char* sender,
                                 GDBusMethodInvocation* invocation) {
  GError* error = NULL;
  if (authorize_write(connection, sender, &error)) return TRUE;
  return_settings_error(invocation, error);
  g_clear_error(&error);
  return FALSE;
}

static gboolean state_path_changed(const SettingsdWallpaperState* before,
                                   const SettingsdWallpaperState* after) {
  return g_strcmp0(before->image_path, after->image_path) != 0;
}

static void emit_state_changes(GDBusConnection* connection,
                               const char* output_name,
                               const SettingsdWallpaperState* before,
                               const SettingsdWallpaperState* after,
                               gboolean changed) {
  if (!changed) return;
  if (state_path_changed(before, after))
    emit_wallpaper_for_output_changed(connection, output_name,
                                      after->image_path);
  emit_wallpaper_state_changed(connection, output_name, after->revision);
}

static gboolean handle_get_legacy(Settingsd* settings,
                                  GVariant* parameters,
                                  GDBusMethodInvocation* invocation) {
  const char* output_name = NULL;
  SettingsdWallpaperState state = {0};
  GError* error = NULL;
  g_variant_get(parameters, "(&s)", &output_name);
  if (!settingsd_wallpaper_state_load(settings, output_name, &state, &error)) {
    return_settings_error(invocation, error);
    g_clear_error(&error);
    return TRUE;
  }
  g_dbus_method_invocation_return_value(
      invocation, g_variant_new("(s)", state.image_path));
  settingsd_wallpaper_state_clear(&state);
  return TRUE;
}

static gboolean handle_set_legacy(GDBusConnection* connection,
                                  const char* sender, Settingsd* settings,
                                  GVariant* parameters,
                                  GDBusMethodInvocation* invocation) {
  const char* output_name = NULL;
  const char* image_path = NULL;
  SettingsdWallpaperState current = {0};
  SettingsdWallpaperState next = {0};
  GError* error = NULL;
  gboolean changed = FALSE;
  gboolean ok = FALSE;

  g_variant_get(parameters, "(&s&s)", &output_name, &image_path);
  if (!valid_output_name(output_name) || image_path == NULL ||
      (*image_path != '\0' && !g_path_is_absolute(image_path))) {
    return_dbus_error(
        invocation, ERROR_INVALID_ARGUMENT,
        "Output names must be stable identifiers and wallpaper paths must be absolute");
    return TRUE;
  }
  if (!authorize_method(connection, sender, invocation)) return TRUE;
  if (!db_begin(settings, invocation)) return TRUE;
  if (!settingsd_wallpaper_state_load(settings, output_name, &current, &error))
    goto failed;
  next = current;
  next.image_path = g_strdup(image_path);
  next.solid_color = g_strdup("");
  next.assignment_kind = image_path[0] == '\0'
      ? SETTINGSD_WALLPAPER_NONE : SETTINGSD_WALLPAPER_IMAGE;
  if (!settingsd_wallpaper_state_store_in_transaction(
          settings, output_name, &current, &next, &changed, &error))
    goto failed;
  if (!db_commit(settings, invocation)) goto done;
  emit_state_changes(connection, output_name, &current, &next, changed);
  ok = TRUE;
  goto done;

failed:
  sqlite3_exec(settings->database, "ROLLBACK", NULL, NULL, NULL);
  return_settings_error(invocation, error);
  g_clear_error(&error);
done:
  settingsd_wallpaper_state_clear(&current);
  settingsd_wallpaper_state_clear(&next);
  if (ok) g_dbus_method_invocation_return_value(invocation, NULL);
  return TRUE;
}

static gboolean handle_get_state(Settingsd* settings, GVariant* parameters,
                                 GDBusMethodInvocation* invocation) {
  const char* output_name = NULL;
  SettingsdWallpaperState state = {0};
  GError* error = NULL;
  g_variant_get(parameters, "(&s)", &output_name);
  if (!settingsd_wallpaper_state_load(settings, output_name, &state, &error)) {
    return_settings_error(invocation, error);
    g_clear_error(&error);
    return TRUE;
  }
  g_dbus_method_invocation_return_value(
      invocation,
      g_variant_new("(tubdss)", state.revision, state.assignment_kind,
                    state.audio_reactive_enabled, state.audio_gain,
                    state.image_path, state.solid_color));
  settingsd_wallpaper_state_clear(&state);
  return TRUE;
}

static gboolean handle_apply_state(GDBusConnection* connection,
                                   const char* sender, Settingsd* settings,
                                   GVariant* parameters,
                                   GDBusMethodInvocation* invocation) {
  const char* output_name = NULL;
  const char* image_path = NULL;
  const char* solid_color = NULL;
  guint64 expected_revision = 0;
  guint32 assignment_kind = 0;
  gboolean audio_reactive_enabled = FALSE;
  double audio_gain = 1.0;
  SettingsdWallpaperState current = {0};
  SettingsdWallpaperState next = {0};
  GError* error = NULL;
  gboolean changed = FALSE;
  gboolean ok = FALSE;

  g_variant_get(parameters, "(&stubd&s&s)", &output_name,
                &expected_revision, &assignment_kind,
                &audio_reactive_enabled, &audio_gain, &image_path,
                &solid_color);
  if (!valid_output_name(output_name) || assignment_kind >
          SETTINGSD_WALLPAPER_SOLID || !isfinite(audio_gain) ||
      audio_gain < 0.0 || audio_gain > 10.0 || image_path == NULL ||
      solid_color == NULL ||
      (assignment_kind == SETTINGSD_WALLPAPER_NONE &&
       (image_path[0] != '\0' || solid_color[0] != '\0')) ||
      (assignment_kind == SETTINGSD_WALLPAPER_IMAGE &&
       (image_path[0] == '\0' || !g_path_is_absolute(image_path) ||
        solid_color[0] != '\0')) ||
      (assignment_kind == SETTINGSD_WALLPAPER_SOLID &&
       (image_path[0] != '\0' || !valid_color(solid_color)))) {
    return_dbus_error(invocation, ERROR_INVALID_ARGUMENT,
                      "Invalid wallpaper state values");
    return TRUE;
  }
  if (!authorize_method(connection, sender, invocation)) return TRUE;
  if (!db_begin(settings, invocation)) return TRUE;
  if (!settingsd_wallpaper_state_load(settings, output_name, &current, &error))
    goto failed;
  if (current.revision != expected_revision) {
    sqlite3_exec(settings->database, "ROLLBACK", NULL, NULL, NULL);
    return_dbus_error(invocation, ERROR_CONFLICT,
                      "Wallpaper state changed while the update was being prepared");
    goto done;
  }
  next = current;
  next.assignment_kind = assignment_kind;
  next.audio_reactive_enabled = audio_reactive_enabled;
  next.audio_gain = audio_gain;
  next.image_path = g_strdup(image_path);
  next.solid_color = assignment_kind == SETTINGSD_WALLPAPER_SOLID
      ? g_ascii_strup(solid_color, -1) : g_strdup("");
  if (!settingsd_wallpaper_state_store_in_transaction(
          settings, output_name, &current, &next, &changed, &error))
    goto failed;
  if (!db_commit(settings, invocation)) goto done;
  emit_state_changes(connection, output_name, &current, &next, changed);
  ok = TRUE;
  goto done;

failed:
  sqlite3_exec(settings->database, "ROLLBACK", NULL, NULL, NULL);
  return_settings_error(invocation, error);
  g_clear_error(&error);
done:
  if (ok)
    g_dbus_method_invocation_return_value(
        invocation, g_variant_new("(t)", next.revision));
  settingsd_wallpaper_state_clear(&current);
  settingsd_wallpaper_state_clear(&next);
  return TRUE;
}

gboolean settingsd_wallpaper_method_call(
    GDBusConnection* connection, const char* sender, const char* method_name,
    GVariant* parameters, GDBusMethodInvocation* invocation,
    Settingsd* settings) {
  if (g_strcmp0(method_name, "GetWallpaperForOutput") == 0)
    return handle_get_legacy(settings, parameters, invocation);
  if (g_strcmp0(method_name, "SetWallpaperForOutput") == 0)
    return handle_set_legacy(connection, sender, settings, parameters,
                             invocation);
  if (g_strcmp0(method_name, "GetWallpaperState") == 0)
    return handle_get_state(settings, parameters, invocation);
  if (g_strcmp0(method_name, "ApplyWallpaperState") == 0)
    return handle_apply_state(connection, sender, settings, parameters,
                              invocation);
  return FALSE;
}
