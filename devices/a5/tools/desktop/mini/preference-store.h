// Batch local presentation choices only. Permissions, lock settings,
// credentials, user documents and the direct shell flag keep their own
// commit semantics. The next paint can always read the newest choice.
// The four status indicators share one coalesced preference write.
static int bar_metrics = 15;
struct preference_set {
  char *path[40], *text[40];
  int count;
  gint status;
};
static struct preference_set current_prefs, queued_prefs;
static int64_t preference_deadline;
static GThread *preference_thread;
static bool visual_preference(const char *key) {
  const char *const names[] = {"appearance",
                               "keyboard-theme",
                               "keyboard-pt",
                               "key-popouts",
                               "hide-key-hints",
                               "icon-style",
                               "icon-tint",
                               "large-icons",
                               "wallpaper",
                               "dark-from",
                               "dark-until",
                               "touch-duration",
                               "bold-text",
                               "larger-text",
                               "increase-contrast",
                               "reduce-transparency",
                               "twelve-hour",
                               "bar-date",
                               "bar-metrics",
                               "battery-percent",
                               "compact-bar",
                               "low-power",
                               "reduce-motion",
                               "monday-start",
                               "disable-pull-search",
                               "disable-pull-controls",
                               "hide-search",
                               "camera-mirror",
                               "camera-auto-rate",
                               "camera-raw-audio",
                               "camera-grid",
                               "removed-apps",
                               "camera-fps",
                               "weather-imperial"};
  for (int i = 0; i < COUNT(names); ++i)
    if (!strcmp(key, names[i]))
      return true;
  return false;
}
static int preference_index(const struct preference_set *set,
                            const char *path) {
  for (int i = 0; i < set->count; i++)
    if (!strcmp(set->path[i], path))
      return i;
  return -1;
}
static bool read_queued(const char *file, char *s, int len) {
  struct preference_set *sets[] = {&queued_prefs, &current_prefs};
  for (int i = 0; i < COUNT(sets); ++i) {
    int j = preference_index(sets[i], file);
    if (j >= 0) {
      g_strlcpy(s, sets[i]->text[j], len);
      return true;
    }
  }
  return false;
}
static bool queue_preference(const char *file, const char *value) {
  int i = preference_index(&queued_prefs, file);
  if (i < 0) {
    if (queued_prefs.count == COUNT(queued_prefs.path))
      return false;
    i = queued_prefs.count++;
    queued_prefs.path[i] = g_strdup(file);
  }
  g_free(queued_prefs.text[i]);
  queued_prefs.text[i] = g_strdup(value);
  if (!preference_deadline)
    preference_deadline = ms() + 650;
  return true;
}
static gpointer write_choices(gpointer arg) {
  struct preference_set *set = arg;
  bool ok = true;
  for (int i = 0; i < set->count; ++i) {
    char *value = g_strconcat(set->text[i], "\n", NULL);
    if (!g_file_set_contents_full(set->path[i], value, -1,
                                  G_FILE_SET_CONTENTS_CONSISTENT |
                                      G_FILE_SET_CONTENTS_DURABLE,
                                  0600, NULL))
      ok = false;
    g_free(value);
  }
  g_atomic_int_set(&set->status, ok ? 1 : -1);
  return NULL;
}
static void poll_preferences(int64_t now, bool finish) {
  do {
    if (current_prefs.count) {
      if (!finish && !g_atomic_int_get(&current_prefs.status))
        return;
      if (preference_thread)
        g_thread_join(preference_thread);
      preference_thread = NULL;
      if (current_prefs.status < 0)
        message("Some settings couldn’t be saved.");
      for (int i = 0; i < current_prefs.count; ++i) {
        g_free(current_prefs.path[i]);
        g_free(current_prefs.text[i]);
      }
      current_prefs = (struct preference_set){0};
    }
    if (!queued_prefs.count || (!finish && now < preference_deadline))
      return;
    current_prefs = queued_prefs;
    queued_prefs = (struct preference_set){0};
    preference_deadline = 0;
    preference_thread =
        g_thread_try_new("vela-prefs", write_choices, &current_prefs, NULL);
    if (!preference_thread)
      g_atomic_int_set(&current_prefs.status, -1);
  } while (finish);
}
