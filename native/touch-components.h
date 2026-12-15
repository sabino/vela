// Touch controls for personal apps. The app supplies content and callbacks.
// The same cell cache, scroll physics, cursor and selection geometry are
// used by the shell. Lua callbacks still share the parent frame's budget.
#include "../sdk/VelaKit.h"

enum { COMPONENT_LIMIT = 5, COMPONENT_TEXT = 16384, COMPONENT_EDIT = 4096 };
typedef struct {
  char key[48];
  bool seen, list, willChange, reduce, damaged;
  int callback, select, slot, font;
  unsigned paper, ink, accent;
  VelaCollectionView collection;
  VelaTextLayout layout;
  VelaTextLines lines;
  guint layoutSerial;
  VelaTextView text;
  VelaTextAction menu;
  char *undo, *redo;
  int undoAt, redoAt;
  int64_t autoscroll;
} AppControl;
static struct {
  AppControl views[COMPONENT_LIMIT];
  int current, width, height, owner[11];
  bool render, cell;
  int keyboard;
  unsigned tick, timer, epoch;
  int64_t covered;
} controls;
static int64_t control_ms(void) { return g_get_monotonic_time() / 1000; }
static void release_reference(int *ref) {
  if (*ref > 0)
    luaL_unref(vm, LUA_REGISTRYINDEX, *ref);
  *ref = 0;
}
static void release_control(AppControl *c) {
  release_reference(&c->callback);
  release_reference(&c->select);
  g_clear_pointer(&c->undo, g_free);
  g_clear_pointer(&c->redo, g_free);
  vela_collection_dispose(&c->collection);
  g_clear_object(&c->layout.layout);
  vela_text_lines_clear(&c->lines);
  *c = (AppControl){0};
}
static void controls_reset(void) {
  unsigned epoch = controls.epoch + 1;
  if (controls.tick && app_canvas)
    gtk_widget_remove_tick_callback(app_canvas, controls.tick);
  if (controls.timer)
    g_source_remove(controls.timer);
  for (int i = 0; i < COMPONENT_LIMIT; i++)
    release_control(&controls.views[i]);
  controls = (typeof(controls)){.epoch = epoch};
}
static void control_change(AppControl *c) {
  if (c->layout.editable && c->callback > 0) {
    lua_rawgeti(vm, LUA_REGISTRYINDEX, c->callback);
    lua_pushstring(vm, pango_layout_get_text(c->layout.layout));
    call(1);
  }
}
static int control_option(lua_State *L, const char *name, int fallback,
                          int minimum, int maximum) {
  lua_getfield(L, 1, name);
  lua_Integer value = luaL_optinteger(L, -1, fallback);
  lua_pop(L, 1);
  if (value < minimum || value > maximum)
    luaL_error(L, "Invalid %s", name);
  return (int)value;
}
static void control_function(lua_State *L, const char *name, int *ref,
                             bool required) {
  release_reference(ref);
  lua_getfield(L, 1, name);
  if (!required && lua_isnil(L, -1))
    lua_pop(L, 1);
  else {
    if (!lua_isfunction(L, -1))
      luaL_error(L, "Define %s as a function", name);
    *ref = luaL_ref(L, LUA_REGISTRYINDEX);
  }
}
static AppControl *control_new(lua_State *L, bool list) {
  if (!cr || !controls.render || controls.cell)
    luaL_error(L, "Place controls inside draw, outside a cell");
  luaL_checktype(L, 1, LUA_TTABLE);
  lua_getfield(L, 1, "id");
  size_t len;
  const char *name = luaL_checklstring(L, -1, &len);
  if (!len || len >= sizeof controls.views[0].key ||
      !g_utf8_validate(name, len, NULL))
    luaL_error(L, "Provide a short, unique control id");
  int slot = -1;
  for (int i = 0; i < COMPONENT_LIMIT; i++) {
    if (!strcmp(controls.views[i].key, name)) {
      slot = i;
      break;
    }
    if (!*controls.views[i].key && slot < 0)
      slot = i;
  }
  if (slot < 0)
    luaL_error(L, "Too many active controls");
  AppControl *c = &controls.views[slot];
  if (c->seen)
    luaL_error(L, "Duplicate control id");
  if (*c->key && c->list != list)
    luaL_error(L, "Control id changed type");
  if (!*c->key) {
    g_strlcpy(c->key, name, sizeof c->key);
    c->slot = -1;
  }
  c->list = list;
  c->seen = true;
  lua_pop(L, 1);
  int x = control_option(L, "x", 0, 0, controls.width);
  int y = control_option(L, "y", 0, 0, controls.height);
  int w =
      control_option(L, "width", controls.width - x, 44, controls.width - x);
  int h =
      control_option(L, "height", controls.height - y, 44, controls.height - y);
  controls.covered += (int64_t)w * h;
  if (controls.covered > (int64_t)controls.width * controls.height)
    luaL_error(L, "Keep combined control area within one screen");
  c->layout.bounds = (VelaRect){x, y, w, h};
  c->ink = control_option(L, "color", night ? 0xf9f9fb : 0x171719, 0, 0xffffff);
  c->paper =
      control_option(L, "background", night ? 0x1c1c1e : 0xffffff, 0, 0xffffff);
  c->accent =
      control_option(L, "accent", night ? 0x67adff : 0x006eed, 0, 0xffffff);
  lua_getfield(L, 1, "reduceMotion");
  c->reduce = reduced_motion || lua_toboolean(L, -1);
  lua_pop(L, 1);
  if (++shapes > 4096)
    luaL_error(L, "Drawing budget exceeded");
  return c;
}
static void display_cell(void *context, cairo_t *row, const VelaCell *cell) {
  AppControl *c = context;
  cairo_t *original = cr;
  cr = row;
  controls.cell = true;
  lua_rawgeti(vm, LUA_REGISTRYINDEX, c->callback);
  lua_pushinteger(vm, cell->index + 1);
  lua_pushinteger(vm, cell->bounds.x);
  lua_pushinteger(vm, cell->bounds.y);
  lua_pushinteger(vm, cell->bounds.width);
  lua_pushinteger(vm, cell->bounds.height);
  // Don't use call() here. A row is part of the same frame, not a new
  // instruction allowance. Run it protected even on a partial GTK expose.
  if (lua_pcall(vm, 5, 0, 0) != LUA_OK)
    fail(lua_tostring(vm, -1) ?: "Cell drawing failed");
  controls.cell = false;
  cr = original;
}
static void did_select(void *context, int index) {
  AppControl *c = context;
  if (!c->select)
    return;
  lua_rawgeti(vm, LUA_REGISTRYINDEX, c->select);
  lua_pushinteger(vm, index + 1);
  in_tap = true;
  call(1);
  in_tap = false;
}
static int ui_list(lua_State *L) {
  AppControl *c = control_new(L, true);
  int count = control_option(L, "count", 0, 0, 1000000);
  int cols =
      control_option(L, "columns", 1, 1, MIN(12, c->layout.bounds.width / 44));
  int height = control_option(L, "rowHeight", 56, 44, 512);
  int revision = control_option(L, "revision", 0, 0, INT32_MAX);
  control_function(L, "displayCell", &c->callback, true);
  control_function(L, "didSelect", &c->select, false);
  VelaListLayout layout = {c->layout.bounds, count, cols, height};
  VelaListDataSource source = {c, display_cell, did_select};
  vela_text_color(cr, c->paper, 1);
  VelaRect b = c->layout.bounds;
  cairo_rectangle(cr, b.x, b.y, b.width, b.height);
  cairo_fill(cr);
  if (count) {
    if (!vela_collection_reload(&c->collection, layout, source, revision))
      return luaL_error(L, "List exceeds the reusable row budget");
    vela_collection_draw(&c->collection, cr, night ? 0xa6a6ad : 0x77777c);
  } else
    vela_collection_dispose(&c->collection);
  lua_pushnumber(L, c->collection.scroll.offset);
  return 1;
}
static void control_scroll_text(AppControl *c, bool reveal) {
  VelaScrollView *scroll = &c->collection.scroll;
  VelaRect b = c->layout.bounds;
  int height = 0;
  pango_layout_get_pixel_size(c->layout.layout, NULL, &height);
  vela_scroll_configure(scroll, scroll->offset, height + 24, b.height);
  if (reveal && c->layout.editable) {
    PangoRectangle p;
    pango_layout_get_cursor_pos(c->layout.layout, c->text.caret, &p, NULL);
    int y = PANGO_PIXELS(p.y), bottom = y + PANGO_PIXELS(p.height) + 24;
    if (y < scroll->offset)
      scroll->offset = y;
    if (bottom > scroll->offset + b.height)
      scroll->offset = MIN(scroll->limit, bottom - b.height);
  }
  c->layout.x = b.x + 14;
  c->layout.y = b.y + 12 - (int)round(scroll->offset);
}
static int ui_text_view(lua_State *L) {
  AppControl *c = control_new(L, false);
  VelaRect b = c->layout.bounds;
  lua_getfield(L, 1, "text");
  size_t n;
  const char *s = luaL_checklstring(L, -1, &n);
  control_function(L, "didChange", &c->callback, false);
  c->layout.editable = c->callback > 0;
  if (n > (c->layout.editable ? COMPONENT_EDIT : COMPONENT_TEXT) ||
      !g_utf8_validate(s, n, NULL))
    return luaL_error(L, "Invalid or oversized UTF-8 text");
  int size = control_option(L, "fontSize", 19, 12, 42);
  PangoLayout *p = c->layout.layout;
  bool first = !p;
  if (!p)
    p = c->layout.layout = pango_cairo_create_layout(cr);
  if (first || size != c->font) {
    PangoFontDescription *type =
        pango_font_description_from_string("Inter, Sans");
    pango_font_description_set_absolute_size(type, size * PANGO_SCALE);
    pango_layout_set_font_description(p, type);
    pango_font_description_free(type);
    pango_layout_set_wrap(p, PANGO_WRAP_WORD_CHAR);
    pango_layout_set_spacing(p, 6 * PANGO_SCALE);
    c->font = size;
  }
  pango_layout_set_width(p, (b.width - 28) * PANGO_SCALE);
  if (first || strcmp(pango_layout_get_text(p), s)) {
    g_clear_pointer(&c->undo, g_free);
    g_clear_pointer(&c->redo, g_free);
    pango_layout_set_text(p, s, (int)n);
    vela_text_clear(&c->text, c->layout.editable ? (int)n : 0);
    c->collection.scroll = (VelaScrollView){0};
    controls.epoch++;
  }
  lua_pop(L, 1);
  control_scroll_text(c, c->willChange);
  c->willChange = false;
  cairo_save(cr);
  vela_text_round(cr, b.x, b.y, b.width, b.height, 18);
  cairo_clip(cr);
  vela_text_color(cr, c->paper, 1);
  cairo_paint(cr);
  vela_text_color(cr, c->ink, 1);
  if (c->collection.scroll.limit) {
    guint serial = pango_layout_get_serial(p);
    if (!c->lines.lines || c->layoutSerial != serial) {
      c->layoutSerial = serial;
      vela_text_lines_build(&c->lines, p);
    }
    vela_text_lines_draw(&c->lines, cr, p, c->layout.x, c->layout.y, b.y,
                         b.y + b.height);
  } else {
    cairo_move_to(cr, c->layout.x, c->layout.y);
    pango_cairo_show_layout(cr, p);
  }
  VelaScrollView *scroll = &c->collection.scroll;
  if (scroll->limit) {
    VelaRect track = {b.x - 3, b.y + 12, b.width, b.height - 24};
    VelaRect indicator = vela_list_indicator(track, (int)round(scroll->offset),
                                             (int)scroll->limit);
    vela_text_round(cr, indicator.x, indicator.y, indicator.width,
                    indicator.height, 2);
    vela_text_color(cr, c->ink, (scroll->drag || scroll->coast) ? .48 : .19);
    cairo_fill(cr);
  }
  cairo_restore(cr);
  lua_pushnumber(L, scroll->offset);
  return 1;
}
static AppControl *focused_control(void) {
  if (!controls.current)
    return NULL;
  AppControl *focus = controls.views + controls.current - 1;
  return focus->seen && !focus->list && focus->layout.layout ? focus : NULL;
}
static void control_focus(bool renew) {
  if (!app_canvas || !running)
    return;
  AppControl *c = focused_control();
  bool editing = c && c->layout.editable;
  if (!editing && !controls.keyboard)
    return;
  if (editing && controls.keyboard && !renew)
    return;
  GtkWidget *win = gtk_widget_get_toplevel(app_canvas);
  if (!GTK_IS_WINDOW(win))
    return;
  controls.keyboard = editing ? (controls.keyboard == 1 ? 2 : 1) : 0;
  char title[sizeof tile.title + 24];
  snprintf(title, sizeof title, "%s%s", tile.title,
           controls.keyboard == 1   ? " · Editing"
           : controls.keyboard == 2 ? " · Typing"
                                    : "");
  gtk_window_set_title(GTK_WINDOW(win), title);
  if (editing)
    gtk_widget_grab_focus(app_canvas);
}
static VelaTextMenu control_menu(AppControl *c) {
  return vela_text_menu(&c->text, &c->layout, controls.width, controls.height,
                        true);
}
static void controls_frame(int w, int h) {
  controls.width = w;
  controls.height = h;
  controls.render = true;
  controls.covered = 0;
  for (int i = 0; i < COMPONENT_LIMIT; i++)
    controls.views[i].seen = controls.views[i].damaged = false;
}
static void controls_finish(void) {
  controls.render = false;
  for (int i = 0; i < COMPONENT_LIMIT; i++) {
    AppControl *c = controls.views + i;
    if (*c->key && !c->seen) {
      if (controls.current == i + 1)
        controls.current = 0;
      release_control(c);
      controls.epoch++;
    }
  }
  AppControl *c = focused_control();
  if (!c) {
    control_focus(false);
    return;
  }
  VelaTextInk ink = {cr, c->accent};
  vela_text_decorate(&c->text, &c->layout, vela_text_shape, &ink);
  if (c->text.magnifying)
    vela_text_paint_loupe(
        cr, &c->text, &c->layout,
        vela_text_loupe(&c->text, &c->layout, controls.width, controls.height),
        c->paper, c->ink, c->accent, night);
  else if (c->text.menu)
    vela_text_paint_menu(cr, control_menu(c), night, c->menu);
}
static void register_components(void) {
  lua_getglobal(vm, "ui");
  lua_pushcfunction(vm, ui_list);
  lua_setfield(vm, -2, "list");
  lua_pushcfunction(vm, ui_text_view);
  lua_setfield(vm, -2, "textView");
  lua_pop(vm, 1);
}

static bool control_replace(AppControl *c, const char *s, bool erase) {
  if (!c || !c->layout.editable || !s || !g_utf8_validate(s, -1, NULL))
    return false;
  const char *old = pango_layout_get_text(c->layout.layout);
  int lo = vela_text_start(&c->text), hi = vela_text_end(&c->text);
  if (lo == hi && erase && lo > 0)
    lo = vela_text_step(c->layout.layout, lo, -1);
  if (strlen(old) - (hi - lo) + strlen(s) > COMPONENT_EDIT)
    return false;
  char value[COMPONENT_EDIT + 1];
  memcpy(value, old, lo);
  memcpy(value + lo, s, strlen(s));
  strcpy(value + lo + strlen(s), old + hi);
  if (!strcmp(old, value))
    return true;
  g_clear_pointer(&c->undo, g_free);
  g_clear_pointer(&c->redo, g_free);
  c->undo = g_strdup(old);
  c->undoAt = c->text.caret;
  pango_layout_set_text(c->layout.layout, value, -1);
  vela_text_clear(&c->text, lo + (int)strlen(s));
  controls.epoch++;
  c->willChange = true;
  control_change(c);
  if (app_canvas)
    gtk_widget_queue_draw(app_canvas);
  return true;
}
static bool control_undo(AppControl *c, bool redo) {
  char **from = redo ? &c->redo : &c->undo, **dest = redo ? &c->undo : &c->redo;
  if (!*from || !c->layout.editable)
    return false;
  g_free(*dest);
  *dest = g_strdup(pango_layout_get_text(c->layout.layout));
  if (redo)
    c->undoAt = c->text.caret;
  else
    c->redoAt = c->text.caret;
  pango_layout_set_text(c->layout.layout, *from, -1);
  g_clear_pointer(from, g_free);
  vela_text_clear(&c->text, redo ? c->redoAt : c->undoAt);
  controls.epoch++;
  c->willChange = true;
  control_change(c);
  if (app_canvas)
    gtk_widget_queue_draw(app_canvas);
  return true;
}
static void control_paste(GtkClipboard *clipboard, const gchar *text,
                          gpointer epoch) {
  if (!text || !app_canvas || !gtk_widget_get_mapped(app_canvas) ||
      GPOINTER_TO_UINT(epoch) != controls.epoch)
    return;
  control_replace(focused_control(), text, false);
}
static bool control_command(AppControl *c, VelaTextAction command) {
  PangoLayout *layout = c->layout.layout;
  const char *s = pango_layout_get_text(layout);
  int start = vela_text_start(&c->text), end = vela_text_end(&c->text);
  c->text.menu = false;
  if (command == VELA_TEXT_SELECT_ALL) {
    c->text.anchor = 0;
    c->text.caret = (int)strlen(s);
    c->text.menu = c->text.caret > 0;
  } else if (command == VELA_TEXT_SELECT) {
    c->text.menu = vela_text_word(&c->text, &c->layout, c->text.caret);
  } else if (running && app_canvas) {
    GtkClipboard *cb = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD);
    // No clipboard read primitive is available to Lua. Paste requires a
    // physical key chord or the system edit menu on the focused text view.
    if (command == VELA_TEXT_PASTE && c->layout.editable) {
      gtk_clipboard_request_text(cb, control_paste,
                                 GUINT_TO_POINTER(++controls.epoch));
    } else if ((command == VELA_TEXT_COPY || command == VELA_TEXT_CUT) &&
               end > start) {
      gtk_clipboard_set_text(cb, s + start, end - start);
      if (command == VELA_TEXT_CUT && c->layout.editable)
        control_replace(c, "", false);
    }
  }
  if (app_canvas)
    gtk_widget_queue_draw(app_canvas);
  return true;
}
static gboolean control_key(GtkWidget *window, GdkEventKey *event,
                            gpointer unused) {
  AppControl *c = focused_control();
  if (!c)
    return FALSE;
  guint key = gdk_keyval_to_lower(event->keyval);
  if (event->state & (GDK_CONTROL_MASK | GDK_META_MASK | GDK_SUPER_MASK)) {
    if (key == GDK_KEY_z && c->layout.editable)
      return control_undo(c, !!(event->state & GDK_SHIFT_MASK));
    if (key == GDK_KEY_a)
      return control_command(c, VELA_TEXT_SELECT_ALL);
    if (key == GDK_KEY_c)
      return control_command(c, VELA_TEXT_COPY);
    if (key == GDK_KEY_x && c->layout.editable)
      return control_command(c, VELA_TEXT_CUT);
    if (key == GDK_KEY_v && c->layout.editable)
      return control_command(c, VELA_TEXT_PASTE);
    return FALSE;
  }
  if (key == GDK_KEY_Escape) {
    controls.current = 0;
    controls.epoch++;
    control_focus(false);
    if (app_canvas)
      gtk_widget_queue_draw(app_canvas);
    return TRUE;
  }
  if (!c->layout.editable || (event->state & GDK_MOD1_MASK))
    return FALSE;
  if (key == GDK_KEY_Left || key == GDK_KEY_Right) {
    int direction = key == GDK_KEY_Left ? -1 : 1;
    bool extend = event->state & GDK_SHIFT_MASK;
    int next = vela_text_step(c->layout.layout, c->text.caret, direction);
    if (!extend && c->text.anchor != c->text.caret)
      next =
          direction < 0 ? vela_text_start(&c->text) : vela_text_end(&c->text);
    if (!extend)
      c->text.anchor = next;
    c->text.caret = next;
    c->text.menu = false;
    c->willChange = true;
    controls.epoch++;
    if (app_canvas)
      gtk_widget_queue_draw(app_canvas);
    return TRUE;
  }
  if (key == GDK_KEY_BackSpace)
    return control_replace(c, "", true);
  if (key == GDK_KEY_Return || key == GDK_KEY_KP_Enter)
    return control_replace(c, "\n", false);
  gunichar u = gdk_keyval_to_unicode(event->keyval);
  if (!u || !g_unichar_isprint(u))
    return FALSE;
  char bytes[8] = {0};
  g_unichar_to_utf8(u, bytes);
  return control_replace(c, bytes, false);
}
static void control_damage(AppControl *c) {
  if (!app_canvas)
    return;
  VelaRect b = c->layout.bounds;
  c->damaged = true;
  gtk_widget_queue_draw_area(app_canvas, b.x, b.y, b.width, b.height);
}
static bool control_advance(int64_t now) {
  bool more = false;
  for (int i = 0; i < COMPONENT_LIMIT; i++) {
    AppControl *c = controls.views + i;
    if (!c->seen)
      continue;
    VelaScrollView *s = &c->collection.scroll;
    if (vela_scroll_advance(s, now)) {
      if (!c->list)
        control_scroll_text(c, false);
      control_damage(c);
      if (s->coast)
        more = true;
    }
    if (!c->list && c->autoscroll && c->slot >= 0 && c->text.magnifying) {
      if (now >= c->autoscroll) {
        VelaRect b = c->layout.bounds;
        double prev = s->offset;
        s->offset =
            vela_bound(prev + (c->text.y < b.y + 18 ? -9 : 9), 0, s->limit);
        control_scroll_text(c, false);
        vela_text_move(&c->text, &c->layout, c->text.x, c->text.y);
        c->autoscroll = prev != s->offset ? now + 16 : 0;
        if (app_canvas)
          gtk_widget_queue_draw(app_canvas);
      }
      if (c->autoscroll)
        more = true;
    }
  }
  return more;
}
static gboolean control_tick(GtkWidget *canvas, GdkFrameClock *clock,
                             gpointer unused) {
  bool active = control_advance(control_ms());
  if (!active)
    controls.tick = 0;
  return active ? G_SOURCE_CONTINUE : G_SOURCE_REMOVE;
}
static void schedule_controls(void) {
  if (app_canvas && !controls.tick)
    controls.tick =
        gtk_widget_add_tick_callback(app_canvas, control_tick, NULL, NULL);
}
static gboolean control_hold(gpointer unused) {
  controls.timer = 0;
  AppControl *c = focused_control();
  if (!c || c->slot < 0 || !c->text.due)
    return G_SOURCE_REMOVE;
  int64_t now = control_ms();
  if (vela_text_hold(&c->text, &c->layout, now)) {
    vela_scroll_stop(&c->collection.scroll);
    if (app_canvas)
      gtk_widget_queue_draw(app_canvas);
  } else if (c->text.due > now)
    controls.timer =
        g_timeout_add((guint)(c->text.due - now), control_hold, NULL);
  return G_SOURCE_REMOVE;
}
static void controls_cancel(void) {
  if (controls.timer)
    g_source_remove(controls.timer);
  if (controls.tick && app_canvas)
    gtk_widget_remove_tick_callback(app_canvas, controls.tick);
  controls.timer = controls.tick = controls.current = 0;
  control_focus(false);
  controls.epoch++;
  memset(controls.owner, 0, sizeof controls.owner);
  for (int i = 0; i < COMPONENT_LIMIT; i++) {
    AppControl *c = controls.views + i;
    vela_scroll_stop(&c->collection.scroll);
    vela_text_cancel(&c->text);
    c->slot = -1;
    c->menu = 0;
    c->autoscroll = 0;
  }
}
static int control_at(double x, double y) {
  AppControl *focus = focused_control();
  if (focus && (vela_text_menu_at(control_menu(focus), x, y) ||
                vela_text_handle(&focus->text, &focus->layout, x, y)))
    return controls.current;
  for (int i = COMPONENT_LIMIT - 1; i >= 0; i--)
    if (controls.views[i].seen &&
        vela_text_inside(controls.views[i].layout.bounds, x, y))
      return i + 1;
  return 0;
}
// A component owns a contact from down through lift or cancellation. The
// app's raw tap or multi-touch callback still receives all other contacts.
static bool control_input(int finger, bool down, bool up, double x, double y,
                          int64_t now) {
  int id = controls.owner[finger];
  if (down) {
    id = controls.owner[finger] = control_at(x, y);
    if (!id && controls.current) {
      controls.current = 0;
      controls.epoch++;
      control_focus(false);
      if (app_canvas)
        gtk_widget_queue_draw(app_canvas);
    }
  }
  if (!id)
    return false;
  AppControl *c = controls.views + id - 1;
  if (up)
    controls.owner[finger] = 0;
  if (!c->seen || (!down && c->slot != finger))
    return true;
  VelaScrollView *s = &c->collection.scroll;
  if (down) {
    if (c->slot >= 0)
      return true;
    c->slot = finger;
    controls.epoch++;
    if (c->list) {
      if (controls.current && app_canvas)
        gtk_widget_queue_draw(app_canvas);
      controls.current = 0;
      vela_collection_begin(&c->collection, x, y, now);
    } else {
      controls.current = id;
      c->menu = vela_text_menu_at(control_menu(c), x, y);
      if (!c->menu) {
        vela_scroll_begin(s, y, now);
        if (!s->interrupt) {
          if (vela_text_begin(&c->text, &c->layout, x, y, now))
            vela_scroll_stop(s);
          if (controls.timer)
            g_source_remove(controls.timer);
          controls.timer = 0;
          if (app_canvas && c->text.due)
            controls.timer = g_timeout_add(340, control_hold, NULL);
        } else
          vela_text_cancel(&c->text);
      }
    }
  } else if (up) {
    c->slot = -1;
    c->autoscroll = 0;
    if (c->list)
      vela_collection_end(&c->collection, x, y, now, false, c->reduce);
    else {
      if (controls.timer)
        g_source_remove(controls.timer);
      controls.timer = 0;
      if (c->menu) {
        if (c->menu == vela_text_menu_at(control_menu(c), x, y))
          control_command(c, c->menu);
        c->menu = 0;
      } else if (vela_scroll_end(s, now, false, c->reduce))
        vela_text_cancel(&c->text);
      else {
        vela_text_hold(&c->text, &c->layout, now);
        vela_text_lift(&c->text, &c->layout, now, false);
      }
    }
    if (s->coast)
      schedule_controls();
    else
      control_focus(!c->list && c->layout.editable);
  } else if (c->list) {
    vela_collection_move(&c->collection, x, y, now);
  } else if (!c->menu) {
    if (vela_text_move(&c->text, &c->layout, x, y)) {
      VelaRect b = c->layout.bounds;
      c->autoscroll =
          c->text.moved && s->limit && (y < b.y + 18 || y > b.y + b.height - 18)
              ? now
              : 0;
      if (c->autoscroll)
        schedule_controls();
    } else if (vela_scroll_move(s, y, now)) {
      c->text.menu = false;
      control_scroll_text(c, false);
    }
  }
  if (app_canvas) {
    if (up || !c->list)
      gtk_widget_queue_draw(app_canvas);
    else
      control_damage(c);
  }
  return true;
}
static gboolean control_wheel(GtkWidget *canvas, GdkEventScroll *event,
                              gpointer unused) {
  int id = control_at(event->x, event->y);
  if (!id)
    return FALSE;
  AppControl *c = controls.views + id - 1;
  double delta = event->direction == GDK_SCROLL_SMOOTH ? event->delta_y
                 : event->direction == GDK_SCROLL_DOWN ? 1.
                 : event->direction == GDK_SCROLL_UP   ? -1.
                                                       : 0.;
  vela_scroll_wheel(&c->collection.scroll, 54. * delta);
  if (!c->list)
    control_scroll_text(c, false);
  control_damage(c);
  return TRUE;
}

// A list has an opaque background. A GTK damage region contained in that
// viewport can be repainted from the row cache without replaying app draw().
static bool redraw_component(cairo_t *ctx, GtkWidget *widget) {
  if (controls.width != gtk_widget_get_allocated_width(widget) ||
      controls.height != gtk_widget_get_allocated_height(widget) ||
      focused_control())
    return false;
  double x, y, right, bottom;
  cairo_clip_extents(ctx, &x, &y, &right, &bottom);
  for (int i = 0; i < COMPONENT_LIMIT; i++) {
    AppControl *c = controls.views + i;
    VelaRect b = c->layout.bounds;
    if (!c->list || !c->seen || !c->damaged || x < b.x || y < b.y ||
        right > b.x + b.width || bottom > b.y + b.height)
      continue;
    c->damaged = false;
    budget = 1500;
    shapes = 0;
    cr = ctx;
    vela_text_color(ctx, c->paper, 1);
    cairo_paint(ctx);
    vela_collection_draw(&c->collection, ctx, night ? 0xa6a6ad : 0x77777c);
    cr = NULL;
    return true;
  }
  return false;
}
