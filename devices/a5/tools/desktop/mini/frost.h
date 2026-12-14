// An optional viewporter allows a tiny backdrop behind a full-size input
// surface. The base is sampled from our own Home artwork, never a screenshot
// of another app. Other windows use a neutral translucent scrim.
static const struct wl_message view_requests[] = {
    {"destroy", "", NULL},
    {"set_source", "ffff", NULL},
    {"set_destination", "ii", NULL}};
static const struct wl_interface view_interface = {"wp_viewport", 1, 3,
                                                   view_requests, 0, NULL};
static const struct wl_interface *view_types[] = {&view_interface,
                                                  &wl_surface_interface};
static const struct wl_message viewporter_requests[] = {
    {"destroy", "", NULL}, {"get_viewport", "no", view_types}};
static const struct wl_interface viewporter_interface = {
    "wp_viewporter", 1, 2, viewporter_requests, 0, NULL};
static struct wl_proxy *viewporter, *viewport;
static void backdrop(cairo_t *cr, int w, int h, int kind) {
  if (kind == SYSTEM_KEYS)
    return;
  cairo_save(cr);
  if (page == HOME && !covered && cache.soft) {
    double sx = (double)w / W, sy = (double)h / H;
    cairo_scale(cr, sx, sy);
    cairo_translate(cr, 0, H - cache.height);
    cairo_scale(
        cr, (double)cache.width / cairo_image_surface_get_width(cache.soft),
        (double)cache.height / cairo_image_surface_get_height(cache.soft));
    cairo_set_source_surface(cr, cache.soft, 0, 0);
    cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_PAD);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint_with_alpha(cr, kind == SEARCH ? .97 : .80);
    cairo_restore(cr);
    cairo_save(cr);
    cairo_scale(cr, sx, sy);
    for (int i = 0; i < slot_count; i++) {
      struct slot s = slots[i];
      if (s.sheet >= 0 && s.sheet != desk.sheet)
        continue;
      cairo_pattern_t *p =
          cairo_pattern_create_radial(s.x, s.y + H - cache.height, 0, s.x,
                                      s.y + H - cache.height, s.size * .9);
      stop(p, 0, (s.id < COUNT(colors) ? colors[s.id] : 0x77aaff), .62);
      stop(p, 1, (s.id < COUNT(colors) ? colors[s.id] : 0x77aaff), 0);
      cairo_set_source(cr, p);
      cairo_rectangle(cr, s.x - s.size, s.y + H - cache.height - s.size,
                      2 * s.size, 2 * s.size);
      cairo_fill(cr);
      cairo_pattern_destroy(p);
    }
  }
  cairo_restore(cr);
  cairo_set_source_rgba(cr, .025, .05, .12, kind == CONTROL ? .27 : .40);
  cairo_paint(cr);
}
