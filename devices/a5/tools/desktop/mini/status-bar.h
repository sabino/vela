// One thin, event-driven status surface serves native and external apps.
enum { STATUS_HEIGHT = 40 };
static int bar_width, bar_height;
static unsigned bar_serial;
static uint64_t bar_metric_serial;
#include "bar-pressure.h"
static void status_paint(int w, int h) {
  if (fullscreen_media() && !meter.until)
    return;
  bool home = !covered && (page == HOME || page == LIBRARY || page == SWITCHER),
       previous = fixed_art;
  Color ink = home || dark || page == CALC || page == CAMERA ||
                      page == MAGNIFIER || page == CLOCK ||
                      (page == PHOTOS && photos.index >= 0)
                  ? WHITE
                  : 0x17171a;
  if (covered) {
    fixed_art = true;
    ink = WHITE;
    box(0, 0, w, h, 0, 0x16171a, 1);
  } else if (home) {
    static cairo_surface_t *strip;
    static int last_w, last_h, wall_style;
    int style = wallpaper * 4 + dark * 2 + (dim || low_power);
    if (!strip || last_w != w || last_h != H || style != wall_style) {
      discard(&strip);
      strip = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
      cairo_t *cr = cairo_create(strip);
      wallpaper_paint(cr, w, H + h, wallpaper, dark, dim || low_power);
      cairo_destroy(cr);
      last_w = w;
      last_h = H;
      wall_style = style;
    }
    cairo_set_source_surface(g, strip, 0, 0);
    cairo_paint(g);
    if (page == SWITCHER)
      box(0, 0, w, h, 0, 0x050618, .56);
    if (page == LIBRARY)
      box(0, 0, w, h, 0, 0x080820, .47);
  } else {
    Color bg = page == CAMERA || page == MAGNIFIER || page == CALC ||
                       (page == PHOTOS && photos.index >= 0)
                   ? 0x000000
               : page == CLOCK ? 0x000000
               : page == CODEX ? (dark ? 0x000000 : WHITE)
               : page == CALENDAR || page == STORE || page == NOTES ||
                       page == MUSIC || page == MEMOS || page == PHOTOS ||
                       page == FILES || page == BOOKS || page == JOURNAL ||
                       page == CONTACTS || page == REMINDERS
                   ? paper(WHITE)
                   : paper(BG);
    if (page == WEATHER && !edit) {
      bg = dark || weather.night ? 0x0a1530 : 0x1756af;
      ink = WHITE;
    }
    if (page == SETTINGS || page == TASKS)
      bg = dark ? 0x000000 : BG;
    fixed_art = true;
    box(0, 0, w, h, 0, bg, 1);
  }
  fixed_art = true;
  int mid = h / 2;
  if (offline && (bar_metrics & BAR_APPS))
    bar_apps = bar_app_count();
  bar_time_and_metrics(w, mid, ink);
  int right = w - 19;
  double bx = right - 32;
  path(bx + .5, mid - 6.5, 26, 13, 4);
  src(ink, .58);
  cairo_set_line_width(g, 1.15);
  cairo_stroke(g);
  line(bx + 29, mid - 1.5, bx + 29, mid + 1.5, 2, ink, .6);
  Color charge = charging                         ? 0x34d769
                 : low_power                      ? 0xffcf32
                 : capacity >= 0 && capacity < 15 ? 0xff3b30
                                                  : ink;
  if (capacity > 0)
    box(bx + 2.4, mid - 4.6, .22 * capacity, 9.2, 2.5, charge, 1);
  if (charging) {
    Color bolt = 0x063e29;
    line(bx + 15, mid - 4, bx + 12, mid, 1.6, bolt, 1);
    line(bx + 12, mid, bx + 16, mid, 1.6, bolt, 1);
    line(bx + 16, mid, bx + 13, mid + 4, 1.6, bolt, 1);
  }
  if (show_percent)
    txt(bx - 6, mid, 14.5, 610, ink, R, 54, pct());
  int net = right - (show_percent ? 93 : 52);
  for (int j = 0; j < 3; j++) {
    cairo_new_sub_path(g);
    cairo_arc(g, net, mid + 6, 3.2 + j * 3.7, -M_PI * .756, -M_PI * .244);
    cairo_set_line_width(g, 2.4);
    src(ink, connected ? 1 : .45);
    cairo_stroke(g);
  }
  dot(net, mid + 6, 1.4, ink, 1);
  if (!connected)
    line(net - 8, mid - 7, net + 7, mid + 7, 1.8, ink, 1);
  // Match the Wi-Fi baseline. Open rotation shows the free-turn arrow,
  // while a locked device adds a high contrast shackle and solid body.
  int rx = net - 30;
  cairo_new_sub_path(g);
  cairo_arc(g, rx, mid, 8.4, -1.23, 3.97);
  src(ink, rot ? 1 : .67);
  cairo_set_line_width(g, 1.7);
  cairo_stroke(g);
  line(rx - 6, mid - 6, rx - 6, mid - 2, 1.8, ink, rot ? 1 : .67);
  line(rx - 6, mid - 6, rx - 10, mid - 6, 1.8, ink, rot ? 1 : .67);
  if (rot) {
    cairo_arc(g, rx, mid - 1, 2.75, M_PI, 2 * M_PI);
    src(ink, 1);
    cairo_set_line_width(g, 1.7);
    cairo_stroke(g);
    box(rx - 4.5, mid - 1.5, 9, 6.7, 1.6, ink, 1);
  } else {
    path(rx - 2.5, mid - 4.5, 5.5, 9, 1.2);
    src(ink, .7);
    cairo_set_line_width(g, 1.2);
    cairo_stroke(g);
  }
  if (camera_indicator())
    dot(net - 49, mid, 4.5, 0x30d158, 1);
  if (audio.recording || chat.task == CAPTURE || voice.active ||
      recording_clip())
    dot(net - (camera_indicator() ? 62 : 49), mid, 4.5, 0xff9700, 1);
  if (meter.until) {
    int cx = w / 2;
    box(cx - 103, mid - 16, 206, 32, 16, ink, .085);
    txt(cx - (meter.percent >= 0 ? 50 : 0), mid, 14, 640, ink, C, 96,
        meter.brightness ? "Brightness" : "Volume");
    if (meter.percent >= 0) {
      box(cx, mid - 2.5, 85, 5, 2.5, ink, .15);
      if (meter.percent)
        box(cx, mid - 2.5, .85 * meter.percent, 5, 2.5, ink, 1);
    }
  } else if (starting_app()) {
    int cx = w / 2;
    box(cx - 88, mid - 15, 176, 30, 15, ink, .09);
    ring(cx - 68, mid, 6, 1.9, .72, ink, 1);
    txt(cx + 10, mid, 14, 610, ink, C, 145, fmt("Opening %s…", starting_app()));
  } else if (!compact_bar) {
    int cx = w / 2;
    if (!home) {
      // One compact navigation group shared by every native app.
      box(cx - 68, mid - 15, 136, 30, 15, ink, .063);
      line(cx - 52, mid - 1, cx - 44, mid - 8, 1.8, ink, 1);
      line(cx - 44, mid - 8, cx - 36, mid - 1, 1.8, ink, 1);
      path(cx - 49.5, mid - 1, 11, 8, 1.8);
      src(ink, 1);
      cairo_set_line_width(g, 1.65);
      cairo_stroke(g);
      ring(cx - 2, mid - 1, 6, 1.85, 1, ink, 1);
      line(cx + 3, mid + 4, cx + 7, mid + 8, 2, ink, 1);
      if (covered) {
        path(cx + 34, mid - 7, 22, 14, 3);
        src(ink, 1);
        cairo_set_line_width(g, 1.4);
        cairo_stroke(g);
        for (int r = 0; r < 2; r++)
          for (int i = 0; i < 4; i++)
            dot(cx + 39 + i * 4, mid - 3 + r * 3, .8, ink, 1);
        line(cx + 41, mid + 3.3, cx + 49, mid + 3.3, 1.5, ink, 1);
      } else {
        line(cx + 36, mid - 5, cx + 41, mid, 2, ink, 1);
        line(cx + 41, mid, cx + 36, mid + 5, 2, ink, 1);
        line(cx + 44, mid + 5, cx + 52, mid + 5, 2, ink, 1);
      }
    } else
      for (int i = -1; i <= 1; i++)
        dot(cx + i * 8, mid, 2.7, ink, .84);
  }
  fixed_art = previous;
}
static void paint_status(bool force) {
  if (!edge || !bar_width || !bar_height || locked || offline)
    return;
  const char *pending = starting_app();
  unsigned id =
      (pending ? (unsigned)*pending * 113387u : 0) + tm.tm_min + tm.tm_hour * 60 +
      2031 * page + 39191u * home_style() + 12447 * show_percent +
      110 * show_date + 1122 * compact_bar + capacity * 107 + 437 * connected +
      811 * charging + 711 * rot + 43991 * covered + 391 * voice.active +
      237 * audio.recording + 31 * (chat.task == CAPTURE) +
      1097 * camera_indicator() + 2053 * recording_clip() +
      435 * (photos.index >= 0) +
      (meter.until ? 99037u + meter.percent * 71u + meter.brightness * 203u
                   : 0);
  uint64_t metrics = bar_refresh(ms());
  if (!force && id == bar_serial && metrics == bar_metric_serial)
    return;
  struct frame f = {0};
  if (!buffer_create(&f, bar_width, bar_height, true))
    return;
  bar_serial = id;
  bar_metric_serial = metrics;
  {
    int n = nh;
    draw_start(f.image);
    status_paint(bar_width, bar_height);
    draw_end();
    nh = n;
  }
  struct wl_region *r = wl_compositor_create_region(compositor);
  wl_region_add(r, 0, 0, bar_width, fullscreen_media() ? 13 : bar_height);
  wl_surface_set_input_region(edge, r);
  wl_region_destroy(r);
  attach_frame(edge, &f, bar_width, bar_height);
}
static void tap_status(double x) {
  if (locked)
    return;
  if (fullscreen_media() || meter.until ||
      (starting_app() && fabs(x - W * .5) < 96))
    return;
  BarLayout layout = bar_layout(bar_width ?: W, starting_app() != NULL);
  if (bar_metrics && x >= layout.clock_end && x < layout.end + 3) {
    handle_request(TASKS);
    return;
  }
  if (x < layout.clock_end) {
    handle_request(CLOCK);
    return;
  }
  if (x > W - 147) {
    handle_request(CONTROL);
    return;
  }
  if (!compact_bar && fabs(x - W * .5) < 75) {
    if (!covered && (page == HOME || page == LIBRARY || page == SWITCHER)) {
      handle_request(CONTROL);
      return;
    }
    int which = x < W * .5 - 22   ? HOME
                : x > W * .5 + 22 ? (covered ? SYSTEM_KEYS : CODEX)
                                  : SEARCH;
    if (which == HOME) {
      if (!top_home.second)
        home_click_down(&top_home, ms());
      if (!home_click_up(&top_home, ms()))
        return;
      which = SWITCH_REQUEST;
    }
    handle_request(which);
    return;
  }
}
