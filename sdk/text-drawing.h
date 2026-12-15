// Shared decorations. Backends can draw these primitives directly or use
// the Cairo implementation. Coordinates are in the parent surface.
#pragma once
#include "text-selection.h"
typedef enum { VELA_TEXT_MARK, VELA_TEXT_BAR, VELA_TEXT_DOT } VelaTextPart;
typedef void (*VelaTextDraw)(void *context, VelaTextPart part, VelaRect rect);
typedef struct {
  VelaRect frame, source;
  double cursorX, cursorTop, cursorBottom;
} VelaLoupe;
typedef enum {
  VELA_TEXT_NONE,
  VELA_TEXT_CUT,
  VELA_TEXT_COPY,
  VELA_TEXT_PASTE,
  VELA_TEXT_SELECT,
  VELA_TEXT_SELECT_ALL
} VelaTextAction;
typedef struct {
  VelaRect bounds;
  int count;
  VelaTextAction action[4];
  int widths[4];
  bool below;
  int tip;
} VelaTextMenu;
static inline VelaRect vela_text_clip(VelaRect r, VelaRect bounds) {
  int x = MAX(r.x, bounds.x), y = MAX(r.y, bounds.y);
  return (VelaRect){x, y,
                    MAX(0, MIN(r.x + r.width, bounds.x + bounds.width) - x),
                    MAX(0, MIN(r.y + r.height, bounds.y + bounds.height) - y)};
}
static inline void vela_text_decorate(const VelaTextView *v,
                                      const VelaTextLayout *l,
                                      VelaTextDraw draw, void *context) {
  int lo = vela_text_start(v), hi = vela_text_end(v);
  bool selected = lo != hi;
  if (!selected && !l->editable && !v->magnifying)
    return;
  VelaRect bounds = l->bounds;
  if (selected) {
    int first = 0;
    int begin = vela_text_index(l, bounds.x, bounds.y, false);
    pango_layout_index_to_line_x(l->layout, begin, false, &first, NULL);
    int n = pango_layout_get_line_count(l->layout);
    for (int i = MAX(0, first - 1); i < n; i++) {
      PangoLayoutLine *line = pango_layout_get_line_readonly(l->layout, i);
      int start = line->start_index, end = start + line->length;
      if (start >= hi)
        break;
      if (end < lo)
        continue;
      PangoRectangle p;
      pango_layout_index_to_pos(l->layout, start, &p);
      int y = l->y + PANGO_PIXELS(p.y), height = PANGO_PIXELS(p.height);
      if (y >= bounds.y + bounds.height)
        break;
      if (y + height <= bounds.y)
        continue;
      int *xs = NULL, count = 0;
      // Bidirectional text can have disjoint visual runs on the same line.
      pango_layout_line_get_x_ranges(line, MAX(start, lo), MIN(end, hi), &xs,
                                     &count);
      for (int j = 0; j < count; j++) {
        int left = PANGO_PIXELS(xs[j * 2]), right = PANGO_PIXELS(xs[j * 2 + 1]);
        VelaRect r = vela_text_clip(
            (VelaRect){l->x + left, y - 1, MAX(1, right - left), height + 2},
            bounds);
        if (r.width && r.height)
          draw(context, VELA_TEXT_MARK, r);
      }
      g_free(xs);
      if (!count && end < hi && end >= lo) {
        VelaRect r = vela_text_clip(
            (VelaRect){l->x + PANGO_PIXELS(p.x), y, 4, height}, bounds);
        if (r.width && r.height)
          draw(context, VELA_TEXT_MARK, r);
      }
    }
  }
  for (int i = 0; i < (selected ? 2 : 1); i++) {
    VelaTextPosition p = vela_text_position(l, i ? hi : lo, i);
    int cx = (int)round(p.x), top = (int)round(p.y),
        bottom = (int)round(p.y + p.height);
    VelaRect bar =
        vela_text_clip((VelaRect){cx - 1, top, 2, bottom - top}, bounds);
    if (!bar.width || !bar.height)
      continue;
    draw(context, VELA_TEXT_BAR, bar);
    int edge = i ? bottom : top;
    if (selected && edge >= bounds.y && edge <= bounds.y + bounds.height)
      draw(context, VELA_TEXT_DOT,
           (VelaRect){cx - 6, edge + (i ? -1 : -11), 12, 12});
  }
}
static inline VelaLoupe vela_text_loupe(const VelaTextView *v,
                                        const VelaTextLayout *l, int width,
                                        int height) {
  VelaTextPosition p = vela_text_position(l, v->caret, v->caret > v->anchor);
  int w = MIN(148, (width - 16) & ~1), h = MIN(68, (height - 16) & ~1);
  if (w < 24 || h < 24)
    return (VelaLoupe){0};
  int x = CLAMP((int)round(v->x) - w / 2, 8, width - w - 8);
  // Anchor to the shaped line. A fingertip oscillating by a fraction of
  // a pixel must not send the lens from above to below the same line.
  int y = (int)floor(p.y) - h - 23;
  if (y < 9)
    y = (int)ceil(p.y + p.height) + 23;
  y = CLAMP(y, 8, height - h - 8);
  int cx = CLAMP((int)round(p.x) - w / 4, 0, width - w / 2);
  int cy = CLAMP((int)round(p.y + p.height * .5) - h / 4, 0, height - h / 2);
  return (VelaLoupe){{x, y, w, h},
                     {cx, cy, w / 2, h / 2},
                     x + (p.x - cx) * 2.,
                     y + (p.y - cy) * 2.,
                     y + (p.y + p.height - cy) * 2.};
}
static inline void vela_text_menu_add(VelaTextMenu *m, VelaTextAction action,
                                      int width) {
  m->action[m->count] = action;
  m->widths[m->count++] = width;
  m->bounds.width += width;
}
static inline VelaTextMenu vela_text_menu(const VelaTextView *v,
                                          const VelaTextLayout *l,
                                          int screenWidth, int screenHeight,
                                          bool clipboard) {
  VelaTextMenu m = {0};
  if (!v->menu || v->magnifying || screenWidth < 104 || screenHeight < 60)
    return m;
  bool selection = v->anchor != v->caret;
  int len = (int)strlen(pango_layout_get_text(l->layout));
  if (selection && clipboard && l->editable)
    vela_text_menu_add(&m, VELA_TEXT_CUT, 67);
  if (selection && clipboard)
    vela_text_menu_add(&m, VELA_TEXT_COPY, 78);
  if (l->editable && clipboard)
    vela_text_menu_add(&m, VELA_TEXT_PASTE, 80);
  if (!selection && len)
    vela_text_menu_add(&m, VELA_TEXT_SELECT, 86);
  if (vela_text_end(v) - vela_text_start(v) < len)
    vela_text_menu_add(&m, VELA_TEXT_SELECT_ALL, 108);
  if (!m.count)
    return m;
  if (m.bounds.width > screenWidth - 16) {
    for (int i = 0; i < m.count; i++)
      m.widths[i] = (screenWidth - 16) / m.count;
    m.bounds.width = m.widths[0] * m.count;
  }
  VelaTextPosition a = vela_text_position(l, vela_text_start(v), false);
  VelaTextPosition b = vela_text_position(l, vela_text_end(v), selection);
  if (b.y + b.height < l->bounds.y || a.y > l->bounds.y + l->bounds.height)
    return (VelaTextMenu){0};
  int center =
      (int)round(fabs(a.y - b.y) < 2 ? (a.x + b.x) * .5
                                     : l->bounds.x + l->bounds.width * .5);
  m.bounds.x =
      CLAMP(center - m.bounds.width / 2, 8, screenWidth - m.bounds.width - 8);
  m.bounds.height = 46;
  m.tip = CLAMP(center - m.bounds.x, 23, m.bounds.width - 23);
  int top = (int)a.y - 68;
  m.below = top < 8 && b.y + b.height + 76 <= screenHeight;
  m.bounds.y =
      CLAMP(m.below ? (int)(b.y + b.height) + 22 : top, 8, screenHeight - 54);
  return m;
}
static inline VelaTextAction vela_text_menu_at(VelaTextMenu m, double x,
                                               double y) {
  if (!vela_text_inside(m.bounds, x, y))
    return VELA_TEXT_NONE;
  x -= m.bounds.x;
  for (int i = 0; i < m.count; i++)
    if ((x -= m.widths[i]) < 0)
      return m.action[i];
  return VELA_TEXT_NONE;
}
static inline const char *vela_text_label(VelaTextAction action) {
  switch (action) {
  case VELA_TEXT_CUT:
    return "Cut";
  case VELA_TEXT_COPY:
    return "Copy";
  case VELA_TEXT_PASTE:
    return "Paste";
  case VELA_TEXT_SELECT:
    return "Select";
  case VELA_TEXT_SELECT_ALL:
    return "Select All";
  default:
    return "";
  }
}
static inline void vela_text_round(cairo_t *cr, double x, double y, double w,
                                   double h, double r) {
  const double half = G_PI_2;
  r = MIN(r, MIN(w, h) * .5);
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - r, y + r, r, -half, 0);
  cairo_arc(cr, x + w - r, y + h - r, r, 0, half);
  cairo_arc(cr, x + r, y + h - r, r, half, G_PI);
  cairo_arc(cr, x + r, y + r, r, G_PI, 3 * half);
  cairo_close_path(cr);
}
static inline void vela_text_shadow(cairo_t *cr, VelaRect b, double radius) {
  for (int i = 8; i > 0; i -= 2) {
    vela_text_round(cr, b.x - i, b.y + 3 - i, b.width + 2 * i, b.height + 2 * i,
                    radius + i);
    cairo_set_source_rgba(cr, .015, .045, .12, .019 + .009 * (8 - i));
    cairo_fill(cr);
  }
}
static inline void vela_text_paint_menu(cairo_t *cr, VelaTextMenu m, bool dark,
                                        VelaTextAction down) {
  if (!m.count)
    return;
  VelaRect b = m.bounds;
  cairo_save(cr);
  vela_text_shadow(cr, b, 19);
  vela_text_round(cr, b.x, b.y, b.width, b.height, 19);
  int tipX = b.x + m.tip, edge = b.y + (m.below ? 1 : b.height - 1);
  cairo_move_to(cr, tipX + (m.below ? -10 : 10), edge);
  cairo_line_to(cr, tipX, edge + (m.below ? -10 : 10));
  cairo_line_to(cr, tipX + (m.below ? 10 : -10), edge);
  cairo_close_path(cr);
  double bg = dark ? .154 : .99;
  cairo_set_source_rgba(cr, bg, bg, dark ? .17 : 1, .99);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, 1, 1, 1, dark ? .19 : .82);
  cairo_set_line_width(cr, 1);
  cairo_stroke(cr);
  vela_text_round(cr, b.x, b.y, b.width, b.height, 19);
  cairo_clip(cr);
  PangoLayout *p = pango_cairo_create_layout(cr);
  PangoFontDescription *font =
      pango_font_description_from_string("Inter Medium");
  pango_font_description_set_absolute_size(font, 16 * PANGO_SCALE);
  pango_layout_set_font_description(p, font);
  pango_font_description_free(font);
  double ink = dark ? .98 : .095;
  for (int i = 0, x = b.x; i < m.count; x += m.widths[i++]) {
    int width = m.widths[i], w, h;
    if (m.action[i] == down) {
      cairo_set_source_rgba(cr, ink, ink, ink, .12);
      cairo_rectangle(cr, x, b.y, width, b.height);
      cairo_fill(cr);
    }
    if (i) {
      cairo_set_source_rgba(cr, ink, ink, ink, .17);
      cairo_rectangle(cr, x, b.y + 10, 1, b.height - 20);
      cairo_fill(cr);
    }
    pango_layout_set_text(p, vela_text_label(m.action[i]), -1);
    pango_layout_get_pixel_size(p, &w, &h);
    cairo_save(cr);
    cairo_translate(cr, x + width * .5, b.y + b.height * .5);
    if (w > width - 6)
      cairo_scale(cr, (width - 6.) / w, 1.);
    cairo_move_to(cr, -w * .5, -h * .5);
    cairo_set_source_rgb(cr, ink, ink, ink);
    pango_cairo_show_layout(cr, p);
    cairo_restore(cr);
  }
  g_object_unref(p);
  cairo_restore(cr);
}

typedef struct {
  cairo_t *cr;
  unsigned color;
} VelaTextInk;
static inline void vela_text_color(cairo_t *cr, unsigned color, double alpha) {
  cairo_set_source_rgba(cr, ((color >> 16) & 255) / 255.,
                        ((color >> 8) & 255) / 255., (color & 255) / 255.,
                        alpha);
}
static inline void vela_text_shape(void *context, VelaTextPart part,
                                   VelaRect r) {
  VelaTextInk *ink = context;
  cairo_t *cr = ink->cr;
  if (part == VELA_TEXT_DOT)
    cairo_arc(cr, r.x + r.width * .5, r.y + r.height * .5, r.width * .5, 0,
              G_PI * 2);
  else
    cairo_rectangle(cr, r.x, r.y, r.width, r.height);
  vela_text_color(cr, ink->color, part == VELA_TEXT_MARK ? .235 : 1.);
  cairo_fill(cr);
}
static inline void vela_text_glass(cairo_t *cr, VelaRect r, bool dark) {
  double radius = r.height * .5;
  // A small shadow outside the lens and a highlight along the upper rim.
  cairo_save(cr);
  cairo_rectangle(cr, r.x - 12, r.y - 12, r.width + 24, r.height + 26);
  vela_text_round(cr, r.x, r.y, r.width, r.height, radius);
  cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
  cairo_clip(cr);
  vela_text_shadow(cr, r, radius);
  cairo_restore(cr);
  cairo_save(cr);
  vela_text_round(cr, r.x + .5, r.y + .5, r.width - 1, r.height - 1, radius);
  cairo_pattern_t *light =
      cairo_pattern_create_linear(0, r.y, 0, r.y + r.height);
  cairo_pattern_add_color_stop_rgba(light, 0, 1, 1, 1, .96);
  cairo_pattern_add_color_stop_rgba(light, .49, .82, .87, 1, dark ? .29 : .73);
  cairo_pattern_add_color_stop_rgba(light, 1, 1, 1, 1, dark ? .5 : .95);
  cairo_set_source(cr, light);
  cairo_set_line_width(cr, 3);
  cairo_stroke_preserve(cr);
  cairo_set_source_rgba(cr, .08, .13, .24, .19);
  cairo_set_line_width(cr, .7);
  cairo_stroke(cr);
  cairo_pattern_destroy(light);
  cairo_restore(cr);
}
// No screen readback. Only this control's text is magnified, so an
// adjacent field (for example a password) cannot enter its lens.
static inline void vela_text_paint_loupe(cairo_t *cr, const VelaTextView *v,
                                         const VelaTextLayout *l,
                                         VelaLoupe lens, unsigned bg,
                                         unsigned fg, unsigned accent,
                                         bool dark) {
  VelaRect b = lens.frame, s = lens.source;
  if (!v->magnifying || !b.width)
    return;
  cairo_save(cr);
  vela_text_round(cr, b.x, b.y, b.width, b.height, b.height * .5);
  cairo_clip(cr);
  vela_text_color(cr, bg, 1);
  cairo_paint(cr);
  cairo_translate(cr, b.x - 2 * s.x, b.y - 2 * s.y);
  cairo_scale(cr, 2, 2);
  cairo_move_to(cr, l->x, l->y);
  vela_text_color(cr, fg, 1);
  pango_cairo_show_layout(cr, l->layout);
  VelaTextInk ink = {cr, accent};
  vela_text_decorate(v, l, vela_text_shape, &ink);
  cairo_restore(cr);
  vela_text_glass(cr, b, dark);
}

// Index once per reflow. The host owns the layout and releases the small
// line table with it. Drawing an arbitrary viewport is O(log n + visible).
typedef struct {
  int x, baseline, top, bottom;
} VelaTextLine;
typedef struct {
  VelaTextLine *lines;
  int count;
} VelaTextLines;
static inline void vela_text_lines_clear(VelaTextLines *r) {
  g_clear_pointer(&r->lines, g_free);
  r->count = 0;
}
static inline void vela_text_lines_build(VelaTextLines *r, PangoLayout *p) {
  vela_text_lines_clear(r);
  r->count = pango_layout_get_line_count(p);
  r->lines = g_new0(VelaTextLine, r->count);
  PangoLayoutIter *it = pango_layout_get_iter(p);
  int i = 0;
  do {
    PangoRectangle area, ink;
    pango_layout_iter_get_line_extents(it, &ink, &area);
    r->lines[i++] = (VelaTextLine){
        area.x, pango_layout_iter_get_baseline(it),
        PANGO_PIXELS_FLOOR(MIN(area.y, ink.y)) - 1,
        PANGO_PIXELS_CEIL(MAX(area.y + area.height, ink.y + ink.height)) + 1};
  } while (i < r->count && pango_layout_iter_next_line(it));
  pango_layout_iter_free(it);
}
static inline void vela_text_lines_draw(const VelaTextLines *r, cairo_t *cr,
                                        PangoLayout *p, int x, int y, int top,
                                        int bottom) {
  int lo = 0, hi = r->count;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (y + r->lines[mid].bottom < top)
      lo = mid + 1;
    else
      hi = mid;
  }
  for (int i = lo; i < r->count && y + r->lines[i].top < bottom; i++) {
    VelaTextLine l = r->lines[i];
    cairo_move_to(cr, x + l.x / (double)PANGO_SCALE,
                  y + l.baseline / (double)PANGO_SCALE);
    pango_cairo_show_layout_line(cr, pango_layout_get_line_readonly(p, i));
  }
}
