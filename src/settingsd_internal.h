#ifndef PLAINROOT_SETTINGSD_INTERNAL_H
#define PLAINROOT_SETTINGSD_INTERNAL_H

#include <gio/gio.h>
#include <sqlite3.h>

typedef struct {
  GMainLoop* loop;
  GDBusNodeInfo* introspection;
  char* gtk_theme;
  char* icon_theme;
  char* color_scheme;
  char* cursor_theme;
  char* wallpaper;
  char* active_theme;
  char* default_output;
  sqlite3* database;
  char* database_path;
  guint schema_version;
  GSettings* interface_settings;
  GDBusConnection* connection;
} Settingsd;

typedef struct {
  guint64 revision;
  guint32 assignment_kind;
  gboolean audio_reactive_enabled;
  double audio_gain;
  char* image_path;
  char* solid_color;
} SettingsdWallpaperState;

enum {
  SETTINGSD_WALLPAPER_NONE = 0,
  SETTINGSD_WALLPAPER_IMAGE = 1,
  SETTINGSD_WALLPAPER_SOLID = 2,
};

void database_error(GError** error, sqlite3* database,
                    const char* operation);
void return_settings_error(GDBusMethodInvocation* invocation,
                           const GError* error);
gboolean valid_output_name(const char* value);
gboolean validate_value(const char* property, const char* value,
                        GError** error);
gboolean authorize_write(GDBusConnection* connection, const char* sender,
                         GError** error);
gboolean write_compatibility_files(Settingsd* settings, GError** error);
void update_gsettings(Settingsd* settings);
gboolean database_save(Settingsd* settings, const char* property,
                       const char* value, GError** error);
gboolean database_load_value(Settingsd* settings, const char* property,
                             char** value, GError** error);
gboolean set_property_value(Settingsd* settings, const char* property,
                            const char* value);
void emit_property_changed(GDBusConnection* connection,
                           const char* property, const char* value);
void emit_wallpaper_for_output_changed(GDBusConnection* connection,
                                       const char* output_name,
                                       const char* wallpaper_path);
gboolean settingsd_wallpaper_state_load(
    Settingsd* settings, const char* output_name,
    SettingsdWallpaperState* state, GError** error);
void settingsd_wallpaper_state_clear(SettingsdWallpaperState* state);
gboolean settingsd_wallpaper_state_store_in_transaction(
    Settingsd* settings, const char* output_name,
    const SettingsdWallpaperState* current,
    SettingsdWallpaperState* next, gboolean* changed, GError** error);
void emit_wallpaper_state_changed(GDBusConnection* connection,
                                  const char* output_name,
                                  guint64 revision);
gboolean settingsd_wallpaper_method_call(
    GDBusConnection* connection, const char* sender, const char* method_name,
    GVariant* parameters, GDBusMethodInvocation* invocation,
    Settingsd* settings);
gboolean settingsd_visualizer_method_call(
    GDBusConnection* connection, const char* sender, const char* method_name,
    GVariant* parameters, GDBusMethodInvocation* invocation,
    Settingsd* settings);

gboolean settingsd_appearance_method_call(
    GDBusConnection* connection, const char* sender, const char* method_name,
    GVariant* parameters, GDBusMethodInvocation* invocation,
    Settingsd* settings);

#endif
