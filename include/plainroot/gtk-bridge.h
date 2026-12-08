/**
 * @file
 * @brief Optional GTK bridge for applying settings received from the desktop service.
 */

#ifndef PLAINROOT_GTK_BRIDGE_H
#define PLAINROOT_GTK_BRIDGE_H

#include <gtk/gtk.h>

G_BEGIN_DECLS

/* Applies CSS to the display until widget is finalized or this call is replaced. */
gboolean plainroot_gtk_bridge_apply(GtkWidget *widget, GError **error);

/* Watches settingsd and reapplies CSS until widget is finalized. Repeated
 * apply/watch calls on the same widget replace the previous attachment. */
gboolean plainroot_gtk_bridge_watch(GtkWidget *widget, GError **error);

/* Creates an icon using the settingsd-selected icon theme without changing the
 * process-wide GTK icon-theme singleton. */
GtkWidget *plainroot_gtk_bridge_new_icon(const char *name, int size);

G_END_DECLS

#endif
