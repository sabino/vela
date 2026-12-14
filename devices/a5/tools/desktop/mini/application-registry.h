// A single-file install state for built-in views, projects and applications
// supplied by the base system. Executables stay owned by their original
// package. None of these strings is evaluated as a command or filename.
static GHashTable *removed_apps;
static char *registry_location;
static bool wolf_installed;
static bool store_search;
#define WOLF_IMAGE "/usr/local/share/vela/librewolf-armv7.sqfs"
static void load_registry(void) {
  if (registry_location && !strcmp(registry_location, config) && !offline)
    return;
  g_free(registry_location);
  registry_location = g_strdup(config);
  if (removed_apps)
    g_hash_table_unref(removed_apps);
  removed_apps = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  enum { bytes = (MAX_EXTERNAL + 76) * 200 };
  char *state = g_malloc(bytes), *p = NULL;
  load(pref("removed-apps"), state, bytes, "");
  for (char *s = strtok_r(state, "\n", &p); s; s = strtok_r(NULL, "\n", &p)) {
    if (*s && strlen(s) < 192 &&
        g_hash_table_size(removed_apps) < MAX_EXTERNAL + 60)
      g_hash_table_add(removed_apps, g_strdup(s));
  }
  g_free(state);
  wolf_installed = offline || !access(WOLF_IMAGE, R_OK);
}
static bool core_component(int id) {
  return id == HOME || id == STORE || id == SETTINGS || id == SEARCH ||
         id == LIBRARY || id == WIFI || id == BT || id == CONTROL;
}
static const char *registration_key(int id) {
  if (id > HOME && id < COUNT(ids))
    return ids[id];
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count) {
    const char *k = catalog[id - EXTERNAL].key;
    if (!strcmp(k, "desktop/supertux2.desktop"))
      return "desktop/supertux-screenpad.desktop";
    return k;
  }
  return NULL;
}
static bool project_registered(const char *id) {
  if (!removed_apps || !id)
    return true;
  char key[192];
  snprintf(key, sizeof key, "my/%s", id);
  return !g_hash_table_contains(removed_apps, key);
}
static bool registered(int id) {
  if (core_component(id) || !removed_apps || !g_hash_table_size(removed_apps))
    return true;
  const char *key = registration_key(id);
  return !key || !g_hash_table_contains(removed_apps, key);
}
static bool register_app(int id, bool get) {
  const char *key = registration_key(id);
  if (!key || core_component(id) || !removed_apps)
    return false;
  GString *state = g_string_new(NULL);
  GHashTableIter it;
  gpointer s;
  g_hash_table_iter_init(&it, removed_apps);
  while (g_hash_table_iter_next(&it, &s, NULL)) {
    if (strcmp(s, key))
      g_string_append_printf(state, "%s\n", (const char *)s);
  }
  if (!get)
    g_string_append(state, key);
  bool ok = store("removed-apps", state->str);
  g_string_free(state, true);
  if (!ok)
    return false;
  if (get)
    g_hash_table_remove(removed_apps, key);
  else
    g_hash_table_add(removed_apps, g_strdup(key));
  catalog_generation++;
  layout_generation++;
  widget_generation++;
  return true;
}
