// Common chrome for the two transient GTK clients. Only the selected scheme
// crosses the privilege boundary, never environment strings from the project.
#include <stdbool.h>
#include <gtk/gtk.h>
static void style_window(bool night) {
  GtkSettings *settings = gtk_settings_get_default();
  g_object_set(settings, "gtk-application-prefer-dark-theme", night, NULL);
  const char *bg = night ? "#09090a" : "#f2f2f7",
             *surface = night ? "#252527" : "#ffffff",
             *text = night ? "#f5f5f7" : "#171719",
             *blue = night ? "#69aaff" : "#006ee7";
  char *css = g_strdup_printf(
      "window, headerbar, .toolbar {background-image:none; "
      "background-color:%s; color:%s; border:none; box-shadow:none;}"
      "headerbar {min-height:56px;padding:0 14px;}"
      "headerbar .title {font-size:19px; font-weight:700;}"
      "button, entry {font-size:16px; border:none; min-height:36px; "
      "padding:3px 13px; "
      "background-image:none; background-color:%s; color:%s; "
      "border-radius:24px; box-shadow:none;}"
      "button {font-weight:600; color:%s;} button:active "
      "{background-color:alpha(%s,0.19);}"
      "entry:focus {box-shadow: inset 0 0 0 2px %s;}"
      "button.suggested-action {background-image:none; "
      "background-color:#007aff; color:white;}",
      bg, text, surface, text, blue, blue, blue);
  GtkCssProvider *theme = gtk_css_provider_new();
  gtk_css_provider_load_from_data(theme, css, -1, NULL);
  gtk_style_context_add_provider_for_screen(
      gdk_screen_get_default(), GTK_STYLE_PROVIDER(theme),
      GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(theme);
  g_free(css);
}
