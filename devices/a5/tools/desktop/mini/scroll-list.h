// Visible rows only. The view keeps one pixel offset. No off-screen backing
// store, unbounded layout, extra input surface or worker per list.
struct list_area {
  int *offset, x, y, w, h, max, owner, overlay;
};
static struct {
  struct list_area areas[3], focus;
  int count, base, origin;
  int64_t last, coast;
  double previous, speed;
  bool drag, interrupt;
} lists;
static void list_reset(void) { lists = (typeof(lists)){0}; }
static void list_begin(int *offset, int x, int y, int w, int h, int extent) {
  h = MAX(1, h);
  int limit = MAX(0, extent - h);
  *offset = CLAMP(*offset, 0, limit);
  struct list_area area = {offset, x, y, w, h, limit, page, panel};
  if (lists.count < COUNT(lists.areas))
    lists.areas[lists.count++] = area;
  if (lists.focus.offset == offset)
    lists.focus = area;
  lists.base = nh;
  cairo_save(g);
  cairo_rectangle(g, x, y, w, h);
  cairo_clip(g);
}
static void list_end(void) {
  cairo_restore(g);
  const struct list_area *a = lists.areas + lists.count - 1;
  // Keep clipped rows from receiving a tap through a header, footer or
  // adjacent column. Completely hidden rows also leave the Tab order.
  int out = lists.base;
  for (int i = lists.base; i < nh; i++) {
    struct Hit r = hits[i];
    double end = MIN(r.y + r.h, a->y + a->h);
    r.y = MAX(r.y, a->y);
    r.h = end - r.y;
    if (r.h >= 10)
      hits[out++] = r;
  }
  nh = out;
  if (a->max) {
    double length = MAX(24., (double)a->h * a->h / (a->h + a->max));
    double y = a->y + (a->h - length) * *a->offset / a->max;
    box(a->x + a->w - 4, y, 3, length, 1.5, MUTED,
        lists.focus.offset == a->offset && (lists.drag || lists.coast) ? .64
                                                                       : .30);
  }
}
static struct list_area list_at(double x, double y) {
  for (int i = lists.count - 1; i >= 0; --i) {
    struct list_area a = lists.areas[i];
    if (page == a.owner && panel == a.overlay && a.max && x >= a.x &&
        y >= a.y && x < a.x + a.w && y < a.y + a.h)
      return a;
  }
  return (struct list_area){0};
}
static void list_down(double x, double y, int64_t now) {
  struct list_area a = list_at(x, y);
  lists.interrupt = lists.coast && a.offset == lists.focus.offset;
  lists.focus = a;
  lists.coast = 0;
  lists.origin = a.offset ? *a.offset : 0;
  lists.last = now;
  lists.previous = y;
  lists.speed = 0;
  lists.drag = false;
}
static bool list_move(double y, int64_t now) {
  struct list_area a = lists.focus;
  if (!a.offset || page != a.owner || panel != a.overlay ||
      (!lists.drag && fabs(press_y - y) < 8))
    return false;
  double dt = CLAMP(now - lists.last, 6, 90);
  double speed = CLAMP((lists.previous - y) / dt, -3.6, 3.6);
  lists.speed = lists.speed * .35 + speed * .65;
  lists.last = now;
  lists.previous = y;
  lists.drag = dirty = true;
  pressed = -1;
  *a.offset = CLAMP(lists.origin + (int)round(press_y - y), 0, a.max);
  return true;
}
static bool list_up(bool cancel, int64_t now) {
  bool moved = lists.drag || lists.interrupt;
  if (lists.drag && lists.focus.offset && !cancel && !reduce && !panel &&
      now - lists.last < 95 && fabs(lists.speed) > .12) {
    lists.coast = now;
    lists.origin = *lists.focus.offset;
  } else
    lists.focus.offset = NULL;
  lists.drag = lists.interrupt = false;
  return moved;
}
static void list_advance(int64_t now) {
  if (!lists.coast)
    return;
  struct list_area a = lists.focus;
  if (a.owner != page || panel || covered || locked || !a.offset ||
      list_at(a.x + 1, a.y + 1).offset != a.offset) {
    lists.coast = 0;
    return;
  }
  double decay = exp(-MAX(0, now - lists.coast) / 192.);
  int pos = round(lists.origin + lists.speed * 192. * (1. - decay));
  *a.offset = CLAMP(pos, 0, a.max);
  if (pos <= 0 || pos >= a.max || fabs(lists.speed) * decay < .042)
    lists.coast = 0;
  dirty = true;
}
