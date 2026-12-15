// One reusable list and collection renderer for the shell and touch apps.
// Data sources draw a cell on request. The number of resident rows depends on
// viewport size, never on the number of records.
#pragma once
#include "scroll.h"
#include <cairo.h>
#include <string.h>

enum { VELA_ROW_LIMIT = 36 };
typedef struct {
  int index, row, column;
  VelaRect bounds;
} VelaCell;
typedef void (*VelaDisplayCell)(void *source, cairo_t *cr,
                                const VelaCell *cell);
typedef struct {
  void *context;
  VelaDisplayCell displayCell;
  void (*didSelect)(void *context, int index);
} VelaListDataSource;
typedef struct {
  cairo_surface_t *pixels;
  int row;
  unsigned serial;
} VelaReusableRow;
typedef struct {
  VelaListLayout layout;
  VelaListDataSource source;
  uint64_t revision;
  int capacity;
  unsigned serial;
  VelaReusableRow row[VELA_ROW_LIMIT];
} VelaListView;

static inline void vela_list_dispose(VelaListView *view) {
  for (int i = 0; i < view->capacity; i++)
    if (view->row[i].pixels)
      cairo_surface_destroy(view->row[i].pixels);
  *view = (VelaListView){0};
}
static inline bool vela_list_configure(VelaListView *v, VelaListLayout a,
                                       VelaListDataSource source,
                                       uint64_t revision) {
  if (!source.displayCell || a.count < 1 || a.columns < 1 || a.rowHeight < 1 ||
      a.bounds.width <= 0 || a.bounds.height <= 0 || a.rowHeight > 2048 ||
      a.bounds.width > 4096 || a.bounds.height > 4096 || a.columns > 128 ||
      a.count > INT32_MAX / a.rowHeight)
    return false;
  if (v->capacity && v->source.displayCell == source.displayCell &&
      v->source.context == source.context &&
      !memcmp(&v->layout, &a, sizeof a)) {
    if (v->revision != revision) {
      // Refresh the pixels without allocating another set of same-sized
      // surfaces. Serial changes on repaint invalidate the GPU texture.
      for (int i = 0; i < v->capacity; i++)
        v->row[i].row = -1;
      v->revision = revision;
    }
    v->source = source;
    return true;
  }
  int visible = (a.bounds.height + a.rowHeight - 1) / a.rowHeight + 1;
  int rows = vela_list_rows(a), bytes = a.bounds.width * 4 * a.rowHeight;
  int budget = (5 * 1024 * 1024) / bytes;
  int cap = visible + 6;
  if (cap > budget)
    cap = budget;
  if (cap > VELA_ROW_LIMIT)
    cap = VELA_ROW_LIMIT;
  if (cap > rows)
    cap = rows;
  if (cap < 1 || (cap < visible && cap < rows))
    return false;
  unsigned serial = v->serial;
  vela_list_dispose(v);
  v->layout = a;
  v->revision = revision;
  v->source = source;
  v->capacity = cap;
  v->serial = serial;
  return true;
}
static inline bool vela_row_cached(const VelaListView *v, int index) {
  if (!v->capacity || index < 0 || index >= vela_list_rows(v->layout))
    return false;
  const VelaReusableRow *r = &v->row[index % v->capacity];
  return r->pixels && r->row == index;
}
static inline void vela_list_display_row(VelaListLayout a,
                                         VelaListDataSource source, cairo_t *cr,
                                         int index, int y) {
  int start = index * a.columns;
  for (int k = 0; k < a.columns && start + k < a.count; k++) {
    VelaRect bounds = vela_list_cell(a, start + k, 0);
    bounds.y = y;
    VelaCell cell = {start + k, index, k, bounds};
    cairo_save(cr);
    cairo_rectangle(cr, bounds.x, bounds.y, bounds.width, bounds.height);
    cairo_clip(cr);
    source.displayCell(source.context, cr, &cell);
    cairo_restore(cr);
  }
}
static inline VelaReusableRow *vela_list_row(VelaListView *v, int index) {
  if (!v->capacity || index < 0 || index >= vela_list_rows(v->layout))
    return NULL;
  VelaReusableRow *r = &v->row[index % v->capacity];
  if (vela_row_cached(v, index))
    return r;
  VelaListLayout a = v->layout;
  if (!r->pixels) {
    r->pixels = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, a.bounds.width,
                                           a.rowHeight);
    if (cairo_surface_status(r->pixels)) {
      cairo_surface_destroy(r->pixels);
      r->pixels = NULL;
      return NULL;
    }
  }
  cairo_t *cr = cairo_create(r->pixels);
  cairo_set_operator(cr, CAIRO_OPERATOR_CLEAR);
  cairo_paint(cr);
  cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
  cairo_translate(cr, -a.bounds.x, 0);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
  vela_list_display_row(a, v->source, cr, index, 0);
  bool ok = !cairo_status(cr);
  cairo_destroy(cr);
  if (!ok) {
    r->row = -1;
    return NULL;
  }
  cairo_surface_flush(r->pixels);
  r->row = index;
  r->serial = ++v->serial;
  return r;
}
static inline void vela_list_reload_row(VelaListView *v, int index) {
  if (vela_row_cached(v, index))
    v->row[index % v->capacity].row = -1;
}
static inline bool vela_list_select(VelaListView *v, int offset, double x,
                                    double y) {
  int index = vela_list_item(v->layout, offset, x, y);
  if (index < 0 || !v->source.didSelect)
    return false;
  v->source.didSelect(v->source.context, index);
  return true;
}
static inline void vela_list_draw(VelaListView *v, cairo_t *cr, int offset) {
  if (!v->capacity)
    return;
  VelaListLayout a = v->layout;
  VelaRect b = a.bounds;
  cairo_save(cr);
  cairo_rectangle(cr, b.x, b.y, b.width, b.height);
  cairo_clip(cr);
  for (int i = offset / a.rowHeight; i < vela_list_rows(a); i++) {
    int top = b.y + i * a.rowHeight - offset;
    if (top >= b.y + b.height)
      break;
    VelaReusableRow *r = vela_list_row(v, i);
    if (r) {
      cairo_set_source_surface(cr, r->pixels, b.x, top);
      cairo_rectangle(cr, b.x, top, b.width, a.rowHeight);
      cairo_fill(cr);
    } else
      vela_list_display_row(a, v->source, cr, i, top);
  }
  cairo_restore(cr);
}
