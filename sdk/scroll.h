// Vela's shared vertical scroll view. The event timestamps are monotonic
// milliseconds. It has no window, drawing dependency, timer or worker.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  double offset, limit;
  double anchor, lastY, startY, velocity;
  int64_t lastTime, coast;
  bool tracking, drag, interrupt;
} VelaScrollView;

static inline double vela_bound(double v, double lo, double hi) {
  return v < lo ? lo : v > hi ? hi : v;
}
static inline void vela_scroll_configure(VelaScrollView *s, double offset,
                                         double content, double viewport) {
  s->limit = fmax(0., content - viewport);
  s->offset = vela_bound(offset, 0., s->limit);
}
static inline void vela_scroll_stop(VelaScrollView *s) {
  s->tracking = s->drag = s->interrupt = false;
  s->velocity = 0;
  s->coast = 0;
}
static inline void vela_scroll_begin(VelaScrollView *s, double y, int64_t now) {
  s->interrupt = !!s->coast;
  s->drag = false;
  s->tracking = true;
  s->lastY = s->startY = y;
  s->anchor = s->offset;
  s->lastTime = now;
  s->velocity = 0;
  s->coast = 0;
}
static inline bool vela_scroll_move(VelaScrollView *s, double y, int64_t now) {
  if (!s->tracking || (!s->drag && fabs(s->startY - y) < 7.))
    return false;
  s->drag = true;
  // Ignore duplicate samples, including the extra motion emitted at lift
  // by some touch stacks. A short window smooths uneven input delivery.
  double distance = s->lastY - y;
  if (fabs(distance) >= .35) {
    double dt = vela_bound(now - s->lastTime, 4., 125.);
    double speed = vela_bound(distance / dt, -4.5, 4.5);
    double mix =
        (s->velocity * speed < 0 || !s->velocity) ? 1. : 1. - exp(-dt / 30.);
    s->velocity += mix * (speed - s->velocity);
    s->lastY = y;
    s->lastTime = now;
  }
  s->offset = vela_bound(s->anchor + s->startY - y, 0., s->limit);
  return true;
}
static inline bool vela_scroll_end(VelaScrollView *s, int64_t now, bool cancel,
                                   bool reduced) {
  bool handled = s->drag || s->interrupt;
  bool canMove = s->velocity > 0 ? s->offset < s->limit : s->offset > 0;
  bool coast = s->tracking && s->drag && !cancel && !reduced && canMove &&
               now - s->lastTime < 88 && fabs(s->velocity) > .08;
  s->tracking = s->drag = s->interrupt = false;
  if (coast) {
    s->anchor = s->offset;
    s->coast = now ? now : 1;
  } else
    vela_scroll_stop(s);
  return handled;
}
static inline bool vela_scroll_advance(VelaScrollView *s, int64_t now) {
  if (!s->coast)
    return false;
  // Integrate the decay analytically. Missed display frames never extend it.
  double factor = exp(-fmax(0., now - s->coast) / 318.);
  double next = s->anchor + s->velocity * 318. * (1. - factor);
  s->offset = vela_bound(next, 0., s->limit);
  if (next <= 0 || next >= s->limit || fabs(s->velocity) * factor < .022)
    vela_scroll_stop(s);
  return true;
}
static inline void vela_scroll_wheel(VelaScrollView *s, double pixels) {
  vela_scroll_stop(s);
  s->offset = vela_bound(s->offset + pixels, 0., s->limit);
}
typedef struct {
  int x, y, width, height;
} VelaRect;
typedef struct {
  VelaRect bounds;
  int count, columns, rowHeight;
} VelaListLayout;
static inline int vela_list_rows(VelaListLayout a) {
  return a.count > 0 && a.columns > 0 ? 1 + (a.count - 1) / a.columns : 0;
}
static inline int vela_list_extent(VelaListLayout a) {
  int64_t h = (int64_t)vela_list_rows(a) * a.rowHeight;
  return h <= 0 ? 0 : h > INT32_MAX ? INT32_MAX : (int)h;
}
static inline int vela_list_item(VelaListLayout a, int offset, double x,
                                 double y) {
  x -= a.bounds.x;
  y -= a.bounds.y;
  if (x < 0 || y < 0 || x >= a.bounds.width || y >= a.bounds.height ||
      a.rowHeight <= 0 || a.columns <= 0 || offset < 0)
    return -1;
  int64_t row = (int64_t)(y + offset) / a.rowHeight;
  // Match the floor-rounded left edge used to draw each column.
  int column = (int)((((int64_t)x + 1) * a.columns - 1) / a.bounds.width);
  int64_t index = row * a.columns + column;
  return index >= 0 && index < a.count ? (int)index : -1;
}
static inline VelaRect vela_list_cell(VelaListLayout l, int index, int offset) {
  if (index < 0 || index >= l.count || l.columns <= 0 || l.rowHeight <= 0)
    return (VelaRect){0};
  int column = index % l.columns;
  int left = (int)((int64_t)column * l.bounds.width / l.columns);
  int right = (int)((int64_t)(column + 1) * l.bounds.width / l.columns);
  return (VelaRect){l.bounds.x + left,
                    l.bounds.y + (index / l.columns) * l.rowHeight - offset,
                    right - left, l.rowHeight};
}
static inline VelaRect vela_list_indicator(VelaRect area, int offset,
                                           int limit) {
  if (limit <= 0 || area.height < 1 || area.width < 4)
    return (VelaRect){0};
  int h = (int)vela_bound(1. * area.height * area.height /
                              (area.height + (double)limit),
                          fmin(24., area.height), area.height);
  int y = area.y + (int)round((area.height - h) *
                              vela_bound((double)offset / limit, 0, 1));
  return (VelaRect){area.x + area.width - 4, y, 3, h};
}
