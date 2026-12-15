// A Pango-backed selectable text view. Offsets are UTF-8 bytes at grapheme
// boundaries, matching Pango's cursor and range APIs. The host owns the
// layout, may reflow it between frames, and supplies a monotonic clock.
#pragma once
#include "scroll.h"
#include <pango/pangocairo.h>
#include <string.h>

typedef enum {
  VELA_TEXT_IDLE,
  VELA_TEXT_PENDING,
  VELA_TEXT_CARET,
  VELA_TEXT_HANDLE,
  VELA_TEXT_WORD
} VelaTextPhase;
typedef struct {
  PangoLayout *layout;
  VelaRect bounds;
  int x, y;
  bool editable;
} VelaTextLayout;
typedef struct {
  int anchor, caret, initialStart, initialEnd;
  int64_t due, lastTap;
  double downX, downY, x, y, lastX, lastY, grabX, grabY;
  VelaTextPhase phase;
  bool menu, magnifying, moved;
} VelaTextView;
typedef struct {
  double x, y, height;
} VelaTextPosition;
static inline int vela_text_start(const VelaTextView *v) {
  return MIN(v->anchor, v->caret);
}
static inline int vela_text_end(const VelaTextView *v) {
  return MAX(v->anchor, v->caret);
}
static inline void vela_text_clear(VelaTextView *v, int caret) {
  *v = (VelaTextView){.anchor = caret, .caret = caret};
}
static inline void vela_text_cancel(VelaTextView *v) {
  v->due = v->lastTap = 0;
  v->phase = VELA_TEXT_IDLE;
  v->magnifying = v->moved = false;
}
static inline bool vela_text_dragging(const VelaTextView *v) {
  return v->phase >= VELA_TEXT_CARET;
}
static inline bool vela_text_inside(VelaRect r, double x, double y) {
  return x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height;
}
// Move over an entire grapheme, including combining accents and joined emoji.
// Use the actual layout, including script-specific cursor stops.
static inline int vela_text_step(PangoLayout *layout, int byte, int direction) {
  const char *s = pango_layout_get_text(layout);
  int len = (int)strlen(s), count = 0;
  byte = CLAMP(byte, 0, len);
  while (byte > 0 && ((unsigned char)s[byte] & 0xc0) == 0x80)
    byte--;
  int index = g_utf8_pointer_to_offset(s, s + byte);
  const PangoLogAttr *a = pango_layout_get_log_attrs_readonly(layout, &count);
  do {
    index += direction < 0 ? -1 : 1;
    if (index <= 0)
      return 0;
    if (index >= count - 1)
      return len;
  } while (!a[index].is_cursor_position);
  return (int)(g_utf8_offset_to_pointer(s, index) - s);
}
static inline int vela_text_index(const VelaTextLayout *l, double x, double y,
                                  bool trailingEdge) {
  int byte = 0, trailing = 0;
  const char *text = pango_layout_get_text(l->layout);
  pango_layout_xy_to_index(l->layout, (int)round((x - l->x) * PANGO_SCALE),
                           (int)round((y - l->y) * PANGO_SCALE), &byte,
                           &trailing);
  const char *p = text + byte;
  if (trailingEdge)
    while (trailing-- > 0 && *p)
      p = g_utf8_next_char(p);
  return (int)(p - text);
}
static inline VelaTextPosition vela_text_position(const VelaTextLayout *l,
                                                  int byte, bool end) {
  PangoRectangle p;
  const char *s = pango_layout_get_text(l->layout);
  byte = CLAMP(byte, 0, (int)strlen(s));
  pango_layout_get_cursor_pos(l->layout, byte, &p, NULL);
  if (end && byte > 0 && s[byte - 1] != '\n') {
    // At a soft line break the trailing handle belongs to the previous
    // line, even though the insertion cursor belongs to the next one.
    int previous = (int)(g_utf8_prev_char(s + byte) - s);
    PangoRectangle prior;
    pango_layout_index_to_pos(l->layout, previous, &prior);
    if (prior.y + prior.height <= p.y) {
      p = prior;
      p.x += p.width;
    }
  }
  return (VelaTextPosition){l->x + p.x / (double)PANGO_SCALE,
                            l->y + p.y / (double)PANGO_SCALE,
                            MAX(2., p.height / (double)PANGO_SCALE)};
}
static inline bool vela_text_word(VelaTextView *v, const VelaTextLayout *l,
                                  int byte) {
  const char *s = pango_layout_get_text(l->layout);
  if (!*s)
    return false;
  int n = 0, len = strlen(s);
  const PangoLogAttr *a = pango_layout_get_log_attrs_readonly(l->layout, &n);
  if (!a || n < 2)
    return false;
  const char *p = byte >= len ? g_utf8_prev_char(s + len) : s + MAX(0, byte);
  int k = (int)g_utf8_pointer_to_offset(s, p);
  int lo = k, hi = k + 1;
  while (lo > 0 && !a[lo].is_word_start && !a[lo].is_word_end)
    lo--;
  while (hi < n - 1 && !a[hi].is_word_end && !a[hi].is_word_start)
    hi++;
  if (!a[lo].is_word_start || !a[hi].is_word_end) {
    // Whitespace or punctuation is selectable too. Don't take an unrelated
    // word just because the touch landed near it.
    lo = k;
    hi = k + 1;
    while (lo > 0 && !a[lo].is_cursor_position)
      lo--;
    while (hi < n - 1 && !a[hi].is_cursor_position)
      hi++;
    if (a[k].is_white && *p != '\n') {
      while (lo > 0 && a[lo - 1].is_white && !a[lo].is_mandatory_break)
        lo--;
      while (hi < n - 1 && a[hi].is_white && !a[hi + 1].is_mandatory_break)
        hi++;
    }
  }
  v->anchor = v->initialStart = (int)(g_utf8_offset_to_pointer(s, lo) - s);
  v->caret = v->initialEnd = (int)(g_utf8_offset_to_pointer(s, hi) - s);
  return v->caret > v->anchor;
}
static inline int vela_text_handle(const VelaTextView *v,
                                   const VelaTextLayout *l, double x,
                                   double y) {
  if (v->anchor == v->caret)
    return 0;
  int which = 0;
  double best = 25.;
  for (int i = 0; i < 2; i++) {
    VelaTextPosition p =
        vela_text_position(l, i ? vela_text_end(v) : vela_text_start(v), i);
    double edge = p.y + (i ? p.height : 0.);
    if (edge < l->bounds.y - 1 || edge > l->bounds.y + l->bounds.height + 1)
      continue;
    double d = hypot(p.x - x, edge + (i ? 4. : -4.) - y);
    if (d < best) {
      which = i ? 1 : -1;
      best = d;
    }
  }
  return which;
}
// Pending touches may turn into ordinary scrolling. A grabbed selection
// handle or double tap immediately claims the gesture.
static inline bool vela_text_begin(VelaTextView *v, const VelaTextLayout *l,
                                   double x, double y, int64_t now) {
  int handle = vela_text_handle(v, l, x, y);
  bool twice = v->lastTap && now >= v->lastTap && now - v->lastTap <= 310 &&
               hypot(x - v->lastX, y - v->lastY) < 31.;
  v->x = v->downX = x;
  v->y = v->downY = y;
  v->grabX = v->grabY = 0;
  v->due = v->lastTap = 0;
  v->moved = v->magnifying = false;
  if (handle) {
    int start = vela_text_start(v), end = vela_text_end(v);
    v->caret = handle < 0 ? start : end;
    v->anchor = handle < 0 ? end : start;
    VelaTextPosition p = vela_text_position(l, v->caret, handle > 0);
    v->grabX = p.x - x;
    v->grabY = p.y + p.height * .5 - y;
    v->menu = false;
    v->phase = VELA_TEXT_HANDLE;
    return true;
  }
  if (twice && vela_text_word(v, l, vela_text_index(l, x, y, false))) {
    v->phase = VELA_TEXT_WORD;
    v->menu = false;
    return true;
  }
  v->phase = VELA_TEXT_PENDING;
  v->due = now + 340;
  return false;
}
static inline bool vela_text_hold(VelaTextView *v, const VelaTextLayout *l,
                                  int64_t now) {
  if (v->phase != VELA_TEXT_PENDING || !v->due || now < v->due)
    return false;
  v->due = 0;
  if (!l->editable &&
      vela_text_word(v, l, vela_text_index(l, v->x, v->y, false)))
    v->phase = VELA_TEXT_WORD;
  else {
    v->anchor = v->caret = vela_text_index(l, v->x, v->y, true);
    v->phase = VELA_TEXT_CARET;
  }
  v->menu = false;
  v->magnifying = true;
  return true;
}
static inline bool vela_text_move(VelaTextView *v, const VelaTextLayout *l,
                                  double x, double y) {
  v->x = x;
  v->y = y;
  double distance = hypot(x - v->downX, y - v->downY);
  if (!vela_text_dragging(v)) {
    if (v->phase == VELA_TEXT_PENDING && distance >= 7.)
      vela_text_cancel(v);
    return false;
  }
  if (distance > 2.)
    v->moved = true;
  if (!v->moved)
    return true;
  v->magnifying = true;
  int at = vela_text_index(l, x + v->grabX, y + v->grabY, true);
  if (v->phase == VELA_TEXT_CARET)
    v->anchor = v->caret = at;
  else if (v->phase == VELA_TEXT_WORD) {
    v->anchor = at < v->initialStart ? v->initialEnd : v->initialStart;
    v->caret = at < v->initialStart ? at : MAX(at, v->initialEnd);
  } else if (at != v->anchor)
    v->caret = at;
  return true;
}
static inline bool vela_text_lift(VelaTextView *v, const VelaTextLayout *l,
                                  int64_t now, bool cancel) {
  bool claimed = vela_text_dragging(v);
  if (cancel) {
    vela_text_cancel(v);
    return claimed;
  }
  if (v->phase == VELA_TEXT_PENDING) {
    v->lastTap = now;
    v->lastX = v->x;
    v->lastY = v->y;
    int index = vela_text_index(l, v->x, v->y, true);
    bool hadRange = v->anchor != v->caret;
    bool same = l->editable && !hadRange && v->caret == index;
    v->anchor = v->caret = index;
    v->menu = same && !v->menu;
    claimed = l->editable || hadRange;
  } else if (claimed)
    v->menu = true;
  v->due = 0;
  v->magnifying = false;
  v->phase = VELA_TEXT_IDLE;
  return claimed;
}
