#include "../src/plainroot-gtk-bridge.c"

static void lifetime(void) {
  GError* error = NULL;
  GtkWidget* widget = g_object_ref_sink(gtk_label_new("Test"));
  g_assert_true(plainroot_gtk_bridge_watch(widget, &error));
  g_assert_no_error(error);
  PlainrootDEGtkBridge* bridge = g_object_get_data(G_OBJECT(widget), "plainroot-gtk-bridge");
  GDBusProxy* old_proxy = g_object_ref(bridge->proxy);
  gulong old_handler = bridge->changed_handler;
  gpointer old_css = bridge->css;
  g_object_add_weak_pointer(G_OBJECT(old_css), &old_css);
  g_assert_true(plainroot_gtk_bridge_watch(widget, &error));
  g_assert_no_error(error);
  g_assert_null(old_css);
  g_assert_false(g_signal_handler_is_connected(old_proxy, old_handler));
  g_object_unref(old_proxy);

  bridge = g_object_get_data(G_OBJECT(widget), "plainroot-gtk-bridge");
  GDBusProxy* proxy = g_object_ref(bridge->proxy);
  gulong handler = bridge->changed_handler;
  gpointer css = bridge->css;
  g_object_add_weak_pointer(G_OBJECT(css), &css);
  g_object_unref(widget);
  g_assert_null(css);
  g_assert_false(g_signal_handler_is_connected(proxy, handler));
  GVariantBuilder changed;
  g_variant_builder_init(&changed, G_VARIANT_TYPE("a{sv}"));
  GVariant* values = g_variant_ref_sink(g_variant_builder_end(&changed));
  char* invalidated[] = {NULL};
  g_signal_emit_by_name(proxy, "g-properties-changed", values, invalidated);
  g_variant_unref(values);
  g_object_unref(proxy);
}

int main(int argc, char** argv) {
  g_test_init(&argc, &argv, NULL);
  gtk_init();
  g_test_add_func("/bridge/widget-lifetime-and-replacement", lifetime);
  return g_test_run();
}
