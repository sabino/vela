// The wallpaper and dock are static during a swipe. Cache tile faces and
// text separately so edit motion never calls a text or image decoder.
struct stamp {
  cairo_surface_t *icon, *label;
  int w, h;
};
static struct {
  cairo_surface_t *plate, *soft;
  struct stamp art[MAX_SLOTS];
  int width, height, version, style, minute, day, capacity, widgets;
  bool charging, connected;
} cache;
static void discard(cairo_surface_t **p) {
  if (*p)
    cairo_surface_destroy(*p);
  *p = NULL;
}
static void discard_art(void) {
  for (int i = 0; i < COUNT(cache.art); i++) {
    discard(&cache.art[i].icon);
    discard(&cache.art[i].label);
  }
}
static void forget_home(void) {
  discard(&cache.plate);
  discard(&cache.soft);
  discard_art();
}
static int home_style(void) {
  return dark | (dim << 1) | (big_icons << 2) | (icon_mode << 3) |
         (tint_index << 6) | (wallpaper << 9) | (opaque_glass << 11) |
         (bold_type << 12) | (contrast << 13) | (large_type << 14) |
         (twelve_hour << 15) | (low_power << 16) | (hide_search << 17) |
         (private_notes << 18) | (monday_start << 19);
}
static int dock_y(void) { return H - (H > W ? 122 : 115); }
static int grid_top(void) { return H > W ? 24 : 10; }
static int grid_columns(void) { return H > W ? 4 : 6; }
static double col_pitch(void) {
  return MIN((W - (H > W ? 52 : 58)) / (double)grid_columns(), 185.);
}
static double row_pitch(void) {
  return (dock_y() - grid_top() - 61.) / (PER_PAGE / grid_columns());
}
static int icon_size(void) {
  return 2 * (CLAMP((int)MIN(col_pitch() * .62,
                             row_pitch() - (big_icons ? 16 : 39)),
                    48, big_icons ? 86 : 72) /
              2);
}
static void place_tiles(void) {
  int cols = grid_columns();
  double dx = col_pitch(), dy = row_pitch(), left = (W - dx * cols) / 2;
  for (int i = 0; i < slot_count; i++) {
    struct slot *s = slots + i;
    if (i < DOCK) {
      s->sheet = -1;
      s->size = s->w = s->h = big_icons ? 75 : 68;
      s->x = round(W * .5 + (i - 2) * MIN((W - 84.) / 5, 94.));
      s->y = dock_y() + 48;
      continue;
    }
    s->sheet = s->cell / PER_PAGE;
    int cell = s->cell % PER_PAGE, group = cell / 4;
    int col = 2 * (group % (cols / 2)) + cell % 2;
    int row = 2 * (group / (cols / 2)) + (cell % 4) / 2;
    bool large = wide_slot(s);
    double center = large ? 1 : .5;
    s->size = icon_size();
    s->w = large ? 2 * MIN(136, round((dx + s->size + 4) / 2)) : s->size;
    s->h = large ? 2 * MIN(113, round((dy + s->size + 3) / 2)) : s->size;
    s->x = round(left + (col + center) * dx);
    s->y = round(grid_top() + (row + center) * dy - (big_icons ? 0 : 11));
  }
}
static int drop_cell(double x, double y, bool wide) {
  double dx = col_pitch(), dy = row_pitch();
  int cols = grid_columns();
  int col = floor((x - (W - dx * cols) / 2) / dx),
      row = floor((y - grid_top()) / dy);
  if (row < 0 || row >= PER_PAGE / cols || col < 0 || col >= cols || x < 16 ||
      x > W - 16)
    return -1;
  int c = cell_for(row * cols + col, cols);
  return desk.sheet * PER_PAGE + (wide ? c / 4 * 4 : c);
}
static void paint_home_wall(void) {
  cairo_save(g);
  cairo_translate(g, 0, -40);
  wallpaper_paint(g, W, H + 40, wallpaper, dark, dim || low_power);
  cairo_restore(g);
}
static void init_home(void) {
  arrange_apps();
  place_tiles();
  int minute = tm.tm_hour * 60 + tm.tm_min;
  int style = home_style();
  if (cache.width != W || cache.height != H || cache.style != style) {
    forget_home();
    cache.width = W;
    cache.height = H;
    cache.style = style;
  }
  if (cache.version != layout_generation) {
    discard_art();
    cache.version = layout_generation;
  }
  if (cache.widgets != widget_generation || cache.minute != minute ||
      cache.day != tm.tm_yday || cache.capacity != capacity ||
      cache.charging != charging || cache.connected != connected) {
    for (int i = 0; i < slot_count; i++)
      if (slots[i].id == CLOCK || slots[i].id == CALENDAR ||
          is_widget(slots[i].id))
        discard(&cache.art[i].icon);
    cache.widgets = widget_generation;
    cache.minute = minute;
    cache.day = tm.tm_yday;
    cache.capacity = capacity;
    cache.charging = charging;
    cache.connected = connected;
  }
  if (!cache.plate) {
    cache.plate = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    cairo_t *parent = g;
    g = cairo_create(cache.plate);
    paint_home_wall();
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
  }
}
static const char *slot_title(int id) {
  return is_folder(id)   ? folder_label(id)
         : is_widget(id) ? widget_names[id - WIDGET]
                         : app_title(id);
}
enum { LABEL_W = 152, LABEL_H = 30, CHROME_H = 60 };
static void home_icon(int id, double x, double y, double size) {
  struct folder *f = folder_at(id);
  if (!f) {
    icon(id, x, y, size);
    return;
  }
  bool prev = fixed_art;
  fixed_art = true;
  double r = size * .24, start = x - size / 2, top = y - size / 2;
  box(start, top + 2, size, size, r, 0x0c162c, .14);
  box(start, top, size, size, r, dark ? 0x252b3e : 0xe2edfa, dark ? .82 : .72);
  path(start + .6, top + .6, size - 1.2, size - 1.2, r);
  src(WHITE, dark ? .22 : .53);
  cairo_set_line_width(g, 1.2);
  cairo_stroke(g);
  for (int i = 0; i < MIN(f->count, FOLDER_PAGE); i++)
    icon(f->app[i], x + (i % 3 - 1) * size * .28, y + (i / 3 - 1) * size * .28,
         size * .225);
  fixed_art = prev;
}
static void face_art(int i, double x, double y) {
  struct slot *s = slots + i;
  if (is_widget(s->id))
    widget_face(s->id, x - s->w * .5, y - s->h * .5, s->w, s->h, s->small);
  else
    home_icon(s->id, x, y, s->size);
}
static void name_art(int i, double x, double y) {
  bool prev = fixed_art;
  fixed_art = true;
  double w = MIN(col_pitch() - 5, LABEL_W - 4);
  const char *s = slot_title(slots[i].id);
  for (int k = -1; k <= 1; k++)
    txt(x + k * .65, y + 1, 14.5, 580, 0x14234b, C, w, s);
  txt(x, y, 14.5, 580, WHITE, C, w, s);
  fixed_art = prev;
}
static void remove_art(double x, double y) {
  dot(x, y + 1, 13, 0x060613, .25);
  dot(x, y, 13, dark ? 0x54545b : 0xf3f4f8, .99);
  line(x - 5, y, x + 5, y, 2.3, lettering(INK), 1);
}
static void sprite(int i, double x, double y, double angle, double scale,
                   bool label) {
  struct slot s = slots[i];
  struct stamp *a = &cache.art[i];
  cairo_t *parent = g;
  int w = s.w + 12, h = s.h + 12;
  if (!a->icon || a->w != w || a->h != h) {
    discard(&a->icon);
    a->w = w;
    a->h = h;
    a->icon = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    g = cairo_create(a->icon);
    cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
    face_art(i, w * .5, h * .5);
    cairo_destroy(g);
    g = parent;
  }
  if (label && !big_icons && (!desk.entrance || scale > .50)) {
    if (!a->label) {
      a->label =
          cairo_image_surface_create(CAIRO_FORMAT_ARGB32, LABEL_W, LABEL_H);
      g = cairo_create(a->label);
      name_art(i, LABEL_W / 2, LABEL_H / 2);
      cairo_destroy(g);
      g = parent;
    }
    cairo_set_source_surface(g, a->label, round(x) - LABEL_W / 2,
                             round(y) + s.h / 2 + 1);
    cairo_rectangle(g, round(x) - LABEL_W / 2, round(y) + s.h / 2 + 1, LABEL_W,
                    LABEL_H);
    if (desk.entrance) {
      cairo_save(g);
      cairo_clip(g);
      cairo_paint_with_alpha(g, CLAMP((scale - .5) * 2, 0., 1.));
      cairo_restore(g);
    } else
      cairo_fill(g);
  }
  cairo_save(g);
  cairo_translate(g, round(x), round(y));
  cairo_rectangle(g, -w * .58, -h * .58, w * 1.16, h * 1.16);
  cairo_clip(g);
  if (angle)
    cairo_rotate(g, angle);
  if (scale != 1)
    cairo_scale(g, scale, scale);
  cairo_set_source_surface(g, a->icon, -w * .5, -h * .5);
  if (angle || scale != 1)
    cairo_pattern_set_filter(cairo_get_source(g), CAIRO_FILTER_FAST);
  cairo_paint(g);
  cairo_restore(g);
}
static void page_chrome(bool paint, bool arranging, int selected_sheet) {
  int n = MIN(page_count, 7), first = CLAMP(desk.sheet - 3, 0, page_count - n);
  double sy = dock_y() - 31, cx = W * .5;
  double px = arranging || hide_search ? cx : cx - 62;
  double step = MIN(29., (W - 400.) / n);
  int span = round(n * step);
  if (paint)
    glass(px - span * .5 - 5, sy - 16, span + 10, 32, 16, .25);
  for (int k = 0; k < n; k++) {
    int p = first + k;
    double x = px + (k - (n - 1) * .5) * step;
    if (paint)
      dot(x, sy, p == selected_sheet ? 4.1 : 3.6, WHITE,
          p == selected_sheet ? 1 : .5);
    hit(p < 2 ? PAGE_ONE + p : NEXT_SHEET + p, x - step * .5, sy - 22, step,
        44);
  }
  if (arranging) {
    if (paint) {
      glass(33, sy - 21, 175, 42, 21, .43);
      line(56, sy - 6, 56, sy + 6, 2, WHITE, 1);
      line(50, sy, 62, sy, 2, WHITE, 1);
      txt(129, sy, 16, 610, WHITE, C, 133, "Add Widget");
      glass(W - 315, sy - 21, 151, 42, 21, .41);
      txt(W - 239, sy, 16, 600, WHITE, C, 133, "Customize");
      box(W - 151, sy - 21, 118, 42, 21, 0xf9f9fc, 1);
      txt(W - 92, sy, 16, 660, 0x0769dd, C, 105, "Done");
    }
    hit(ADD_WIDGET, 33, sy - 24, 175, 48);
    hit(CUSTOMIZE_HOME, W - 315, sy - 24, 151, 48);
    hit(FINISH_EDIT, W - 151, sy - 24, 118, 48);
  } else if (!hide_search) {
    double x = px + span * .5 + 15;
    if (paint) {
      glass(x, sy - 17, 111, 34, 17, .36);
      ring(x + 24, sy - 1, 5.5, 1.9, 1, WHITE, 1);
      line(x + 28, sy + 3, x + 33, sy + 8, 1.9, WHITE, 1);
      txt(x + 66, sy, 15, 580, WHITE, C, 70, "Search");
    }
    hit(SEARCH, x, sy - 22, 111, 44);
  }
}
static void page_control(bool paint) {
  page_chrome(paint, desk.arranging, desk.sheet);
}
static void register_slots(void) {
  for (int i = 0; i < slot_count; i++) {
    struct slot s = slots[i];
    if (i >= DOCK && s.sheet != desk.sheet)
      continue;
    double dx = s.w / 2. + 8;
    hit(s.id, s.x - dx, s.y - s.h * .5 - 6, 2 * dx,
        s.h + (i < DOCK || big_icons ? 12 : 33));
    if (desk.arranging && is_widget(s.id))
      hit(WIDGET_REMOVE + s.id - WIDGET, s.x - s.w * .5 - 14,
          s.y - s.h * .5 - 13, 39, 39);
  }
}
static double wiggle_angle(int i, int64_t now) {
  return .041 * sin((now % 60000) * (.0209 + (i % 3) * .00105) + i * 2.42);
}
static void dock_glass(double y) {
  double dw = MIN(W - 64, 5 * 94 + 16);
  glass((W - dw) * .5, y, dw, 96, 34, dark ? .27 : .56);
}
static int64_t home_frame_time;
static double dock_slide(int64_t now) {
  if (!desk.entrance)
    return 0;
  double t = CLAMP((now - desk.entrance - 56) / 325., 0., 1.);
  return (H - dock_y() + 72) * pow(1 - t, 3) * cos(t * 2.85);
}
static void wiggle_frame(cairo_surface_t *image, int64_t now) {
  g = cairo_create(image);
  for (int i = 0; i < slot_count; i++) {
    struct slot s = slots[i];
    if ((s.sheet >= 0 && s.sheet != desk.sheet) || is_widget(s.id))
      continue;
    int r = s.size / 2 + 6;
    cairo_set_source_surface(g, cache.plate, 0, 0);
    cairo_rectangle(g, s.x - r, s.y - r, 2 * r, 2 * r);
    cairo_fill(g);
    if (i < DOCK) {
      cairo_save(g);
      cairo_rectangle(g, s.x - r, s.y - r, 2 * r, 2 * r);
      cairo_clip(g);
      dock_glass(dock_y());
      cairo_restore(g);
    }
    sprite(i, s.x, s.y, wiggle_angle(i, now), 1, false);
  }
  cairo_destroy(g);
  cairo_surface_flush(image);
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
    if (x < -s.w * .62 - 12 || x > W + s.w * .62 + 12)
      continue;
    double angle = 0, scale = 1;
    if (desk.entrance) {
      if (!dock && s.sheet != desk.sheet)
        continue;
      double delay = dock ? 56
                          : 10 + 56 * fabs(s.y - H * .41) / H +
                                36 * fabs(s.x - W * .5) / W;
      double t = CLAMP((now - desk.entrance - delay) / 325., 0., 1.);
      if (t <= .012)
        continue;
      if (dock)
        y += dock_slide(now);
      else {
        double f = pow(1 - t, 3) * cos(2.84 * t);
        x += (x - W * .5) * .41 * f;
        y += (y - H * .43) * .39 * f;
        scale = MAX(.025, 1 - f);
      }
    } else if (desk.arranging && !reduce) {
      angle = wiggle_angle(i, now) * (wide_slot(&s) ? .27 : .84);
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
    render_tile(i, x, y, angle,
                i == desk.target ? (desk.grouping ? .68 : .83) : scale, false);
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
    double w = held ? s.w * 1.14 + 4 : s.w + (desk.grouping ? 31 : 14),
           h = held ? s.h * 1.14 + 4 : s.h + (desk.grouping ? 31 : 14);
    box(x - w / 2, y - h / 2 + (held ? 8 : 0), w, h, h * .24,
        held ? 0x0c0e31 : WHITE, held ? .33 : .45);
  }
  sprite(i, x, y, angle, scale, !held && i >= DOCK);
  if (is_widget(s.id) && desk.arranging && !held)
    remove_art(x - s.w * .5 + 5, y - s.h * .5 + 6);
}
static void gallery_view(void);
static void folder_view(void);
static void home_screen(void) {
  init_home();
  cairo_set_source_surface(g, cache.plate, 0, 0);
  cairo_paint(g);
  int64_t now = home_frame_time ?: ms();
  double drop = dock_slide(now);
  dock_glass(dock_y() + drop);
  register_slots();
  cairo_save(g);
  cairo_translate(g, 0, drop);
  page_control(true);
  cairo_restore(g);
  tile_positions(now, draw_tile);
  if (desk.gallery)
    gallery_view();
  else if (inside.id)
    folder_view();
}
