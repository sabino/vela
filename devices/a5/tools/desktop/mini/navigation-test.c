// Stable launcher identities, application removal, gestures and multitasking.
// Only local fixtures. No radio, browser, account, input or camera access.
#define main desktop_entry
#include "mini.c"
#undef main
#include <assert.h>
static void paint_fixture(const char *name) {
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(s);
  for (int i = 0; i < nh; i++) {
    struct Hit h = hits[i];
    if (h.x < -.1 || h.y < -.1 || h.w <= 0 || h.h <= 0 || h.x + h.w > W + .5 ||
        h.y + h.h > H + .5 || at(h.x + h.w * .5, h.y + h.h * .5) != h.id) {
      fprintf(stderr, "invalid %s id %d in %dx%d at %.0f,%.0f\n", name, h.id, W,
              H, h.x, h.y);
      abort();
    }
  }
  const char *dir = getenv("NAV_PREVIEW");
  if (dir && *name) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s-%d-%s.png", dir, name, W,
             dark ? "dark" : "light");
    assert(!cairo_surface_write_to_png(s, path));
  }
  cairo_surface_destroy(s);
}
static struct Hit target(int id) {
  for (int i = 0; i < nh; ++i)
    if (hits[i].id == id)
      return hits[i];
  fprintf(stderr, "missing %d on %d\n", id, page);
  abort();
}
static void finger_tap(int id) {
  struct Hit h = target(id);
  begin(h.x + h.w / 2, h.y + h.h / 2);
  end(press_x, press_y, false);
}
static void fixture(const char *app, const char *title, const char *command) {
  char *dir = g_build_filename(config, "usr/share/applications", NULL);
  assert(!g_mkdir_with_parents(dir, 0700));
  char *p = g_build_filename(dir, app, NULL);
  assert(g_file_set_contents(
      p,
      fmt("[Desktop Entry]\nType=Application\nName=%s\nExec=%s\n", title,
          command),
      -1, NULL));
  g_free(p);
  g_free(dir);
}
static void store_checks(void) {
  go(STORE);
  game_tab = false;
  paint_fixture("store");
  assert(shop.featured == WEB && shop_open(WEB));
  assert(registered(CLOCK) && !register_app(STORE, false) &&
         !register_app(SETTINGS, false));
  int games[] = {catalog_id("desktop/supertux-screenpad.desktop"),
                 catalog_id("desktop/neverball.desktop")};
  int apps[] = {
      OPALINE,  CLOCK,    NOTES,
      MUSIC,    PHOTOS,   CALENDAR,
      BOOKS,    TASKS,    WEB,
      games[0], games[1], catalog_id("desktop/screenpad-editor.desktop")};
  for (int i = 0; i < COUNT(apps); i++) {
    int id = apps[i];
    assert(id > 0 && listed(id));
    shop_jump(id);
    paint_fixture("");
    finger_tap(DROP_APP + id);
    assert(registered(id));
    paint_fixture("");
    finger_tap(DROP_APP + id);
    assert(!registered(id));
    prefs();
    arrange_apps();
    assert(!registered(id) && find_slot(id) < 0);
    if (id == CLOCK)
      assert(find_slot(W_CLOCK) < 0);
    if (id == games[0])
      assert(catalog_id("desktop/supertux2.desktop") == -1);
    build_index();
    for (int j = 0; j < index_count; j++)
      assert(index_items[j].action != id);
    shop_jump(id);
    paint_fixture("");
    finger_tap(GET_APP + id);
    assert(registered(id));
    prefs();
    arrange_apps();
    assert(registered(id) && find_slot(id) >= 0);
  }
  shop_jump(games[0]);
  paint_fixture("games");
  finger_tap(STORE_SEARCH);
  assert(store_search && panel == SEARCH);
  strcpy(input, "super tux");
  paint_fixture("store-search");
  assert(shown_results >= 1);
  choose_result(0);
  assert(!panel && !store_search && game_tab && page == STORE);
  shop_jump(CLOCK);
  paint_fixture("");
  begin(W / 2, shop.start + 48);
  motion(W / 2, shop.start + 184);
  assert(lists.physics.drag && lists.focus.offset == &shop.offset);
  end(W / 2, shop.start + 184, false);
  assert(!lists.physics.drag);
  // The return stroke in landscape can land on the bottom of the banner.
  // It must move the list even though no row can be tapped there.
  shop.offset = 220;
  paint_fixture("");
  assert(at(W / 2, 225) < 0 && list_at(W / 2, 225).offset == &shop.offset);
  begin(W / 2, 225);
  motion(W / 2, 359);
  assert(lists.physics.drag && shop.offset == 86);
  end(W / 2, 359, true);
  assert(!lists.physics.coast && page == STORE);
  double bx = (W + MIN(888, W - 60)) / 2 - 71;
  int featured = shop_primary(shop.featured);
  assert(at(bx, 163) == featured);
  begin(bx, 163);
  assert(pressed == featured);
  motion(bx, 81);
  assert(pressed < 0 && lists.physics.drag);
  end(bx, 81, true);
  assert(page == STORE && !shop.confirm_browser);
}
static int faces;
static void count_face(int i, double x, double y, double angle, double scale,
                       bool held) {
  (void)i;
  (void)x;
  (void)y;
  (void)angle;
  (void)held;
  assert(scale > 0 && scale < 1.15);
  ++faces;
}
static void entrance_check(void) {
  go(HOME);
  arrange_apps();
  place_tiles();
  faces = 0;
  desk.entrance = 1000;
  tile_positions(1000, count_face);
  assert(faces == 0 && dock_y() + dock_slide(1000) > H);
  tile_positions(1140, count_face);
  assert(faces > 0);
  home_advance(1450);
  assert(!desk.entrance && !dock_slide(1450));
}
static void gesture_checks(void) {
  go(HOME);
  go(NOTES);
  paint_fixture("");
  action(NAME);
  assert(edit);
  strcpy(input, "Unsaved local fixture");
  action(HOME);
  assert(!edit && paused[NOTES].text);
  go(CALC);
  paint_fixture("");
  begin(3, 340);
  motion(96, 344);
  end(110, 346, false);
  assert(page == NOTES && edit && !strcmp(input, "Unsaved local fixture"));
  begin(7, 360);
  motion(102, 358);
  end(126, 346, false);
  assert(page == CALC && !edit);
  begin(12, 340);
  end(128, 334, true);
  assert(page == CALC);
  begin(37, 332);
  end(149, 333, false);
  assert(page == CALC);
  int64_t now = ms();
  assert(start_navigation(NAV_BOTTOM, W * .5, H - 1, now));
  navigation_end(W * .5, H - 137, false, now + 127);
  assert(page == HOME);
  go(CLOCK);
  paint_fixture("");
  now = ms();
  assert(start_navigation(NAV_BOTTOM, W * .5, H - 5, now));
  navigation_move(W * .5, H - 102, now + 175);
  navigation_step(now + 290);
  assert(page == SWITCHER);
  navigation_end(W * .5, H - 142, false, now + 380);
  assert(page == SWITCHER);
  struct win synthetic = {
      .minimized = true, .serial = 37, .used = ++tasks.order};
  strcpy(synthetic.key, "browser");
  wins = &synthetic;
  paint_fixture("switcher");
  assert(tasks.total >= 3);
  wins = NULL;
  paint_fixture("");
  int n = tasks.total;
  struct Hit h = target(SWITCH_OPEN);
  double x = h.x + h.w / 2, y = h.y + h.h * .56;
  begin(x, y);
  motion(x, y - 94);
  end(x, y - 96, false);
  paint_fixture("");
  assert(tasks.total == n - 1);
  finger_tap(SWITCH_CLEAR);
  paint_fixture("close-all");
  finger_tap(SWITCH_CANCEL);
  paint_fixture("");
  assert(tasks.total == n - 1);
  finger_tap(SWITCH_CLEAR);
  paint_fixture("");
  finger_tap(SWITCH_CONFIRM);
  rebuild_tasks();
  assert(!tasks.total && page == HOME);
  // The external keyboard occupies a small surface. A swipe from its own
  // last row must not type a space or disappear into the app beneath it.
  int old_h = H;
  H -= keyboard_height();
  show_panel(SYSTEM_KEYS, false);
  assert(panel == SYSTEM_KEYS);
  int bottom = keyboard_height();
  now = ms();
  begin(W * .5, bottom - 4);
  assert(navigation.edge == NAV_BOTTOM && pressed == -1);
  motion(W * .5, bottom - 111);
  navigation_end(W * .5, bottom - 165, false, now + 355);
  assert(page == SWITCHER && !panel && !navigation.edge);
  H = old_h;
  go(HOME);
  now = ms();
  assert(start_navigation(NAV_BOTTOM, W * .5, H - 1, now));
  navigation_end(W * .5, H - 141, false, now + 358);
  assert(page == SWITCHER);
  go(HOME);
  locked = true;
  assert(!start_navigation(NAV_LEFT, 0, 350, ms()));
  locked = false;
}
static void reach_end(int *offset) {
  struct list_area a = {0};
  paint_fixture("");
  for (int i = 0; i < lists.count; ++i)
    if (lists.areas[i].offset == offset)
      a = lists.areas[i];
  assert(a.offset && a.max > 0);
  *offset = 0;
  paint_fixture("");
  int current = page;
  double x = a.x + a.w / 2, y = a.y + a.h - 32;
  begin(x, y);
  motion(x + 1, y - 65);
  assert(lists.physics.drag && *offset == MIN(a.max, 65));
  end(x + 1, y - 65, false);
  assert(page == current);
  if (lists.physics.coast)
    list_advance(lists.physics.coast + 1000);
  paint_fixture("");
  for (int step = 0; *offset < a.max && step < 18; step++) {
    begin(x, y);
    motion(x, a.y + 16);
    end(x, a.y + 16, false);
    paint_fixture("");
  }
  assert(*offset == a.max && page == current);
  if (lists.physics.coast)
    list_advance(lists.physics.coast + 1000);
}
static void list_checks(void) {
  go(SETTINGS);
  settings_section(APPLICATIONS);
  reach_end(&app_offset);
  int pos = app_offset, side = settings_offset;
  paint_fixture("applications-end");
  action(SWITCHER);
  // The original view must be found by identity even if the ordering changes.
  recent_visit(CALC);
  paint_fixture("");
  assert(page == SWITCHER && tasks.parked);
  action(HOME);
  assert(page == SETTINGS && section == APPLICATIONS && app_offset == pos &&
         settings_offset == side && !tasks.parked);
  action(LIBRARY);
  reach_end(&library_page);
  pos = library_page;
  action(MY_APPS);
  action(HOME);
  assert(page == LIBRARY && library_page == pos);
  action(HOME);
  assert(page == SETTINGS);
  go(CALENDAR);
  begin(430, 315);
  end(220, 312, false);
  assert(month_delta == 1);
  selected = 21;
  action(SWITCHER);
  paint_fixture("");
  action(HOME);
  assert(page == CALENDAR && month_delta == 1 && selected == 21);
  action(SWITCHER);
  paint_fixture("");
  for (int i = 0; i < tasks.total; i++)
    if (tasks.cards[i].id == CALENDAR)
      switcher_action(SWITCH_CLOSE + i);
  action(HOME);
  assert(page == HOME);
  go(TIPS);
  tip_page = 0;
  paint_fixture("");
  begin(W * .65, 340);
  end(W * .31, 339, false);
  assert(tip_page == 1);
  go(CLOCK);
  clock_app.tab = WORLD_TIME;
  reach_end(&clock_app.start);
  go(PHOTOS);
  replace_album(g_new0(struct media_file, 67), 67);
  reach_end(&photos.scroll);
  assert(photos.offset > 0 && photos.offset < photos.count);
  target(PICTURE_ITEM + photos.count - photos.offset - 1);
  go(CODEX);
  reset_models();
  models.count = 14;
  models.loaded = true;
  models.items[0].count = 11;
  chat.view = MODEL_MENU;
  reach_end(&models.start);
  target(MODEL_SELECT + 13);
  reach_end(&models.level_start);
  target(EFFORT_SELECT + 10);
  finger_tap(MODEL_SELECT + 13);
  assert(models.selected == 13);
  chat.view = 0;
  go(HOME);
  show_panel(SEARCH, false);
  strcpy(input, "a");
  reach_end(&first_result);
  assert(panel == SEARCH && *input);
  close_panel();
  go(HOME);
  puts("PASS touch scrolling to last rows, dual model lists, swipe navigation "
       "and Home returning to the parked view or safely handling a close");
}
int main(void) {
  offline = true;
  inter();
  tick();
  char state[] = "./nav-XXXXXX";
  config = mkdtemp(state);
  assert(config);
  assert(!setenv("VELA_DEMO_ROOT", config, 1));
  assert(!setenv("VELA_DEMO_PROJECTS", config, 1));
  fixture("supertux2.desktop", "SuperTux 2", "supertux2");
  fixture("supertux-screenpad.desktop", "Touch",
          "screenpad supertux -- supertux2");
  fixture("neverball.desktop", "Neverball", "neverball");
  fixture("screenpad-editor.desktop", "Screenpad Editor", "screenpad-editor");
  for (int i = 0; i < 4; ++i) {
    W = i % 2 ? 768 : 1024;
    H = i % 2 ? 984 : 728;
    assert(store("appearance", i < 2 ? "1" : "2"));
    prefs();
    dark = i >= 2;
    arrange_apps();
    store_checks();
    entrance_check();
    gesture_checks();
    list_checks();
  }
  puts("PASS App Store lifecycle, widgets, Search, previous/next app, draft, "
       "Home, swipe-and-hold, flick to dismiss and Close All");
  return 0;
}
