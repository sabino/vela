// Five dock slots followed by two pages. The file contains one app name per
// line. Ignore duplicates, removed apps, and unknown entries on every reload.
enum { DOCK = 5, FIRST_PAGE = 6, PAGE_ONE = 1300, PAGE_TWO, FINISH_EDIT };
static const int defaults[] = {FILES,    TERMINAL, CODEX, SETTINGS, LIBRARY,
                               CALENDAR, CLOCK,    NOTES, CALC,     STORE,
                               WEB,      CONTROL,  WIFI,  BT,       CONVERT,
                               SKETCH,   FOCUS,    PAIRS, GLOW,     TRIO};
struct slot {
  int id, x, y, size, sheet;
};
static struct slot slots[COUNT(defaults)];
static int slot_count, apps_mask = -1;
static struct {
  int sheet, held, target, landing, exchanged, launching;
  bool tracking, arranging, swipe, moved, compressing;
  double x, y, position, from, start_x, start_y;
  int64_t down, hold, edge, settle, drop, entrance, pulse;
} desk = {.held = -1, .target = -1, .landing = -1, .exchanged = -1};

static void arrange_apps(void) {
  int mask = 0;
  for (int i = 0; i < 6; ++i)
    if (installed[i])
      mask |= 1 << i;
  if (mask == apps_mask)
    return;
  apps_mask = mask;
  bool want[COUNT(names)] = {0};
  for (int i = 0; i < COUNT(defaults); i++) {
    int id = defaults[i];
    want[id] = id < CONVERT || id > TRIO || installed[id - CONVERT];
  }
  char saved[512], *cursor;
  load(pref("home-order"), saved, sizeof saved, "");
  slot_count = 0;
  for (char *name = strtok_r(saved, "\n", &cursor); name;
       name = strtok_r(NULL, "\n", &cursor))
    for (int id = 0; id < COUNT(names); id++)
      if (want[id] && !strcmp(name, names[id])) {
        slots[slot_count++].id = id;
        want[id] = false;
      }
  for (int i = 0; i < COUNT(defaults); i++)
    if (want[defaults[i]])
      slots[slot_count++].id = defaults[i];
}
static bool swap_icons(int a, int z) {
  int id = slots[a].id;
  slots[a].id = slots[z].id;
  slots[z].id = id;
  GString *line = g_string_new(NULL);
  for (int i = 0; i < slot_count; i++) {
    if (i)
      g_string_append_c(line, '\n');
    g_string_append(line, names[slots[i].id]);
  }
  bool ok = store("home-order", line->str);
  g_string_free(line, true);
  if (!ok) {
    slots[z].id = slots[a].id;
    slots[a].id = id;
  }
  return ok;
}
static int slot_at(double x, double y, bool drop) {
  int best = -1;
  double distance = 1e9;
  for (int i = 0; i < slot_count; i++) {
    struct slot s = slots[i];
    if (s.sheet >= 0 && s.sheet != desk.sheet)
      continue;
    double dx = fabs(x - s.x), dy = y - s.y;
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
  desk.tracking = desk.swipe = desk.arranging = desk.moved = desk.compressing =
      false;
  desk.hold = desk.edge = desk.drop = desk.entrance = desk.settle = desk.pulse =
      0;
  desk.position = desk.sheet;
  desk.held = desk.target = desk.landing = desk.exchanged = -1;
}
static void turn_page(int sheet, int64_t now) {
  desk.from = desk.position;
  desk.sheet = CLAMP(sheet, 0, 1);
  desk.settle = reduce || fabs(desk.position - desk.sheet) < .001 ? 0 : now;
  if (!desk.settle)
    desk.position = desk.sheet;
  key_focus = -1;
  dirty = true;
}
static void home_down(double x, double y, int64_t now) {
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
  desk.hold = desk.held >= 0 && !desk.arranging ? now + 430 : 0;
}
static void home_due(int64_t now) {
  if (desk.tracking && desk.hold && now >= desk.hold) {
    desk.hold = 0;
    desk.arranging = true;
    pressed = -1;
    dirty = true;
  }
  if (desk.edge && now >= desk.edge) {
    desk.edge = 0;
    turn_page(1 - desk.sheet, now);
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
    desk.target = slot_at(x, y, true);
    if ((x < 32 && desk.sheet) || (x > W - 32 && !desk.sheet)) {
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
      desk.position = p < 0 ? p * .16 : p > 1 ? 1 + (p - 1) * .16 : p;
    }
  }
  dirty = true;
}
static bool home_up(double x, double y, bool cancel, int64_t now) {
  if (!desk.tracking)
    return false;
  if (!cancel)
    home_due(now);
  if (!cancel && !desk.moved && hypot(x - press_x, y - press_y) > 11)
    home_move(x, y, now);
  int i = desk.held;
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
    if (desk.moved && dest >= 0 && dest != i && swap_icons(i, dest)) {
      desk.exchanged = i;
      i = dest;
    }
    desk.landing = i;
    desk.start_x = desk.moved ? x : slots[i].x;
    desk.start_y = (desk.moved ? y : slots[i].y) - 18;
    desk.drop = reduce ? 0 : now;
    return true;
  }
  if (desk.moved)
    return true;
  int id = at(x, y);
  if (desk.arranging && id != PAGE_ONE && id != PAGE_TWO) {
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
    double t = (now - desk.settle) / 210.;
    desk.position = desk.from + (desk.sheet - desk.from) * ease(t);
    if (t >= 1)
      desk.settle = 0;
  }
  if (desk.entrance && now - desk.entrance >= 360)
    desk.entrance = 0;
  if (desk.pulse && now - desk.pulse >= 220)
    desk.pulse = 0;
  if (desk.drop && now - desk.drop >= 190)
    desk.drop = 0;
}
static bool home_moving(void) {
  return page == HOME && H >= 680 && !covered && !locked && !reduce &&
         (desk.compressing || desk.arranging || desk.entrance || desk.drop ||
          desk.settle || desk.pulse);
}
