#include "settingsd_internal.h"

#include <errno.h>
#include <math.h>
#include <string.h>

#define ERROR_INVALID_ARGUMENT "org.plainroot.Settingsd.Error.InvalidArgument"
#define ERROR_CONFLICT "org.plainroot.Settingsd.Error.Conflict"

enum {
  VISUALIZER_SOURCE_DEFAULT_OUTPUT_MONITOR = 0,
  VISUALIZER_SOURCE_INPUT_NODE = 1,
  VISUALIZER_SOURCE_OUTPUT_MONITOR_NODE = 2,
  VISUALIZER_VIEW_BARS = 0,
  VISUALIZER_VIEW_WAVE = 1,
  VISUALIZER_VIEW_WAVE_LINE = 2,
  VISUALIZER_VIEW_SPECTRUM_WAVES = 3,
  VISUALIZER_FIELD_ENABLED = 1u << 0,
  VISUALIZER_FIELD_OUTPUT = 1u << 1,
  VISUALIZER_FIELD_SOURCE = 1u << 2,
  VISUALIZER_FIELD_VIEW = 1u << 3,
  VISUALIZER_FIELD_GAIN = 1u << 4,
  VISUALIZER_FIELD_ACCENT_COLOR = 1u << 5,
  VISUALIZER_FIELD_BAR_COUNT = 1u << 6,
  VISUALIZER_FIELD_ALL = (1u << 7) - 1u,
};

typedef struct {
  guint64 revision;
  gboolean enabled;
  char* output_name;
  guint32 source_kind;
  char* source_node_name;
  guint32 view;
  double gain;
  char* accent_color;
  guint32 bar_count;
} VisualizerState;

static char* setting_key(const char* suffix) {
  return g_strdup_printf("Visualizer:%s", suffix);
}

static gboolean load_value(Settingsd* settings, const char* key,
                           const char* fallback, char** value,
                           GError** error) {
  if (!database_load_value(settings, key, value, error)) return FALSE;
  if (*value == NULL) *value = g_strdup(fallback);
  return *value != NULL;
}

static gboolean parse_uint32(const char* value, guint32* result) {
  char* end = NULL;
  guint64 parsed;
  errno = 0;
  parsed = g_ascii_strtoull(value, &end, 10);
  if (errno != 0 || end == value || *end != '\0' || parsed > G_MAXUINT32)
    return FALSE;
  *result = (guint32)parsed;
  return TRUE;
}

static gboolean parse_revision(const char* value, guint64* result) {
  char* end = NULL;
  guint64 parsed;
  errno = 0;
  parsed = g_ascii_strtoull(value, &end, 10);
  if (errno != 0 || end == value || *end != '\0') return FALSE;
  *result = parsed;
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

static gboolean parse_gain(const char* value, double* result) {
  char* end = NULL;
  double parsed;
  errno = 0;
  parsed = g_ascii_strtod(value, &end);
  if (errno != 0 || end == value || *end != '\0' || !isfinite(parsed) ||
      parsed < 0.0 || parsed > 10.0)
    return FALSE;
  *result = parsed;
  return TRUE;
}

static gboolean valid_color(const char* color) {
  if (color == NULL || color[0] == '\0') return TRUE;
  if (strlen(color) != 7 || color[0] != '#') return FALSE;
  for (guint index = 1; index < 7; ++index)
    if (!g_ascii_isxdigit(color[index])) return FALSE;
  return TRUE;
}

static gboolean valid_node_name(const char* value) {
  if (value == NULL || value[0] == '\0' || strlen(value) > 255 ||
      !g_utf8_validate(value, -1, NULL))
    return FALSE;
  for (const char* cursor = value; *cursor != '\0';
       cursor = g_utf8_next_char(cursor)) {
    if (g_unichar_iscntrl(g_utf8_get_char(cursor))) return FALSE;
  }
  return TRUE;
}

static gboolean valid_state(const VisualizerState* state) {
  if (state == NULL || (state->enabled != FALSE && state->enabled != TRUE) ||
      state->output_name == NULL || state->source_node_name == NULL ||
      state->accent_color == NULL ||
      (state->output_name[0] != '\0' &&
       !valid_output_name(state->output_name)) ||
      state->source_kind > VISUALIZER_SOURCE_OUTPUT_MONITOR_NODE ||
      state->view > VISUALIZER_VIEW_SPECTRUM_WAVES ||
      !isfinite(state->gain) || state->gain < 0.0 || state->gain > 10.0 ||
      !valid_color(state->accent_color) || state->bar_count < 1 ||
      state->bar_count > 1024)
    return FALSE;
  if (state->source_kind == VISUALIZER_SOURCE_DEFAULT_OUTPUT_MONITOR)
    return state->source_node_name[0] == '\0';
  return valid_node_name(state->source_node_name);
}

static void state_clear(VisualizerState* state) {
  if (state == NULL) return;
  g_free(state->output_name);
  g_free(state->source_node_name);
  g_free(state->accent_color);
  memset(state, 0, sizeof(*state));
}

static gboolean state_copy(const VisualizerState* source,
                           VisualizerState* destination) {
  *destination = *source;
  destination->output_name = g_strdup(source->output_name);
  destination->source_node_name = g_strdup(source->source_node_name);
  destination->accent_color = g_strdup(source->accent_color);
  if (destination->output_name == NULL ||
      destination->source_node_name == NULL ||
      destination->accent_color == NULL) {
    state_clear(destination);
    return FALSE;
  }
  return TRUE;
}

static gboolean state_load(Settingsd* settings, VisualizerState* state,
                           GError** error) {
  char* keys[9] = {NULL};
  char* revision = NULL;
  char* values[8] = {NULL};
  const char* suffixes[] = {
      "Revision", "Enabled", "Output", "SourceKind", "SourceNode",
      "View", "Gain", "AccentColor", "BarCount"};
  const char* defaults[] = {
      "0", "false", "", "0", "", "0", "1", "", "24"};
  gboolean ok = FALSE;

  memset(state, 0, sizeof(*state));
  for (guint index = 0; index < G_N_ELEMENTS(keys); ++index) {
    keys[index] = setting_key(suffixes[index]);
    if (keys[index] == NULL) {
      g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_NOMEM,
                          "Unable to allocate visualizer setting keys");
      goto done;
    }
  }
  for (guint index = 0; index < G_N_ELEMENTS(values); ++index) {
    if (!load_value(settings, keys[index + 1], defaults[index + 1],
                    &values[index], error))
      goto done;
  }
  if (!load_value(settings, keys[0], defaults[0], &revision, error))
    goto done;
  if (!parse_revision(revision, &state->revision) ||
      !parse_boolean(values[0], &state->enabled) ||
      !parse_uint32(values[2], &state->source_kind) ||
      !parse_uint32(values[4], &state->view) ||
      !parse_gain(values[5], &state->gain) ||
      !parse_uint32(values[7], &state->bar_count)) {
    g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
                        "Stored visualizer state contains an invalid value");
    goto done;
  }
  state->output_name = values[1];
  values[1] = NULL;
  state->source_node_name = values[3];
  values[3] = NULL;
  state->accent_color = values[6];
  values[6] = NULL;
  if (!valid_state(state)) {
    g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
                        "Stored visualizer state violates its schema");
    goto done;
  }
  ok = TRUE;

done:
  if (!ok) state_clear(state);
  for (guint index = 0; index < G_N_ELEMENTS(keys); ++index)
    g_free(keys[index]);
  for (guint index = 0; index < G_N_ELEMENTS(values); ++index)
    g_free(values[index]);
  g_free(revision);
  return ok;
}

static gboolean state_equal(const VisualizerState* left,
                            const VisualizerState* right) {
  return left->enabled == right->enabled &&
      g_strcmp0(left->output_name, right->output_name) == 0 &&
      left->source_kind == right->source_kind &&
      g_strcmp0(left->source_node_name, right->source_node_name) == 0 &&
      left->view == right->view && left->gain == right->gain &&
      g_strcmp0(left->accent_color, right->accent_color) == 0 &&
      left->bar_count == right->bar_count;
}

static gboolean state_store(Settingsd* settings, VisualizerState* next,
                            const VisualizerState* current, GError** error) {
  const char* suffixes[] = {
      "Enabled", "Output", "SourceKind", "SourceNode", "View", "Gain",
      "AccentColor", "BarCount", "Revision"};
  char* keys[G_N_ELEMENTS(suffixes)] = {NULL};
  char enabled_text[6];
  char source_kind_text[16];
  char view_text[16];
  char gain_text[G_ASCII_DTOSTR_BUF_SIZE];
  char bar_count_text[16];
  char* revision_text = NULL;
  const char* enabled_value = next->enabled ? "true" : "false";
  gboolean ok = FALSE;

  if (!valid_state(next)) {
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                        "Invalid visualizer state update");
    return FALSE;
  }
  if (state_equal(current, next)) {
    next->revision = current->revision;
    return TRUE;
  }
  if (current->revision == G_MAXUINT64) {
    g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_FAILED,
                        "Visualizer state revision is exhausted");
    return FALSE;
  }
  next->revision = current->revision + 1;
  g_snprintf(enabled_text, sizeof(enabled_text), "%s", enabled_value);
  g_snprintf(source_kind_text, sizeof(source_kind_text), "%u",
             next->source_kind);
  g_snprintf(view_text, sizeof(view_text), "%u", next->view);
  g_ascii_dtostr(gain_text, sizeof(gain_text), next->gain);
  g_snprintf(bar_count_text, sizeof(bar_count_text), "%u", next->bar_count);
  revision_text = g_strdup_printf("%" G_GUINT64_FORMAT, next->revision);
  if (revision_text == NULL) {
    g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_NOMEM,
                        "Unable to allocate visualizer state revision");
    goto done;
  }
  for (guint index = 0; index < G_N_ELEMENTS(keys); ++index) {
    keys[index] = setting_key(suffixes[index]);
    if (keys[index] == NULL) {
      g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_NOMEM,
                          "Unable to allocate visualizer setting keys");
      goto done;
    }
  }
  if (!database_save(settings, keys[0], enabled_text, error) ||
      !database_save(settings, keys[1], next->output_name, error) ||
      !database_save(settings, keys[2], source_kind_text, error) ||
      !database_save(settings, keys[3], next->source_node_name, error) ||
      !database_save(settings, keys[4], view_text, error) ||
      !database_save(settings, keys[5], gain_text, error) ||
      !database_save(settings, keys[6], next->accent_color, error) ||
      !database_save(settings, keys[7], bar_count_text, error) ||
      !database_save(settings, keys[8], revision_text, error))
    goto done;
  ok = TRUE;

done:
  for (guint index = 0; index < G_N_ELEMENTS(keys); ++index)
    g_free(keys[index]);
  g_free(revision_text);
  return ok;
}

static gboolean begin_transaction(Settingsd* settings,
                                   GDBusMethodInvocation* invocation) {
  if (sqlite3_exec(settings->database, "BEGIN IMMEDIATE", NULL, NULL, NULL) ==
      SQLITE_OK)
    return TRUE;
  GError* error = NULL;
  database_error(&error, settings->database,
                 "Beginning visualizer state transaction");
  return_settings_error(invocation, error);
  g_clear_error(&error);
  return FALSE;
}

static gboolean commit_transaction(Settingsd* settings,
                                   GDBusMethodInvocation* invocation) {
  if (sqlite3_exec(settings->database, "COMMIT", NULL, NULL, NULL) ==
      SQLITE_OK)
    return TRUE;
  GError* error = NULL;
  database_error(&error, settings->database,
                 "Committing visualizer state transaction");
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

static gboolean valid_input_update(guint32 field_mask, gboolean enabled,
                                   const char* output_name,
                                   guint32 source_kind,
                                   const char* source_node_name,
                                   guint32 view, double gain,
                                   const char* accent_color,
                                   guint32 bar_count) {
  if (field_mask == 0 || (field_mask & ~VISUALIZER_FIELD_ALL) != 0)
    return FALSE;
  if ((field_mask & VISUALIZER_FIELD_ENABLED) != 0 &&
      enabled != FALSE && enabled != TRUE)
    return FALSE;
  if ((field_mask & VISUALIZER_FIELD_OUTPUT) != 0 &&
      (output_name == NULL || (output_name[0] != '\0' &&
                               !valid_output_name(output_name))))
    return FALSE;
  if ((field_mask & VISUALIZER_FIELD_SOURCE) != 0 &&
      (source_node_name == NULL ||
       source_kind > VISUALIZER_SOURCE_OUTPUT_MONITOR_NODE ||
       (source_kind == VISUALIZER_SOURCE_DEFAULT_OUTPUT_MONITOR
            ? source_node_name[0] != '\0'
            : !valid_node_name(source_node_name))))
    return FALSE;
  if ((field_mask & VISUALIZER_FIELD_VIEW) != 0 &&
      view > VISUALIZER_VIEW_SPECTRUM_WAVES)
    return FALSE;
  if ((field_mask & VISUALIZER_FIELD_GAIN) != 0 &&
      (!isfinite(gain) || gain < 0.0 || gain > 10.0))
    return FALSE;
  if ((field_mask & VISUALIZER_FIELD_ACCENT_COLOR) != 0 &&
      !valid_color(accent_color))
    return FALSE;
  if ((field_mask & VISUALIZER_FIELD_BAR_COUNT) != 0 &&
      (bar_count < 1 || bar_count > 1024))
    return FALSE;
  return TRUE;
}

static void emit_visualizer_state_changed(GDBusConnection* connection,
                                          guint64 revision) {
  g_dbus_connection_emit_signal(
      connection, NULL, "/org/plainroot/Settingsd", "org.plainroot.Settingsd",
      "VisualizerStateChanged", g_variant_new("(t)", revision), NULL);
}

static gboolean handle_get_state(Settingsd* settings,
                                 GDBusMethodInvocation* invocation) {
  VisualizerState state = {0};
  GError* error = NULL;
  if (!state_load(settings, &state, &error)) {
    return_settings_error(invocation, error);
    g_clear_error(&error);
    return TRUE;
  }
  g_dbus_method_invocation_return_value(
      invocation, g_variant_new("(tbsusudsu)", state.revision, state.enabled,
                                state.output_name, state.source_kind,
                                state.source_node_name, state.view, state.gain,
                                state.accent_color, state.bar_count));
  state_clear(&state);
  return TRUE;
}

static gboolean handle_apply_state(GDBusConnection* connection,
                                   const char* sender, Settingsd* settings,
                                   GVariant* parameters,
                                   GDBusMethodInvocation* invocation) {
  guint64 expected_revision = 0;
  guint32 field_mask = 0;
  gboolean enabled = FALSE;
  const char* output_name = NULL;
  guint32 source_kind = 0;
  const char* source_node_name = NULL;
  guint32 view = 0;
  double gain = 1.0;
  const char* accent_color = NULL;
  guint32 bar_count = 24;
  VisualizerState current = {0};
  VisualizerState next = {0};
  GError* error = NULL;
  gboolean changed;
  gboolean ok = FALSE;

  g_variant_get(parameters, "(tub&su&sud&su)", &expected_revision,
                &field_mask, &enabled, &output_name, &source_kind,
                &source_node_name, &view, &gain, &accent_color, &bar_count);
  if (!valid_input_update(field_mask, enabled, output_name, source_kind,
                          source_node_name, view, gain, accent_color,
                          bar_count)) {
    g_dbus_method_invocation_return_dbus_error(
        invocation, ERROR_INVALID_ARGUMENT,
        "Invalid visualizer settings update");
    return TRUE;
  }
  if (!authorize_method(connection, sender, invocation)) return TRUE;
  if (!begin_transaction(settings, invocation)) return TRUE;
  if (!state_load(settings, &current, &error)) goto failed;
  if (current.revision != expected_revision) {
    sqlite3_exec(settings->database, "ROLLBACK", NULL, NULL, NULL);
    g_dbus_method_invocation_return_dbus_error(
        invocation, ERROR_CONFLICT,
        "Visualizer state changed while the update was being prepared");
    goto done;
  }
  if (!state_copy(&current, &next)) {
    g_set_error_literal(&error, G_FILE_ERROR, G_FILE_ERROR_NOMEM,
                        "Unable to copy visualizer state");
    goto failed;
  }
  if ((field_mask & VISUALIZER_FIELD_ENABLED) != 0) next.enabled = enabled;
  if ((field_mask & VISUALIZER_FIELD_OUTPUT) != 0) {
    g_free(next.output_name);
    next.output_name = g_strdup(output_name);
  }
  if ((field_mask & VISUALIZER_FIELD_SOURCE) != 0) {
    next.source_kind = source_kind;
    g_free(next.source_node_name);
    next.source_node_name = g_strdup(source_node_name);
  }
  if ((field_mask & VISUALIZER_FIELD_VIEW) != 0) next.view = view;
  if ((field_mask & VISUALIZER_FIELD_GAIN) != 0) next.gain = gain;
  if ((field_mask & VISUALIZER_FIELD_ACCENT_COLOR) != 0) {
    g_free(next.accent_color);
    next.accent_color = g_ascii_strup(accent_color, -1);
  }
  if ((field_mask & VISUALIZER_FIELD_BAR_COUNT) != 0)
    next.bar_count = bar_count;
  if (next.output_name == NULL || next.source_node_name == NULL ||
      next.accent_color == NULL || !valid_state(&next)) {
    g_set_error_literal(&error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                        "Visualizer update produced an invalid state");
    goto failed;
  }
  changed = !state_equal(&current, &next);
  if (changed && !state_store(settings, &next, &current, &error)) goto failed;
  if (!changed) next.revision = current.revision;
  if (!commit_transaction(settings, invocation)) goto done;
  if (changed) emit_visualizer_state_changed(connection, next.revision);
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
  state_clear(&current);
  state_clear(&next);
  return TRUE;
}

gboolean settingsd_visualizer_method_call(
    GDBusConnection* connection, const char* sender, const char* method_name,
    GVariant* parameters, GDBusMethodInvocation* invocation,
    Settingsd* settings) {
  if (g_strcmp0(method_name, "GetVisualizerState") == 0)
    return handle_get_state(settings, invocation);
  if (g_strcmp0(method_name, "ApplyVisualizerState") == 0)
    return handle_apply_state(connection, sender, settings, parameters,
                              invocation);
  return FALSE;
}
