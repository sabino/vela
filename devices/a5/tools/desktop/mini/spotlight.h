// Search is local. Keep a short-lived list of titles, never network requests,
// history or an index of the user's files. Revalidate projects on launch.
enum {
  INDEX_LIMIT = MAX_EXTERNAL + 144,
  FIND_PROJECT = 1900,
  FIND_DESKTOP,
  FIND_MATH,
  FIND_NOTE
};
struct match {
  int action, icon, score;
  char title[124], detail[72], address[192];
};
static struct match *index_items;
static int index_count, shown_results;
static struct match displayed[10];
static char last_query[sizeof input];
static void index_item(int target, int art, const char *name,
                       const char *detail, const char *addr) {
  if (index_count == INDEX_LIMIT || !name || !valid_label(name) ||
      strlen(addr) >= sizeof index_items[0].address)
    return;
  struct match *m = &index_items[index_count++];
  m->action = target;
  m->icon = art;
  g_strlcpy(m->title, name, sizeof m->title);
  g_strlcpy(m->detail, detail, sizeof m->detail);
  g_strlcpy(m->address, addr, sizeof m->address);
}
static void build_index(void) {
  if (index_items)
    g_free(index_items);
  index_count = 0;
  index_items = g_new0(struct match, INDEX_LIMIT);
  if (store_search) {
    refresh_catalog();
    for (int i = 1; i < COUNT(ids); i++)
      if (listed(i))
        index_item(STORE_FOCUS + i, i, names[i],
                   shop_open(i) ? "Open in App Store" : "Get in App Store",
                   shop_caption(i));
    for (int j = 0; j < catalog_count; j++)
      if (listed(EXTERNAL + j))
        index_item(STORE_FOCUS + EXTERNAL + j, EXTERNAL + j, catalog[j].title,
                   shop_open(EXTERNAL + j) ? "On this iPad"
                                           : "Get in App Store",
                   catalog[j].key);
    return;
  }
  const char *aliases[] = {
      "",
      "",
      "timer stopwatch",
      "write memo",
      "math",
      "install games",
      "preferences",
      "control center",
      "apps",
      "file manager",
      "shell",
      "chat ai assistant voice",
      "",
      "units",
      "draw",
      "timer",
      "",
      "",
      "",
      "web internet",
      "wifi network wireless",
      "devices headphones pair",
      "photo video selfie",
      "images library gallery",
      "zoom lens",
      "tasks checklist",
      "people address book",
      "diary",
      "songs mp3 audio wav player",
      "recording microphone audio recorder",
      "read library ebooks text markdown",
      "city forecast rain temperature climate",
      "draw board pencil sketch whiteboard",
      "play arcade SuperTux Neverball",
      "guide help gestures",
      "quick actions favorites",
      "directions map places openstreetmap",
      "processes services memory cpu performance task manager",
      "charge",
      "brightness dark light theme keyboard appearance",
      "auto lock sleep password",
      "version",
      "desktop"};
  _Static_assert(COUNT(aliases) == APPS + 1,
                 "Search aliases must match the app registry");
  if (!notes_search) {
    if (settings_search) {
      for (int j = 0; j < COUNT(topics); j++)
        index_item(OPTION + topics[j].id, topics[j].art, topics[j].title,
                   "Settings", topics[j].keywords);
      return;
    }
    for (int i = 1; i <= APPS; i++) {
      if (!registered(i) || i == SEARCH ||
          (i >= CONVERT && i <= TRIO && !installed[i - CONVERT]))
        continue;
      index_item(i, i,
                 i == APPS      ? "Desktop"
                 : i == CONTROL ? "Control Center"
                                : names[i],
                 (i == WIFI || i == BT || i >= BATTERY) ? "Settings" : "App",
                 aliases[i]);
    }
    for (int j = 0; j < COUNT(topics); j++)
      if (topics[j].id >= GENERAL)
        index_item(OPTION + topics[j].id, topics[j].art, topics[j].title,
                   "Settings", topics[j].keywords);
    index_item(MY_APPS, LIBRARY, "My apps", "App Library", "projects");
  }
  for (int i = 0; i < COUNT(notes); i++) {
    if (!registered(NOTES) || (!notes_search && private_notes) ||
        note_in_bin(i) || !*notes[i])
      continue;
    char *line =
        g_utf8_substring(notes[i], 0, MIN(26, g_utf8_strlen(notes[i], -1)));
    line[strcspn(line, "\r\n")] = 0;
    index_item(FIND_NOTE + i, NOTES, *line ? line : "Untitled", "Notes", "");
    g_free(line);
  }
  if (hide_apps || notes_search)
    return;
  refresh_catalog();
  for (int i = 0; i < catalog_count; i++) {
    if (!available(EXTERNAL + i))
      continue;
    const struct entry *e = catalog + i;
    index_item(e->project ? FIND_PROJECT : FIND_DESKTOP, EXTERNAL + i, e->title,
               e->project ? "My apps" : "Linux app", e->key);
  }
}
static int result_rows(void) { return H > W ? 7 : 3; }
static int score_match(const struct match *m, const char *text) {
  if (notes_search && m->action >= FIND_NOTE &&
      m->action < FIND_NOTE + COUNT(notes)) {
    char *body = g_utf8_casefold(notes[m->action - FIND_NOTE], -1);
    bool found = strstr(body, text) != NULL;
    g_free(body);
    if (found)
      return 5;
  }
  char *s = g_utf8_casefold(m->title, -1);
  int score = ((!strcmp(text, "super tux") || !strcmp(text, "super tux 2")) &&
               !strcmp(s, "supertux"))
                  ? 7
              : !strcmp(s, text)                           ? 6
              : g_str_has_prefix(s, text)                  ? 5
              : g_str_match_string(text, s, true)          ? 4
              : g_str_match_string(text, m->address, true) ? 3
              : strstr(s, text)                            ? 2
                                                           : 0;
  g_free(s);
  return score;
}
static bool simple_sum(const char *text, struct match *m) {
  char *end;
  double a = g_ascii_strtod(text, &end);
  if (end == text)
    return false;
  while (*end == ' ')
    end++;
  char op = *end;
  if (!op || !strchr("+-*/x", op))
    return false;
  char *right = end + 1;
  double b = g_ascii_strtod(right, &end);
  if (end == right || *end || (op == '/' && b == 0))
    return false;
  double value = op == '+'   ? a + b
                 : op == '-' ? a - b
                 : op == '/' ? a / b
                             : a * b;
  if (!isfinite(value))
    return false;
  m->action = FIND_MATH;
  m->icon = CALC;
  g_ascii_formatd(m->title, sizeof m->title, "%.12g", value);
  strcpy(m->detail, "Calculator");
  return true;
}
static int find_matches(void) {
  if (strcmp(last_query, input)) {
    first_result = 0;
    g_strlcpy(last_query, input, sizeof last_query);
  }
  char *text = g_utf8_casefold(input, -1);
  g_strstrip(text);
  int found = 0, rows = result_rows();
  shown_results = 0;
  if (!store_search && registered(CALC) && *text &&
      simple_sum(text, &displayed[0])) {
    found = shown_results = 1;
  }
  for (int i = 0; i < index_count; i++)
    index_items[i].score = *text ? score_match(index_items + i, text) : 0;
  for (int j = 7; j >= 2; j--)
    for (int i = 0; i < index_count; i++) {
      struct match *m = index_items + i;
      if (m->score == j && found++ >= first_result && shown_results < rows)
        displayed[shown_results++] = *m;
    }
  g_free(text);
  return found;
}
static void choose_result(int row) {
  if (row < 0 || row >= shown_results)
    return;
  struct match m = displayed[row];
  close_panel();
  int id = m.action;
  if (id >= STORE_FOCUS && id < STORE_FOCUS + EXTERNAL + MAX_EXTERNAL) {
    int item = id - STORE_FOCUS;
    if (page != STORE)
      go(STORE);
    if (listed(item))
      shop_jump(item);
    return;
  }
  if ((id >= OPTION && id <= OPTION + APPS) ||
      (id >= OPTION + GENERAL && id < OPTION + SETTINGS_END)) {
    open_target(SETTINGS);
    settings_section(id - OPTION);
  } else if (id == FIND_PROJECT || id == FIND_DESKTOP)
    launch_entry(m.address);
  else if (id >= FIND_NOTE && id < FIND_NOTE + COUNT(notes)) {
    note.filter = 0;
    select_note(id - FIND_NOTE);
    open_target(NOTES);
  } else if (id == FIND_MATH) {
    digit(0);
    result(g_ascii_strtod(m.title, NULL));
    open_target(CALC);
  } else if (id >= BATTERY && id <= APPS) {
    open_target(SETTINGS);
    settings_section(id);
  } else
    open_target(id);
  explicit_bzero(&m, sizeof m);
}
static void finish_query(void) {
  if (!*input)
    return;
  find_matches();
  choose_result(0);
}
static int search_width(void) { return MIN(644, W - 76); }
static int search_y(void) { return H > W ? 82 : 34; }
static int search_bottom(void) {
  return search_y() + (*input ? 149 + result_rows() * 62 : 318);
}
static void spotlight(void) {
  int w = search_width(), x = (W - w) / 2, y = search_y();
  bool cached = !store_search &&
                (!removed_apps || !g_hash_table_size(removed_apps)) &&
                !notes_search && !settings_search && !*input && w == 644 &&
                draw_plate("search", dark, x - 9, y - 9, w + 18, 341);
  if (!cached) {
    frosted(x, y, w, 70, 35);
    ring(x + 33, y + 32, 10, 2.5, 1, lettering(MUTED), 1);
    line(x + 41, y + 40, x + 48, y + 47, 2.8, lettering(MUTED), 1);
    int len = g_utf8_strlen(input, -1), limit = MAX(22, (w - 126) / 15);
    const char *q = g_utf8_offset_to_pointer(input, MAX(0, len - limit));
    txt(x + 64, y + 35, 23, 490, *input ? INK : MUTED, L, w - 129,
        *input            ? q
        : store_search    ? "Search App Store"
        : notes_search    ? "Search Notes"
        : settings_search ? "Search Settings"
                          : "Search");
    int cursor;
    pango_layout_get_pixel_size(layout, &cursor, NULL);
    box(x + 61 + (*input ? cursor + 5 : 0), y + 21, 2.5, 29, 1, BLUE, 1);
    hit(QUERY_FOCUS, x, y, w - 60, 70);
    cross_button(*input ? QUERY_CLEAR : DISMISS, x + w - 35, y + 35);
  } else {
    hit(QUERY_FOCUS, x, y, w - 60, 70);
    hit(DISMISS, x + w - 57, y + 13, 44, 44);
  }
  int total = find_matches();
  y += 85;
  if (!*input && store_search) {
    frosted(x, y, w, 233, 29);
    txt(x + 23, y + 30, 17, 665, INK, L, w - 48, "App Store");
    int featured[] = {WEB, TASKS, CAMERA};
    for (int i = 0; i < 3; i++) {
      int id = featured[i], ty = y + 53 + i * 56;
      displayed[i].action = STORE_FOCUS + id;
      icon(id, x + 39, ty + 25, 34);
      txt(x + 72, ty + 25, 17, 550, INK, L, w - 120, names[id]);
      chevron(x + w - 29, ty + 25, 1, lettering(MUTED));
      hit(RESULT + i, x + 12, ty, w - 24, 52);
    }
    shown_results = 3;
    return;
  }
  if (!*input && notes_search) {
    frosted(x, y, w, 233, 29);
    txt(x + 23, y + 30, 17, 665, INK, L, w - 48, "Notes");
    for (int i = 0; i < MIN(3, index_count); i++) {
      int ty = y + 53 + i * 56;
      displayed[i] = index_items[i];
      icon(NOTES, x + 39, ty + 25, 33);
      txt(x + 72, ty + 25, 17, 550, INK, L, w - 120, displayed[i].title);
      hit(RESULT + i, x + 12, ty, w - 24, 52);
    }
    shown_results = MIN(3, index_count);
    if (!shown_results)
      txt(x + w / 2, y + 111, 18, 510, MUTED, C, w - 40, "No saved notes");
    return;
  }
  if (!*input && settings_search) {
    frosted(x, y, w, 233, 29);
    txt(x + 23, y + 30, 17, 665, INK, L, w - 48, "Settings");
    int indices[] = {3, 4, 5};
    for (int i = 0; i < 3; i++) {
      const struct section_entry *e = topics + indices[i];
      int ty = y + 53 + i * 56;
      icon(e->art, x + 39, ty + 25, 33);
      txt(x + 72, ty + 25, 17, 550, INK, L, w - 120, e->title);
      chevron(x + w - 28, ty + 25, 1, lettering(MUTED));
      displayed[i].action = OPTION + e->id;
      hit(RESULT + i, x + 12, ty, w - 24, 52);
    }
    shown_results = 3;
    return;
  }
  if (!*input) {
    if (!cached) {
      frosted(x, y, w, 233, 29);
      txt(x + 23, y + 30, 17, 670, INK, L, w - 56, "Suggestions");
    }
    int choices[] = {CODEX, WEB,     NOTES,   CALC, FILES, SETTINGS,
                     STORE, LIBRARY, CONTROL, WIFI, BT},
        tiles[6], n = 0;
    for (int i = 0; i < COUNT(choices) && n < 6; i++)
      if (available(choices[i]))
        tiles[n++] = choices[i];
    for (int i = 0; i < n; i++) {
      double step = (w - 22.) / 6, cx = x + 11 + (i + .5) * step;
      int id = tiles[i];
      if (!cached) {
        icon(id, cx, y + 89, 56);
        txt(cx, y + 137, 14, 560, INK, C, step - 4, names[id]);
      }
      hit(RESULT + i, cx - step / 2, y + 52, step, 103);
      displayed[i].action = id;
    }
    if (!cached)
      line(x + 19, y + 163, x + w - 19, y + 163, 1, lettering(MUTED), .17);
    const int ids[] = {WIFI, BT, DISPLAY};
    for (int i = 0; i < 3; i++) {
      int id = ids[i], u = x + 12 + i * (w - 24) / 3;
      if (!cached) {
        icon(id, u + 29, y + 197, 31);
        txt(u + 55, y + 197, 16, 580, INK, L, w / 3 - 68, names[id]);
      }
      hit(RESULT + 6 + i, u, y + 167, (w - 24) / 3, 59);
      displayed[i + 6].action = id;
    }
    shown_results = 9;
    return;
  }
  int h = shown_results ? 59 + shown_results * 62 : 144;
  frosted(x, y, w, h, 28);
  if (!total) {
    txt(x + w / 2, y + 58, 21, 650, INK, C, w - 56, "No matches");
    txt(x + w / 2, y + 91, 16, 510, MUTED, C, w - 56,
        "Try an app, a setting, a note title or a calculation.");
    return;
  }
  txt(x + 23, y + 26, 16, 660, MUTED, L, w - 184,
      first_result ? "More results"
      : total == 1 ? "Top hit"
                   : "Top matches");
  if (first_result) {
    chevron(x + w - 85, y + 26, -1, BLUE);
    hit(LESS_RESULTS, x + w - 108, y + 4, 46, 44);
  }
  if (total > first_result + shown_results) {
    chevron(x + w - 33, y + 26, 1, BLUE);
    hit(MORE_RESULTS, x + w - 56, y + 4, 46, 44);
  }
  for (int i = 0; i < shown_results; i++) {
    int u = y + 48 + i * 62;
    struct match *m = displayed + i;
    if (!i)
      box(x + 11, u, w - 22, 61, 18, dark ? 0x24426d : 0xcde1ff, .84);
    else if (i > 1)
      line(x + 77, u, x + w - 24, u, 1, lettering(MUTED), .18);
    icon(m->icon, x + 44, u + 30, 42);
    txt(x + 80, u + 19, 17, 640, INK, L, w - 148, m->title);
    txt(x + 80, u + 41, 14, 500, MUTED, L, w - 148, m->detail);
    if (!i)
      key_art(EDIT + 34, x + w - 39, u + 30, lettering(BLUE));
    else
      chevron(x + w - 39, u + 30, 1, lettering(MUTED));
    hit(RESULT + i, x + 11, u, w - 22, 61);
  }
}
