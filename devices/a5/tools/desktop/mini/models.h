// model/list describes the account and provider, including future effort IDs.
// Only these two preferences are persisted. Never cache an account response.
enum {
  MODEL_MENU = 2200,
  MODEL_RELOAD,
  MODEL_EARLIER,
  MODEL_LATER,
  MODEL_DONE,
  EFFORT_EARLIER,
  EFFORT_LATER,
  MODEL_AUTO,
  HISTORY_OLDER,
  HISTORY_NEWER,
  CHAT_TOOLS,
  CHAT_FILES,
  CHAT_COPY,
  CHAT_EDIT,
  CHAT_BOTTOM,
  CHAT_TOP,
  CHAT_RETRY,
  DICTATE_NOW,
  MODEL_SELECT = 2240,
  EFFORT_SELECT = 2310,
  CHAT_MAX = 2350,
  MAX_MODELS = 64,
  MAX_LEVELS = 16,
  MODEL_ROWS = 6,
  EFFORT_ROWS = 7
};
struct effort {
  char id[36], hint[144];
};
struct model_info {
  char id[144], name[128], description[212];
  int count, normal;
  struct effort levels[MAX_LEVELS];
};
static struct {
  struct model_info *items;
  int count, selected, level, default_item, start, level_start;
  char id[144], effort[36], title[128];
  bool loaded, confirmed;
} models;
static int arrlen(J *);
static void load_model_choice(void) {
  char data[1024];
  load(pref("codex-model"), data, sizeof data, "");
  J *choice = json_tokener_parse(data);
  safe_text(models.id, sizeof models.id, str(choice, "model"));
  safe_text(models.effort, sizeof models.effort, str(choice, "effort"));
  safe_text(models.title, sizeof models.title, str(choice, "name"));
  if (choice)
    json_object_put(choice);
}
static void reset_models(void) {
  g_free(models.items);
  models.items = g_new0(struct model_info, MAX_MODELS);
  models.count = models.default_item = models.selected = models.level =
      models.start = models.level_start = 0;
  models.confirmed = models.loaded = false;
}
static void request_models(const char *cursor) {
  J *p = obj();
  json_object_object_add(p, "limit", json_object_new_int(48));
  json_object_object_add(p, "includeHidden", json_object_new_boolean(false));
  if (*cursor)
    put_s(p, "cursor", cursor);
  request(8, "model/list", p);
  status_line("Checking available models…");
}
static bool model_token(const char *s, size_t bound) {
  if (!s || !*s || strlen(s) >= bound || !g_utf8_validate(s, -1, NULL))
    return false;
  for (; *s; s++)
    if ((unsigned char)*s < 33 || *s == 127)
      return false;
  return true;
}
static void select_model(int index) {
  if (index < 0 || index >= models.count)
    return;
  models.selected = index;
  struct model_info *m = models.items + index;
  models.level = m->normal;
  if (!strcmp(models.id, m->id))
    for (int k = 0; k < m->count; k++)
      if (!strcmp(m->levels[k].id, models.effort))
        models.level = k;
  models.level_start = models.level / EFFORT_ROWS * EFFORT_ROWS;
}
static bool parse_models(J *res) {
  if (!models.items)
    reset_models();
  J *data = field(res, "data");
  int before = models.count;
  for (int i = 0; i < arrlen(data) && models.count < MAX_MODELS; i++) {
    J *item = json_object_array_get_idx(data, i);
    const char *id = str(item, "model"), *name = str(item, "displayName");
    if (!*id)
      id = str(item, "id");
    if (json_object_get_boolean(field(item, "hidden")) ||
        !model_token(id, sizeof models.id))
      continue;
    bool dup = false;
    for (int j = 0; j < models.count; j++)
      if (!strcmp(models.items[j].id, id))
        dup = true;
    if (dup)
      continue;
    if (json_object_get_boolean(field(item, "isDefault")))
      models.default_item = models.count;
    struct model_info *m = models.items + models.count++;
    safe_text(m->id, sizeof m->id, id);
    safe_text(m->name, sizeof m->name, *name ? name : id);
    safe_text(m->description, sizeof m->description, str(item, "description"));
    g_strdelimit(m->name, "\r\n\t", ' ');
    g_strdelimit(m->description, "\r\n\t", ' ');
    J *a = field(item, "supportedReasoningEfforts");
    for (int j = 0; j < arrlen(a) && m->count < MAX_LEVELS; j++) {
      J *o = json_object_array_get_idx(a, j);
      const char *v = str(o, "reasoningEffort");
      if (!model_token(v, sizeof models.effort))
        continue;
      if (!strcmp(v, str(item, "defaultReasoningEffort")))
        m->normal = m->count;
      struct effort *e = m->levels + m->count++;
      safe_text(e->id, sizeof e->id, v);
      safe_text(e->hint, sizeof e->hint, str(o, "description"));
      g_strdelimit(e->hint, "\r\n\t", ' ');
    }
  }
  const char *next = str(res, "nextCursor");
  if (*next && models.count < MAX_MODELS && models.count > before && chat.tx) {
    request_models(next);
    return false;
  }
  models.loaded = models.count > 0;
  int index = models.default_item;
  for (int i = 0; i < models.count; i++)
    if (!strcmp(models.id, models.items[i].id))
      index = i;
  models.start = index / MODEL_ROWS * MODEL_ROWS;
  select_model(index);
  if (models.loaded) {
    struct model_info *m = models.items + index;
    models.confirmed =
        !strcmp(m->id, models.id) &&
        (!*models.effort ||
         (m->count && !strcmp(models.effort, m->levels[models.level].id)));
  }
  return true;
}
static bool save_model(bool automatic) {
  if (!automatic && (!models.loaded || models.selected >= models.count))
    return false;
  J *p = obj();
  if (!automatic) {
    struct model_info *m = &models.items[models.selected];
    put_s(p, "model", m->id);
    put_s(p, "name", m->name);
    if (m->count)
      put_s(p, "effort", m->levels[models.level].id);
  }
  bool ok = store("codex-model",
                  json_object_to_json_string_ext(p, JSON_C_TO_STRING_PLAIN));
  json_object_put(p);
  if (ok) {
    load_model_choice();
    models.confirmed = !automatic;
  }
  return ok;
}
static const char *level_title(const char *s) {
  const char *keys[] = {"none",  "minimal", "low",   "medium",    "high",
                        "xhigh", "max",     "ultra", "persistent"};
  const char *values[] = {"None",       "Minimal", "Low",   "Medium",    "High",
                          "Extra high", "Max",     "Ultra", "Persistent"};
  for (int i = 0; i < COUNT(keys); i++)
    if (!strcmp(s, keys[i]))
      return values[i];
  return s;
}
