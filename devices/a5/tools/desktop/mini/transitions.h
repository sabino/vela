// Only two short-lived images are needed to animate between native views.
// They are released on the final frame, on interruption, and on lock.
struct scene {
  int page, panel, editor;
};
static struct scene visible = {-1, 0, 0};
static cairo_surface_t *last_image;
static bool entering = true;
enum transition {
  STILL,
  OPEN_CARD,
  CLOSE_CARD,
  PUSH,
  POP,
  RISE,
  RESUME_VIEW,
  TO_SWITCHER,
  FROM_SWITCHER
};
static struct {
  enum transition kind;
  int64_t start;
  int duration, left, top, reveal;
  struct task_rect box;
  double x, y;
  cairo_surface_t *old, *next;
} animation;
static double launch_x, launch_y;
static struct scene current_scene(void) {
  int panel = page == SETTINGS   ? section
              : page == STORE    ? game_tab
              : page == CALENDAR ? month_delta
              : page == NOTES    ? book
              : page == MY_APPS  ? shelf_page
              : page == CODEX    ? chat.view
                                 : 0;
  return (struct scene){page, panel, edit};
}
static void stop_transition(void) {
  discard(&animation.old);
  discard(&animation.next);
  animation.kind = STILL;
  animation.reveal = 0;
}
static void finish_transition(void) {
  int serial = animation.reveal;
  stop_transition();
  if (serial && !locked && !covered && page == SWITCHER) {
    struct win *w = window_for_serial(serial);
    if (w && !w->closing)
      activate_window(w);
    else
      dirty = true;
  }
}
static void note_launch(int id) {
  launch_x = W * .5;
  launch_y = H * .76;
  for (int i = 0; i < slot_count; i++) {
    struct slot s = slots[i];
    if (s.id == id && (s.sheet < 0 || s.sheet == desk.sheet)) {
      launch_x = s.x;
      launch_y = s.y;
      break;
    }
  }
  if (at(press_x, press_y) == id && press_y < grid_top()) {
    launch_x = press_x;
    launch_y = press_y;
  }
}
static void prepare_transition(enum transition kind) {
  stop_transition();
  animation.kind = kind;
  animation.duration = kind == OPEN_CARD ? 295 : kind == CLOSE_CARD ? 265 : 230;
  if (kind == TO_SWITCHER || kind == FROM_SWITCHER) {
    animation.duration = kind == TO_SWITCHER ? 325 : 280;
    animation.box = flight.box;
    if (kind == FROM_SWITCHER && reveal_preview())
      animation.reveal = flight.from_serial;
  }
  animation.x = CLAMP(launch_x, 42., W - 42.);
  animation.y = CLAMP(launch_y, 42., H - 42.);
  bool panel = visible.page == page && visible.editor == edit;
  animation.left = panel && page == SETTINGS ? side_width() : 0;
  animation.top = !panel             ? 0
                  : page == STORE    ? 144
                  : page == CALENDAR ? 157
                                     : 77;
}
static void begin_transition(enum transition kind) {
  prepare_transition(kind);
  bool compact = kind == TO_SWITCHER && (flight.external || !last_image);
  animation.old = compact
                      ? cairo_surface_reference(flight_image())
                      : cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  animation.next = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  if (cairo_surface_status(animation.old) ||
      cairo_surface_status(animation.next)) {
    stop_transition();
    return;
  }
  if (!compact) {
    cairo_t *copy = cairo_create(animation.old);
    cairo_set_source_surface(copy, last_image, 0, 0);
    cairo_paint(copy);
    cairo_destroy(copy);
  }
  if (animation.reveal) {
    cairo_t *cr = cairo_create(animation.next);
    paint_crop(cr, reveal_preview(), 0, 0, W, H, 0, false, 1, true);
    cairo_destroy(cr);
    flight.reveal = false;
    dirty = false;
  } else
    draw(animation.next);
  flight.fold = false;
  animation.start = ms();
}
struct moving_card {
  double x, y, w, h, radius;
};
static struct moving_card switch_position(double t) {
  struct task_rect goal = animation.box;
  double k = animation.kind == TO_SWITCHER ? ease(t) : 1. - ease(t);
  return (struct moving_card){goal.x * k, goal.y * k, W + (goal.w - W) * k,
                              H + (goal.h - H) * k, 26 * MIN(1., k * 2.1)};
}
static void paint_switch_motion(cairo_t *cr, double t) {
  bool shrink = animation.kind == TO_SWITCHER;
  cairo_surface_t *app = shrink ? animation.old : animation.next;
  cairo_set_source_surface(cr, shrink ? animation.next : animation.old, 0, 0);
  cairo_paint(cr);
  struct moving_card rect = switch_position(t);
  cairo_save(cr);
  g = cr;
  path(rect.x, rect.y, rect.w, rect.h, rect.radius);
  cairo_clip(cr);
  cairo_translate(cr, rect.x, rect.y);
  cairo_scale(cr, rect.w / cairo_image_surface_get_width(app),
              rect.h / cairo_image_surface_get_height(app));
  cairo_set_source_surface(cr, app, 0, 0);
  cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
  cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
  cairo_paint(cr);
  cairo_restore(cr);
}
static void card(cairo_t *cr, double extent, cairo_surface_t *app) {
  double w = round(74 + (W - 74) * extent), h = round(74 + (H - 74) * extent);
  double x = round((animation.x - 37) * (1 - extent)),
         y = round((animation.y - 37) * (1 - extent));
  double r = MIN(18 + extent * 22, (1 - extent) * 180);
  cairo_save(cr);
  g = cr;
  path(x, y, w, h, r);
  cairo_translate(cr, x, y);
  cairo_scale(cr, w / W, h / H);
  cairo_set_source_surface(cr, app, 0, 0);
  cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
  cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
  cairo_fill(cr);
  cairo_restore(cr);
}
static void transition_frame(cairo_surface_t *image, int64_t now) {
  double t =
      CLAMP((now - animation.start) / (double)animation.duration, 0., 1.);
  cairo_t *cr = cairo_create(image);
  if (t >= 1) {
    cairo_set_source_surface(cr, animation.next, 0, 0);
    cairo_paint(cr);
    finish_transition();
  } else if (animation.kind == TO_SWITCHER || animation.kind == FROM_SWITCHER) {
    paint_switch_motion(cr, t);
  } else if (animation.kind == OPEN_CARD || animation.kind == CLOSE_CARD) {
    bool open = animation.kind == OPEN_CARD;
    cairo_set_source_surface(cr, open ? animation.old : animation.next, 0, 0);
    cairo_paint(cr);
    double u = open ? t : 1 - t;
    card(cr, 1 - pow(1 - u, 2.45), open ? animation.next : animation.old);
  } else {
    int x = animation.left, y = animation.top;
    double k = 1 - ease(t);
    int dx = animation.kind == RISE
                 ? 0
                 : round((W - x) * k) * (animation.kind == PUSH ? 1 : -1);
    int dy = animation.kind == RISE ? round(H * k) : 0;
    cairo_set_source_surface(cr, animation.next, 0, 0);
    cairo_paint(cr);
    cairo_rectangle(cr, x, y, W - x, H - y);
    cairo_clip(cr);
    int offset = animation.kind == PUSH  ? x - W
                 : animation.kind == POP ? W - x
                                         : 0;
    cairo_set_source_surface(cr, animation.old, dx + offset,
                             dy - (animation.kind == RISE ? H : 0));
    cairo_rectangle(cr, x + dx + offset,
                    y + dy - (animation.kind == RISE ? H : 0), W - x, H - y);
    cairo_fill(cr);
    cairo_set_source_surface(cr, animation.next, dx, dy);
    cairo_rectangle(cr, x + dx, y + dy, W - x, H - y);
    cairo_fill(cr);
  }
  cairo_destroy(cr);
  cairo_surface_flush(image);
}
static enum transition choose_transition(struct scene target) {
  if (!reduce && !covered && !locked && H >= 680 && flight.box.w > 0) {
    if (target.page == SWITCHER && visible.page == SWITCHER && reveal_preview())
      return FROM_SWITCHER;
    if (target.page == SWITCHER && visible.page != SWITCHER && flight_image())
      return TO_SWITCHER;
    if (visible.page == SWITCHER && target.page != HOME &&
        target.page == flight.open_id && !flight.from_serial)
      return FROM_SWITCHER;
  }
  if (reduce || covered || locked || H < 680 || visible.page < 0 || entering)
    return STILL;
  if (target.page != visible.page) {
    if (target.page == HOME)
      return CLOSE_CARD;
    if (visible.page == HOME)
      return OPEN_CARD;
    return target.page == LIBRARY ? POP : PUSH;
  }
  if (target.editor != visible.editor)
    return target.editor ? RISE : POP;
  if (target.panel != visible.panel)
    return target.panel > visible.panel ? PUSH : POP;
  return STILL;
}
static cairo_surface_t *steady[2];
static bool present(cairo_surface_t *image, int64_t now) {
  bool menu = rail.only && page == SETTINGS && visible.page == SETTINGS &&
              !edit && !animation.kind && !clock_app.ringing && rail.image &&
              last_image;
  rail.only = false;
  if (menu) {
    g = cairo_create(image);
    if (image != last_image) {
      cairo_set_source_surface(g, last_image, 0, 0);
      cairo_paint(g);
    }
    software_menu();
    retarget_rail();
    cairo_destroy(g);
    cairo_surface_flush(image);
    last_image = image;
    dirty = false;
    return false;
  }
  bool wiggle = desk.arranging && !desk.tracking && !desk.settle &&
                !desk.drop && !desk.entrance && home_moving() &&
                !animation.kind;
  if (!wiggle || dirty || !cache.plate)
    steady[0] = steady[1] = NULL;
  if (wiggle && (steady[0] == image || steady[1] == image)) {
    wiggle_frame(image, now);
    last_image = image;
    return true;
  }
  struct scene target = current_scene();
  enum transition k = choose_transition(target);
  if (dirty && animation.kind &&
      !(animation.kind == TO_SWITCHER && page == SWITCHER && !tasks.dragging))
    stop_transition();
  if (k != STILL)
    begin_transition(k);
  if (entering && page == HOME && !reduce && !covered && H >= 680)
    desk.entrance = now;
  entering = false;
  if (animation.kind)
    transition_frame(image, MAX(now, animation.start));
  else {
    home_advance(now);
    home_frame_time = now;
    draw(image);
    home_frame_time = 0;
    // Texture creation on a cold start is not animation time.
    if (desk.entrance && desk.entrance == now)
      desk.entrance = MAX(now, ms());
  }
  if (page != HOME)
    forget_home();
  visible = current_scene();
  last_image = image;
  if (wiggle)
    steady[steady[0] ? 1 : 0] = image;
  return false;
}
