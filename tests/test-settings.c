#include <gio/gio.h>
#include <glib/gstdio.h>

/* Inject one failed write after earlier compatibility outputs have committed. */
static const char* fail_path;
static gboolean test_file_set_contents(const char* path, const char* contents,
                                       gssize length, GError** error) {
  if (fail_path != NULL && g_str_has_suffix(path, fail_path)) {
    fail_path = NULL;
    g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_NOSPC, "Injected disk-full failure");
    return FALSE;
  }
  return g_file_set_contents(path, contents, length, error);
}
#define g_file_set_contents test_file_set_contents
#define main settingsd_main
#include "../src/settingsd.c"
#undef main
#undef g_file_set_contents

static Settingsd settings;

static void put(const char* relative, const char* contents) {
  char* path = g_build_filename(g_get_user_config_dir(), relative, NULL);
  char* parent = g_path_get_dirname(path);
  g_assert_cmpint(g_mkdir_with_parents(parent, 0700), ==, 0);
  g_assert_true(g_file_set_contents(path, contents, -1, NULL));
  g_free(parent);
  g_free(path);
}

static char* read_config(const char* relative) {
  char* path = g_build_filename(g_get_user_config_dir(), relative, NULL);
  char* contents = NULL;
  g_assert_true(g_file_get_contents(path, &contents, NULL, NULL));
  g_free(path);
  return contents;
}

static void preservation(void) {
  GError* error = NULL;
  put("gtk-3.0/settings.ini", "# custom preferences\n[Settings]\ngtk-font-name=Example 13\ngtk-cursor-theme-size=48\n");
  put("gtk-4.0/settings.ini", "[Settings]\ngtk-enable-animations=false\n");
  put("xsettingsd/xsettingsd.conf", "# keep me\nXft/DPI 144\nGtk/CursorThemeSize 48\nNet/ThemeName \"Old\"\n");
  put("glib-2.0/settings/keyfile", "[other/app]\nvalue='keep'\n[org/gnome/desktop/interface]\ncursor-size=48\n");
  g_assert_true(sync_compatibility(&settings, &error));
  g_assert_no_error(error);
  char* gtk = read_config("gtk-3.0/settings.ini");
  g_assert_nonnull(strstr(gtk, "gtk-font-name=Example 13"));
  g_assert_nonnull(strstr(gtk, "gtk-cursor-theme-size=48"));
  g_assert_nonnull(strstr(gtk, "# custom preferences"));
  g_free(gtk);
  char* xsettings = read_config("xsettingsd/xsettingsd.conf");
  g_assert_nonnull(strstr(xsettings, "Xft/DPI 144"));
  g_assert_nonnull(strstr(xsettings, "Gtk/CursorThemeSize 48"));
  g_assert_null(strstr(xsettings, "Old"));
  g_free(xsettings);
  char* backend = read_config("glib-2.0/settings/keyfile");
  GKeyFile* keyfile = g_key_file_new();
  g_assert_true(g_key_file_load_from_data(keyfile, backend, -1, 0, &error));
  char* text = g_key_file_get_value(keyfile, "org/gnome/desktop/interface", "gtk-theme", &error);
  GVariant* value = g_variant_parse(G_VARIANT_TYPE_STRING, text, NULL, NULL, &error);
  g_assert_no_error(error);
  g_assert_cmpstr(g_variant_get_string(value, NULL), ==, settings.gtk_theme);
  g_assert_cmpint(g_key_file_get_integer(keyfile, "org/gnome/desktop/interface", "cursor-size", NULL), ==, 48);
  g_assert_nonnull(strstr(backend, "value='keep'"));
  g_variant_unref(value);
  g_key_file_unref(keyfile);
  g_free(text);
  g_free(backend);
}

static void rollback(void) {
  GError* error = NULL;
  const char* original = "[Settings]\ngtk-theme-name=Before\ngtk-font-name=Keep 12\n";
  put("gtk-3.0/settings.ini", original);
  put("gtk-4.0/settings.ini", "[Settings]\n");
  char* xsettings_path = g_build_filename(g_get_user_config_dir(), "xsettingsd/xsettingsd.conf", NULL);
  g_unlink(xsettings_path);
  fail_path = "glib-2.0/settings/keyfile";
  g_assert_false(apply_property(&settings, "GtkTheme", "Changed", &error));
  g_assert_error(error, G_FILE_ERROR, G_FILE_ERROR_NOSPC);
  g_clear_error(&error);
  char* actual = read_config("gtk-3.0/settings.ini");
  g_assert_cmpstr(actual, ==, original);
  g_assert_false(g_file_test(xsettings_path, G_FILE_TEST_EXISTS));
  g_assert_cmpstr(settings.gtk_theme, ==, "Adwaita");
  char* value = NULL;
  g_assert_true(database_load_value(&settings, "GtkTheme", &value, &error));
  g_assert_cmpstr(value, ==, "Adwaita");
  g_free(value);
  g_free(actual);
  g_free(xsettings_path);
}

static void malformed(void) {
  GError* error = NULL;
  put("gtk-3.0/settings.ini", "[Settings]\ngtk-theme-name=Keep\n");
  put("gtk-4.0/settings.ini", "not an ini file\n");
  g_assert_false(sync_compatibility(&settings, &error));
  g_assert_nonnull(error);
  g_clear_error(&error);
  char* contents = read_config("gtk-3.0/settings.ini");
  g_assert_cmpstr(contents, ==, "[Settings]\ngtk-theme-name=Keep\n");
  g_free(contents);
  contents = read_config("gtk-4.0/settings.ini");
  g_assert_cmpstr(contents, ==, "not an ini file\n");
  g_free(contents);
}

int main(int argc, char** argv) {
  g_test_init(&argc, &argv, NULL);
  settings.gtk_theme = g_strdup("Adwaita");
  settings.icon_theme = g_strdup("Adwaita");
  settings.cursor_theme = g_strdup("Adwaita");
  settings.color_scheme = g_strdup("prefer-light");
  settings.wallpaper = g_strdup("");
  settings.active_theme = g_strdup("");
  g_assert_true(database_open(&settings, NULL));
  g_test_add_func("/settings/preservation", preservation);
  g_test_add_func("/settings/rollback", rollback);
  g_test_add_func("/settings/malformed", malformed);
  int result = g_test_run();
  sqlite3_close(settings.database);
  g_free(settings.database_path);
  g_free(settings.gtk_theme);
  g_free(settings.icon_theme);
  g_free(settings.cursor_theme);
  g_free(settings.color_scheme);
  g_free(settings.wallpaper);
  g_free(settings.active_theme);
  return result;
}
