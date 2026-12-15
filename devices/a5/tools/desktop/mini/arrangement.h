// Each page has six groups of four cells. A group stays together through
// rotation, so a widget can trade places with a group without losing apps.
enum {
  DOCK = 5,
  FIRST_PAGE = 6,
  PER_PAGE = 24,
  PAGE_ONE = 1300,
  PAGE_TWO,
  FINISH_EDIT,
  ADD_WIDGET,
  CUSTOMIZE_HOME,
  CLOSE_GALLERY,
  NEXT_SHEET = 1320,
  WIDGET = 3600,
  W_CLOCK = WIDGET,
  W_BATTERY,
  W_CODEX,
  W_CALENDAR,
  W_NOTES,
  W_STORAGE,
  W_NETWORK,
  W_WEATHER,
  WIDGET_END,
  WIDGET_COUNT = WIDGET_END - WIDGET,
  WIDGET_ADD = 3620,
  WIDGET_REMOVE = 3640,
  WIDGET_SIZE = 3660,
  WIDGET_EDIT = 3680,
  MAX_SLOTS = MAX_EXTERNAL + 80,
  MAX_PAGES = MAX_SLOTS / PER_PAGE + 4
};
static const char *const widget_names[] = {"Clock",    "Batteries", "Codex",
                                           "Calendar", "Notes",     "Storage",
                                           "Wi-Fi",    "Weather"};
static const char *const widget_keys[] = {"clock",    "battery", "codex",
                                          "calendar", "notes",   "storage",
                                          "network",  "weather"};
static const int widget_dest[] = {CLOCK, BATTERY, CODEX, CALENDAR,
                                  NOTES, INFO,    WIFI,  WEATHER};
static const int defaults[] = {
    FILES,   TERMINAL,  CODEX,     SETTINGS, LIBRARY, CALENDAR,  CLOCK,
    NOTES,   CALC,      STORE,     WEB,      CONTROL, WIFI,      BT,
    CONVERT, SKETCH,    FOCUS,     PAIRS,    GLOW,    TRIO,      CAMERA,
    PHOTOS,  MAGNIFIER, REMINDERS, CONTACTS, JOURNAL, MUSIC,     MEMOS,
    BOOKS,   WEATHER,   FREEFORM,  GAMES,    TIPS,    SHORTCUTS, MAPS,
    TASKS,   OPALINE};
struct slot {
  int id, x, y, size, sheet, cell, w, h;
  bool small;
};
static struct slot slots[MAX_SLOTS];
static int slot_count, apps_mask = -1, page_count = 2, layout_catalog;
static struct {
  int sheet, held, target, landing, exchanged, launching, edge_dir, gallery;
  bool tracking, arranging, swipe, moved, compressing, returning;
  double x, y, position, from, start_x, start_y;
  int64_t down, hold, edge, settle, drop, entrance, pulse, group_due;
  bool grouping;
} desk = {.held = -1, .target = -1, .landing = -1, .exchanged = -1};
static bool is_widget(int id) { return id >= WIDGET && id < WIDGET_END; }
static bool wide_slot(const struct slot *s) {
  return is_widget(s->id) && !s->small;
}
static int find_slot(int id) {
  for (int i = 0; i < slot_count; i++)
    if (slots[i].id == id)
      return i;
  return -1;
}
static int occupied(int cell) {
  for (int i = 0; i < slot_count; i++) {
    struct slot *s = slots + i;
    if (s->cell == cell ||
        (cell >= 0 && wide_slot(s) && cell / 4 == s->cell / 4))
      return i;
  }
  return -1;
}
static int cell_for(int j, int cols) {
  int r = j / cols, c = j % cols;
  return (r / 2 * (cols / 2) + c / 2) * 4 + (r % 2) * 2 + c % 2;
}
static int free_cell(int start, bool wide) {
  for (int j = start; j < MAX_PAGES * PER_PAGE; j += wide ? 4 : 1) {
    int cell = wide ? j : j / PER_PAGE * PER_PAGE + cell_for(j % PER_PAGE, 6);
    if (occupied(cell) >= 0)
      continue;
    if (wide && (occupied(cell + 1) >= 0 || occupied(cell + 2) >= 0 ||
                 occupied(cell + 3) >= 0))
      continue;
    return cell;
  }
  return -1;
}
static bool is_folder(int id);
static struct folder *folder_at(int id);
static bool available(int id) {
  if (is_folder(id))
    return folder_at(id) != NULL;
  if (is_widget(id))
    return registered(widget_dest[id - WIDGET]);
  return id > 0 && registered(id) &&
         (id < CONVERT || id > TRIO || installed[id - CONVERT]);
}
static const char *identity(int id) {
  if (is_widget(id))
    return fmt("widget/%s", widget_keys[id - WIDGET]);
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count)
    return catalog[id - EXTERNAL].key;
  return app_title(id);
}
static int item_id(const char *key) {
  for (int j = 0; j < COUNT(defaults); j++)
    if (available(defaults[j]) && !strcmp(names[defaults[j]], key))
      return defaults[j];
  if (g_str_has_prefix(key, "widget/"))
    for (int j = 0; j < WIDGET_COUNT; j++)
      if (!strcmp(key + 7, widget_keys[j]))
        return WIDGET + j;
  return catalog_id(key);
}
#include "folders.h"
static void update_pages(void) {
  page_count = 2;
  for (int i = 0; i < slot_count; i++) {
    struct slot *s = slots + i;
    s->sheet = i < DOCK ? -1 : s->cell / PER_PAGE;
    page_count = MAX(page_count, s->sheet + 1);
  }
  if (desk.sheet >= page_count)
    desk.position = desk.sheet = page_count - 1;
  ++layout_generation;
  dirty = true;
}
#include "layout-store.h"
static bool save_layout(void) {
  GString *lines = g_string_new("Vela 2");
  for (int i = 0; i < slot_count; i++) {
    g_string_append_printf(lines, "\n%d %d ", slots[i].cell, slots[i].small);
    struct folder *f = folder_at(slots[i].id);
    if (f)
      folder_line(lines, f);
    else
      g_string_append(lines, identity(slots[i].id));
  }
  bool ok = store_layout(lines->str);
  g_string_free(lines, true);
  if (ok)
    update_pages();
  else
    apps_mask = -1;
  return ok;
}
static void append_app(int id, int start) {
  if (!available(id) || find_slot(id) >= 0 || grouped_app(id) ||
      slot_count >= MAX_SLOTS)
    return;
  int cell = slot_count < DOCK ? slot_count - DOCK : free_cell(start, false);
  if (cell < 0 && slot_count >= DOCK)
    cell = free_cell(0, false);
  if (cell >= 0 || slot_count < DOCK)
    slots[slot_count++] = (struct slot){.id = id, .cell = cell};
}
static void arrange_apps(void) {
  if (!desk.tracking && !desk.arranging && !inside.id)
    refresh_catalog();
  int mask = 0;
  for (int i = 0; i < 6; i++)
    if (installed[i])
      mask |= 1 << i;
  if (mask == apps_mask && layout_catalog == catalog_generation)
    return;
  apps_mask = mask;
  layout_catalog = catalog_generation;
  reset_folders();
  char *saved = g_malloc0(MAX_SLOTS * 288), *cursor;
  load_layout(saved, MAX_SLOTS * 288);
  bool modern = g_str_has_prefix(saved, "Vela 2\n");
  slot_count = 0;
  if (modern) {
    // Collect by position, including holes. Resolve missing dock entries
    // before laying out the grid. A removed package can never change IDs.
    struct slot *tmp = g_new0(struct slot, MAX_SLOTS);
    int count = 0;
    for (char *line = strtok_r(saved + 7, "\n", &cursor);
         line && count < MAX_SLOTS; line = strtok_r(NULL, "\n", &cursor)) {
      int cell, small, n = 0;
      if (sscanf(line, "%6d %1d %n", &cell, &small, &n) != 2 || !n ||
          cell < -DOCK || cell >= MAX_PAGES * PER_PAGE ||
          (small != 0 && small != 1))
        continue;
      int id = g_str_has_prefix(line + n, "folder/\t")
                   ? parse_folder(line + n, tmp, count)
                   : item_id(line + n);
      bool taken = false;
      for (int j = 0; j < count && !taken; j++)
        taken = folder_contains(folder_at(tmp[j].id), id);
      if (taken)
        continue;
      if (id <= 0 || !available(id) ||
          (is_widget(id) && (cell < 0 || (!small && cell % 4))))
        continue;
      tmp[count++] = (struct slot){
          .id = id, .cell = cell, .small = is_widget(id) && small};
    }
    for (int c = -DOCK; c < 0; c++) {
      int id = -1;
      for (int i = 0; i < count; i++)
        if (tmp[i].cell == c && find_slot(tmp[i].id) < 0) {
          id = tmp[i].id;
          break;
        }
      if (id < 0)
        for (int j = 0; j < COUNT(defaults); j++) {
          int a = defaults[j];
          if (!available(a) || find_slot(a) >= 0)
            continue;
          bool reserved = false;
          for (int i = 0; i < count; i++)
            if ((tmp[i].cell < 0 && tmp[i].id == a) ||
                folder_contains(folder_at(tmp[i].id), a))
              reserved = true;
          if (!reserved) {
            id = a;
            break;
          }
        }
      if (id > 0)
        append_app(id, 0);
    }
    for (int i = 0; i < count && slot_count < MAX_SLOTS; i++) {
      struct slot s = tmp[i];
      if (s.cell < 0 || occupied(s.cell) >= 0 || find_slot(s.id) >= 0 ||
          grouped_app(s.id))
        continue;
      if (wide_slot(&s) &&
          (occupied(s.cell + 1) >= 0 || occupied(s.cell + 2) >= 0 ||
           occupied(s.cell + 3) >= 0))
        continue;
      slots[slot_count++] = s;
    }
    g_free(tmp);
  } else {
    bool legacy = *saved != 0;
    int order[COUNT(defaults)], n = 0;
    for (char *line = strtok_r(saved, "\n", &cursor); line && n < COUNT(order);
         line = strtok_r(NULL, "\n", &cursor)) {
      int id = item_id(line);
      if (id <= 0 || id >= EXTERNAL)
        continue;
      bool dup = false;
      for (int k = 0; k < n; k++)
        dup |= order[k] == id;
      if (!dup)
        order[n++] = id;
    }
    for (int k = 0; k < COUNT(defaults); k++) {
      int id = defaults[k];
      if (!available(id))
        continue;
      bool dup = false;
      for (int j = 0; j < n; j++)
        dup |= order[j] == id;
      if (!dup)
        order[n++] = id;
    }
    for (int i = 0; i < MIN(DOCK, n); i++)
      append_app(order[i], 0);
    for (int i = DOCK; i < n; i++) {
      int cell = i < DOCK + FIRST_PAGE
                     ? 12 + cell_for(i - DOCK, 6)
                     : PER_PAGE + cell_for(i - DOCK - FIRST_PAGE, 6);
      if (!legacy && (order[i] == CAMERA || order[i] == PHOTOS))
        continue;
      slots[slot_count++] = (struct slot){.id = order[i], .cell = cell};
    }
    for (int i = 0; i < 3; i++)
      if (available(WIDGET + i))
        slots[slot_count++] = (struct slot){.id = WIDGET + i, .cell = i * 4};
  }
  g_free(saved);
  for (int i = 0; i < COUNT(defaults); i++)
    if (defaults[i] != CAMERA && defaults[i] != PHOTOS)
      append_app(defaults[i], 0);
  // Fill the first free row with installed touch games and personal apps.
  const char *games[] = {"desktop/supertux-screenpad.desktop",
                         "desktop/neverball.desktop",
                         "desktop/numptyphysics.desktop"};
  for (int i = 0; i < COUNT(games); i++)
    append_app(catalog_id(games[i]), 0);
  append_app(CAMERA, 0);
  append_app(PHOTOS, 0);
  for (int i = 0; i < catalog_count; i++)
    if (catalog[i].project)
      append_app(EXTERNAL + i, 0);
  for (int i = 0; i < catalog_count; i++)
    if (!catalog[i].alternate)
      append_app(EXTERNAL + i, 0);
  update_pages();
}
static bool swap_icons(int a, int z) {
  if (a == z || a < 0 || z < 0 || a >= slot_count || z >= slot_count ||
      (a < DOCK && is_widget(slots[z].id)) ||
      (z < DOCK && is_widget(slots[a].id)))
    return false;
  if (wide_slot(slots + a) || wide_slot(slots + z)) {
    if (a < DOCK || z < DOCK)
      return false;
    int g1 = slots[a].cell / 4, g2 = slots[z].cell / 4;
    for (int i = DOCK; i < slot_count; i++) {
      int cell = slots[i].cell;
      if (cell / 4 == g1)
        slots[i].cell = g2 * 4 + cell % 4;
      if (cell / 4 == g2)
        slots[i].cell = g1 * 4 + cell % 4;
    }
  } else {
    int id = slots[a].id;
    bool sm = slots[a].small;
    slots[a].id = slots[z].id;
    slots[a].small = slots[z].small;
    slots[z].id = id;
    slots[z].small = sm;
  }
  return save_layout();
}
static void modify_widget(int id, int op) {
  int i = find_slot(id);
  if (op == WIDGET_REMOVE && i >= DOCK) {
    memmove(slots + i, slots + i + 1, (slot_count - i - 1) * sizeof *slots);
    slot_count--;
  } else if (op == WIDGET_ADD && available(id) && i < 0 &&
             slot_count < MAX_SLOTS) {
    int c = free_cell(desk.sheet * PER_PAGE, true);
    if (c < 0)
      c = free_cell(0, true);
    if (c < 0) {
      message("Make space for a widget first.");
      return;
    }
    slots[slot_count++] = (struct slot){.id = id, .cell = c};
    desk.position = desk.sheet = c / PER_PAGE;
  } else if (op == WIDGET_SIZE && i >= DOCK) {
    struct slot *s = &slots[i];
    if (s->small) {
      int origin = s->cell;
      s->cell = -100;
      int c = origin / 4 * 4;
      for (int j = 0; j < 4; j++)
        if (occupied(c + j) >= 0) {
          c = free_cell(desk.sheet * PER_PAGE, true);
          break;
        }
      if (c < 0)
        c = free_cell(0, true);
      if (c < 0) {
        s->cell = origin;
        message("Make space for this size first.");
        return;
      }
      s->cell = c;
      desk.position = desk.sheet = c / PER_PAGE;
    }
    s->small = !s->small;
  } else
    return;
  desk.gallery = 0;
  desk.drop = 0;
  save_layout();
}
static int slot_at(double x, double y, bool drop) {
  int best = -1;
  double distance = 1e9;
  for (int i = 0; i < slot_count; i++) {
    struct slot s = slots[i];
    if (s.sheet >= 0 && s.sheet != desk.sheet)
      continue;
    double dx = fabs(x - s.x), dy = y - s.y;
    if (wide_slot(&s)) {
      if (dx <= s.w * .5 + 3 && fabs(dy) <= s.h * .5 + 3)
        return i;
      continue;
    }
    if (dx > (drop ? (i < DOCK ? 53 : 85) : s.size * .68) ||
        dy < -(drop ? 62 : s.size * .5 + 8) ||
        dy > (i < DOCK ? 46 : s.size * .5 + 34))
      continue;
    double r = dx * dx + dy * dy;
    if (r < distance) {
      best = i;
      distance = r;
    }
  }
  return best;
}
static void home_cancel(void) {
  close_folder();
  desk.grouping = false;
  desk.group_due = 0;
  desk.returning = false;
  desk.gallery = 0;
  desk.tracking = desk.swipe = desk.arranging = desk.moved = desk.compressing =
      false;
  desk.hold = desk.edge = desk.drop = desk.entrance = desk.settle = desk.pulse =
      0;
  desk.position = desk.sheet;
  desk.held = desk.target = desk.landing = desk.exchanged = -1;
}
static void turn_page(int sheet, int64_t now) {
  desk.returning = false;
  desk.from = desk.position;
  desk.sheet = CLAMP(sheet, 0, page_count - 1);
  desk.settle = reduce || fabs(desk.position - desk.sheet) < .001 ? 0 : now;
  if (!desk.settle)
    desk.position = desk.sheet;
  key_focus = -1;
  dirty = true;
}
// Returning from an app only uncovers the current page. This command is
// reserved for a single Home action made while the grid itself is in front.
static void home_shortcut(int64_t now) {
  bool editing = desk.arranging || desk.gallery || inside.id;
  double here = desk.position;
  home_cancel();
  if (!editing) {
    desk.position = here;
    turn_page(0, now);
    desk.returning = desk.settle != 0;
  }
  dirty = true;
}
static void home_down(double x, double y, int64_t now) {
  desk.grouping = false;
  desk.group_due = 0;
  desk.tracking = true;
  desk.entrance = desk.drop = desk.settle = 0;
  desk.position = desk.sheet;
  desk.swipe = desk.moved = false;
  desk.x = x;
  desk.y = y;
  desk.down = now;
  desk.held = slot_at(x, y, false);
  desk.target = -1;
  desk.compressing = desk.held >= 0 && !desk.arranging && !reduce;
  desk.hold = !desk.arranging && (desk.held >= 0 || pressed < 0)
                  ? now + (int[]){260, 430, 730}[hold_speed]
                  : 0;
}
static void home_due(int64_t now) {
  if (desk.tracking && desk.hold && now >= desk.hold) {
    desk.hold = 0;
    desk.arranging = true;
    pressed = -1;
    dirty = true;
  }
  if (desk.group_due && now >= desk.group_due) {
    desk.group_due = 0;
    desk.grouping =
        desk.tracking && desk.arranging && can_group(desk.held, desk.target);
    dirty = true;
  }
  if (desk.edge && now >= desk.edge) {
    desk.group_due = 0;
    desk.grouping = false;
    desk.edge = 0;
    turn_page(desk.sheet + desk.edge_dir, now);
  }
}
static void home_move(double x, double y, int64_t now) {
  double dx = x - press_x, dy = y - press_y;
  desk.x = x;
  desk.y = y;
  if (!desk.moved && dx * dx + dy * dy <= 121)
    return;
  desk.moved = true;
  desk.compressing = false;
  desk.hold = 0;
  pressed = -1;
  if (desk.arranging && desk.held >= 0) {
    int prior = desk.target;
    desk.target = slot_at(x, y, true);
    bool center = can_group(desk.held, desk.target) &&
                  hypot(x - slots[desk.target].x, y - slots[desk.target].y) <
                      slots[desk.target].size * .51;
    if (prior != desk.target || !center) {
      desk.group_due = 0;
      desk.grouping = false;
    }
    if (center && !desk.grouping && !desk.group_due)
      desk.group_due = now + 235;
    if ((x < 32 && desk.sheet) || (x > W - 32 && desk.sheet + 1 < page_count)) {
      desk.edge_dir = x < 32 ? -1 : 1;
      if (!desk.edge)
        desk.edge = now + 370;
    } else
      desk.edge = 0;
  } else {
    desk.held = -1;
    if (!desk.swipe && fabs(dx) > fabs(dy) * 1.25)
      desk.swipe = true;
    if (desk.swipe && !reduce) {
      double p = desk.sheet - dx / W;
      desk.position = p < 0 ? p * .16
                      : p > page_count - 1
                          ? page_count - 1 + (p - page_count + 1) * .16
                          : p;
    }
  }
  dirty = true;
}
static int drop_cell(double x, double y, bool wide);
static void place_tiles(void);
static bool home_up(double x, double y, bool cancel, int64_t now) {
  if (!desk.tracking)
    return false;
  // Only a previously armed target can accept a folder. Time spent
  // drawing a frame must not turn an ordinary drop into a hidden merge.
  desk.group_due = 0;
  if (!cancel)
    home_due(now);
  if (!cancel && !desk.moved && hypot(x - press_x, y - press_y) > 11)
    home_move(x, y, now);
  int i = desk.held;
  int merge = desk.grouping ? desk.target : -1;
  desk.grouping = false;
  desk.group_due = 0;
  desk.tracking = desk.compressing = false;
  desk.hold = desk.edge = 0;
  desk.held = desk.target = -1;
  if (desk.swipe) {
    double dx = press_x - x;
    int shift = (!cancel && (fabs(dx) > W * .21 ||
                             (fabs(dx) > 43 && now - desk.down < 260)))
                    ? (dx > 0 ? 1 : -1)
                    : 0;
    desk.swipe = false;
    turn_page(desk.sheet + shift, now);
    return true;
  }
  if (cancel)
    return true;
  if (desk.arranging && i >= 0) {
    int dest = slot_at(x, y, true);
    desk.exchanged = -1;
    if (desk.moved && dest >= 0 && dest == merge && can_group(i, dest) &&
        hypot(x - slots[dest].x, y - slots[dest].y) < slots[dest].size * .58) {
      int folder = group_slots(i, dest);
      if (folder >= 0) {
        place_tiles();
        desk.arranging = false;
        desk.drop = 0;
        return true;
      }
    }
    if (!desk.moved && is_folder(slots[i].id) && now - desk.down < 350) {
      open_folder(slots[i].id);
      return true;
    }
    bool large = wide_slot(&slots[i]);
    int cell = drop_cell(x, y, large);
    if (desk.moved && cell >= 0 && occupied(cell) < 0 && i >= DOCK) {
      if (large) {
        int src = slots[i].cell / 4, dst = cell / 4;
        for (int j = DOCK; j < slot_count; j++)
          if (slots[j].cell / 4 == dst)
            slots[j].cell = src * 4 + slots[j].cell % 4;
      }
      slots[i].cell = cell;
      save_layout();
    } else if (desk.moved && dest >= 0 && dest != i) {
      bool group = large || wide_slot(&slots[dest]);
      if (swap_icons(i, dest) && !group) {
        desk.exchanged = i;
        i = dest;
      }
    } else if (!desk.moved && is_widget(slots[i].id) && now - desk.down < 350) {
      desk.gallery = slots[i].id;
    }
    place_tiles();
    desk.landing = i;
    desk.start_x = desk.moved ? x : slots[i].x;
    desk.start_y = (desk.moved ? y : slots[i].y) - 18;
    desk.drop = reduce ? 0 : now;
    return true;
  }
  if (desk.moved)
    return true;
  int id = at(x, y);
  if (desk.arranging && id < 0 && now - desk.down < 250) {
    home_cancel();
    return true;
  }
  return false;
}
static double ease(double t) {
  double r = 1 - CLAMP(t, 0., 1.);
  return 1 - r * r * r;
}
static void home_advance(int64_t now) {
  if (desk.compressing && now - desk.down >= 100)
    desk.compressing = false;
  if (desk.settle) {
    double duration =
        desk.returning ? 255. + MIN(180., fabs(desk.from) * 45.) : 210.;
    double t = CLAMP((now - desk.settle) / duration, 0., 1.);
    double k = desk.returning ? t * t * (3. - 2. * t) : ease(t);
    desk.position = desk.from + (desk.sheet - desk.from) * k;
    if (t >= 1) {
      desk.settle = 0;
      desk.returning = false;
    }
  }
  if (desk.entrance && now - desk.entrance >= 420)
    desk.entrance = 0;
  if (desk.pulse && now - desk.pulse >= 220)
    desk.pulse = 0;
  if (desk.drop && now - desk.drop >= 190)
    desk.drop = 0;
}
static bool home_moving(void) {
  return page == HOME && !desk.gallery && !inside.id && H >= 680 && !covered &&
         !locked && !reduce &&
         (desk.compressing || desk.arranging || desk.entrance || desk.drop ||
          desk.settle || desk.pulse);
}
