// Vela owns the system bar. The compositor retains the original
// touch focus when a contact crosses its boundary. Popup children have empty
// input regions, so every gesture stays in the parent's coordinate space.
// A drag moves already-rendered surfaces without rasterizing or reading back
// the underlying application.
static struct zwlr_layer_surface_v1 *edge_layer;
struct slice {
  struct wl_surface *surface;
  struct wl_subsurface *sub;
  int x, y, w, h;
};
static struct {
  struct zwlr_layer_surface_v1 *layer;
  struct slice head, keys, feedback;
  struct wl_callback *frame;
  int w, h, legend, nh;
  struct Hit keyboard[48];
  bool mapped, move, held, opening, drag, animate, opening_to;
  int64_t start, down;
  double amount, from;
} pop;
static void drop_slice(struct slice *s) {
  if (s->sub)
    wl_subsurface_destroy(s->sub);
  if (s->surface)
    wl_surface_destroy(s->surface);
  *s = (struct slice){0};
}
static void unmap_overlay(void) {
  sync_bubble(true);
  drop_slice(&pop.feedback);
  drop_slice(&pop.keys);
  drop_slice(&pop.head);
  if (pop.frame)
    wl_callback_destroy(pop.frame);
  if (viewport) {
    wl_proxy_marshal_flags(viewport, 0, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
    viewport = NULL;
  }
  if (pop.layer)
    zwlr_layer_surface_v1_destroy(pop.layer);
  if (overlay)
    wl_surface_destroy(overlay);
  if (pointed == overlay)
    pointed = NULL;
  overlay = NULL;
  memset(&pop, 0, sizeof pop);
}
static void close_panel(void) {
  edge_pending = false;
  if (!panel)
    return;
  list_reset();
  text_forget();
  if (panel == SEARCH) {
    store_search = settings_search = notes_search = false;
    if (edit == QUERY)
      cancel_edit();
    if (index_items) {
      explicit_bzero(index_items, INDEX_LIMIT * sizeof *index_items);
      g_free(index_items);
      index_items = NULL;
    }
    index_count = first_result = shown_results = 0;
    explicit_bzero(last_query, sizeof last_query);
    explicit_bzero(displayed, sizeof displayed);
  }
  if (panel == SYSTEM_KEYS) {
    stop_keys();
    reset_keys();
  }
  unmap_overlay();
  panel = expanded = nh = 0;
  key_focus = pressed = -1;
  dirty = true;
}
static void attach_frame(struct wl_surface *dest, struct frame *f, int w,
                         int h) {
  cairo_surface_flush(f->image);
  wl_surface_attach(dest, f->wl, 0, 0);
  wl_surface_damage(dest, 0, 0, w, h);
  wl_surface_commit(dest);
  // Allocate once per content change. The server owns its reference after
  // commit and we never modify or reuse an in-flight buffer.
  recycle(f);
}
#include "status-bar.h"
static void overlay_configured(void *d, struct zwlr_layer_surface_v1 *l,
                               uint32_t serial, uint32_t w, uint32_t h) {
  zwlr_layer_surface_v1_ack_configure(l, serial);
  if (!w || !h || w > 4096 || h > 4096)
    return;
  if (l == edge_layer) {
    bar_width = w;
    bar_height = h;
    paint_status(true);
    return;
  }
  if (pop.w == (int)w && pop.h == (int)h)
    return;
  pop.w = w;
  pop.h = h;
  pop.mapped = false;
  pop.legend = -1;
  dirty = true;
}
static void overlay_closed(void *d, struct zwlr_layer_surface_v1 *l) {
  if (l == edge_layer)
    manage_edge(false);
  else
    close_panel();
}
static const struct zwlr_layer_surface_v1_listener overlay_listener = {
    overlay_configured, overlay_closed};
static struct zwlr_layer_surface_v1 *create_layer(struct wl_surface *s,
                                                  const char *name, int anchor,
                                                  int h, int zone, bool keys) {
  struct zwlr_layer_surface_v1 *l = zwlr_layer_shell_v1_get_layer_surface(
      shell, s, NULL, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, name);
  zwlr_layer_surface_v1_add_listener(l, &overlay_listener, NULL);
  zwlr_layer_surface_v1_set_anchor(l, anchor);
  zwlr_layer_surface_v1_set_size(l, 0, h);
  zwlr_layer_surface_v1_set_exclusive_zone(l, zone);
  zwlr_layer_surface_v1_set_keyboard_interactivity(
      l, keys ? ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE
              : ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
  wl_surface_commit(s);
  return l;
}
// External toplevels receive all ordinary contacts. Two narrow invisible
// strips retain touch focus across the boundary without a full-screen buffer.
static struct zwlr_layer_surface_v1 *side_layer, *floor_layer;
static void strip_drop(struct wl_surface **surface,
                       struct zwlr_layer_surface_v1 **owner) {
  if (*surface == pointed)
    pointed = NULL;
  if (*owner)
    zwlr_layer_surface_v1_destroy(*owner);
  if (*surface)
    wl_surface_destroy(*surface);
  *surface = NULL;
  *owner = NULL;
}
static void strip_configure(void *arg, struct zwlr_layer_surface_v1 *l,
                            uint32_t serial, uint32_t w, uint32_t h) {
  zwlr_layer_surface_v1_ack_configure(l, serial);
  if (!w || !h || w > 4096 || h > 4096)
    return;
  struct wl_surface *s = *(struct wl_surface **)arg;
  struct frame f = {0};
  if (!s || !buffer_create(&f, w, h, true))
    return;
  attach_frame(s, &f, w, h);
}
static void strip_closed(void *arg, struct zwlr_layer_surface_v1 *l) {
  if (l == side_layer)
    strip_drop(&side_strip, &side_layer);
  if (l == floor_layer)
    strip_drop(&floor_strip, &floor_layer);
}
static const struct zwlr_layer_surface_v1_listener strip_listener = {
    strip_configure, strip_closed};
static void gesture_strip(bool show, bool side) {
  struct wl_surface **s = side ? &side_strip : &floor_strip;
  struct zwlr_layer_surface_v1 **l = side ? &side_layer : &floor_layer;
  if (!show) {
    if (*s)
      strip_drop(s, l);
    return;
  }
  if (*s)
    return;
  *s = wl_compositor_create_surface(compositor);
  *l = zwlr_layer_shell_v1_get_layer_surface(
      shell, *s, NULL, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
      side ? "vela-previous" : "vela-switcher");
  zwlr_layer_surface_v1_add_listener(*l, &strip_listener, s);
  zwlr_layer_surface_v1_set_anchor(*l, side ? 7 : 14);
  zwlr_layer_surface_v1_set_size(*l, side ? SIDE_BAND : 0,
                                 side ? 0 : FLOOR_BAND);
  zwlr_layer_surface_v1_set_exclusive_zone(*l, -1);
  if (side)
    zwlr_layer_surface_v1_set_margin(*l, STATUS_HEIGHT, 0, FLOOR_BAND, 0);
  wl_surface_commit(*s);
}
static bool edge_full;
static void manage_edge(bool on) {
  if (offline || !sub || !shell)
    return;
  bool gestures = on && covered && (!panel || panel == SYSTEM_KEYS);
  gesture_strip(gestures, true);
  gesture_strip(gestures, false);
  bool full = fullscreen_media();
  if (on && !edge) {
    edge_full = full;
    edge = wl_compositor_create_surface(compositor);
    edge_layer = create_layer(edge, "vela-edge", 13, STATUS_HEIGHT,
                              full ? -1 : STATUS_HEIGHT, false);
  } else if (on && edge_full != full) {
    edge_full = full;
    zwlr_layer_surface_v1_set_exclusive_zone(edge_layer,
                                             full ? -1 : STATUS_HEIGHT);
    bar_serial = 0;
    wl_surface_commit(edge);
  } else if (!on && edge) {
    if (pointed == edge)
      pointed = NULL;
    zwlr_layer_surface_v1_destroy(edge_layer);
    wl_surface_destroy(edge);
    edge = NULL;
    edge_layer = NULL;
    bar_width = bar_height = 0;
  }
}
// Keep the reserved workspace stable while the opaque lock is mapped.
// The parked strip is transparent and input-empty. Wake changes its pixels
// without changing the work area or forcing the launcher to resize twice.
static void park_status(void) {
  if (offline || !edge || !edge_layer)
    return;
  gesture_strip(false, true);
  gesture_strip(false, false);
  meter.until = 0;
  bar_serial = 0;
  struct frame f = {0};
  if (!bar_width || !buffer_create(&f, bar_width, STATUS_HEIGHT, true)) {
    manage_edge(false);
    return;
  }
  struct wl_region *none = wl_compositor_create_region(compositor);
  wl_surface_set_input_region(edge, none);
  wl_region_destroy(none);
  edge_full = false;
  zwlr_layer_surface_v1_set_exclusive_zone(edge_layer, STATUS_HEIGHT);
  attach_frame(edge, &f, bar_width, STATUS_HEIGHT);
}
static void edge_begin(double x, double y) {
  if (top_home.due && !compact_bar && x > W * .5 - 75 && x < W * .5 - 22)
    home_click_down(&top_home, ms());
  stop_tour();
  pressed = -1;
  press_x = x;
  press_y = y;
  edge_pending = true;
}
static void settle_panel(bool open) {
  if (offline || reduce || fabs(pop.amount - (open ? 1 : 0)) < .002) {
    if (!open) {
      close_panel();
      return;
    }
    pop.amount = 1;
    pop.move = true;
    pop.animate = false;
    return;
  }
  pop.animate = true;
  pop.opening_to = open;
  pop.from = pop.amount;
  pop.start = 0;
}
static void dismiss_panel(void) { settle_panel(false); }
static void show_panel(int kind, bool drag) {
  if (locked)
    return;
  if (panel)
    close_panel();
  if (kind == SEARCH && edit && !commit_edit())
    return;
  if (kind == SYSTEM_KEYS && !covered && !offline) {
    if (edit)
      return;
    kind = SEARCH;
  }
  if (!offline && !sub) {
    if (kind == SEARCH)
      launch("fuzzel", NULL);
    else if (kind == SYSTEM_KEYS)
      launch("kbd-toggle", NULL);
    else
      go(CONTROL);
    return;
  }
  if (kind == SYSTEM_KEYS && !offline && !start_keys()) {
    launch("kbd-toggle", NULL);
    return;
  }
  // Sysfs battery reads can block for 100 ms. The minute tick keeps
  // the charge up to date, and the overlay only needs these two now.
  if (kind == CONTROL && !offline) {
    bright = num(BL "brightness", bright);
    volume = read_volume();
    rot = !access("/run/rotation-lock", F_OK);
  }
  home_cancel();
  stop_transition();
  if (pending_frame) {
    wl_callback_destroy(pending_frame);
    pending_frame = NULL;
  }
  rail.only = false;
  vela_scroll_stop(&rail.physics);
  list_reset();
  text_forget();
  if (audio.recording)
    sound_stop();
  if (cam.active)
    camera_end();
  pause_movie();
  panel = kind;
  pressed = key_focus = -1;
  nh = 0;
  edge_pending = hide_keys = false;
  dirty = true;
  if (kind == SEARCH) {
    edit = QUERY;
    reset_keys();
    *input = 0;
    build_index();
  } else if (kind == CONTROL) {
    quick_status();
  } else
    reset_keys();
  pop.opening = pop.held = pop.drag = drag;
  pop.down = ms();
  pop.legend = -1;
  if (!offline) {
    overlay = wl_compositor_create_surface(compositor);
    if (viewporter)
      viewport = wl_proxy_marshal_flags(viewporter, 1, &view_interface, 1, 0,
                                        NULL, overlay);
    bool kb = kind == SYSTEM_KEYS;
    int h = kb ? keyboard_height() : 0;
    pop.layer = create_layer(overlay,
                             kb               ? "vela-keyboard"
                             : kind == SEARCH ? "vela-search"
                                              : "vela-controls",
                             kb ? 14 : 15, h, kb ? h : -1, kind == SEARCH);
  }
  if (!drag)
    settle_panel(true);
}
static void panel_down(void) {
  if (pop.animate && !pop.opening_to) {
    pressed = -1;
    return;
  }
  pop.held = true;
  pop.down = ms();
  if (pressed == BRIGHT || pressed == VOL_SLIDER)
    panel_level(pressed, press_y, false);
  pop.move = true;
}
static void panel_move(double x, double y) {
  double dx = x - press_x, dy = y - press_y;
  if (edge_pending) {
    if (no_edge_gesture || dy < 7 || dy < fabs(dx) * .7)
      return;
    show_panel(CONTROL, true);
  }
  if (!panel || !pop.held)
    return;
  if (pressed == BRIGHT || pressed == VOL_SLIDER) {
    panel_level(pressed, y, false);
    return;
  }
  if (panel == SYSTEM_KEYS || (pressed >= EDIT && pressed < K_LAST))
    return;
  if (!pop.drag && dy < -12 && -dy > fabs(dx)) {
    pop.drag = true;
    pop.animate = false;
    pressed = -1;
  }
  if (pop.drag && !reduce) {
    double travel = panel == CONTROL ? control_bottom() : search_bottom();
    pop.amount = CLAMP((pop.opening ? 0. : 1.) + dy / travel, 0., 1.);
    pop.move = true;
  }
}
static bool outside_panel(double x, double y) {
  if (panel == CONTROL)
    return x < control_x() || x > W - 28 || y < control_top() ||
           y > control_bottom();
  if (panel == SEARCH) {
    if (!hide_keys && y >= pop.h - keyboard_height())
      return false;
    return fabs(x - W * .5) > search_width() * .5 || y < search_y() ||
           y > search_y() + 85 +
                   (!*input ? 233
                    : shown_results
                        ? 59 + MIN(shown_results, result_rows()) * 62
                        : 144);
  }
  return false;
}
static void panel_end(double x, double y, bool cancel) {
  if (edge_pending) {
    edge_pending = false;
    if (!cancel && hypot(x - press_x, y - press_y) < 14)
      tap_status(x);
    else
      top_home = (struct home_click){0};
    return;
  }
  if (!pop.held)
    return;
  pop.held = false;
  pop.move = true;
  int id = pressed;
  pressed = -1;
  if (list_up(cancel, ms())) {
    dirty = true;
    return;
  }
  if (pop.drag) {
    bool open = !pop.opening;
    if (!cancel) {
      double dy = y - press_y;
      double threshold = ms() - pop.down < 280 ? 40 : 84;
      open = pop.opening ? dy > threshold : dy > -threshold;
    }
    pop.opening = pop.drag = false;
    settle_panel(open);
    return;
  }
  if (id == VOL_SLIDER || id == BRIGHT) {
    if (!cancel)
      panel_level(id, y, true);
    else if (id == VOL_SLIDER)
      volume = read_volume();
    return;
  }
  if (cancel)
    return;
  if (flick_key(id, x, y))
    return;
  if (id == BRIGHT || hypot(x - press_x, y - press_y) > 36)
    return;
  if (id < 0 && outside_panel(x, y)) {
    dismiss_panel();
    return;
  }
  if (id >= 0 && at(x, y) == id)
    action(id);
}
static void panel_frame(void *d, struct wl_callback *f, uint32_t time) {
  wl_callback_destroy(f);
  pop.frame = NULL;
}
static const struct wl_callback_listener panel_listener = {panel_frame};
static void position_slice(struct slice *s, int dy) {
  if (s->sub)
    wl_subsurface_set_position(s->sub, s->x, s->y + dy);
}
static bool create_slice(struct slice *s, struct frame *f, int x, int y, int w,
                         int h) {
  if (!s->surface) {
    s->surface = wl_compositor_create_surface(compositor);
    s->sub = wl_subcompositor_get_subsurface(sub, s->surface, overlay);
    struct wl_region *r = wl_compositor_create_region(compositor);
    wl_surface_set_input_region(s->surface, r);
    wl_region_destroy(r);
  }
  s->x = x;
  s->y = y;
  s->w = w;
  s->h = h;
  return buffer_create(f, w, h, true);
}
// A single tiny subsurface works with both GLES and the software renderer.
// Its input region stays empty, so the original key retains touch focus.
static struct slice preview_layer;
static unsigned preview_revision;
static struct wl_surface *preview_parent;
static void sync_bubble(bool clear) {
  if (clear)
    preview_clear();
  if (offline)
    return;
  struct wl_surface *parent = panel ? overlay : surface;
  if (!sub || !parent || !preview_visible() ||
      (panel && (pop.animate || hide_keys))) {
    drop_slice(&preview_layer);
    preview_parent = NULL;
    return;
  }
  if (preview_parent != parent)
    drop_slice(&preview_layer);
  if (preview_layer.surface && preview_revision == bubble.revision)
    return;
  struct frame f = {0};
  if (!buffer_create(&f, bubble.w, bubble.h, true))
    return;
  if (!preview_layer.surface) {
    preview_layer.surface = wl_compositor_create_surface(compositor);
    preview_layer.sub =
        wl_subcompositor_get_subsurface(sub, preview_layer.surface, parent);
    struct wl_region *r = wl_compositor_create_region(compositor);
    wl_surface_set_input_region(preview_layer.surface, r);
    wl_region_destroy(r);
  }
  preview_parent = parent;
  preview_revision = bubble.revision;
  wl_subsurface_set_position(preview_layer.sub, bubble.x, bubble.y);
  int n = nh;
  draw_start(f.image);
  cairo_translate(g, -bubble.x, -bubble.y);
  preview_paint();
  draw_end();
  nh = n;
  attach_frame(preview_layer.surface, &f, bubble.w, bubble.h);
}
static bool panel_content(void) {
  struct frame f = {0};
  lists_start();
  text_begin_frame();
  layer_paint = true;
  nh = 0;
  if (panel != SYSTEM_KEYS) {
    int x = panel == CONTROL ? control_x() - 9 : (W - search_width()) / 2 - 9;
    int y = (panel == CONTROL ? control_top() : search_y()) - 9;
    int w = panel == CONTROL ? 426 : search_width() + 18;
    if (panel == SEARCH && selection.active)
      y = MAX(0, y - 120);
    int h = (panel == CONTROL ? control_bottom() : search_bottom()) - y + 14;
    if (!create_slice(&pop.head, &f, x, y, w, h))
      return false;
    draw_start(f.image);
    cairo_translate(g, -x, -y);
    if (panel == CONTROL)
      control();
    else
      spotlight();
    lists_finish();
    text_end_frame();
    text_draw_cairo();
    draw_end();
    attach_frame(pop.head.surface, &f, w, h);
  }
  if (panel != CONTROL && !hide_keys) {
    int state = shift + 2 * symbol + 4 * caps_lock + 8 * portuguese +
                16 * dark_keys() + 32 * can_undo + 64 * can_redo;
    if (pop.legend != state || !pop.keys.surface) {
      int n = nh, h = keyboard_height();
      if (!create_slice(&pop.keys, &f, 0, H - h, W, h))
        return false;
      int a = pressed;
      pressed = -1;
      draw_start(f.image);
      nh = n;
      cairo_translate(g, 0, h - H);
      draw_keyboard();
      draw_end();
      pressed = a;
      attach_frame(pop.keys.surface, &f, W, h);
      pop.legend = state;
      pop.nh = nh - n;
      memcpy(pop.keyboard, hits + n, pop.nh * sizeof *hits);
    } else {
      memcpy(hits + nh, pop.keyboard, pop.nh * sizeof *hits);
      nh += pop.nh;
    }
  } else
    drop_slice(&pop.keys);
  return true;
}
static void panel_feedback(void) {
  if (!preview_visible() && pressed >= 0 && pressed != BRIGHT &&
      pressed != VOL_SLIDER && !pop.drag) {
    for (int i = nh - 1; i >= 0; i--) {
      struct Hit a = hits[i];
      if (a.id != pressed || press_x < a.x || press_x >= a.x + a.w ||
          press_y < a.y || press_y >= a.y + a.h)
        continue;
      struct frame f = {0};
      int w = round(a.w), h = round(a.h);
      if (!create_slice(&pop.feedback, &f, round(a.x), round(a.y), w, h))
        break;
      cairo_t *ctx = cairo_create(f.image);
      g = ctx;
      bool key = pressed >= EDIT && pressed < K_LAST;
      double p = key ? (W > 900 ? 6 : 4) : 2;
      box(p, 5, w - 2 * p, h - 10, key ? 7 : MIN(22., h * .4),
          key && dark_keys() ? 0xfdfdff : 0x203460, key ? .24 : .1);
      cairo_destroy(ctx);
      attach_frame(pop.feedback.surface, &f, w, h);
      position_slice(&pop.feedback, 0);
      return;
    }
  }
  drop_slice(&pop.feedback);
}
static bool panel_update(int64_t now) {
  // Refresh live radio text after settling. Scans may finish mid-drag.
  if (dirty && (!pop.mapped || (!pop.animate && !pop.drag))) {
    if (!panel_content())
      return false;
    dirty = false;
  }
  layer_paint = false;
  pop.move = false;
  if (pop.animate) {
    // First map with a few pixels in view so the compositor can upload
    // both children. Start easing on its first acknowledgement.
    if (!pop.mapped && pop.opening_to)
      pop.from = MAX(pop.from, .075);
    if (!pop.start && pop.mapped)
      pop.start = now;
    double t = pop.start
                   ? MAX(0, now - pop.start) / (pop.opening_to ? 235. : 185.)
                   : 0;
    pop.amount = pop.from + ((pop.opening_to ? 1. : 0.) - pop.from) * ease(t);
    if (t >= 1) {
      pop.animate = false;
      if (!pop.opening_to)
        return false;
    }
  }
  int top = panel == CONTROL ? control_bottom() : search_bottom();
  position_slice(&pop.head, -round((1 - pop.amount) * (top + 14)));
  position_slice(&pop.keys, round((1 - pop.amount) * keyboard_height()));
  if (!pop.animate)
    panel_feedback();
  else
    drop_slice(&pop.feedback);
  if (pop.animate || pop.drag || dirty || pressed == BRIGHT ||
      lists.physics.drag || lists.physics.coast) {
    pop.frame = wl_surface_frame(overlay);
    wl_callback_add_listener(pop.frame, &panel_listener, NULL);
  }
  if (!pop.mapped) {
    struct frame base = {0};
    int step = page == HOME && !covered ? 4 : 16;
    int w = viewport ? MAX(1, W / step) : W,
        h = viewport ? MAX(1, H / step) : H;
    if (!buffer_create(&base, w, h, true))
      return false;
    if (viewport)
      wl_proxy_marshal_flags(viewport, 2, NULL, 1, 0, W, H);
    cairo_t *cr = cairo_create(base.image);
    backdrop(cr, w, h, panel);
    cairo_destroy(cr);
    attach_frame(overlay, &base, W, H);
    pop.mapped = true;
  } else {
    wl_surface_damage(overlay, 0, 0, 1, 1);
    wl_surface_commit(overlay);
  }
  return true;
}
static void paint_panel(int64_t now) {
  if (!pop.frame && !pop.animate && !pop.drag)
    list_advance(now);
  if (pop.mapped && pop.drag && !pop.move && !pop.animate)
    return;
  if (!pop.w || !pop.h || pop.frame || (!dirty && !pop.move && !pop.animate))
    return;
  int w = W, h = H;
  W = pop.w;
  H = pop.h;
  bool ok = panel_update(now);
  layer_paint = false;
  W = w;
  H = h;
  if (!ok)
    close_panel();
}
