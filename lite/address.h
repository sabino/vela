// SPDX-License-Identifier: GPL-2.0-or-later
// Only fixed field modes are visible to the shell. Page and query text
// never double as a keyboard request or an application title.
static gboolean lite_entry_focus(GtkWidget *entry, GdkEventFocus *ev,
                                 gpointer unused) {
  GtkWidget *top = gtk_widget_get_toplevel(entry);
  if (GTK_IS_WINDOW(top))
    gtk_window_set_title(GTK_WINDOW(top),
                         ev->in ? "Web Lite · Address" : "Web Lite");
  if (ev->in)
    gtk_editable_select_region(GTK_EDITABLE(entry), 0, -1);
  return FALSE;
}
static nserror lite_location(const char *s, nsurl **url) {
  char *input = g_strdup(s);
  g_strstrip(input);
  nserror res = NSERROR_BAD_URL;
  const char *colon = strchr(input, ':');
  if (!*input)
    res = nsurl_create(nsoption_charp(homepage_url), url);
  else if (g_str_has_prefix(input, "https://") ||
           g_str_has_prefix(input, "http://"))
    res = nsurl_create(input, url);
  else if (!strpbrk(input, " \t\n") && strchr(input, '.') &&
           (!colon || g_ascii_isdigit(colon[1]))) {
    char *addr = g_strconcat("https://", input, NULL);
    res = nsurl_create(addr, url);
    g_free(addr);
  } else if (!colon || strchr(input, ' ')) {
    char *quoted = g_uri_escape_string(input, NULL, FALSE);
    char *query =
        g_strconcat("https://lite.duckduckgo.com/lite/?q=", quoted, NULL);
    res = nsurl_create(query, url);
    g_free(query);
    g_free(quoted);
  }
  g_free(input);
  return res;
}
