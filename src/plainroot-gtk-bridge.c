#include <plainroot/gtk-bridge.h>

#include <gio/gio.h>

#define BUS_NAME "org.plainroot.Settingsd"
#define OBJECT_PATH "/org/plainroot/Settingsd"
#define INTERFACE_NAME "org.plainroot.Settingsd"

typedef struct {
  GdkDisplay* display;
  gulong changed_handler;
  GDBusProxy* proxy;
  GtkCssProvider* css;
} PlainrootDEGtkBridge;

static void replace_css(PlainrootDEGtkBridge* bridge) {
  GdkDisplay* display = bridge->display;
  GVariant* value = g_dbus_proxy_get_cached_property(bridge->proxy, "GtkTheme");
  const char* theme_name =
      value != NULL ? g_variant_get_string(value, NULL) : "Adwaita";

  if (bridge->css != NULL)
    gtk_style_context_remove_provider_for_display(
        display, GTK_STYLE_PROVIDER(bridge->css));
  g_clear_object(&bridge->css);
  bridge->css = gtk_css_provider_new();
  gtk_css_provider_load_named(bridge->css, theme_name, NULL);
  gtk_style_context_add_provider_for_display(display,
                                             GTK_STYLE_PROVIDER(bridge->css),
                                             GTK_STYLE_PROVIDER_PRIORITY_USER);
  if (value != NULL) g_variant_unref(value);
}

static void apply_state(PlainrootDEGtkBridge* bridge) { replace_css(bridge); }

static void properties_changed(GDBusProxy* proxy, GVariant* changed,
                               GStrv invalidated, gpointer user_data) {
  PlainrootDEGtkBridge* bridge = user_data;
  (void)proxy;
  (void)changed;
  (void)invalidated;
  apply_state(bridge);
}

static void bridge_free(PlainrootDEGtkBridge* bridge) {
  if (bridge->changed_handler != 0)
    g_signal_handler_disconnect(bridge->proxy, bridge->changed_handler);
  if (bridge->css != NULL)
    gtk_style_context_remove_provider_for_display(
        bridge->display, GTK_STYLE_PROVIDER(bridge->css));
  g_clear_object(&bridge->css);
  g_clear_object(&bridge->proxy);
  g_clear_object(&bridge->display);
  g_free(bridge);
}

static char* selected_icon_theme(void) {
  GDBusProxy* proxy;
  GVariant* value;
  GError* error = NULL;
  char* theme = NULL;

  proxy = g_dbus_proxy_new_for_bus_sync(
      G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_NONE, NULL, BUS_NAME, OBJECT_PATH,
      INTERFACE_NAME, NULL, &error);
  if (proxy == NULL) {
    g_clear_error(&error);
    return g_strdup("Adwaita");
  }
  value = g_dbus_proxy_get_cached_property(proxy, "IconTheme");
  if (value != NULL)
    theme = g_variant_dup_string(value, NULL);
  g_clear_pointer(&value, g_variant_unref);
  g_object_unref(proxy);
  if (theme != NULL && *theme != '\0') return theme;
  g_free(theme);
  return g_strdup("Adwaita");
}

static gboolean bridge_create(GtkWidget* widget, PlainrootDEGtkBridge** result,
                              GError** error) {
  PlainrootDEGtkBridge* bridge = g_new0(PlainrootDEGtkBridge, 1);
  bridge->display = g_object_ref(gtk_widget_get_display(widget));
  bridge->proxy = g_dbus_proxy_new_for_bus_sync(
      G_BUS_TYPE_SESSION, G_DBUS_PROXY_FLAGS_NONE, NULL, BUS_NAME, OBJECT_PATH,
      INTERFACE_NAME, NULL, error);
  if (bridge->proxy == NULL) {
    bridge_free(bridge);
    return FALSE;
  }
  *result = bridge;
  return TRUE;
}

/* The widget owns both the one-shot provider and any active subscription.
 * Replacing its data tears down the previous provider/subscription first. */
static gboolean attach_bridge(GtkWidget* widget, gboolean watch, GError** error) {
  PlainrootDEGtkBridge* bridge;
  g_return_val_if_fail(GTK_IS_WIDGET(widget), FALSE);
  if (!bridge_create(widget, &bridge, error)) return FALSE;
  g_object_set_data_full(G_OBJECT(widget), "plainroot-gtk-bridge", bridge,
                         (GDestroyNotify)bridge_free);
  apply_state(bridge);
  if (watch)
    bridge->changed_handler = g_signal_connect(
        bridge->proxy, "g-properties-changed",
        G_CALLBACK(properties_changed), bridge);
  return TRUE;
}

gboolean plainroot_gtk_bridge_apply(GtkWidget* widget, GError** error) {
  return attach_bridge(widget, FALSE, error);
}

gboolean plainroot_gtk_bridge_watch(GtkWidget* widget, GError** error) {
  return attach_bridge(widget, TRUE, error);
}

GtkWidget* plainroot_gtk_bridge_new_icon(const char* name, int size) {
  GtkIconTheme* theme = gtk_icon_theme_new();
  GtkIconPaintable* paintable;
  GtkWidget* image;
  char* theme_name = selected_icon_theme();

  gtk_icon_theme_set_theme_name(theme, theme_name);
  paintable =
      gtk_icon_theme_lookup_icon(theme, name, NULL, size, 1, GTK_TEXT_DIR_NONE,
                                 GTK_ICON_LOOKUP_FORCE_SYMBOLIC);
  image = paintable != NULL
              ? gtk_image_new_from_paintable(GDK_PAINTABLE(paintable))
              : gtk_image_new();
  if (paintable != NULL) g_object_unref(paintable);
  gtk_image_set_pixel_size(GTK_IMAGE(image), size);
  g_object_unref(theme);
  g_free(theme_name);
  return image;
}
