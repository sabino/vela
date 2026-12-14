// Ordered identically in Settings and in the status bar.
enum {
  BAR_RAM = 1,
  BAR_CPU = 2,
  BAR_DISK = 4,
  BAR_APPS = 8,
  BAR_COUNTERS = BAR_RAM | BAR_CPU | BAR_DISK,
  BAR_METRIC_CHOICE = 15160
};
static void bar_glyph(int kind, double x, double y, double size, Color c,
                      bool paused) {
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, size / 16., size / 16.);
  cairo_set_line_width(g, 1.55);
  src(c, 1);
  if (kind == BAR_RAM) {
    path(-7.7, -4.9, 15.4, 9, 2);
    cairo_stroke(g);
    for (int i = -1; i <= 1; i++) {
      line(i * 4, -2.1, i * 4, 1.3, 1.85, c, 1);
      line(i * 4, 4.2, i * 4, 6.1, 1.55, c, 1);
    }
  } else if (kind == BAR_CPU) {
    path(-5.3, -5.3, 10.6, 10.6, 2);
    cairo_stroke(g);
    for (int i = -1; i <= 1; i += 2) {
      for (int j = -1; j <= 1; j += 2) {
        line(i * 5.4, j * 2.2, i * 7.35, j * 2.2, 1.5, c, 1);
        line(j * 2.2, i * 5.4, j * 2.2, i * 7.35, 1.5, c, 1);
      }
    }
    box(-2.2, -2.2, 4.4, 4.4, 1, c, 1);
  } else if (kind == BAR_DISK) {
    cairo_move_to(g, -7, 1.3);
    cairo_line_to(g, -4.6, -5.2);
    cairo_line_to(g, 4.6, -5.2);
    cairo_line_to(g, 7, 1.3);
    cairo_stroke(g);
    path(-7.2, .4, 14.4, 5.5, 2);
    cairo_stroke(g);
    dot(4.35, 3.1, .95, c, 1);
  } else {
    path(-7.3, -3.8, 11.3, 10, 2.2);
    cairo_stroke(g);
    cairo_move_to(g, -3.7, -6.6);
    cairo_line_to(g, 4.9, -6.6);
    cairo_curve_to(g, 6.4, -6.6, 7, -5.9, 7, -4.4);
    cairo_line_to(g, 7, 2.6);
    cairo_stroke(g);
    if (paused) {
      line(-3.2, -.9, -3.2, 3.1, 1.5, c, 1);
      line(-.1, -.9, -.1, 3.1, 1.5, c, 1);
    }
  }
  cairo_restore(g);
}
static void bar_setting_row(int x, int y, int w, int id, const char *name,
                            bool on, int index, int count, int metric) {
  box(x, y, w, 50, 16, WHITE, 1);
  if (index)
    box(x, y, w, 21, 0, WHITE, 1);
  if (index + 1 < count)
    box(x, y + 29, w, 21, 0, WHITE, 1);
  int left = x + 18;
  if (metric >= 0) {
    static const Color accents[] = {0x9954db, 0x1874ef, 0xF28526, 0x13aa7b};
    Color accent = accents[metric];
    box(x + 15, y + 11, 28, 28, 8, accent, 1);
    bar_glyph(1 << metric, x + 29, y + 25, 18, 0xfefefe, false);
    left = x + 55;
  }
  if (index)
    line(left, y, x + w, y, 1, lettering(MUTED), .17);
  txt(left, y + 25, 17, 510, INK, L, x + w - left - 98, name);
  toggle(id, x + w - 18, y + 25, on);
  hit(id, x, y, w - 91, 50);
}
static void bar_settings_view(int x, int w) {
  int y = 106;
  bar_setting_row(x, y, w, SHOW_DATE, "Show Date", show_date, 0, 3, -1);
  bar_setting_row(x, y + 50, w, SHOW_PERCENT, "Battery Percentage",
                  show_percent, 1, 3, -1);
  bar_setting_row(x, y + 100, w, STATUS_COMPACT, "Compact Status Bar",
                  compact_bar, 2, 3, -1);
  if (H >= 790)
    hint(x, y + 170, w, "Compact hides the date and center controls.");
  y += H >= 790 ? 210 : 185;
  txt(x + 5, y, 17, 640, INK, L, w - 175, "Live Indicators");
  txt(x + w - 11, y, 16, 550, BLUE, R, 155, "Task Manager");
  hit(TASKS, x + w - 170, y - 22, 170, 44);
  y += 27;
  const char *labels[] = {"Memory Usage", "CPU Usage", "Disk Pressure",
                          "Running Apps"};
  for (int i = 0; i < 4; i++)
    bar_setting_row(x, y + 50 * i, w, BAR_METRIC_CHOICE + i, labels[i],
                    !!(bar_metrics & (1 << i)), i, 4, i);
  y += 200;
  if (H >= 790) {
    hint(x, y + 22, w, "Tap an indicator to open Task Manager.");
    hint(x, y + 48, w, "Disk shows how long storage is busy.");
    hint(x, y + 74, w, "Paused games are excluded from the count.");
    y += 100;
  } else {
    if (H >= 710)
      hint(x, y + 22, w, "Tap an indicator to open Task Manager.");
    y += H >= 710 ? 45 : 15;
  }
  group_row(x, y, w, OPTION + TIME_DATE, "Date & Time",
            twelve_hour ? "12-hour" : "24-hour", 0, 2);
  group_row(x, y + 55, w, OPTION + CONTROL_SETTINGS, "Control Center", "", 1,
            2);
}
