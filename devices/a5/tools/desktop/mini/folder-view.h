// Nine icons per board. Moving an icon beyond the glass exposes the exact
// Home layout underneath. Releasing over an empty cell uses that cell.
static void backdrop(cairo_t *cr, int w, int h, int kind);
struct folder_box {
  int left, top, w, h, dx, dy;
};
static struct folder_box folder_bounds(void) {
  int w = MIN(504, W - 110), h = MIN(520, H - 181);
  return (struct folder_box){(W - w) / 2, (H - h) / 2 + 29, w,
                             h,           (w - 36) / 3,     (h - 60) / 3};
}
static int folder_index_at(double x, double y) {
  struct folder_box b = folder_bounds();
  if (x < b.left + 18 || y < b.top + 18 || x >= b.left + b.w - 18 ||
      y >= b.top + b.h - 42)
    return -1;
  return inside.sheet * FOLDER_PAGE +
         CLAMP((int)((y - b.top - 18) / b.dy), 0, 2) * 3 +
         CLAMP((int)((x - b.left - 18) / b.dx), 0, 2);
}
static void folder_glass(double x, double y, double w, double h, double r) {
  for (int i = 3; i >= 1; i--)
    box(x - i * 1.5, y + 4 - i, w + i * 3, h + i * 2, r + i * 1.5, 0x091534,
        .055);
  cairo_pattern_t *glow = cairo_pattern_create_linear(x, y, x + w * .66, y + h);
  stop(glow, 0, dark ? 0x393d50 : 0xf3f7ff, dark ? .88 : .83);
  stop(glow, .55, dark ? 0x23283b : 0xe3edff, dark ? .91 : .72);
  stop(glow, 1, dark ? 0x303246 : 0xe8ecfa, dark ? .91 : .83);
  path(x, y, w, h, r);
  cairo_set_source(g, glow);
  cairo_fill(g);
  cairo_pattern_destroy(glow);
  path(x + .75, y + .75, w - 1.5, h - 1.5, r);
  src(WHITE, dark ? .20 : .6);
  cairo_set_line_width(g, 1.5);
  cairo_stroke(g);
}
static void folder_editor(void) {
  bool saved = fixed_art;
  fixed_art = true;
  backdrop(g, W, H, SEARCH);
  struct folder *f = folder_at(inside.id);
  if (!f) {
    fixed_art = saved;
    return;
  }
  int h = H - keyboard_height(), w = MIN(W - 64, 560), x = (W - w) / 2,
      y = MAX(20, h / 2 - 122);
  folder_glass(x, y, w, 244, 36);
  Color ink = dark ? WHITE : 0x192039, muted = dark ? 0xc3c8d5 : 0x555d70;
  txt(W * .5, y + 39, 22, 670, ink, C, w - 96, "Folder Name");
  box(x + 23, y + 75, w - 46, 60, 20, dark ? 0x151723 : WHITE, .85);
  text_field(FIELD_INPUT, (VelaRect){x + 41, y + 80, w - 117, 50}, input, 21,
             560, ink, dark ? 0x151723 : WHITE, false, false);
  int clear = x + w - 56;
  dot(clear, y + 105, 11, muted, .82);
  line(clear - 3.5, y + 101.5, clear + 3.5, y + 108.5, 1.9, WHITE, 1);
  line(clear - 3.5, y + 108.5, clear + 3.5, y + 101.5, 1.9, WHITE, 1);
  hit(FOLDER_CLEAR_NAME, clear - 24, y + 81, 48, 48);
  char *suggest = g_strdup_printf("Automatic  ·  %s", folder_suggestion(f));
  txt(W * .5, y + 158, 15, 520, muted, C, w - 72, suggest);
  g_free(suggest);
  button(CANCEL, x + 23, y + 184, 112, 44, dark ? 0x454a59 : 0xffffff, ink,
         "Cancel");
  button(SAVE, x + w - 135, y + 184, 112, 44, BLUE, WHITE, "Save");
  fixed_art = saved;
  keypad();
}
static void folder_view(void) {
  struct folder *f = folder_at(inside.id);
  if (!f)
    return;
  bool prev = fixed_art;
  fixed_art = true;
  nh = 0;
  struct folder_box b = folder_bounds();
  int count = (f->count + FOLDER_PAGE - 1) / FOLDER_PAGE;
  if (!inside.outside) {
    backdrop(g, W, H, SEARCH);
    int title = b.top - 55;
    txt(W * .5, title, 33, 670, WHITE, C, b.w - 101, folder_label(inside.id));
    int pencil = b.left + b.w - 22;
    dot(pencil, title, 18, WHITE, .17);
    line(pencil - 6, title + 5, pencil + 4, title - 5, 3.5, WHITE, 1);
    line(pencil + 5.5, title - 6.5, pencil + 6, title - 7, 3.5, WHITE, 1);
    dot(pencil - 7, title + 7, 1, WHITE, .94);
    hit(FOLDER_NAME, b.left, title - 27, b.w, 54);
    folder_glass(b.left, b.top, b.w, b.h, 54);
    cairo_save(g);
    path(b.left, b.top, b.w, b.h, 54);
    cairo_clip(g);
    for (int i = 0; i < f->count; i++) {
      int j = i % FOLDER_PAGE;
      int x = b.left + 18 + b.dx * (j % 3 + .5) +
              (i / FOLDER_PAGE - inside.sheet) * b.w + inside.shift;
      int y = b.top + 18 + b.dy * (j / 3 + .5) - 10;
      if (x < b.left - 65 || x > b.left + b.w + 65 ||
          (inside.drag && i == inside.held))
        continue;
      if (i == inside.target)
        box(x - 49, y - 49, 98, 98, 26, WHITE, .25);
      icon(f->app[i], x, y, 74);
      txt(x, y + 57, 15, 580, dark ? WHITE : 0x18233a, C, b.dx - 8,
          app_title(f->app[i]));
      if (!inside.paging && i / FOLDER_PAGE == inside.sheet)
        hit(FOLDER_ITEM + i, x - 62, y - 48, 124, 119);
    }
    cairo_restore(g);
    if (count > 1)
      for (int j = 0; j < count; j++)
        dot(W * .5 + 17 * (j - (count - 1) * .5), b.top + b.h - 22, 3.5,
            dark ? WHITE : 0x1d2f4c, inside.sheet == j ? .9 : .32);
  }
  if (inside.drag && inside.held >= 0 && inside.held < f->count) {
    box(inside.x - 48, inside.y - 60, 96, 96, 26, 0x071128, .28);
    icon(f->app[inside.held], inside.x, inside.y - 18, 86);
  }
  fixed_art = prev;
}
static void folder_due(int64_t now) {
  if (!inside.id || !inside.down)
    return;
  if (inside.hold && now >= inside.hold) {
    inside.hold = 0;
    inside.drag = inside.held >= 0;
    pressed = -1;
    dirty = true;
  }
  if (inside.edge && now >= inside.edge) {
    inside.edge = 0;
    int last = (folder_at(inside.id)->count - 1) / FOLDER_PAGE;
    inside.sheet = CLAMP(inside.sheet + (inside.x < W * .5 ? -1 : 1), 0, last);
    inside.target = -1;
    dirty = true;
  }
}
static void folder_down(double x, double y) {
  inside.down = true;
  inside.x = x;
  inside.y = y;
  inside.held = pressed >= FOLDER_ITEM && pressed < FOLDER_ITEM + FOLDER_LIMIT
                    ? pressed - FOLDER_ITEM
                    : -1;
  inside.target = -1;
  inside.since = ms();
  inside.hold =
      inside.held < 0 ? 0 : inside.since + (int[]){235, 360, 660}[hold_speed];
  dirty = true;
}
static void folder_move(double x, double y) {
  if (!inside.down)
    return;
  folder_due(ms());
  struct folder_box b = folder_bounds();
  inside.x = x;
  inside.y = y;
  if (inside.drag) {
    inside.outside = x < b.left - 14 || x > b.left + b.w + 14 ||
                     y < b.top - 14 || y > b.top + b.h + 14;
    inside.target = inside.outside ? -1 : folder_index_at(x, y);
    if (!inside.outside && (x < b.left + 30 || x > b.left + b.w - 30)) {
      if (!inside.edge)
        inside.edge = ms() + 420;
    } else
      inside.edge = 0;
  } else if (hypot(x - press_x, y - press_y) > 11) {
    inside.hold = 0;
    pressed = -1;
    if (fabs(x - press_x) > fabs(y - press_y) &&
        folder_at(inside.id)->count > FOLDER_PAGE) {
      inside.paging = true;
      bool edge =
          (x > press_x && !inside.sheet) ||
          (x < press_x &&
           inside.sheet == (folder_at(inside.id)->count - 1) / FOLDER_PAGE);
      inside.shift = (x - press_x) * (edge ? .19 : 1);
    }
  }
  dirty = true;
}
static void folder_up(double x, double y, int id, bool cancel) {
  struct folder *f = folder_at(inside.id);
  if (!f || !inside.down)
    return;
  if (!cancel)
    folder_move(x, y);
  int src = inside.held, dest = inside.target;
  bool drag = inside.drag, outside = inside.outside, paging = inside.paging;
  inside.down = inside.drag = inside.paging = inside.outside = false;
  inside.hold = inside.edge = 0;
  inside.held = inside.target = -1;
  inside.shift = 0;
  dirty = true;
  if (cancel)
    return;
  if (drag) {
    if (outside)
      ungroup_app(inside.id, src, x, y);
    else if (src >= 0 && src < f->count && dest >= 0 && dest != src) {
      dest = MIN(dest, f->count - 1);
      int item = f->app[src];
      memmove(f->app + src, f->app + src + 1,
              (f->count - 1 - src) * sizeof item);
      memmove(f->app + dest + 1, f->app + dest,
              (f->count - 1 - dest) * sizeof item);
      f->app[dest] = item;
      ++folder_generation;
      save_layout();
    }
    return;
  }
  if (paging) {
    if (fabs(x - press_x) > 54)
      inside.sheet = CLAMP(inside.sheet + (x > press_x ? -1 : 1), 0,
                           (f->count - 1) / FOLDER_PAGE);
    return;
  }
  if (hypot(x - press_x, y - press_y) > 24 || id != at(x, y))
    return;
  if (id >= 0)
    action(id);
  else {
    struct folder_box b = folder_bounds();
    if (x < b.left || x > b.left + b.w || y < b.top || y > b.top + b.h)
      close_folder();
  }
}
static bool folder_action(int id) {
  if (is_folder(id)) {
    open_folder(id);
    return true;
  }
  struct folder *f = folder_at(inside.id);
  if (!f)
    return false;
  if (id == FOLDER_NAME) {
    edit = FOLDER_NAME;
    ++editor_revision;
    reset_keys();
    g_strlcpy(input, folder_label(inside.id), sizeof input);
    note.cursor = strlen(input);
    return true;
  }
  if (id == FOLDER_CLEAR_NAME && edit == FOLDER_NAME) {
    *input = 0;
    return true;
  }
  if (id >= FOLDER_ITEM && id < FOLDER_ITEM + f->count) {
    int member = f->app[id - FOLDER_ITEM];
    close_folder();
    action(member);
    return true;
  }
  return false;
}
