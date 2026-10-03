#include <gio/gio.h>
#include <stdio.h>

/* Model a non-GLib event loop that keeps a keyfile backend snapshot, then
 * writes an unrelated cursor preference when another window opens. */
int main(void) {
  GSettings* settings = g_settings_new("org.gnome.desktop.interface");
  char* theme = g_settings_get_string(settings, "gtk-theme");
  g_print("%s\n", theme);
  fflush(stdout);
  g_free(theme);
  if (getchar() == EOF) return 1;
  g_settings_set_string(settings, "cursor-theme", "StaleClientCursor");
  g_settings_sync();
  g_object_unref(settings);
  return 0;
}
