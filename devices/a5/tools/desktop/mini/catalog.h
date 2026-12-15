// One catalog feeds Home, Library and Search. Never deserialize a command
// from a layout. Only system launchers and validated Vela IDs are launchable.
#include <dlfcn.h>
#include <limits.h>
enum { EXTERNAL = 3000, MAX_EXTERNAL = 512, LIB_BACK = 3550, LIB_MORE };
// Keep a single byte of the desktop classification. Never use the visible
// translated label, command line or the current catalog order as an identity.
enum group_kind {
  GROUP_OTHER,
  GROUP_GAMES,
  GROUP_PHOTOS,
  GROUP_SOUND,
  GROUP_ART,
  GROUP_WORK,
  GROUP_TOOLS,
  GROUP_DEV,
  GROUP_WEB,
  GROUP_READ,
  GROUP_SYSTEM,
  GROUP_MAPS,
  GROUP_COUNT
};
static uint8_t desktop_group(const char *categories) {
  if (!categories)
    return GROUP_OTHER;
  static const struct {
    const char *key;
    uint8_t kind;
  } groups[] = {{"Game", GROUP_GAMES},         {"Development", GROUP_DEV},
                {"Photography", GROUP_PHOTOS}, {"Graphics", GROUP_ART},
                {"Audio", GROUP_SOUND},        {"Music", GROUP_SOUND},
                {"Video", GROUP_PHOTOS},       {"AudioVideo", GROUP_SOUND},
                {"Office", GROUP_WORK},        {"Network", GROUP_WEB},
                {"Education", GROUP_READ},     {"Science", GROUP_READ},
                {"Settings", GROUP_SYSTEM},    {"System", GROUP_SYSTEM},
                {"Utility", GROUP_TOOLS}};
  for (int i = 0; i < COUNT(groups); i++) {
    size_t len = strlen(groups[i].key);
    for (const char *p = categories; p && *p;) {
      if (!strncmp(p, groups[i].key, len) && (!p[len] || p[len] == ';'))
        return groups[i].kind;
      p = strchr(p, ';');
      if (p)
        ++p;
    }
  }
  return GROUP_OTHER;
}
struct entry {
  char key[192], title[124], art[256];
  bool project, alternate, game;
  uint8_t group;
};
static struct entry catalog[MAX_EXTERNAL];
static int catalog_count, catalog_generation, library_page;
static bool catalog_stale = true;
static int catalog_watch = -1;
#include "application-registry.h"
static void watch_apps(void) {
  if (offline || catalog_watch < 0)
    return;
  const char *dirs[] = {"/usr/local/share/applications",
                        "/usr/share/applications", VELA_PROJECTS,
                        VELA_PROJECTS "/" VELA_APPS};
  for (int j = 0; j < COUNT(dirs); j++)
    inotify_add_watch(catalog_watch, dirs[j],
                      IN_ONLYDIR | IN_DONT_FOLLOW | IN_DELETE_SELF |
                          IN_MOVE_SELF | IN_CREATE | IN_CLOSE_WRITE |
                          IN_DELETE | IN_MOVED_FROM | IN_MOVED_TO);
}
static void catalog_changed(void) {
  if (catalog_watch < 0)
    return;
  char buf[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
  ssize_t n;
  while ((n = read(catalog_watch, buf, sizeof buf)) > 0) {
    for (char *p = buf; p < buf + n;) {
      const struct inotify_event *e = (const struct inotify_event *)p;
      if (!e->len || !strcmp(e->name, VELA_APPS) ||
          g_str_has_suffix(e->name, ".desktop") ||
          g_str_has_suffix(e->name, ".vela") ||
          g_str_has_suffix(e->name, ".night")) {
        catalog_stale = true;
        dirty = true;
      }
      p += sizeof *e + e->len;
    }
  }
  if (catalog_stale)
    watch_apps();
}
static bool valid_label(const char *);
static void launch(const char *, const char *);
static int compare_entries(const void *a, const void *b) {
  const struct entry *x = a, *y = b;
  int c = g_ascii_strcasecmp(x->title, y->title);
  return c ? c : strcmp(x->key, y->key);
}
static const char *catalog_root(void) {
  return offline ? getenv("VELA_DEMO_ROOT") : "";
}
static const char *app_title(int id) {
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count)
    return catalog[id - EXTERNAL].title;
  return id >= 0 && id < COUNT(names) ? names[id] : "";
}
static bool desktop_name(const char *s) {
  if (!g_str_has_suffix(s, ".desktop") || !g_ascii_isalnum(*s) ||
      strlen(s) > 174)
    return false;
  for (; *s; s++)
    if (!g_ascii_isalnum(*s) && !strchr("._+-", *s))
      return false;
  return true;
}
static bool shows_here(GKeyFile *file, const char *field, bool fallback) {
  char **list =
      g_key_file_get_string_list(file, "Desktop Entry", field, NULL, NULL);
  if (!list)
    return fallback;
  bool found = g_strv_contains((const char *const *)list, "labwc") ||
               g_strv_contains((const char *const *)list, "wlroots");
  g_strfreev(list);
  return found;
}
static bool runnable(const char *cmd) {
  if (!cmd || !*cmd || *cmd == '-')
    return false;
  if (offline)
    return true;
  char *path = g_find_program_in_path(cmd);
  bool ok = path != NULL;
  g_free(path);
  return ok;
}
static bool read_launcher(const char *file, const char *id, struct entry *e) {
  const char *group = "Desktop Entry";
  struct stat st;
  if (stat(file, &st) || !S_ISREG(st.st_mode) || st.st_size > 256 * 1024 ||
      (!offline && (st.st_uid != 0 || (st.st_mode & 0022))))
    return false;
  GKeyFile *k = g_key_file_new();
  if (!g_key_file_load_from_file(k, file, G_KEY_FILE_NONE, NULL)) {
    g_key_file_free(k);
    return false;
  }
  char *name = g_key_file_get_locale_string(k, group, "Name", NULL, NULL);
  char *type = g_key_file_get_string(k, group, "Type", NULL);
  char *exec = g_key_file_get_string(k, group, "Exec", NULL);
  char *check = g_key_file_get_string(k, group, "TryExec", NULL);
  char *art = g_key_file_get_string(k, group, "Icon", NULL);
  char **argv = NULL;
  bool ok = !g_strcmp0(type, "Application") && name && valid_label(name) &&
            !g_key_file_get_boolean(k, group, "Hidden", NULL) &&
            !g_key_file_get_boolean(k, group, "NoDisplay", NULL) &&
            shows_here(k, "OnlyShowIn", true) &&
            !shows_here(k, "NotShowIn", false) && (!check || runnable(check)) &&
            exec && g_shell_parse_argv(exec, NULL, &argv, NULL) &&
            runnable(argv[0]);
  if (ok) {
    const char *n = strrchr(argv[0], '/');
    n = n ? n + 1 : argv[0];
    if (!strcmp(n, "cascadia-mini") ||
        !strcmp(n, "cascadia-desktop-settings") || !strcmp(n, "vela-web") ||
        !strcmp(n, "foot") || !strcmp(n, "footclient") ||
        (!strcmp(n, "pcmanfm") && (!argv[1] || argv[1][0] == '%')))
      ok = false;
    if (!strcmp(id, "supertux-screenpad.desktop") && !runnable("supertux2"))
      ok = false;
  }
  if (ok) {
    snprintf(e->key, sizeof e->key, "desktop/%s", id);
    safe_text(e->title, sizeof e->title,
              !strcmp(id, "supertux-screenpad.desktop") ? "SuperTux"
              : !strcmp(id, "screenpad-editor.desktop") ? "Screenpad"
                                                        : name);
    safe_text(e->art, sizeof e->art, art ?: "");
    char *categories = g_key_file_get_string(k, group, "Categories", NULL);
    e->game = (categories && strstr(categories, "Game;")) ||
              g_str_has_prefix(id, "supertux") ||
              g_str_has_prefix(id, "numpty") ||
              g_str_has_prefix(id, "neverball");
    if (!strcmp(id, "screenpad-editor.desktop"))
      e->game = false;
    e->group = e->game ? GROUP_GAMES : desktop_group(categories);
    g_free(categories);
  }
  g_strfreev(argv);
  g_free(art);
  g_free(name);
  g_free(type);
  g_free(exec);
  g_free(check);
  g_key_file_free(k);
  return ok;
}
static const char *const system_dirs[] = {"/usr/local/share/applications",
                                          "/usr/share/applications"};
static void refresh_catalog(void) {
  if (!catalog_stale)
    return;
  catalog_stale = false;
  ++catalog_generation;
  catalog_count = 0;
  int fd = app_dir();
  DIR *d = fd < 0 ? NULL : fdopendir(fd);
  struct dirent *de;
  if (d) {
    VelaTile *t = g_new(VelaTile, 1);
    while (catalog_count < MAX_EXTERNAL / 2 && (de = readdir(d))) {
      size_t n = strlen(de->d_name);
      if (n < 6 || n > 37 || !g_str_has_suffix(de->d_name, ".vela"))
        continue;
      char id[33];
      g_strlcpy(id, de->d_name, n - 4);
      if (vela_read(fd, id, t, NULL) <= 0)
        continue;
      struct entry *e = &catalog[catalog_count++];
      *e = (struct entry){.project = true};
      snprintf(e->key, sizeof e->key, "my/%s", id);
      safe_text(e->title, sizeof e->title, t->title);
    }
    g_free(t);
    closedir(d);
  } else if (fd >= 0)
    close(fd);
  const char *root = catalog_root();
  GHashTable *seen =
      g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  bool touch = false;
  for (int i = 0; root && i < COUNT(system_dirs); i++) {
    char dir[PATH_MAX];
    snprintf(dir, sizeof dir, "%s%s", root, system_dirs[i]);
    d = opendir(dir);
    if (!d)
      continue;
    while (catalog_count < MAX_EXTERNAL && (de = readdir(d))) {
      const char *name = de->d_name;
      if (!desktop_name(name) || !g_hash_table_add(seen, g_strdup(name)))
        continue;
      char *p = g_build_filename(dir, name, NULL);
      struct entry e = {0};
      if (read_launcher(p, name, &e)) {
        catalog[catalog_count++] = e;
        if (!strcmp(name, "supertux-screenpad.desktop"))
          touch = true;
      }
      g_free(p);
    }
    closedir(d);
  }
  g_hash_table_destroy(seen);
  if (touch)
    for (int i = 0; i < catalog_count; i++)
      if (!strcmp(catalog[i].key, "desktop/supertux2.desktop")) {
        catalog[i].alternate = true;
        strcpy(catalog[i].title, "SuperTux (keys)");
      }
  qsort(catalog, catalog_count, sizeof catalog[0], compare_entries);
}
static int catalog_id(const char *key) {
  for (int i = 0; i < catalog_count; i++)
    if (!strcmp(catalog[i].key, key) && registered(EXTERNAL + i))
      return EXTERNAL + i;
  return -1;
}
static void launch_entry(const char *key) {
  if (offline) {
    message("Launch this app on the iPad.");
    return;
  }
  if (catalog_id(key) < 0) {
    message("Get this app in App Store.");
    return;
  }
  if (!begin_external(key))
    return;
  if (g_str_has_prefix(key, "my/") && local_installed(key + 3)) {
    launch("vela-open", key + 3);
    return;
  }
  if (g_str_has_prefix(key, "desktop/") && desktop_name(key + 8)) {
    launch("gtk-launch", key + 8);
    return;
  }
  catalog_stale = true;
  message("App unavailable. Check the installation.");
}

// Only the known, non-administrative game entries are exposed to the
// foreground device tool. The owner can launch other apps directly.
static bool game_request(GString *status, const char *id) {
  static const char *keys[] = {"supertux", "neverball", "numptyphysics"};
  static const char *entries[] = {"desktop/supertux-screenpad.desktop",
                                  "desktop/neverball.desktop",
                                  "desktop/numptyphysics.desktop"};
  refresh_catalog();
  for (int j = 0; j < COUNT(entries); j++) {
    const char *entry = entries[j];
    if (!j && catalog_id(entry) < 0)
      entry = "desktop/supertux2.desktop";
    if (catalog_id(entry) < 0)
      continue;
    if (status)
      g_string_append_printf(status, " %s", keys[j]);
    else if (id && !strcmp(keys[j], id)) {
      launch_entry(entry);
      return true;
    }
  }
  return false;
}
