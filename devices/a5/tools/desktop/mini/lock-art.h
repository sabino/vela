/* Overlay a quiet clock and the live battery on the shared wallpaper. */
static void glass_plate(cairo_t *cr, struct screen *s, const char *percentage) {
  double w = s->width, h = s->height, cx = w / 2;
  wallpaper_paint(cr, w, h, s->wall, s->night, s->dim);
  cairo_pattern_t *veil = cairo_pattern_create_linear(0, 0, 0, h);
  cairo_pattern_add_color_stop_rgba(veil, 0, .015, .024, .105, .35);
  cairo_pattern_add_color_stop_rgba(veil, .48, .04, .018, .12, 0);
  cairo_pattern_add_color_stop_rgba(veil, 1, .027, .02, .09, .38);
  cairo_set_source(cr, veil);
  cairo_paint(cr);
  cairo_pattern_destroy(veil);
  double ny = h * .082;
  cairo_arc(cr, cx, ny - 4, 7, M_PI, 2 * M_PI);
  cairo_set_line_width(cr, 3.3);
  cairo_set_source_rgba(cr, 1, 1, 1, .96);
  cairo_stroke(cr);
  rounded(cr, cx - 11, ny - 5, 22, 17, 4);
  cairo_fill(cr);
  label(cr, cx, h * .16, 24, s->date, .98, .99, 1, PANGO_WEIGHT_MEDIUM);
  label(cr, cx, h * .288, w > h ? 138 : 148, s->clock, .99, .99, 1,
        PANGO_WEIGHT_SEMIBOLD);
  double y = h * .458;
  rounded(cr, cx - 96, y - 26, 192, 52, 26);
  cairo_set_source_rgba(cr, .08, .09, .23, .48);
  cairo_fill_preserve(cr);
  cairo_set_source_rgba(cr, 1, 1, 1, .38);
  cairo_set_line_width(cr, 1.2);
  cairo_stroke(cr);
  cairo_new_sub_path(cr);
  cairo_arc(cr, cx - 62, y, 15, 0, M_PI * 2);
  cairo_set_line_width(cr, 4);
  cairo_set_source_rgba(cr, 1, 1, 1, .25);
  cairo_stroke(cr);
  if (s->capacity > 0) {
    cairo_arc(cr, cx - 62, y, 15, -M_PI_2, -M_PI_2 + s->capacity * M_PI / 50.);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_source_rgb(cr, .44, 1, .7);
    cairo_stroke(cr);
  }
  char text[64];
  snprintf(text, sizeof text, "%s  %s", percentage,
           s->charging ? "charging" : "battery");
  label(cr, cx + 19, y, 16, s->capacity < 0 ? "Unavailable" : text, 1, 1, 1,
        PANGO_WEIGHT_SEMIBOLD);
  label(cr, cx, track_top(s) - 36, 21, s->name, .96, .97, 1,
        PANGO_WEIGHT_MEDIUM);
}
