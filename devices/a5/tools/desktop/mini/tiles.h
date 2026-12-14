// Only the moving parts are composited at frame rate. The three widgets and
// silk wallpaper share one opaque image. Labels stay still during the wiggle.
static struct {
  cairo_surface_t *plate, *soft;
  struct Hit widgets[3];
  struct {
    cairo_surface_t *icon, *label;
    int size;
  } art[COUNT(names)];
  int width, height, day, minute, capacity;
  bool dim, dark, charging;
} cache;
static void discard(cairo_surface_t **p) {
  if (*p)
    cairo_surface_destroy(*p);
  *p = NULL;
}
static void forget_home(void) {
  discard(&cache.plate);
  discard(&cache.soft);
  for (int i = 0; i < COUNT(cache.art); i++) {
    discard(&cache.art[i].icon);
    discard(&cache.art[i].label);
  }
}
static int dock_y(void) { return H - (H > W ? 146 : 128); }
static int grid_top(void) {
  return ceil(H * (H > W ? .088 : .065) + CLAMP(H * .217, 130, 181));
}
static void place_tiles(void) {
  int span = MIN(888, W - 72), dy = dock_y(), top = grid_top(),
      space = dy - top - 80;
  for (int i = 0; i < slot_count; i++) {
    struct slot *s = &slots[i];
    if (i < DOCK) {
      s->sheet = -1;
      s->size = 70;
      s->x = round(W * .5 + (i - 2) * (MIN(W - 64, 558) - 34) / 5.);
      s->y = dy + 52;
      continue;
    }
    s->sheet = i >= DOCK + FIRST_PAGE;
    int j = i - DOCK - s->sheet * FIRST_PAGE;
    int n = s->sheet ? slot_count - DOCK - FIRST_PAGE : FIRST_PAGE;
    int cols = H > W ? 3 : (n <= 6 ? n : (n + 1) / 2),
        rows = (n + cols - 1) / cols;
    int count = MIN(cols, n - (j / cols) * cols);
    int gap = MIN(space / rows, H > W ? 194 : 154);
    s->x = round(W * .5 + (j % cols - (count - 1) * .5) * span / cols);
    s->y = round(top + space * .49 + (j / cols - (rows - 1) * .5) * gap - 11);
    s->size = CLAMP(gap - 40, 54, H > W ? 80 : 76);
  }
}
static void init_home(void) {
  arrange_apps();
  place_tiles();
  int minute = tm.tm_hour * 60 + tm.tm_min;
  if (!cache.plate || cache.width != W || cache.height != H ||
      cache.dark != dark || cache.dim != dim || cache.capacity != capacity ||
      cache.charging != charging || cache.day != tm.tm_yday ||
      cache.minute != minute) {
    discard(&cache.plate);
    discard(&cache.art[CLOCK].icon);
    discard(&cache.art[CALENDAR].icon);
    cache.width = W;
    cache.height = H;
    cache.dim = dim;
    cache.dark = dark;
    cache.minute = minute;
    cache.day = tm.tm_yday;
    cache.capacity = capacity;
    cache.charging = charging;
    cache.plate = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    cairo_t *parent = g;
    int active = pressed;
    pressed = -1;
    g = cairo_create(cache.plate);
    cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
    home_widgets();
    memcpy(cache.widgets, hits, sizeof cache.widgets);
    double dw = MIN(W - 64, 558);
    glass((W - dw) * .5, dock_y(), dw, 105, 34, .54);
    glass(W * .5 - 117, dock_y() - 68, 94, 39, 20, .34);
    cairo_destroy(g);
    // Average small groups once per wallpaper/clock update. The GPU path
    // releases the large plate after uploading, keeping only this thumbnail.
    discard(&cache.soft);
    int sw = MAX(1, W / 24), sh = MAX(1, H / 24);
    cache.soft = cairo_image_surface_create(CAIRO_FORMAT_RGB24, sw, sh);
    cairo_surface_flush(cache.plate);
    unsigned char *pixels = cairo_image_surface_get_data(cache.plate);
    unsigned char *out = cairo_image_surface_get_data(cache.soft);
    int stride = cairo_image_surface_get_stride(cache.plate);
    if (pixels && out) {
      for (int y = 0; y < sh; y++)
        for (int x = 0; x < sw; x++) {
          unsigned sums[3] = {0};
          for (int j = 0; j < 4; j++)
            for (int i = 0; i < 4; i++) {
              unsigned char *p = pixels +
                                 ((y * 8 + j * 2 + 1) * H / (sh * 8)) * stride +
                                 4 * ((x * 8 + i * 2 + 1) * W / (sw * 8));
              for (int k = 0; k < 3; k++)
                sums[k] += p[k];
            }
          for (int k = 0; k < 3; k++)
            out[4 * (y * sw + x) + k] = sums[k] / 16;
        }
      cairo_surface_mark_dirty(cache.soft);
    }
    g = parent;
    pressed = active;
  }
  memcpy(hits, cache.widgets, sizeof cache.widgets);
  nh = COUNT(cache.widgets);
}
static void sprite(struct slot s, double x, double y, double angle,
                   double scale, bool label) {
  if (x < -85 || x > W + 85)
    return;
  int id = s.id;
  cairo_t *parent = g;
  if (!cache.art[id].icon || cache.art[id].size != s.size) {
    discard(&cache.art[id].icon);
    cache.art[id].size = s.size;
    cache.art[id].icon =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 96, 96);
    g = cairo_create(cache.art[id].icon);
    cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
    icon(id, 48, 48, s.size);
    cairo_destroy(g);
    g = parent;
  }
  if (label && !cache.art[id].label) {
    cache.art[id].label =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 144, 32);
    g = cairo_create(cache.art[id].label);
    for (int j = -1; j <= 1; j++)
      txt(72 + j, 17, 15, 610, 0x151332, C, 138, names[id]);
    txt(72, 16, 15, 610, WHITE, C, 138, names[id]);
    cairo_destroy(g);
    g = parent;
  }
  cairo_save(g);
  cairo_translate(g, round(x), round(y));
  if (label) {
    cairo_set_source_surface(g, cache.art[id].label, -72, s.size / 2 + 3);
    cairo_rectangle(g, -72, s.size / 2 + 3, 144, 32);
    cairo_fill(g);
  }
  // Clip the axis-aligned destination before transforming the pattern.
  // Rotating the clip itself creates an antialiased mask for every tile.
  int r = s.size / 2 + 6;
  if (scale > 1)
    r = 54;
  cairo_rectangle(g, -r, -r, 2 * r, 2 * r);
  cairo_clip(g);
  if (angle)
    cairo_rotate(g, angle);
  if (scale != 1)
    cairo_scale(g, scale, scale);
  cairo_set_source_surface(g, cache.art[id].icon, -48, -48);
  if (angle || scale != 1)
    cairo_pattern_set_filter(cairo_get_source(g), CAIRO_FILTER_FAST);
  cairo_paint(g);
  cairo_restore(g);
}
static void page_control(void) {
  double x = W * .5, sy = dock_y() - 49, t = CLAMP(desk.position, 0., 1.);
  dot(x - 91, sy, 4, WHITE, .46);
  dot(x - 49, sy, 4, WHITE, .46);
  box(x - 100 + 42 * t, sy - 4, 18, 8, 4, WHITE, 1);
  hit(PAGE_ONE, x - 117, sy - 23, 47, 46);
  hit(PAGE_TWO, x - 70, sy - 23, 47, 46);
  if (desk.arranging) {
    button(FINISH_EDIT, x - 10, sy - 20, 127, 40, WHITE, BLUE, "Done");
  } else {
    glass(x - 10, sy - 19, 127, 38, 19, .39);
    ring(x + 22, sy - 1, 6, 2, 1, WHITE, 1);
    line(x + 26, sy + 3, x + 31, sy + 8, 2, WHITE, 1);
    txt(x + 65, sy, 16, 580, WHITE, C, 90, "Search");
    hit(SEARCH, x - 10, sy - 24, 127, 48);
  }
}
static double wiggle_angle(int i, int64_t now) {
  return .041 * sin((now % 60000) * (.0209 + (i % 3) * .00105) + i * 2.42);
}
// A steady edit frame changes only the icon squares. Keep the labels, clock,
// wallpaper, page indicator and the Done button in both shared buffers.
static void wiggle_frame(cairo_surface_t *image, int64_t now) {
  g = cairo_create(image);
  for (int i = 0; i < slot_count; i++) {
    struct slot s = slots[i];
    if (s.sheet >= 0 && s.sheet != desk.sheet)
      continue;
    int r = s.size / 2 + 6;
    cairo_set_source_surface(g, cache.plate, 0, 0);
    cairo_rectangle(g, s.x - r, s.y - r, 2 * r, 2 * r);
    cairo_fill(g);
    sprite(s, s.x, s.y, wiggle_angle(i, now), 1, false);
  }
  cairo_destroy(g);
  cairo_surface_flush(image);
}
static void register_slots(void) {
  for (int i = 0; i < slot_count; i++) {
    struct slot s = slots[i];
    bool dock = i < DOCK;
    if (dock || s.sheet == desk.sheet) {
      double r = s.size * .68;
      hit(s.id, s.x - r, s.y - s.size * .5 - 8, 2 * r,
          s.size + (dock ? 16 : 42));
    }
  }
}
typedef void (*PaintTile)(int, double, double, double, double, bool);
static void tile_positions(int64_t now, PaintTile render_tile) {
  int held = desk.arranging ? desk.held : -1;
  for (int i = 0; i < slot_count; i++) {
    if (i == held)
      continue;
    struct slot s = slots[i];
    bool dock = i < DOCK;
    double x = s.x + (dock ? 0 : (s.sheet - desk.position) * W), y = s.y;
    if (x < -85 || x > W + 85)
      continue;
    double angle = 0, scale = 1;
    if (desk.entrance) {
      double delay = dock ? 64 : MAX(0, (s.y - grid_top()) * .12);
      double t = CLAMP((now - desk.entrance - delay) / 285., 0., 1.);
      double lift = (1 - t) * (1 - t) * cos(t * 3.65);
      x += (x - W * .5) * lift * (dock ? .08 : .29);
      y += lift * (dock ? 94 : 67);
      scale = 1 - .12 * lift;
    } else if (desk.arranging && !reduce) {
      angle = wiggle_angle(i, now);
    } else if (desk.held == i && !reduce) {
      double t = ease((now - desk.down + 18) / 115.);
      scale = 1 - .054 * t;
      y += 1.5 * t;
    }
    if (desk.pulse && desk.launching == s.id) {
      double t = CLAMP((now - desk.pulse) / 220., 0., 1.);
      scale = 1 + .095 * sin(M_PI * t);
      y -= 10 * sin(M_PI * t);
    }
    if (desk.drop && (i == desk.landing || i == desk.exchanged)) {
      double f = 1 - ease((now - desk.drop) / 190.);
      struct slot other = slots[desk.landing];
      if (i != desk.exchanged || other.sheet < 0 || other.sheet == desk.sheet) {
        x += ((i == desk.landing ? desk.start_x : other.x) - x) * f;
        y += ((i == desk.landing ? desk.start_y : other.y) - y) * f;
      }
      if (i == desk.landing)
        scale += .10 * f;
    }
    render_tile(i, x, y, angle, i == desk.target ? .83 : scale, false);
  }
  if (held >= 0) {
    struct slot s = slots[held];
    double x = desk.moved ? desk.x : s.x, y = (desk.moved ? desk.y : s.y) - 18;
    render_tile(held, x, y, 0, reduce ? 1 : 1.12, true);
  }
}
static void draw_tile(int i, double x, double y, double angle, double scale,
                      bool held) {
  struct slot s = slots[i];
  if (held || i == desk.target) {
    double a = held ? s.size * 1.14 + 4 : s.size + 14;
    box(x - a / 2, y - a / 2 + (held ? 8 : 0), a, a, a * .27,
        held ? 0x0c0e31 : WHITE, held ? .33 : .45);
  }
  sprite(s, x, y, angle, scale, !held && i >= DOCK);
}
static void home_screen(void) {
  init_home();
  cairo_set_source_surface(g, cache.plate, 0, 0);
  cairo_paint(g);
  page_control();
  register_slots();
  tile_positions(ms(), draw_tile);
}
