// Accept only contacts whose first sample is inside a narrow edge band.
// Home swipes stay fast. A deliberate upward swipe or a short hold after
// lifting the page enters the same switcher as a double Home press.
enum { NAV_NONE, NAV_LEFT, NAV_BOTTOM, NAV_HELD };
enum { SIDE_BAND = 16, FLOOR_BAND = 19 };
static struct {
  int edge;
  double x, y, dx, dy;
  int64_t start, due;
} navigation;
static void handle_request(int id);
static void open_target(int id);
enum { RETURN_PREVIOUS = -14003 };
static bool defer_external(int to);
static void clear_navigation(void) { navigation = (typeof(navigation)){0}; }
static bool start_navigation(int kind, double x, double y, int64_t now) {
  if (locked || (panel && panel != SYSTEM_KEYS) || clock_app.ringing ||
      (page == SWITCHER && tasks.confirm))
    return false;
  navigation = (typeof(navigation)){kind, x, y, 0, 0, now, 0};
  pressed = -1;
  stop_tour();
  return true;
}
static void previous_task(void) {
  if (covered && defer_external(RETURN_PREVIOUS))
    return;
  int serial = 0;
  if (covered) {
    struct win *active = NULL;
    for (struct win *w = wins; w; w = w->next)
      if (!w->minimized &&
          (!active || w->active || (!active->active && w->used > active->used)))
        active = w;
    if (active)
      serial = active->serial;
  }
  rebuild_tasks();
  for (int i = 0; i < tasks.total; i++) {
    struct card c = tasks.cards[i];
    if (c.serial ? c.serial == serial : (!covered && c.id == page))
      continue;
    struct win *w = c.serial ? window_for_serial(c.serial) : NULL;
    if (c.serial && (!w || w->closing))
      continue;
    if (!w && c.id <= 0)
      continue;
    if (panel)
      close_panel();
    park_editor();
    if (w) {
      if (page == SWITCHER)
        go(HOME);
      activate_window(w);
    } else if (c.id >= EXTERNAL) {
      if (covered)
        handle_request(HOME);
      action(c.id);
    } else
      open_target(c.id);
    return;
  }
  if (covered || page != HOME)
    open_target(HOME);
}
static void navigation_move(double x, double y, int64_t now) {
  navigation.dx = x - navigation.x;
  navigation.dy = navigation.y - y;
  if (navigation.edge == NAV_BOTTOM) {
    bool up = navigation.dy > 63 && navigation.dy > fabs(navigation.dx) * 1.16;
    if (!up)
      navigation.due = 0;
    else if (!navigation.due)
      navigation.due = MAX(navigation.start + 245, now + 105);
  }
}
static void navigation_step(int64_t now) {
  if (navigation.edge != NAV_BOTTOM || !navigation.due || now < navigation.due)
    return;
  navigation.edge = NAV_HELD;
  navigation.due = 0;
  open_target(SWITCHER);
}
static void navigation_end(double x, double y, bool cancel, int64_t now) {
  if (!cancel)
    navigation_move(x, y, now);
  typeof(navigation) swipe = navigation;
  clear_navigation();
  if (cancel || locked || swipe.edge == NAV_HELD)
    return;
  if (swipe.edge == NAV_LEFT) {
    if (swipe.dx > 58 && swipe.dx > fabs(swipe.dy) * 1.24)
      previous_task();
    return;
  }
  if (swipe.dy > 52 && swipe.dy > fabs(swipe.dx) * 1.14)
    open_target(now - swipe.start >= 230 ? SWITCHER : HOME);
  else if (!covered && fabs(swipe.dx) < 10 && fabs(swipe.dy) < 10 &&
           fabs(swipe.x - W / 2) < 115 && !edit && page != HOME && !panel)
    open_target(HOME);
}
