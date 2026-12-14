// A preview belongs to one touch, never to the keyboard backing image.
// Keep it just long enough for short taps to survive a compositor frame.
static struct {
  struct Hit key;
  int editor, panel, x, y, w, h;
  bool alternate, down, show;
  int64_t until;
  char glyph[8], flick[8];
  unsigned revision;
} bubble;
static void preview_clear(void) {
  unsigned rev = bubble.revision + 1;
  explicit_bzero(&bubble, sizeof bubble);
  bubble.revision = rev;
}
static bool preview_visible(void) {
  return bubble.show && key_popouts && !locked && (!covered || panel) &&
         edit != PASSWORD && !(panel == SYSTEM_KEYS && private_web_entry) &&
         (edit || panel == SYSTEM_KEYS) && bubble.editor == edit &&
         panel == bubble.panel;
}
static void preview_begin(int id) {
  preview_clear();
  if (!key_popouts || edit == PASSWORD ||
      (panel == SYSTEM_KEYS && private_web_entry) ||
      (!edit && panel != SYSTEM_KEYS) || id < EDIT || id >= EDIT + 30)
    return;
  for (int i = nh - 1; i >= 0; i--) {
    struct Hit k = hits[i];
    if (k.id != id || press_x < k.x || press_x >= k.x + k.w || press_y < k.y ||
        press_y >= k.y + k.h)
      continue;
    g_strlcpy(bubble.glyph, legend(id - EDIT, false), sizeof bubble.glyph);
    g_strlcpy(bubble.flick, legend(id - EDIT, true), sizeof bubble.flick);
    if (!*bubble.glyph)
      return;
    bubble.key = k;
    bubble.editor = edit;
    bubble.panel = panel;
    bubble.w = round(k.w) + 35;
    int extra = W >= 900 ? 78 : 68;
    bubble.x = CLAMP(round(k.x + (k.w - bubble.w) / 2), 0, W - bubble.w);
    bubble.y = MAX(panel == SYSTEM_KEYS ? -extra : 0, round(k.y) - extra);
    bubble.h = ceil(k.y + k.h) + 4 - bubble.y;
    bubble.show = bubble.down = true;
    return;
  }
}
static void preview_motion_key(double x, double y) {
  if (!bubble.down)
    return;
  double dx = fabs(press_x - x), dy = y - press_y;
  bool alt = dy >= 16 && dy <= 106 && dx <= 50;
  bool show = alt || (at(x, y) == bubble.key.id && hypot(x - press_x, dy) < 34);
  if (show != bubble.show || alt != bubble.alternate) {
    bubble.alternate = alt;
    bubble.show = show;
    bubble.revision++;
    dirty = true;
  }
}
static void preview_lift(double x, double y, bool cancel) {
  if (!bubble.down)
    return;
  preview_motion_key(x, y);
  if (cancel || !bubble.show) {
    preview_clear();
    return;
  }
  bubble.down = false;
  bubble.until = ms() + 74;
}
static void preview_paint(void) {
  const struct Hit a = bubble.key;
  double x = bubble.x + 7, y = bubble.y + 6, w = bubble.w - 14;
  double lower = a.y + 5, base = a.y + a.h - 6, pad = W >= 900 ? 6 : 4;
  double l = a.x + pad, r = a.x + a.w - pad, mid = a.x + a.w / 2;
  double neck = lower - 14, corner = 15;
  bool dk = dark_keys(), prev = key_paint;
  key_paint = true;
  cairo_save(g);
  cairo_new_path(g);
  cairo_move_to(g, x + corner, y);
  cairo_line_to(g, x + w - corner, y);
  cairo_curve_to(g, x + w - 4, y, x + w, y + 5, x + w, y + corner);
  cairo_line_to(g, x + w, neck - 10);
  cairo_curve_to(g, x + w, neck + 4, r, neck + 3, r, lower + 6);
  cairo_line_to(g, r, base - 7);
  cairo_curve_to(g, r, base - 2, r - 3, base, r - 8, base);
  cairo_line_to(g, l + 8, base);
  cairo_curve_to(g, l + 3, base, l, base - 2, l, base - 7);
  cairo_line_to(g, l, lower + 6);
  cairo_curve_to(g, l, neck + 3, x, neck + 4, x, neck - 10);
  cairo_line_to(g, x, y + corner);
  cairo_curve_to(g, x, y + 5, x + 4, y, x + corner, y);
  cairo_close_path(g);
  for (int i = 3; i >= 1; i--) {
    src(0x050918, dk ? .13 : .055);
    cairo_set_line_width(g, 2 * i + 1);
    cairo_stroke_preserve(g);
  }
  cairo_pattern_t *shine = cairo_pattern_create_linear(x, y, x, base);
  stop(shine, 0, dk ? 0x73757e : 0xffffff, 1);
  stop(shine, 1, dk ? 0x494b55 : 0xf7f8fd, 1);
  cairo_set_source(g, shine);
  cairo_fill_preserve(g);
  cairo_pattern_destroy(shine);
  src(WHITE, dk ? .36 : .95);
  cairo_set_line_width(g, 1);
  cairo_stroke(g);
  txt(x + w / 2, (y + neck) / 2, W >= 900 ? 40 : 35, 490, dk ? WHITE : 0x14161c,
      C, w - 10, bubble.alternate ? bubble.flick : bubble.glyph);
  if (bubble.alternate)
    dot(mid, lower + 13, 3, dk ? 0x98c7ff : 0x007aff, 1);
  cairo_restore(g);
  key_paint = prev;
}
