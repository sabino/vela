// Register scrollable content during layout. Both the shell and third-party
// views use the same gesture recognizer, bounds, cells and deceleration.
#include "../../../../../sdk/list-view.h"

struct list_area {
  int *offset, x, y, w, h, max, owner, overlay, drag_top;
};
static struct {
  struct list_area areas[4], focus, building;
  int count, base;
  VelaScrollView physics;
  bool only, uncached;
} lists;

typedef void (*CellPainter)(const VelaCell *);
static struct {
  VelaListView view;
  CellPainter paint;
  struct cell_actions actions[VELA_ROW_LIMIT];
  int *offset;
  int page, first, last, style;
  cairo_surface_t *plate;
  unsigned generation;
  bool registered;
} collection;

static void forget_collection(void) {
  vela_list_dispose(&collection.view);
  g_clear_pointer(&collection.plate, cairo_surface_destroy);
  collection.registered = false;
  collection.offset = NULL;
  collection.generation++;
}
static void list_reset(void) {
  lists = (typeof(lists)){0};
  forget_collection();
}
static void lists_start(void) {
  lists.count = 0;
  lists.only = false;
  collection.registered = false;
}
static void lists_finish(void) {
  if (!collection.registered && collection.offset)
    forget_collection();
}
static VelaRect list_rect(struct list_area a) {
  return (VelaRect){a.x, a.y, a.w, a.h};
}
static void list_begin(int *offset, int x, int y, int w, int h, int extent) {
  h = MAX(1, h);
  int limit = MAX(0, extent - h);
  *offset = CLAMP(*offset, 0, limit);
  struct list_area area = {offset, x, y, w, h, limit, page, panel, y};
  if (lists.count < COUNT(lists.areas))
    lists.areas[lists.count++] = area;
  if (lists.focus.offset == offset) {
    lists.focus = area;
    lists.physics.limit = limit;
  }
  lists.building = area;
  lists.base = nh;
  cairo_save(g);
  cairo_rectangle(g, x, y, w, h);
  cairo_clip(g);
}
static bool clipped_hit(struct Hit *r, VelaRect area) {
  double end = MIN(r->y + r->h, area.y + area.height);
  double right = MIN(r->x + r->w, area.x + area.width);
  r->y = MAX(r->y, area.y);
  r->x = MAX(r->x, area.x);
  r->h = end - r->y;
  r->w = right - r->x;
  return r->h >= 10 && r->w >= 10;
}
static void list_end(void) {
  cairo_restore(g);
  const struct list_area *a = &lists.building;
  VelaRect area = list_rect(*a);
  // No tap-through past a clipped edge or behind a fixed header.
  int out = lists.base;
  for (int i = lists.base; i < nh; i++) {
    struct Hit r = hits[i];
    if (clipped_hit(&r, area))
      hits[out++] = r;
  }
  nh = out;
  if (a->max) {
    VelaRect r = vela_list_indicator(area, *a->offset, a->max);
    box(r.x, r.y, r.width, r.height, 1.5, MUTED,
        lists.focus.offset == a->offset &&
                (lists.physics.drag || lists.physics.coast)
            ? .64
            : .30);
  }
}
// The adjoining banner can participate in a vertical pan while the row
// clip stays fixed. Header buttons still own a press without movement.
static void list_header(int *offset, int top) {
  for (int i = 0; i < lists.count; i++)
    if (lists.areas[i].offset == offset)
      lists.areas[i].drag_top = CLAMP(top, 0, lists.areas[i].y);
}
static struct list_area list_at(double x, double y) {
  for (int i = lists.count - 1; i >= 0; --i) {
    struct list_area a = lists.areas[i];
    if (page == a.owner && panel == a.overlay && a.max && x >= a.x &&
        y >= a.drag_top && x < a.x + a.w && y < a.y + a.h)
      return a;
  }
  return (struct list_area){0};
}
static void list_down(double x, double y, int64_t now) {
  struct list_area a = list_at(x, y);
  if (!a.offset || lists.focus.offset != a.offset)
    vela_scroll_stop(&lists.physics);
  lists.focus = a;
  if (!a.offset)
    return;
  vela_scroll_configure(&lists.physics, *a.offset, a.max + a.h, a.h);
  vela_scroll_begin(&lists.physics, y, now);
  if (lists.physics.interrupt)
    pressed = -1;
}
static void scroll_changed(int *offset, int previous);
static void list_publish(void) {
  int *offset = lists.focus.offset;
  int previous = *offset;
  *offset = (int)round(lists.physics.offset);
  scroll_changed(offset, previous);
  lists.only = dirty = true;
}
static bool list_move(double y, int64_t now) {
  struct list_area a = lists.focus;
  if (!a.offset || page != a.owner || panel != a.overlay ||
      !vela_scroll_move(&lists.physics, y, now))
    return false;
  pressed = -1;
  list_publish();
  return true;
}
static bool list_up(bool cancel, int64_t now) {
  bool moved = vela_scroll_end(&lists.physics, now, cancel, reduce);
  if (!lists.physics.coast)
    lists.focus.offset = NULL;
  return moved;
}
static void list_advance(int64_t now) {
  if (!lists.physics.coast)
    return;
  struct list_area a = lists.focus;
  if (a.owner != page || panel != a.overlay || (covered && !panel) || locked ||
      !a.offset || list_at(a.x + 1, a.y + 1).offset != a.offset) {
    vela_scroll_stop(&lists.physics);
    lists.focus.offset = NULL;
    return;
  }
  vela_scroll_advance(&lists.physics, now);
  list_publish();
}
static bool list_wheel(double x, double y, double distance) {
  struct list_area a = list_at(x, y);
  if (!a.offset)
    return false;
  lists.focus = a;
  vela_scroll_configure(&lists.physics, *a.offset, a.max + a.h, a.h);
  vela_scroll_wheel(&lists.physics, distance);
  list_publish();
  return true;
}

// A row is rasterized only when it enters the reuse window or changes.
// Keep the cell's actions with its pixels so a fast swipe cannot leave
// behind the old Open, Remove or selection targets.
static void paint_list_cell(void *context, cairo_t *cr, const VelaCell *cell) {
  if (cr == g) {
    collection.paint(cell);
    return;
  }
  struct cell_actions *a =
      collection.actions + cell->row % collection.view.capacity;
  if (!cell->column) {
    a->count = 0;
    a->relative = 0;
  }
  cairo_t *previous = g;
  PangoLayout *old_layout = layout;
  PangoFontDescription *old_font = font;
  g = cr;
  layout = pango_cairo_create_layout(cr);
  pango_layout_set_single_paragraph_mode(layout, true);
  font = pango_font_description_from_string("Inter");
  recording_actions = a;
  collection.paint(cell);
  recording_actions = NULL;
  pango_font_description_free(font);
  g_object_unref(layout);
  g = previous;
  layout = old_layout;
  font = old_font;
}
// Some grids expose a sliding set of action slots. Record absolute indexes
// and map them to the newly visible slots during hit testing.
static void relative_item_hit(int base, int index, int first, double x,
                              double y, double w, double h) {
  if (recording_actions &&
      recording_actions->count < COUNT(recording_actions->items))
    recording_actions->relative |= 1u << recording_actions->count;
  hit(base + index - (recording_actions ? 0 : first), x, y, w, h);
}
static void list_reload_item(int *offset, int index) {
  if (index >= 0 && collection.offset == offset &&
      collection.view.layout.columns > 0)
    vela_list_reload_row(&collection.view,
                         index / collection.view.layout.columns);
}
static void retarget_cells(void) {
  VelaListView *view = &collection.view;
  VelaListLayout a = view->layout;
  VelaRect b = a.bounds;
  int offset = *collection.offset;
  int trailing = nh - collection.last;
  if (collection.first < 0 || collection.last < collection.first ||
      trailing < 0)
    return;
  struct Hit fixed[COUNT(hits)];
  if (trailing)
    memcpy(fixed, hits + collection.last, trailing * sizeof(*hits));
  nh = collection.first;
  for (int row = offset / a.rowHeight; row < vela_list_rows(a); row++) {
    int y = b.y + row * a.rowHeight - offset;
    if (y >= b.y + b.height)
      break;
    if (!vela_row_cached(view, row))
      continue;
    struct cell_actions *actions = collection.actions + row % view->capacity;
    for (int i = 0; i < actions->count && nh < COUNT(hits) - trailing; i++) {
      struct Hit h = actions->items[i];
      if (actions->relative & (1u << i))
        h.id -= offset / a.rowHeight * a.columns;
      h.y += y;
      if (clipped_hit(&h, b))
        hits[nh++] = h;
    }
  }
  collection.last = nh;
  if (trailing) {
    memcpy(hits + nh, fixed, trailing * sizeof(*hits));
    nh += trailing;
  }
}
static int home_style(void);
static void raw_cell(void *context, cairo_t *cr, const VelaCell *cell) {
  (void)cr;
  CellPainter paint = *(CellPainter *)context;
  paint(cell);
}
static void app_list_content(int *offset, VelaRect b, int count, int columns,
                             int height, uint64_t revision, CellPainter painter,
                             bool patterned, int extent) {
  VelaListLayout a = {b, count, columns, height};
  list_begin(offset, b.x, b.y, b.width, b.height,
             extent < 0 ? vela_list_extent(a) : extent);
  // One bounded cache follows the scrolling pane. A second static pane
  // never evicts the rows that are under the user's finger.
  if (lists.uncached || !lists.building.max ||
      (collection.registered && lists.focus.offset != offset) ||
      (lists.focus.offset && lists.focus.offset != offset &&
       (lists.physics.tracking || lists.physics.coast))) {
    VelaListDataSource raw = {.context = &painter, .displayCell = raw_cell};
    for (int i = *offset / height; i < vela_list_rows(a); i++) {
      int y = b.y + i * height - *offset;
      if (y >= b.y + b.height)
        break;
      vela_list_display_row(a, raw, g, i, y);
    }
    list_end();
    return;
  }
  VelaListDataSource source = {.displayCell = paint_list_cell};
  revision = (revision * UINT64_C(0x100000001b3)) ^ (unsigned)home_style();
  if (collection.paint != painter || collection.offset != offset ||
      collection.style != home_style() || collection.page != page ||
      memcmp(&collection.view.layout, &a, sizeof a)) {
    forget_collection();
    collection.paint = painter;
    collection.page = page;
    collection.style = home_style();
  }
  if (vela_list_configure(&collection.view, a, source, revision)) {
    collection.offset = offset;
    collection.registered = true;
    if (!collection.plate && lists.building.max && !offline) {
      // Uniform surfaces need just one texel. Wallpaper is cropped once.
      int w = patterned ? MAX(1, b.width / 4) : 1,
          h = patterned ? MAX(1, b.height / 4) : 1;
      collection.plate = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
      cairo_t *capture = cairo_create(collection.plate);
      if (patterned)
        cairo_scale(capture, w / (double)b.width, h / (double)b.height);
      cairo_set_source_surface(capture, cairo_get_target(g), -b.x, -b.y);
      cairo_paint(capture);
      cairo_destroy(capture);
      if (cairo_surface_status(collection.plate))
        g_clear_pointer(&collection.plate, cairo_surface_destroy);
    }
    collection.first = collection.last = nh;
    vela_list_draw(&collection.view, g, *offset);
    if (nh == collection.first)
      retarget_cells();
  } else {
    for (int row = *offset / height; row < vela_list_rows(a); row++) {
      int y = b.y + row * height - *offset;
      if (y >= b.y + b.height)
        break;
      vela_list_display_row(a, source, g, row, y);
    }
  }
  list_end();
}

static void app_list(int *offset, VelaRect b, int count, int columns,
                     int height, uint64_t revision, CellPainter painter,
                     bool patterned) {
  app_list_content(offset, b, count, columns, height, revision, painter,
                   patterned, -1);
}
