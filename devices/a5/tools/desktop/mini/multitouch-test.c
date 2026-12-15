// Protocol-level input. No touch device, microphone, lens or user data needed.
#define main desktop_entry
#include "mini.c"
#undef main
#include <assert.h>

static void paint_test_view(const char *name) {
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(s);
  const char *dir = getenv("GESTURE_PREVIEW");
  if (dir && name) {
    char *path = g_strdup_printf("%s/%s-%d.png", dir, name, W);
    assert(!cairo_surface_write_to_png(s, path));
    g_free(path);
  }
  cairo_surface_destroy(s);
}
static void land(int id, int x, int y) {
  down(NULL, NULL, 1, 0, surface, id, wl_fixed_from_int(x),
       wl_fixed_from_int(y));
}
static void slide(int id, int x, int y) {
  move_touch(NULL, NULL, 0, id, wl_fixed_from_int(x), wl_fixed_from_int(y));
}
static void lift(int id) { up(NULL, NULL, 1, 0, id); }
static void sample_frame(void) { touchframe(NULL, NULL); }
static void ink_test(void) {
  go(FREEFORM);
  paint_test_view("tools");
  action(PEN_EXPAND);
  paint_test_view(NULL);
  assert(board.width == W && board.height == H && board.wide);
  cairo_surface_flush(board.sheet);
  const uint32_t *grid =
      (const uint32_t *)cairo_image_surface_get_data(board.sheet);
  int stride = cairo_image_surface_get_stride(board.sheet) / 4;
  for (int x = 13; x + 1 < W; x += 26)
    for (int y = 0; y < H; y++) {
      bool dot = (y % 26 == 13 && y + 1 < H) || y % 26 == 14;
      assert((grid[y * stride + x] & 0xffffffu) ==
             (dot ? 0xe0e4eeu : 0xffffffu));
    }
  board.color = 1;
  for (int i = 0; i < 10; i++) {
    land(i * 917, 48 + i * 67, 190);
    assert(contacts.count == i + 1);
  }
  assert(board.count == 10 && contacts.mode == INK_STREAMS);
  land(99999, 55, 220);
  assert(contacts.count == 10 && board.count == 10);
  for (int row = 1; row <= 120; row++) {
    for (int i = 9; i >= 0; i--)
      slide(i * 917, 48 + i * 67 + round(20 * sin(.061 * row + i * .7)),
            190 + row * 3);
    sample_frame();
    if (row == 1)
      paint_test_view(NULL);
  }
  assert(ink_ready());
  assert(board.patches[0].right < board.patches[9].left);
  lift(0);
  lift(4 * 917);
  assert(board.down && contacts.count == 8);
  land(0, 150, 580);
  slide(0, 250, 600);
  for (int i = 9; i >= 0; i--)
    lift(i * 917);
  assert(!contacts.count && !board.down && board.count == 1212);
  for (int j = 0; j < 10; j++) {
    for (int i = 0; i < 121; i++) {
      struct mark a = board.marks[j * 121 + i];
      assert(a.first == (i == 0) && a.unused == 0);
      assert(fabs(a.x * W / 65535. - 48 - j * 67) < 22);
    }
  }
  paint_test_view("multi-ink");
  action(PEN_UNDO);
  assert(board.count == 1210);
  action(PEN_UNDO);
  assert(board.count == 1089);
  action(PEN_REDO);
  paint_test_view(NULL);
  land(30, 100, 460);
  land(34, 300, 460);
  slide(34, 330, 520);
  cancel_touch(NULL, NULL);
  assert(!contacts.count && !board.down && board.count == 1210);
  action(PEN_EXPAND);
  go(HOME);
  go(FREEFORM);
  assert(board.count == 1210);
  go(HOME);
}
static void zoom_test(void) {
  page = PHOTOS;
  photos.count = 1;
  photos.files = g_new0(struct media_file, 1);
  photos.index = 0;
  photos.zoom = 1;
  photos.image = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  cairo_t *cr = cairo_create(photos.image);
  wallpaper_paint(cr, W, H, 0, false, false);
  cairo_destroy(cr);
  paint_test_view(NULL);
  int cx = W / 2, cy = H / 2;
  land(92, cx - 155, cy - 25);
  land(7, cx + 45, cy - 25);
  slide(7, cx + 145, cy - 25);
  slide(92, cx - 255, cy - 25);
  assert(photos.zoom == 1);
  sample_frame();
  assert(photos.zoom == 2 && photos.pan_x == 55 && photos.pan_y == 25);
  lift(92);
  slide(7, cx + 35, cy + 45);
  lift(7);
  assert(photos.pan_x == -55 && photos.pan_y == 95 && !photos.immersive);
  paint_test_view("photo-zoom");
  land(0, cx, cy);
  slide(0, -1000, cy);
  lift(0);
  assert(photos.pan_x == -W * .5 && photos.index == 0);
  for (int i = 0; i < 2; i++) {
    land(38, cx, cy);
    lift(38);
    paint_test_view(NULL);
  }
  assert(photos.zoom == 1 && !photos.immersive && photos.pan_x == 0);
  action(PICTURE_ROTATE);
  zoom_photo(50, 0, 0, 0, 0);
  assert(photos.zoom == 8);
  zoom_photo(.1, 0, 0, 0, 0);
  assert(photos.zoom == 1 && photos.pan_x == 0 && photos.pan_y == 0);
  go(HOME);
  page = CAMERA;
  cam.dev.buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 640, 480);
  cam.dev.frames = 1;
  cam.active = true;
  cam.zoom = 0;
  paint_test_view(NULL);
  land(800, cx - 100, cy);
  land(401, cx + 100, cy);
  slide(800, cx - 140, cy);
  slide(401, cx + 140, cy);
  lift(401);
  lift(800);
  assert(fabs(exp2(cam.zoom) - 1.4) < .0001);
  paint_test_view("camera-zoom");
  cairo_surface_t *tmp = NULL;
  assert(camera_pixels(cam.dev.buf, 1, false, cam.zoom, &tmp) == tmp);
  assert(cairo_image_surface_get_width(tmp) == 480);
  discard(&tmp);
  cam.active = false;
  cam.dev.frames = 0;
  discard(&cam.dev.buf);
  go(HOME);
}
static void land_key(int finger, int key) {
  for (int j = 0; j < nh; j++)
    if (hits[j].id == EDIT + key) {
      struct Hit h = hits[j];
      land(finger, h.x + h.w * .5, h.y + h.h * .5);
      return;
    }
  assert(0);
}
static void keyboard_test(void) {
  go(NOTES);
  edit = NOTES;
  reset_keys();
  note.cursor = 0;
  *input = 0;
  paint_test_view(NULL);
  land_key(48, 30);
  land_key(45, 0);
  lift(45);
  land_key(46, 1);
  lift(48);
  lift(46);
  land_key(619, 2);
  land_key(901, 3);
  lift(901);
  lift(619);
  assert(!strcmp(input, "QWer"));
  edit = 0;
  go(HOME);
}
static struct Hit locate(int id) {
  for (int i = 0; i < nh; i++)
    if (hits[i].id == id)
      return hits[i];
  fprintf(stderr, "Missing control %d, page %d\n", id, page);
  abort();
}
static void activate_hit(int id) {
  struct Hit h = locate(id);
  land(84, h.x + h.w * .5, h.y + h.h * .5);
  lift(84);
}
static void folder_test(void) {
  apps_mask = -1;
  go(HOME);
  paint_test_view(NULL);
  struct slot a = slots[find_slot(CALENDAR)], z = slots[find_slot(CLOCK)];
  assert(a.sheet == 0 && z.sheet == 0);
  int initial = slot_count;
  land(10, a.x, a.y);
  home_due(desk.hold);
  slide(10, z.x, z.y);
  sample_frame();
  assert(desk.group_due && desk.arranging);
  home_due(desk.group_due);
  assert(desk.grouping);
  lift(10);
  assert(inside.id && slot_count == initial - 1 && !desk.arranging &&
         !contacts.count);
  int id = inside.id;
  assert(is_folder(id) && grouped_app(CALENDAR) && grouped_app(CLOCK));
  assert(!strcmp(folder_label(id), "Productivity"));
  paint_test_view("folder");
  activate_hit(FOLDER_NAME);
  assert(edit == FOLDER_NAME);
  paint_test_view("name");
  activate_hit(FOLDER_CLEAR_NAME);
  assert(!*input);
  add("My day");
  activate_hit(SAVE);
  assert(!edit && !strcmp(folder_label(id), "My day"));
  paint_test_view(NULL);
  struct Hit first = locate(FOLDER_ITEM), second = locate(FOLDER_ITEM + 1);
  land(192, first.x + 50, first.y + 50);
  folder_due(inside.hold);
  slide(192, second.x + 50, second.y + 50);
  lift(192);
  assert(folder_at(inside.id)->app[0] == CALENDAR);
  land(203, 40, 180);
  lift(203);
  assert(!inside.id);
  paint_test_view("folder-home");
  assert(find_slot(CALENDAR) < 0 && find_slot(CLOCK) < 0);
  apps_mask = -1;
  arrange_apps();
  id = slots[occupied(z.cell)].id;
  assert(is_folder(id) && !strcmp(folder_label(id), "My day") &&
         folder_at(id)->count == 2);
  assert(!strcmp(identity(W_CLOCK), "widget/clock") && find_slot(W_CLOCK) >= 0);
  int group = group_slots(find_slot(NOTES), find_slot(id));
  assert(id == group && folder_at(id)->count == 3 && !inside.id);
  paint_test_view(NULL);
  activate_hit(id);
  paint_test_view(NULL);
  assert(inside.id && nh >= 4);
  first = locate(FOLDER_ITEM);
  land(11, first.x + 35, first.y + 42);
  folder_due(inside.hold);
  slide(11, 64, 180);
  sample_frame();
  assert(inside.outside);
  lift(11);
  assert(slot_count == initial - 1 && find_slot(CALENDAR) >= 0 && !inside.id);
  assert(ungroup_app(id, 0, 30, 300));
  assert(!folder_at(id) && slot_count == initial && find_slot(CLOCK) >= 0);
  assert(slots[occupied(z.cell)].id == NOTES);
  assert(desktop_group("Graphics;Photography;") == GROUP_PHOTOS);
  assert(desktop_group("Game;ArcadeGame;") == GROUP_GAMES);
  assert(desktop_group("Development") == GROUP_DEV);
  struct folder entertainment = {.count = 2, .app = {PHOTOS, MUSIC}};
  assert(!strcmp(folder_suggestion(&entertainment), "Media"));
  paint_test_view(NULL);
  int before = desk.sheet;
  struct slot src = slots[find_slot(NOTES)];
  land(51, src.x, src.y);
  home_due(desk.hold);
  land(871, 570, 480);
  slide(871, 362, 488);
  sample_frame();
  assert(desk.sheet == before + 1 && desk.held == find_slot(NOTES));
  lift(871);
  cancel_touch(NULL, NULL);
  home_cancel();
  turn_page(0, ms());
  home_advance(ms() + 500);
  paint_test_view(NULL);
}
static void momentum_test(void) {
  int fixture[] = {NOTES,   CLOCK,     FILES,     SETTINGS, FREEFORM, CONTACTS,
                   JOURNAL, REMINDERS, SHORTCUTS, WEATHER,  TIPS,     CALENDAR,
                   CALC,    BOOKS,     GAMES,     PHOTOS};
  for (int j = 0; j < COUNT(fixture); j++) {
    recent_visit(fixture[j]);
  }
  go(SWITCHER);
  paint_test_view("recent");
  assert(task_pages() >= 3);
  int64_t start = ms();
  double x0 = W * .72, y = H * .38;
  begin(x0, y);
  drag_task(x0 - 96, y, start + 26);
  drag_task(x0 - 265, y, start + 73);
  assert(tasks.dragging && tasks.shift < 0 && tasks.velocity < 0);
  paint_test_view("glide");
  end(x0 - 265, y, false);
  assert(tasks.coast && tasks.goal <= -W);
  double left = tasks.shift;
  advance_tasks(tasks.coast + 45);
  assert(tasks.shift < left);
  begin(x0, y);
  assert(tasks.caught && !tasks.coast);
  end(x0, y, false);
  assert(page == SWITCHER);
  advance_tasks(ms() + 2000);
  assert(!task_moving());
  paint_test_view(NULL);
  int pre = tasks.first;
  begin(x0, y);
  motion(x0 - W * .63, y);
  end(x0 - W * .63, y, false);
  advance_tasks(ms() + 2000);
  assert(tasks.first > pre && !tasks.shift && !task_moving());
  paint_test_view("recent-next");
  int f = tasks.first;
  struct Hit h = locate(SWITCH_OPEN + f);
  assert(h.x == task_rect_at(f).x && h.y == task_rect_at(f).y);
  begin(h.x + 60, h.y + 85);
  motion(h.x + 60, h.y - 45);
  end(h.x + 60, h.y - 45, true);
  advance_tasks(ms() + 2000);
  assert(page == SWITCHER && !tasks.dragging);
  go(HOME);
}
static void interruption_test(void) {
  go(CALC);
  paint_test_view(NULL);
  land(15, W / 2, H - 5);
  slide(15, W / 2, H - 142);
  sample_frame();
  assert(navigation.due);
  navigation_step(navigation.due + 1);
  lift(15);
  assert(page == SWITCHER && !navigation.edge && !contacts.count);
  go(CALC);
  paint_test_view(NULL);
  for (int i = 0; i < 4; i++)
    land(100 + i, 165 + i * 94, 392);
  for (int i = 0; i < 4; i++)
    slide(100 + i, 165 + i * 94, 235);
  sample_frame();
  for (int i = 3; i >= 0; i--)
    lift(100 + i);
  assert(page == SWITCHER && !contacts.count);
  go(HOME);
}
static void sample_test(void) {
  // Use the same owner-only datagram protocol as the live shell.
  char path[] = "./cadence-XXXXXX";
  assert(mkdtemp(path));
  char *prior = g_strdup(getenv("XDG_RUNTIME_DIR"));
  assert(!setenv("XDG_RUNTIME_DIR", path, 1));
  struct sockaddr_un addr;
  sock = endpoint(&addr);
  assert(sock >= 0 && !bind(sock, (void *)&addr, sizeof addr));
  for (int i = 0; i < 2; i++) {
    pid_t child = fork();
    assert(child >= 0);
    if (!child) {
      close(sock);
      _exit(measure_request(i == 0));
    }
    struct pollfd p = {sock, POLLIN, 0};
    assert(poll(&p, 1, 4000) == 1);
    control_requests();
    int status;
    assert(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
           !WEXITSTATUS(status));
    if (i == 0) {
      assert(cadence);
      for (int j = 0; j < FRAME_LIMIT + 3; j++)
        note_frame();
      assert(cadence->count == FRAME_LIMIT);
    } else
      assert(!cadence);
  }
  close(sock);
  sock = -1;
  assert(!unlink(addr.sun_path) && !rmdir(path));
  if (prior)
    setenv("XDG_RUNTIME_DIR", prior, 1);
  else
    unsetenv("XDG_RUNTIME_DIR");
  g_free(prior);
}
int main(void) {
  offline = true;
  inter();
  tick();
  static char dummy;
  surface = (struct wl_surface *)&dummy;
  for (int i = 0; i < 2; i++) {
    char root[] = "./contacts-XXXXXX";
    config = mkdtemp(root);
    assert(config);
    prefs();
    W = i ? 768 : 1024;
    H = i ? 984 : 728;
    ink_test();
    zoom_test();
    keyboard_test();
    folder_test();
    momentum_test();
    interruption_test();
    locked = true;
    land(17, 200, 230);
    assert(!contacts.count);
    locked = false;
  }
  sample_test();
  puts("PASS ten contacts, cancellation, per-stroke undo, zoom and pan, "
       "fractional capture, key rollover, folder naming and persistence, "
       "momentum, navigation, lock exclusion and bounded frame sampling");
  return 0;
}
