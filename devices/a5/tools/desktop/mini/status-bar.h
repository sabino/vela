// Use the existing upper gesture surface. Over an external app the original
// task switcher remains available, including its keyboard and window controls.
enum { STATUS_HEIGHT = 40 };
static int bar_width, bar_height;
static unsigned bar_serial;
static void status_paint(int w, int h) {
  bool home = page == HOME || page == LIBRARY, previous = fixed_art;
  Color ink = home || dark || page == CALC || page == CAMERA ||
                      page == MAGNIFIER || page == CLOCK ||
                      (page == PHOTOS && photos.index >= 0)
                  ? WHITE
                  : 0x17171a;
  if (home) {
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
    if (page == SETTINGS)
      bg = dark ? 0x000000 : BG;
    fixed_art = true;
    box(0, 0, w, h, 0, bg, 1);
  }
  fixed_art = true;
  int mid = h / 2;
  char date[36];
  strftime(date, sizeof date, "%a  %b %e", &tm);
  txt(19, mid, 15, 660, ink, L, 108,
      twelve_hour ? fmt("%s %s", when, tm.tm_hour >= 12 ? "PM" : "AM") : when);
  if (show_date && !compact_bar)
    txt(twelve_hour ? 111 : 78, mid, 14.5, 580, ink, L, 147, date);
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
  if (rot) {
    ring(net - 27, mid - 2, 4, 1.7, 1, ink, 1);
    box(net - 33, mid - 1, 12, 8, 2, ink, 1);
  }
  if (camera_indicator())
    dot(net - 49, mid, 4.5, 0x30d158, 1);
  if (audio.recording || chat.task == CAPTURE || voice.active ||
      recording_clip())
    dot(net - (camera_indicator() ? 62 : 49), mid, 4.5, 0xff9700, 1);
  if (!compact_bar) {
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
      line(cx + 36, mid - 5, cx + 41, mid, 2, ink, 1);
      line(cx + 41, mid, cx + 36, mid + 5, 2, ink, 1);
      line(cx + 44, mid + 5, cx + 52, mid + 5, 2, ink, 1);
    } else
      for (int i = -1; i <= 1; i++)
        dot(cx + i * 8, mid, 2.7, ink, .84);
  }
  fixed_art = previous;
}
static void paint_status(bool force) {
  if (!edge || !bar_width || !bar_height || locked || offline)
    return;
  unsigned id = tm.tm_min + tm.tm_hour * 60 + 2031 * page +
                39191u * home_style() + 12447 * show_percent + 110 * show_date +
                1122 * compact_bar + capacity * 107 + 437 * connected +
                811 * charging + 711 * rot + 43991 * covered +
                391 * voice.active + 237 * audio.recording +
                31 * (chat.task == CAPTURE) + 1097 * camera_indicator() +
                2053 * recording_clip() + 435 * (photos.index >= 0);
  if (!force && id == bar_serial)
    return;
  bar_serial = id;
  struct frame f = {0};
  if (!buffer_create(&f, bar_width, bar_height, true))
    return;
  if (!covered) {
    int n = nh;
    draw_start(f.image);
    status_paint(bar_width, bar_height);
    draw_end();
    nh = n;
  }
  struct wl_region *r = wl_compositor_create_region(compositor);
  wl_region_add(r, 0, 0, bar_width,
                covered ? (no_edge_gesture ? 0 : 12) : bar_height);
  wl_surface_set_input_region(edge, r);
  wl_region_destroy(r);
  attach_frame(edge, &f, bar_width, bar_height);
}
static void tap_status(double x) {
  if (covered || locked)
    return;
  if (x <= (show_date && !compact_bar ? 212 : 100)) {
    handle_request(CLOCK);
    return;
  }
  if (x > W - 147) {
    handle_request(CONTROL);
    return;
  }
  if (!compact_bar && fabs(x - W * .5) < 75) {
    if (page == HOME || page == LIBRARY) {
      handle_request(CONTROL);
      return;
    }
    int which = x < W * .5 - 22 ? HOME : x > W * .5 + 22 ? CODEX : SEARCH;
    handle_request(which);
    return;
  }
}
