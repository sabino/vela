// No display, application launch, live account or persistent device profile.
#define main mini_entry
#include "mini.c"
#undef main
#include <assert.h>
static void check_counters(void) {
  BarPressure p = {0};
  BarCounters a = {.at = 1000, .ram = 70}, b = {.at = 3000, .ram = 77};
  bar_cpu_totals(&a, "cpu 100 0 50 200 10 0 0 0 10 0\ncpu0 1\n");
  bar_cpu_totals(&b, "cpu 110 0 70 260 20 0 0 0 10 0\n");
  bar_disk_totals(&a, "251 0 ftl0 0 0 0 0 0 0 0 0 0 0 0\n251 2 ftl0p2 11 0 2 0 "
                      "3 0 4 0 1 80 120\n");
  bar_disk_totals(&b, "251 2 ftl0p2 12 0 4 0 3 0 7 0 1 1080 141\n");
  assert(a.drive == 1 && a.busy == 80 && a.completed == 14);
  bar_observe(&p, a, BAR_COUNTERS);
  assert(p.ram == 70 && p.cpu == -1 && p.disk == -1);
  bar_observe(&p, b, BAR_COUNTERS);
  assert(p.ram == 77 && p.cpu == 30 && p.disk == 50);
  b.at = 5000;
  bar_observe(&p, b, BAR_COUNTERS);
  assert(!p.stalled);
  b.at = 7000;
  bar_observe(&p, b, BAR_COUNTERS);
  assert(p.stalled);
  b.at = 9000;
  b.flight = 0;
  b.completed++;
  b.busy += 2900;
  bar_observe(&p, b, BAR_COUNTERS);
  assert(!p.stalled && p.disk == 100);
  b.at = 11000;
  b.busy = 1;
  bar_observe(&p, b, BAR_COUNTERS);
  assert(p.disk == -1);
  b.at = 14000;
  bar_observe(&p, b, BAR_RAM);
  assert(p.disk == -1 && p.cpu == -1);
  assert(bar_percent(1, 0) == -1 && bar_percent(2, 1) == 100);
}
static void check_apps(void) {
  page = HOME;
  assert(!bar_app_count().running);
  tasks.native[0] = (struct recent_view){.id = NOTES, .used = 31};
  tasks.native[1] = (struct recent_view){.id = WEB, .used = 41};
  assert(!bar_app_count().running);
  page = SETTINGS;
  assert(!bar_app_count().running);
  page = TASKS;
  assert(!bar_app_count().running);
  page = NOTES;
  assert(bar_app_count().running == 1);
  page = CODEX;
  chat.task = ASK;
  assert(bar_app_count().running == 1);
  page = HOME;
  assert(bar_app_count().running == 1);
  chat.task = IDLE;
  struct win list[] = {
      {.app_id = "firefox", .browser = true, .key = "browser"},
      {.app_id = "vela-browser", .browser = true, .key = "browser"},
      {.app_id = "foot", .key = "terminal", .minimized = true},
      {.app_id = "foot", .key = "terminal"},
      {.app_id = "cascadia-mini"},
      {.app_id = "screenpad"},
      {.app_id = "wvkbd-mobintl"},
      {.app_id = "task-killer"},
      {.app_id = "dropbear"},
      {.app_id = "waybar"},
      {.app_id = "labwc"},
      {.app_id = "neverball", .closing = true},
      {.app_id = "vela-app", .key = "my/day"},
      {.app_id = "vela-app", .key = "my/week"},
      {.app_id = "SuperTux", .key = "desktop/supertux-screenpad.desktop"},
      {.app_id = "supertux2", .key = "desktop/supertux2.desktop"}};
  for (int i = 1; i < COUNT(list); i++)
    list[i - 1].next = &list[i];
  wins = list;
  assert(bar_app_count().running == 5);
  clients[0] = (struct app_job){.pid = 82,
                                .key = "desktop/supertux2.desktop",
                                .game = true,
                                .paused = true,
                                .has_window = true};
  BarApps a = bar_app_count();
  assert(a.running == 4 && a.paused);
  clients[0] = (struct app_job){0};
  wins = NULL;
  tasks.native[0] = tasks.native[1] = (struct recent_view){0};
}
static void check_idle(void) {
  page = HOME;
  bar_width = W;
  bar_height = 40;
  // The sampler checks only whether a status surface exists.
  edge = (struct wl_surface *)(void *)&pressure;
  offline = false;
  bar_metrics = 0;
  assert(bar_metrics_timeout(-1, 1000) == -1);
  bar_metrics = BAR_APPS;
  assert(bar_metrics_timeout(-1, 1000) == -1);
  bar_metrics = 15;
  pm.data = g_new0(PMData, 1);
  pm.data->snapshot = g_new0(PMSample, 1);
  PMSample *s = pm.data->snapshot;
  s->memory = 100;
  s->available = 27;
  s->time = 1000;
  s->total = 120;
  s->idle = 45;
  strcpy(s->disk.name, "ftl0p2");
  s->disk.busy = 140;
  bar_refresh(1000);
  assert(pressure.ram == 73 && pressure.cpu == -1 && pressure.due == 1950);
  s->time = 1950;
  s->total += 100;
  s->idle += 74;
  s->disk.busy += 475;
  uint64_t serial = bar_refresh(1950);
  assert(pressure.cpu == 26 && pressure.disk == 50);
  assert(bar_metrics_timeout(-1, 1950) == 2000);
  assert(bar_refresh(2000) == serial);
  s->time = 3950;
  s->total += 200;
  s->idle += 148;
  s->disk.busy += 1000;
  low_power = true;
  assert(bar_refresh(3950) == serial);
  assert(bar_metrics_timeout(-1, 3950) == 5000);
  low_power = false;
  locked = true;
  assert(bar_metrics_timeout(-1, 3950) == -1 && pressure.mask == 0);
  locked = false;
  page = CAMERA;
  assert(bar_metrics_timeout(-1, 4010) == -1);
  g_free(s);
  g_clear_pointer(&pm.data, g_free);
  page = HOME;
  edge = NULL;
  offline = true;
  if (getenv("BAR_PROC_TEST")) {
    BarCounters raw = bar_sample(BAR_COUNTERS, ms());
    assert(raw.ram >= 0 && raw.ram <= 100 && raw.total > 0);
    puts("PASS live aggregate memory and CPU counters");
  }
}
static void check_geometry(void) {
  for (int w = 640; w <= 1024; w += 8)
    for (int options = 0; options < 8; options++)
      for (int mask = 1; mask < 16; mask++)
        for (int context = 0; context < 3; context++) {
          compact_bar = options & 1;
          twelve_hour = options & 2;
          show_date = options & 4;
          bar_metrics = mask;
          meter.until = context == 1;
          BarLayout l = bar_layout(w, context == 2);
          assert(l.end <= l.limit && l.x < l.end && l.clock_end < l.x);
          if (l.rows == 1)
            assert(l.end - l.x == bar_span(mask, l.narrow));
          else
            assert(l.rows == 2 && l.end - l.x >= 96);
        }
  meter.until = 0;
  bar_metrics = 15;
  compact_bar = false;
  twelve_hour = true;
  show_date = true;
}
static void bar_preview(const char *name, bool with_settings) {
  cairo_surface_t *frame = cairo_image_surface_create(
      CAIRO_FORMAT_RGB24, W, 40 + (with_settings ? H : 0));
  if (with_settings) {
    cairo_surface_t *body =
        cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    draw(body);
    for (int i = 0; i < nh; i++) {
      struct Hit a = hits[i];
      assert(a.y >= 0 && a.x >= 0 && a.x + a.w <= W + .5 &&
             a.y + a.h <= H + .5);
      assert(at(a.x + a.w / 2, a.y + a.h / 2) == a.id);
    }
    cairo_t *cr = cairo_create(frame);
    cairo_set_source_surface(cr, body, 0, 40);
    cairo_paint(cr);
    cairo_destroy(cr);
    cairo_surface_destroy(body);
  }
  draw_start(frame);
  cairo_rectangle(g, 0, 0, W, 40);
  cairo_clip(g);
  status_paint(W, 40);
  draw_end();
  assert(!cairo_surface_status(frame));
  const char *dir = getenv("BAR_PREVIEW");
  if (dir) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s-%d-%s.png", dir, name, W,
             dark ? "dark" : "light");
    assert(!cairo_surface_write_to_png(frame, path));
  }
  cairo_surface_destroy(frame);
}
static void pressure_previews(void) {
  page = SETTINGS;
  section = BAR_SETTINGS;
  reveal_section(section);
  tm.tm_wday = 3;
  tm.tm_mon = 8;
  tm.tm_mday = 30;
  tm.tm_hour = 23;
  strcpy(when, "11:58");
  twelve_hour = show_date = show_percent = true;
  capacity = 100;
  connected = true;
  rot = true;
  pressure = (BarPressure){.cpu = 37, .ram = 64, .disk = 8};
  bar_preview("settings", true);
  pressure.ram = pressure.cpu = pressure.disk = 100;
  page = NOTES;
  bar_preview("max", false);
  meter.until = 1;
  meter.percent = 100;
  bar_preview("volume", false);
  meter.until = 0;
  pressure.stalled = true;
  bar_preview("wait", false);
  pressure.stalled = false;
  page = HOME;
  struct win game = {.app_id = "supertux2",
                     .key = "desktop/supertux2.desktop",
                     .minimized = true};
  clients[0] = (struct app_job){.pid = 84,
                                .key = "desktop/supertux2.desktop",
                                .game = true,
                                .paused = true,
                                .has_window = true};
  wins = &game;
  bar_preview("paused", false);
  wins = NULL;
  clients[0] = (struct app_job){.pid = 83, .key = "browser"};
  bar_preview("opening", false);
  clients[0] = (struct app_job){0};
  twelve_hour = false;
  strcpy(when, "23:58");
  bar_preview("home", false);
  covered = true;
  bar_preview("external", false);
  covered = false;
  bar_width = W;
  bar_height = 40;
  BarLayout geometry = bar_layout(W, false);
  tap_status(geometry.x + 6);
  assert(page == TASKS);
  tap_status(22);
  assert(page == CLOCK);
}
int main(void) {
  W = 1024;
  H = 728;
  offline = true;
  inter();
  tick();
  char temp[] = "./pressure-XXXXXX";
  config = mkdtemp(temp);
  assert(config);
  prefs();
  assert(bar_metrics == 15 && visual_preference("bar-metrics"));
  page = SETTINGS;
  section = BAR_SETTINGS;
  for (int i = 0; i < 4; i++) {
    action(BAR_METRIC_CHOICE + i);
    prefs();
    assert(bar_metrics == (15 & ~((1 << (i + 1)) - 1)));
  }
  assert(!bar_metrics);
  for (int i = 0; i < 4; i++)
    action(BAR_METRIC_CHOICE + i);
  prefs();
  assert(bar_metrics == 15);
  check_counters();
  check_apps();
  check_idle();
  check_geometry();
  for (int i = 0; i < 2; i++) {
    W = i ? 768 : 1024;
    H = i ? 984 : 728;
    for (int j = 0; j < 2; j++) {
      dark = large_type = j;
      pressure_previews();
    }
  }
  drop_rail();
  assert(!unlink(pref("bar-metrics")) && !rmdir(temp));
  puts("PASS four switches, persistence, CPU/RAM/FTL pressure, adaptive bar, "
       "idle/lock, live app identity, pause, and taps");
  return 0;
}
