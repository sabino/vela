// Folder ids live for one catalog generation only. Disk records contain
// validated app keys. A folder cannot contain a widget or another folder.
enum {
  FOLDER_BASE = 3700,
  FOLDER_COUNT = MAX_SLOTS / 2,
  FOLDER_LIMIT = 36,
  FOLDER_PAGE = 9,
  FOLDER_DISMISS = 4001,
  FOLDER_REMOVE,
  FOLDER_CLEAR_NAME,
  FOLDER_ITEM = 4010
};
struct folder {
  char name[97];
  uint8_t count;
  int app[FOLDER_LIMIT];
};
static struct folder *folders[FOLDER_COUNT];
static unsigned folder_generation;
static struct {
  int id, sheet, held, target;
  bool down, paging, drag, outside;
  double x, y, shift;
  int64_t since, hold, edge;
} inside;
static bool is_folder(int id) {
  return id >= FOLDER_BASE && id < FOLDER_BASE + FOLDER_COUNT;
}
static struct folder *folder_at(int id) {
  return is_folder(id) ? folders[id - FOLDER_BASE] : NULL;
}
static void close_folder(void) {
  if (edit == FOLDER_NAME)
    cancel_edit();
  inside = (typeof(inside)){.held = -1, .target = -1};
}
static void open_folder(int id) {
  if (!folder_at(id))
    return;
  close_folder();
  inside.id = id;
  desk.arranging = desk.tracking = false;
  desk.hold = desk.edge = desk.drop = desk.entrance = desk.pulse = 0;
  desk.held = desk.target = -1;
  key_focus = -1;
  dirty = true;
}
static void reset_folders(void) {
  close_folder();
  for (int i = 0; i < FOLDER_COUNT; i++)
    g_clear_pointer(&folders[i], g_free);
  ++folder_generation;
}
static int new_folder(void) {
  for (int i = 0; i < FOLDER_COUNT; i++)
    if (!folders[i]) {
      folders[i] = g_new0(struct folder, 1);
      return FOLDER_BASE + i;
    }
  return -1;
}
static bool folder_contains(const struct folder *f, int id) {
  if (!f || is_folder(id))
    return false;
  for (int j = 0; j < f->count; j++)
    if (f->app[j] == id)
      return true;
  return false;
}
static bool grouped_app(int id) {
  for (int i = 0; i < slot_count; i++)
    if (folder_contains(folder_at(slots[i].id), id))
      return true;
  return false;
}
static int app_group(int id) {
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count) {
    const struct entry *e = catalog + id - EXTERNAL;
    return e->game ? GROUP_GAMES : e->project ? GROUP_DEV : e->group;
  }
  switch (id) {
  case GAMES:
  case PAIRS:
  case TRIO:
  case GLOW:
    return GROUP_GAMES;
  case CAMERA:
  case PHOTOS:
  case OPALINE:
    return GROUP_PHOTOS;
  case MEMOS:
  case MUSIC:
    return GROUP_SOUND;
  case SKETCH:
  case FREEFORM:
    return GROUP_ART;
  case TERMINAL:
  case CODEX:
    return GROUP_DEV;
  case BOOKS:
  case TIPS:
    return GROUP_READ;
  case CLOCK:
  case CALENDAR:
  case NOTES:
  case JOURNAL:
  case FILES:
  case REMINDERS:
  case CONTACTS:
  case FOCUS:
    return GROUP_WORK;
  case MAPS:
  case WEATHER:
    return GROUP_MAPS;
  case WEB:
    return GROUP_WEB;
  case SETTINGS:
  case WIFI:
  case BT:
  case CONTROL:
  case TASKS:
    return GROUP_SYSTEM;
  default:
    return GROUP_TOOLS;
  }
}
static const char *folder_suggestion(const struct folder *f) {
  static const char *const names[GROUP_COUNT] = {
      "My Apps",      "Games",        "Photo & Video", "Music & Audio",
      "Art & Design", "Productivity", "Utilities",     "Developer",
      "Internet",     "Reading",      "System",        "Outdoors"};
  if (!f || f->count < 2)
    return names[0];
  int tally[GROUP_COUNT] = {0}, most = 0;
  for (int i = 0; i < f->count; i++) {
    int k = app_group(f->app[i]);
    tally[k]++;
    if (tally[k] > tally[most])
      most = k;
  }
  if (most && 2 * tally[most] > f->count)
    return names[most];
  if (tally[GROUP_PHOTOS] + tally[GROUP_SOUND] + tally[GROUP_ART] == f->count)
    return tally[GROUP_ART] ? "Creativity" : "Media";
  if (tally[GROUP_WORK] + tally[GROUP_TOOLS] + tally[GROUP_DEV] == f->count)
    return "Productivity";
  if (tally[GROUP_SYSTEM] + tally[GROUP_TOOLS] + tally[GROUP_DEV] == f->count)
    return "Tools";
  if (tally[GROUP_GAMES] + tally[GROUP_PHOTOS] + tally[GROUP_SOUND] +
          tally[GROUP_READ] ==
      f->count)
    return "Entertainment";
  if (f->count == 2) {
    const char *label =
        fmt("%s & %s", app_title(f->app[0]), app_title(f->app[1]));
    if (g_utf8_strlen(label, -1) <= 24)
      return label;
  }
  return most && tally[most] > 1 ? names[most] : "Favorites";
}
static const char *folder_label(int id) {
  struct folder *f = folder_at(id);
  return f && *f->name ? f->name : folder_suggestion(f);
}
static void folder_line(GString *line, const struct folder *f) {
  g_string_append_printf(line, "folder/\t%s", f->name);
  for (int j = 0; j < f->count; j++)
    g_string_append_printf(line, "\t%s", identity(f->app[j]));
}
// Skip missing apps and reject duplicate memberships. A single survivor
// inherits the folder's cell. Zero survivors leave the cell free.
static int parse_folder(char *key, const struct slot *known, int count) {
  char *name = key + 8, *rest = strchr(name, '\t');
  if (!rest)
    return -1;
  *rest++ = 0;
  if (!g_utf8_validate(name, -1, NULL) || g_utf8_strlen(name, -1) > 24 ||
      strpbrk(name, "\r\n"))
    return -1;
  struct folder data = {0};
  g_strlcpy(data.name, name, sizeof data.name);
  while (rest && data.count < FOLDER_LIMIT) {
    char *app = strsep(&rest, "\t");
    int id = item_id(app);
    if (id <= 0 || is_widget(id) || is_folder(id) || !available(id) ||
        folder_contains(&data, id))
      continue;
    bool taken = false;
    for (int i = 0; i < count && !taken; i++)
      taken = known[i].id == id || folder_contains(folder_at(known[i].id), id);
    if (!taken)
      data.app[data.count++] = id;
  }
  if (data.count < 2)
    return data.count ? data.app[0] : -1;
  int id = new_folder();
  if (id >= 0)
    *folder_at(id) = data;
  return id;
}
static bool save_layout(void);
static bool save_folder_name(void) {
  struct folder *f = folder_at(inside.id);
  if (!f)
    return true;
  char *name = g_strstrip(input);
  if (strpbrk(name, "\r\n\t") || !g_utf8_validate(name, -1, NULL) ||
      g_utf8_strlen(name, -1) > 24) {
    message("Choose a name up to 24 characters.");
    return false;
  }
  if (!strcmp(name, folder_suggestion(f)))
    name = "";
  g_strlcpy(f->name, name, sizeof f->name);
  ++folder_generation;
  return save_layout();
}
static bool can_group(int from, int to) {
  // The dock always has five pinned positions. A pinned app can receive a
  // folder, and can move back onto the grid by trading places as usual.
  if (from < DOCK || from >= slot_count || to < 0 || to >= slot_count ||
      from == to)
    return false;
  int source = slots[from].id, target = slots[to].id;
  struct folder *f = folder_at(target);
  return !is_widget(source) && !is_folder(source) && !is_widget(target) &&
         (!is_folder(target) || (f && f->count < FOLDER_LIMIT));
}
static int group_slots(int from, int to) {
  if (!can_group(from, to))
    return -1;
  int id = slots[to].id;
  bool fresh = !is_folder(id);
  if (fresh) {
    id = new_folder();
    if (id < 0)
      return -1;
    struct folder *f = folder_at(id);
    f->app[f->count++] = slots[to].id;
    slots[to].id = id;
  }
  struct folder *f = folder_at(id);
  f->app[f->count++] = slots[from].id;
  memmove(slots + from, slots + from + 1,
          (slot_count - from - 1) * sizeof *slots);
  --slot_count;
  ++folder_generation;
  save_layout();
  if (fresh)
    open_folder(id);
  return id;
}
static int drop_cell(double x, double y, bool wide);
static bool ungroup_app(int folder, int index, double x, double y) {
  int slot = find_slot(folder);
  struct folder *f = folder_at(folder);
  if (slot < 0 || !f || index < 0 || index >= f->count ||
      slot_count >= MAX_SLOTS)
    return false;
  int cell = drop_cell(x, y, false);
  if (cell < 0 || occupied(cell) >= 0)
    cell = free_cell(desk.sheet * PER_PAGE, false);
  if (cell < 0)
    cell = free_cell(0, false);
  if (cell < 0)
    return false;
  int id = f->app[index];
  slots[slot_count++] = (struct slot){.id = id, .cell = cell};
  memmove(f->app + index, f->app + index + 1,
          (f->count - index - 1) * sizeof *f->app);
  if (--f->count == 1) {
    slots[slot].id = f->app[0];
    g_clear_pointer(&folders[folder - FOLDER_BASE], g_free);
  }
  ++folder_generation;
  close_folder();
  desk.sheet = cell / PER_PAGE;
  desk.position = desk.sheet;
  save_layout();
  return true;
}
