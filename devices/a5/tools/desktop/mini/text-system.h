// Layout owns text. This adapter remembers only visible Pango layouts and
// one selection for the entire seat. Private password fields never bind.
#include "../../../../../sdk/text-drawing.h"
enum {
  FIELD_INPUT = 1,
  FIELD_NOTE,
  FIELD_RECORD,
  FIELD_READER,
  FIELD_DRAFT,
  FIELD_MESSAGE,
  FIELD_COUNT = FIELD_MESSAGE + 32
};
struct text_target {
  VelaTextLayout l;
  Color ink, paper, accent;
  int *offset, limit, style;
  unsigned layoutRevision;
  bool seen, opens;
};
static struct {
  struct text_target fields[FIELD_COUNT];
  VelaTextView view;
  int active, owner, editor, overlay, opening;
  int64_t open_at, scroll_at;
  VelaTextAction menu;
  bool touching, only, split, manual;
  int vertical, horizontal;
  struct {
    PangoLayout *layout;
    struct text_line {
      int x, baseline, top, bottom;
    } *lines;
    int count, x, y;
    Color color;
    unsigned revision;
  } bands;
} selection;
static unsigned editor_revision;
static void paste_key(void);
static void copy_cut(const char *, int, int);
static void release_bands(void) {
  g_clear_object(&selection.bands.layout);
  g_clear_pointer(&selection.bands.lines, g_free);
  selection.bands.count = 0;
}
static void text_forget(void) {
  release_bands();
  for (int i = 1; i < FIELD_COUNT; i++)
    g_clear_object(&selection.fields[i].l.layout);
  selection = (typeof(selection)){.split = selection.split};
}
static void text_begin_frame(void) {
  if (selection.owner != page || selection.editor != edit ||
      selection.overlay != panel)
    text_forget();
  selection.owner = page;
  selection.editor = edit;
  selection.overlay = panel;
  for (int i = 1; i < FIELD_COUNT; i++)
    selection.fields[i].seen = false;
  selection.only = false;
}
static struct text_target *text_current(void) {
  if (!selection.active || selection.owner != page ||
      selection.editor != edit || selection.overlay != panel ||
      edit == PASSWORD)
    return NULL;
  struct text_target *field = selection.fields + selection.active;
  return field->l.layout ? field : NULL;
}
static void text_unfocus(void) {
  selection.active = selection.opening = 0;
  selection.open_at = selection.scroll_at = 0;
  selection.menu = VELA_TEXT_NONE;
  selection.touching = false;
  vela_text_clear(&selection.view, 0);
}
static void text_bind(int key, PangoLayout *p, VelaRect bounds, int x, int y,
                      Color ink, Color paper, Color accent, int *offset,
                      int limit, bool opens) {
  if (edit == PASSWORD || key < 1 || key >= FIELD_COUNT || bounds.width <= 0 ||
      bounds.height <= 0)
    return;
  struct text_target *field = selection.fields + key;
  bool writing = key == FIELD_INPUT;
  if (field->l.layout && selection.active == key &&
      strcmp(pango_layout_get_text(field->l.layout), pango_layout_get_text(p)))
    text_unfocus();
  if (writing && !selection.active) {
    selection.active = key;
    note.cursor = CLAMP(note.cursor, 0, (int)strlen(input));
    vela_text_clear(&selection.view, note.cursor);
  }
  if (writing && selection.active == key &&
      selection.view.phase == VELA_TEXT_IDLE &&
      selection.view.caret != note.cursor)
    vela_text_clear(&selection.view, CLAMP(note.cursor, 0, (int)strlen(input)));
  unsigned revision = field->layoutRevision;
  g_object_ref(p);
  g_clear_object(&field->l.layout);
  *field = (struct text_target){.l = {p, bounds, x, y, writing},
                                .ink = ink,
                                .paper = paper,
                                .style = home_style(),
                                .layoutRevision = revision,
                                .accent = accent,
                                .offset = offset,
                                .limit = limit,
                                .opens = opens,
                                .seen = true};
}
static void text_end_frame(void) {
  for (int i = 1; i < FIELD_COUNT; i++) {
    struct text_target *f = selection.fields + i;
    if (!f->seen && f->l.layout) {
      if (selection.active == i)
        text_unfocus();
      if (selection.bands.layout == f->l.layout)
        release_bands();
      g_clear_object(&f->l.layout);
    }
  }
}
static VelaTextMenu text_menu(void) {
  struct text_target *f = text_current();
  if (!f)
    return (VelaTextMenu){0};
  return vela_text_menu(&selection.view, &f->l, W, H, true);
}
static void text_draw_cairo(void) {
  struct text_target *f = text_current();
  if (!f || selection.split)
    return;
  VelaTextInk ink = {g, f->accent};
  cairo_save(g);
  vela_text_decorate(&selection.view, &f->l, vela_text_shape, &ink);
  if (selection.view.magnifying)
    vela_text_paint_loupe(g, &selection.view, &f->l,
                          vela_text_loupe(&selection.view, &f->l, W, H),
                          f->paper, f->ink, f->accent, dark);
  else if (selection.view.menu)
    vela_text_paint_menu(g, text_menu(), dark, selection.menu);
  cairo_restore(g);
}
static void text_redraw(void) {
  if (!dirty)
    selection.only = true;
  dirty = true;
}
static void text_changed(void) {
  selection.manual = false;
  selection.open_at = selection.scroll_at = 0;
  if (selection.active != FIELD_INPUT)
    text_unfocus();
  vela_text_clear(&selection.view, note.cursor);
  selection.only = false;
  dirty = true;
}
static bool text_range(int *lo, int *hi) {
  struct text_target *f = text_current();
  if (!f || !f->l.editable || strcmp(pango_layout_get_text(f->l.layout), input))
    return false;
  *lo = vela_text_start(&selection.view);
  *hi = vela_text_end(&selection.view);
  return *lo >= 0 && *hi > *lo && *hi <= (int)strlen(input);
}
static bool text_editing(void) {
  return writing_text() ||
         (edit != PASSWORD && edit && selection.active == FIELD_INPUT &&
          text_current() != NULL);
}
static void text_remove(int start, int end) {
  if (start < 0 || end <= start || end > (int)strlen(input))
    return;
  memmove(input + start, input + end, strlen(input + end) + 1);
  note.cursor = start;
  text_changed();
}
static int editor_step(int at, int direction) {
  PangoLayout *p = selection.fields[FIELD_INPUT].l.layout;
  if (p && !strcmp(pango_layout_get_text(p), input))
    return vela_text_step(p, at, direction);
  // Several hardware or repeat events may arrive before the next repaint.
  // Resolve boundaries from the new text, never from a stale layout.
  int n = (int)g_utf8_strlen(input, -1);
  int index =
      g_utf8_pointer_to_offset(input, input + CLAMP(at, 0, (int)strlen(input)));
  PangoLogAttr *attrs = g_new0(PangoLogAttr, n + 1);
  pango_get_log_attrs(input, -1, -1, pango_language_get_default(), attrs,
                      n + 1);
  do {
    index += direction;
  } while (index > 0 && index < n && !attrs[index].is_cursor_position);
  g_free(attrs);
  return (int)(g_utf8_offset_to_pointer(input, CLAMP(index, 0, n)) - input);
}
static void editor_move(int direction, bool extend) {
  int lo = 0, hi = 0;
  bool range = text_range(&lo, &hi);
  int next = range && !extend ? (direction < 0 ? lo : hi)
                              : editor_step(note.cursor, direction);
  if (!extend || !range)
    selection.view.anchor = extend ? note.cursor : next;
  selection.view.caret = note.cursor = next;
  selection.manual = selection.view.menu = false;
  selection.only = false;
  ++editor_revision;
  dirty = true;
}
static bool perform_text_action(VelaTextAction act) {
  struct text_target *f = text_current();
  if (!f || act == VELA_TEXT_NONE)
    return false;
  VelaTextView *v = &selection.view;
  int lo = vela_text_start(v), hi = vela_text_end(v);
  const char *s = pango_layout_get_text(f->l.layout);
  if (f->l.editable && strcmp(s, input))
    return false;
  v->menu = false;
  if (act == VELA_TEXT_SELECT_ALL) {
    v->anchor = 0;
    v->caret = (int)strlen(s);
    v->menu = v->caret > 0;
  } else if (act == VELA_TEXT_SELECT) {
    v->menu = vela_text_word(v, &f->l, v->caret);
  } else if (act == VELA_TEXT_PASTE && f->l.editable) {
    paste_key();
  } else if ((act == VELA_TEXT_COPY || act == VELA_TEXT_CUT) && lo >= 0 &&
             hi > lo && hi <= (int)strlen(s)) {
    char *copy = g_strndup(s + lo, hi - lo);
    if (act == VELA_TEXT_CUT && f->l.editable)
      copy_cut(copy, lo, hi);
    else
      copy_text(copy);
    g_free(copy);
  }
  if (f->l.editable)
    note.cursor = v->caret;
  text_redraw();
  return true;
}
static bool text_press(double x, double y, int64_t now) {
  if (locked || edit == PASSWORD || (panel && panel != SEARCH))
    return false;
  selection.open_at = 0;
  selection.menu = vela_text_menu_at(text_menu(), x, y);
  if (selection.menu) {
    pressed = -1;
    selection.touching = true;
    text_redraw();
    return true;
  }
  if (lists.physics.interrupt)
    return false;
  int found = 0;
  struct text_target *active = text_current();
  if (active && vela_text_handle(&selection.view, &active->l, x, y))
    found = selection.active;
  if (!found && selection.owner == page && selection.editor == edit &&
      selection.overlay == panel) {
    for (int i = 1; i < FIELD_COUNT; i++) {
      struct text_target *f = selection.fields + i;
      if (f->seen && f->l.layout && vela_text_inside(f->l.bounds, x, y)) {
        found = i;
        break;
      }
    }
  }
  if (!found) {
    if (active && (selection.view.menu ||
                   selection.view.anchor != selection.view.caret)) {
      selection.view.menu = false;
      if (!(pressed >= EDIT && pressed < K_LAST) && pressed != NOTE_LEFT &&
          pressed != NOTE_RIGHT) {
        selection.view.anchor = selection.view.caret;
        selection.view.lastTap = 0;
        ++editor_revision;
      }
      text_redraw();
    }
    return false;
  }
  if (found == FIELD_NOTE &&
      (pressed >= NOTE_TOGGLE && pressed < NOTE_TOGGLE + 128))
    return false;
  if (found != selection.active) {
    text_unfocus();
    selection.active = found;
    vela_text_clear(&selection.view, found == FIELD_INPUT ? note.cursor : 0);
  }
  struct text_target *f = selection.fields + found;
  ++editor_revision;
  selection.touching = true;
  selection.opening = f->opens ? pressed : 0;
  pressed = -1;
  if (vela_text_begin(&selection.view, &f->l, x, y, now)) {
    if (f->l.editable)
      note.cursor = selection.view.caret;
    vela_scroll_stop(&lists.physics);
    text_redraw();
  }
  return true;
}
static bool text_motion(double x, double y, int64_t now) {
  if (!selection.touching)
    return false;
  if (selection.menu)
    return true;
  struct text_target *f = text_current();
  if (!f)
    return false;
  if (!vela_text_move(&selection.view, &f->l, x, y)) {
    if (selection.view.phase == VELA_TEXT_IDLE) {
      selection.touching = false;
      selection.view.menu = false;
    }
    return false;
  }
  if (f->l.editable)
    note.cursor = selection.view.caret;
  VelaRect b = f->l.bounds;
  if (f->offset && selection.view.moved &&
      ((y < b.y + 23 && *f->offset) ||
       (y > b.y + b.height - 23 && *f->offset < f->limit)))
    selection.scroll_at = now;
  else
    selection.scroll_at = 0;
  text_redraw();
  return true;
}
static bool text_release(double x, double y, bool cancel, int64_t now) {
  if (!selection.touching)
    return false;
  selection.touching = false;
  selection.scroll_at = 0;
  struct text_target *f = text_current();
  if (selection.menu) {
    VelaTextAction act = selection.menu;
    selection.menu = VELA_TEXT_NONE;
    if (!cancel && act == vela_text_menu_at(text_menu(), x, y))
      perform_text_action(act);
  } else if (f) {
    if (!cancel)
      vela_text_hold(&selection.view, &f->l, now);
    bool claimed = vela_text_lift(&selection.view, &f->l, now, cancel);
    if (f->l.editable)
      note.cursor = selection.view.caret;
    if (!cancel && !claimed && selection.opening > 0 && selection.view.lastTap)
      selection.open_at = now + 315;
  }
  list_up(true, now);
  pressed = -1;
  text_redraw();
  return true;
}
static void text_tick(int64_t now) {
  if (locked || (covered && !panel))
    return;
  struct text_target *f = text_current();
  if (!f)
    return;
  if (selection.open_at && now >= selection.open_at) {
    int command = selection.opening, caret = selection.view.caret;
    selection.open_at = 0;
    if (f->opens && command > 0) {
      action(command);
      if (edit)
        note.cursor = CLAMP(caret, 0, (int)strlen(input));
      dirty = true;
    }
    return;
  }
  if (!selection.touching)
    return;
  VelaTextView *v = &selection.view;
  if (vela_text_hold(v, &f->l, now)) {
    if (f->l.editable)
      note.cursor = v->caret;
    vela_scroll_stop(&lists.physics);
    text_redraw();
  }
  if (selection.scroll_at && now >= selection.scroll_at && f->offset) {
    VelaRect b = f->l.bounds;
    int delta = v->y < b.y + 23 ? -1 : 1;
    int step = CLAMP(
        (int)round(fabs(v->y - (delta < 0 ? b.y + 23 : b.y + b.height - 23)) *
                   .36),
        3, 24);
    int before = *f->offset;
    *f->offset = CLAMP(before + delta * step, 0, f->limit);
    if (before == *f->offset) {
      selection.scroll_at = 0;
      return;
    }
    selection.manual = true;
    scroll_changed(f->offset, before);
    vela_text_move(v, &f->l, v->x, v->y);
    if (f->l.editable)
      note.cursor = v->caret;
    selection.scroll_at = now + 19;
    selection.only = false;
    dirty = true;
  }
}

// Shared single-line and wrapped field. Only the visible fragment is
// painted. The caret tracks the same Pango layout used for hit testing.
static void text_field(int key, VelaRect b, const char *s, int size, int weight,
                       Color ink, Color paper, bool multiline, bool opens) {
  PangoLayout *p = pango_cairo_create_layout(g);
  PangoFontDescription *type = pango_font_description_from_string("Inter");
  int point = size + (large_type && size < 22 ? 2 : 0);
  pango_font_description_set_absolute_size(type, point * PANGO_SCALE);
  pango_font_description_set_weight(
      type, (PangoWeight)MIN(780, weight + 80 * bold_type));
  pango_layout_set_font_description(p, type);
  pango_font_description_free(type);
  if (multiline) {
    pango_layout_set_width(p, (b.width - 5) * PANGO_SCALE);
    pango_layout_set_wrap(p, PANGO_WRAP_WORD_CHAR);
    pango_layout_set_spacing(p, 4 * PANGO_SCALE);
  } else
    pango_layout_set_single_paragraph_mode(p, true);
  pango_layout_set_text(p, s, -1);
  int width, height;
  pango_layout_get_pixel_size(p, &width, &height);
  int x = b.x + 2, y = b.y + MAX(0, (b.height - height) / 2);
  bool editable = key == FIELD_INPUT;
  int limit = MAX(0, height - b.height);
  int *offset = NULL;
  if (editable) {
    note.cursor = CLAMP(note.cursor, 0, (int)strlen(s));
    PangoRectangle cursor;
    pango_layout_get_cursor_pos(p, note.cursor, &cursor, NULL);
    int cx = PANGO_PIXELS(cursor.x), cy = PANGO_PIXELS(cursor.y);
    int bottom = cy + PANGO_PIXELS(cursor.height);
    if (multiline) {
      if (!selection.manual && !selection.touching) {
        if (cy < selection.vertical)
          selection.vertical = cy;
        if (bottom > selection.vertical + b.height)
          selection.vertical = bottom - b.height;
      }
      offset = &selection.vertical;
      *offset = CLAMP(*offset, 0, limit);
      y -= *offset;
    } else {
      if (cx < selection.horizontal + 2)
        selection.horizontal = cx - 2;
      if (cx > selection.horizontal + b.width - 6)
        selection.horizontal = cx - b.width + 6;
      selection.horizontal =
          CLAMP(selection.horizontal, 0, MAX(0, width - b.width + 6));
      x -= selection.horizontal;
    }
  } else if (multiline)
    y -= limit;
  if (offset && limit)
    list_begin(offset, b.x, b.y, b.width, b.height, height);
  else {
    cairo_save(g);
    cairo_rectangle(g, b.x, b.y, b.width, b.height);
    cairo_clip(g);
  }
  text_bind(key, p, b, x, y, ink, paper, lettering(BLUE), offset, limit, opens);
  cairo_move_to(g, x, y);
  src(ink, 1);
  pango_cairo_show_layout(g, p);
  if (offset && limit)
    list_end();
  else
    cairo_restore(g);
  g_object_unref(p);
}

// Pin a single shaped paragraph. A compact line index allows an entering
// strip to render only the lines it intersects, even at the end of a book.
static void text_strip(const VelaCell *cell) {
  typeof(selection.bands) *r = &selection.bands;
  int top = cell->row * cell->bounds.height;
  int lo = 0, hi = r->count;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (r->lines[mid].bottom < top)
      lo = mid + 1;
    else
      hi = mid;
  }
  src(r->color, 1);
  for (int i = lo; i < r->count && r->lines[i].top < top + cell->bounds.height;
       i++) {
    struct text_line l = r->lines[i];
    cairo_move_to(g, l.x / (double)PANGO_SCALE,
                  cell->bounds.y - top + l.baseline / (double)PANGO_SCALE);
    pango_cairo_show_layout_line(g,
                                 pango_layout_get_line_readonly(r->layout, i));
  }
}
static void text_body(int key, VelaRect b, int extent) {
  struct text_target *f = selection.fields + key;
  PangoLayout *p = f->l.layout;
  if (extent <= b.height) {
    if (selection.bands.layout)
      release_bands();
    list_begin(f->offset, b.x, b.y, b.width, b.height, extent);
    cairo_move_to(g, f->l.x, f->l.y);
    src(f->ink, 1);
    pango_cairo_show_layout(g, p);
    list_end();
    return;
  }
  typeof(selection.bands) *r = &selection.bands;
  int dy = f->l.y + *f->offset - b.y;
  if (r->layout != p || r->x != f->l.x || r->y != dy || r->color != f->ink) {
    release_bands();
    r->layout = g_object_ref(p);
    r->revision++;
    r->x = f->l.x;
    r->y = dy;
    r->color = f->ink;
    r->count = pango_layout_get_line_count(p);
    r->lines = g_new0(struct text_line, r->count);
    PangoLayoutIter *it = pango_layout_get_iter(p);
    int i = 0;
    do {
      PangoRectangle area, ink;
      pango_layout_iter_get_line_extents(it, &ink, &area);
      r->lines[i++] = (struct text_line){
          r->x * PANGO_SCALE + area.x,
          r->y * PANGO_SCALE + pango_layout_iter_get_baseline(it),
          r->y + PANGO_PIXELS_FLOOR(MIN(area.y, ink.y)) - 1,
          r->y +
              PANGO_PIXELS_CEIL(MAX(area.y + area.height, ink.y + ink.height)) +
              1};
    } while (i < r->count && pango_layout_iter_next_line(it));
    pango_layout_iter_free(it);
  }
  enum { STRIP_HEIGHT = 144 };
  app_list_content(f->offset, b, (extent + STRIP_HEIGHT - 1) / STRIP_HEIGHT, 1,
                   STRIP_HEIGHT, r->revision, text_strip, false, extent);
}
