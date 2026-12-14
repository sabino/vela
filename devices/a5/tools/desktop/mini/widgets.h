// The drawing also supplies gallery previews. Time, network status and
// power come from the normal desktop tick. There are no widget processes.
static void widget_face(int id, double x, double y, double w, double h,
                        bool small) {
  bool night = icon_dark(), prior = fixed_art;
  fixed_art = true;
  const int kind = id - WIDGET;
  Color ink = night ? 0xfafafa : 0x19191b, muted = night ? 0xb3b4bc : 0x676771;
  bool clear = icon_mode == 3, tint = icon_mode == 4;
  Color accent = tint ? tint_palette[tint_index] : 0x107aff;
  Color card = night ? 0x1f2025 : 0xfdfdff;
  if (clear || tint) {
    ink = clear ? WHITE : accent;
    muted = mix_color(ink, WHITE, .38);
    card = 0x121827;
  }
  Color green = tint ? accent : night ? 0x40df7a : 0x26c15c;
  bool hero = id == W_CLOCK || id == W_CODEX || id == W_WEATHER;
  double r = MIN(w, h) * .192;
  box(x + 1, y + 5, w - 2, h, r, 0x020626, .16);
  if (hero || clear || tint) {
    ink = tint ? accent : WHITE;
    muted = 0xe0e8ff;
    if (clear && !opaque_glass)
      glass(x, y, w, h, r, .36);
    else if (tint)
      grad(x, y, w, h, r, mix_color(0x121218, accent, .21), 0x0e1015);
    else if (id == W_CLOCK || id == W_WEATHER)
      grad(x, y, w, h, r, night ? 0x101e43 : 0x1547ae,
           night ? 0x425ba0 : 0x60adff);
    else
      grad(x, y, w, h, r, night ? 0x313137 : 0x343540,
           night ? 0x0c0c0e : 0x101116);
  } else
    box(x, y, w, h, r, card, opaque_glass ? 1 : .975);
  path(x + .6, y + .6, w - 1.2, h - 1.2, r);
  src(WHITE, .24);
  cairo_set_line_width(g, 1.2);
  cairo_stroke(g);
  double cx = x + w * .5, cy = y + h * .5;
  if (small) {
    if (id == W_BATTERY) {
      ring(cx, cy, w * .375, 5, 1, muted, .25);
      if (capacity >= 0)
        ring(cx, cy, w * .375, 5, capacity * .01, green, 1);
      txt(cx, cy, w * .215, 680, ink, C, w * .69, pct());
    } else if (id == W_CLOCK)
      txt(cx, cy, w * .29, 630, ink, C, w - 5, when);
    else if (id == W_CALENDAR) {
      txt(cx, cy - h * .23, h * .17, 710, 0xf64747, C, w - 9, fmt("%.3s", day));
      txt(cx, cy + h * .12, h * .53, 500, ink, C, w - 5, fmt("%d", tm.tm_mday));
    } else {
      icon(widget_dest[kind], cx, cy, h * .72);
    }
    fixed_art = prior;
    return;
  }
  const double left = x + w * .086, top = y + h * .14;
  char date[96];
  strftime(date, sizeof date, "%a, %b %e", &tm);
  double sz = MIN(h / 185., w / 205.);
  cairo_save(g);
  path(x, y, w, h, r);
  cairo_clip(g);
  switch (id) {
  case W_CLOCK:
    for (int i = 0; i < 3; i++) {
      cairo_arc(g, x + w * .79, y + h * 1.23, h * (.6 + i * .21), 0, 2 * M_PI);
      src(WHITE, .052);
      cairo_fill(g);
    }
    txt(left, top + 4, 16 * sz, 630, muted, L, w - 30, date);
    txt(cx - 1, cy - 1, MIN(w * .287, h * .34), 520, ink, C, w - 12, when);
    txt(left, y + h * .825, 15 * sz, 560, muted, L, w - 28,
        twelve_hour
            ? (tm.tm_hour >= 12 ? "PM  ·  Local time" : "AM  ·  Local time")
            : "Local time");
    break;
  case W_BATTERY: {
    double radius = h * .236;
    ring(cx, y + h * .343, radius, h * .043, 1, muted, .18);
    if (capacity > 0)
      ring(cx, y + h * .343, radius, h * .043, 1. * capacity / 100,
           capacity < 20 && !charging ? 0xff453a : green, 1);
    double xx = cx - h * .066, yy = y + h * .242;
    box(xx, yy, .132 * h, .20 * h, 4, ink, 1);
    box(xx + 2, yy + 2, .132 * h - 4, .2 * h - 4, 2, card, 1);
    dot(cx, yy + .18 * h, 1.4, ink, 1);
    if (charging) {
      line(cx + 2, yy + 9, cx - 4, yy + 18, 3, green, 1);
      line(cx - 4, yy + 18, cx + 4, yy + 18, 3, green, 1);
      line(cx + 4, yy + 18, cx - 2, yy + 26, 3, green, 1);
    }
    txt(cx, y + h * .715, h * .19, 610, ink, C, w - 22, pct());
    txt(cx, y + h * .881, 14 * sz, 540, muted, C, w - 24,
        charging    ? "Charging"
        : low_power ? "Low power mode"
                    : "iPad mini");
    break;
  }
  case W_CODEX:
    icon(CODEX, left + 20, y + h * .235, 41 * sz);
    txt(left + 52, y + h * .235, 22 * sz, 660, ink, L, w - 85, "Codex");
    txt(left, y + h * .504, 16 * sz, 500, muted, L, w - 24,
        "What can I help with?");
    box(left, y + h * .642, w * .828, h * .235, h * .123, WHITE, .15);
    txt(left + 17, y + h * .759, 16 * sz, 560, ink, L, w - 71, "Ask Codex");
    for (int j = 0; j < 5; j++) {
      int l = (int[]){4, 8, 12, 6, 3}[j];
      line(x + w * .78 + 5 * j, y + h * .759 - l, x + w * .78 + 5 * j,
           y + h * .759 + l, 2.6, ink, 1);
    }
    break;
  case W_CALENDAR: {
    txt(left, top, 19 * sz, 670, tint ? accent : 0xff3b30, L, w * .68, mon);
    txt(x + w * .91, top, 16 * sz, 580, ink, R, w * .30,
        fmt("%d", 1900 + tm.tm_year));
    int first = (tm.tm_wday + 35 - tm.tm_mday + 1 - monday_start) % 7;
    struct tm end = tm;
    end.tm_mday = 0;
    end.tm_mon++;
    end.tm_hour = 12;
    mktime(&end);
    for (int i = 0; i < 7; i++)
      txt(left + (i + .5) * w * .118, y + h * .282, 11 * sz, 680, muted, C, 24,
          fmt("%c", "SMTWTFS"[(i + monday_start) % 7]));
    for (int i = 1; i <= end.tm_mday; i++) {
      int at = first + i - 1;
      double dx = left + (at % 7 + .5) * w * .118,
             dy = y + h * (.395 + .10 * (at / 7));
      if (i == tm.tm_mday)
        dot(dx, dy, 9 * sz, 0xff3b30, 1);
      txt(dx, dy, 12 * sz, 560, i == tm.tm_mday ? WHITE : ink, C, 24,
          fmt("%d", i));
    }
    break;
  }
  case W_NOTES: {
    box(x, y, w, h * .3, 0, tint ? accent : 0xffcb2e, 1);
    txt(left, y + h * .16, 18 * sz, 710, INK, L, w * .80, "Notes");
    for (int i = 0; i < 3; i++) {
      const char *n = private_notes || note_in_bin(i) ? "" : notes[i];
      char *title = g_strndup(n, strcspn(n, "\n\r"));
      txt(left, y + h * (.421 + .21 * i), 16 * sz, 550, ink, L, w * .83,
          *title ? title : fmt("Note %d", i + 1));
      g_free(title);
      if (i < 2)
        line(left, y + h * (.53 + .21 * i), x + w, y + h * (.53 + .21 * i), 1,
             muted, .21);
    }
    break;
  }
  case W_STORAGE: {
    struct statvfs fs;
    bool ok = !statvfs("/", &fs) && fs.f_blocks;
    txt(left, top, 17 * sz, 640, ink, L, w - 32, "iPad storage");
    txt(left, cy - 10, 34 * sz, 610, ink, L, w - 28,
        ok ? fmt("%.1f GB", fs.f_bavail * (double)fs.f_frsize / 1e9) : "—");
    box(left, cy + h * .093, w * .828, 10, 5, muted, .19);
    if (ok)
      box(left, cy + h * .093,
          w * .828 * (1 - fs.f_bavail / (double)fs.f_blocks), 10, 5, accent, 1);
    txt(left, y + h * .81, 15 * sz, 510, muted, L, w - 28,
        ok ? fmt("Free of %.1f GB", fs.f_blocks * (double)fs.f_frsize / 1e9)
           : "Unavailable");
    break;
  }
  case W_NETWORK:
    icon(WIFI, cx, cy - h * .15, 60 * sz);
    txt(cx, cy + h * .15, 24 * sz, 650, ink, C, w - 22,
        connected ? "Connected" : "Offline");
    txt(cx, cy + h * .335, 15 * sz, 510, muted, C, w - 22, "Wi-Fi settings");
    break;
  case W_WEATHER:
    if (*weather.city.name) {
      txt(left, top, 17 * sz, 630, ink, L, w - 28, weather.city.name);
      txt(left, cy - 12, 44 * sz, 520, ink, L, w * .5,
          fmt("%d°", degrees(weather.temp)));
      weather_glyph(x + w * .72, y + h * .4, h * .29, weather.code,
                    weather.night);
      txt(left, y + h * .68, 17 * sz, 600, ink, L, w - 21,
          sky_name(weather.code));
      txt(left, y + h * .837, 13 * sz, 520, muted, L, w - 20, weather.observed);
    } else {
      weather_glyph(cx, y + h * .35, h * .42, 2, false);
      txt(cx, y + h * .72, 17 * sz, 610, ink, C, w - 12, "Choose a city");
    }
    break;
  }
  cairo_restore(g);
  fixed_art = prior;
}
