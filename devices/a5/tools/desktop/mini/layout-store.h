// Only the main loop touches slots, preferences or messages. The worker
// receives immutable bytes and publishes one result. A burst of edits keeps
// the most recent queued layout and never issues out-of-order writes.
struct layout_write {
  char *path, *data, *queued;
  int ready;
};
static struct layout_write home_write;
static gpointer persist_layout(gpointer arg) {
  struct layout_write *w = arg;
  bool ok = g_file_set_contents_full(
      w->path, w->data, -1,
      G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
  g_atomic_int_set(&w->ready, ok ? 1 : -1);
  return NULL;
}
static bool begin_layout_write(char *data) {
  home_write.path = g_strdup(pref("home-order"));
  home_write.data = data;
  GThread *thread =
      g_thread_try_new("vela-layout", persist_layout, &home_write, NULL);
  if (!thread) {
    g_clear_pointer(&home_write.path, g_free);
    g_clear_pointer(&home_write.data, g_free);
    message("Layout not saved. Check available memory.");
    return false;
  }
  g_thread_unref(thread);
  return true;
}
static bool store_layout(const char *s) {
  if (offline)
    return store("home-order", s);
  char *bytes = g_strconcat(s, "\n", NULL);
  if (home_write.data) {
    g_free(home_write.queued);
    home_write.queued = bytes;
    return true;
  }
  if (g_mkdir_with_parents(config, 0755)) {
    g_free(bytes);
    message("Could not save Home.");
    return false;
  }
  return begin_layout_write(bytes);
}
static void poll_layout_write(void) {
  int result = g_atomic_int_get(&home_write.ready);
  if (!result)
    return;
  g_clear_pointer(&home_write.path, g_free);
  g_clear_pointer(&home_write.data, g_free);
  g_atomic_int_set(&home_write.ready, 0);
  if (home_write.queued) {
    char *next = g_steal_pointer(&home_write.queued);
    if (begin_layout_write(next))
      return;
    result = -1;
  }
  if (result < 0) {
    apps_mask = -1;
    message("Could not save Home. Check free space.");
  }
}
static void load_layout(char *dest, size_t n) {
  const char *latest = home_write.queued ?: home_write.data;
  if (latest)
    g_strlcpy(dest, latest, n);
  else
    load(pref("home-order"), dest, n, "");
}
