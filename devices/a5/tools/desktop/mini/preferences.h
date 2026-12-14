// Sections have stable identifiers for Search, deep links and the sidebar.
struct section_entry {
  int id;
  const char *title;
  int art;
  const char *keywords;
  int space;
};
static const struct section_entry topics[] = {
    {WIFI, "Wi-Fi", WIFI, "internet known networks", 0},
    {BT, "Bluetooth", BT, "paired devices", 0},
    {BATTERY, "Battery", BATTERY,
     "charging low power mode percentage battery health", 0},
    {GENERAL, "General", SETTINGS,
     "about storage date time software name desktop", 12},
    {DISPLAY, "Display & Brightness", DISPLAY,
     "appearance brightness dark light automatic", 0},
    {HOME_SETTINGS, "Home Screen & Dock", LIBRARY,
     "icons large small clear tinted widgets edit", 0},
    {PADLOCK, "Lock Screen", PADLOCK, "sleep name auto lock wake tap", 0},
    {WALLPAPER, "Wallpaper", PHOTOS, "background lock image home", 0},
    {ACCESSIBILITY, "Accessibility", MAGNIFIER,
     "motion contrast text size transparency touch", 0},
    {BAR_SETTINGS, "Status Bar", CONTROL,
     "battery percentage clock date memory RAM CPU usage disk pressure "
     "running apps indicators", 0},
    {CONTROL_SETTINGS, "Control Center", CONTROL, "pull down controls swipe",
     0},
    {SOUNDS, "Sounds", FOCUS, "volume mute speakers", 12},
    {SEARCH_SETTINGS, "Search", WEB,
     "spotlight suggestions notes privacy results", 0},
    {PRIVACY, "Privacy & Security", PADLOCK,
     "camera microphone access permission", 0},
    {KEYBOARD, "Keyboard", TERMINAL,
     "keyboard globe theme typing portuguese flick keys", 0},
    {TIME_DATE, "Date & Time", CLOCK, "clock calendar format 24 hour", 0},
    {CODEX, "Codex", CODEX,
     "assistant chat model reasoning effort voice account login", 12},
    {CAMERA_SETTINGS, "Camera", CAMERA, "mirror video grid", 0},
    {CALENDAR_SETTINGS, "Calendar", CALENDAR, "week start monday sunday", 0},
    {APPLICATIONS, "Apps", APPS, "installed applications", 0},
    {SERVICES, "Services", TASKS,
     "startup processes background task manager daemons", 12},
    {DEVELOPER, "Developer", TERMINAL, "sdk build test workspace", 0},
    {APPS, "Desktop", FILES, "labwc catacomb boot session", 0},
    {STORAGE, "iPad Storage", FILES, "space capacity", 0},
    {INFO, "About", INFO, "iPad mini model system version power shut down", 0}};
static int settings_offset, settings_origin, app_offset, volume = -1,
                                                         previous_volume = 50;
static bool settings_drag, layout_confirm, settings_search, notes_search;
static int side_width(void) { return MIN(310, MAX(258, (int)(W * .335))); }
static int row_pos(int i) {
  int y = 0;
  for (int j = 0; j <= i && j < COUNT(topics); j++)
    y += topics[j].space;
  return y + i * 52;
}
static int sidebar_bottom(void) {
  return MAX(0, row_pos(COUNT(topics)) - H + 194);
}
static void scroll_settings(int offset) {
  settings_offset = CLAMP(offset, 0, sidebar_bottom());
  dirty = true;
}
static void reveal_section(int id) {
  for (int i = 0; i < COUNT(topics); i++)
    if (topics[i].id == id) {
      int y = row_pos(i) - settings_offset;
      if (y < 0)
        scroll_settings(row_pos(i) - 6);
      if (y + 52 > H - 194)
        scroll_settings(row_pos(i) + 52 - (H - 194) + 6);
      break;
    }
}
static int read_volume(void) {
  if (offline)
    return 42;
  char *out = NULL;
  char *args[] = {"/usr/bin/amixer", "sget", "Left Speaker", NULL};
  int value = -1;
  if (g_spawn_sync(NULL, args, NULL, G_SPAWN_STDERR_TO_DEV_NULL, NULL, NULL,
                   &out, NULL, NULL, NULL)) {
    char *pc = strstr(out, " [");
    if (pc && sscanf(pc, " [%d%%]", &value) == 1)
      value = CLAMP(value, 0, 100);
  }
  g_free(out);
  return value;
}
static void set_volume(int v) {
  v = CLAMP(v, 0, 100);
  if (!offline) {
    char level[8];
    snprintf(level, sizeof level, "%d%%", v);
    for (int i = 0; i < 2; i++) {
      char *args[] = {"/usr/bin/amixer",
                      "-q",
                      "sset",
                      i ? "Right Speaker" : "Left Speaker",
                      level,
                      NULL};
      int status = -1;
      if (!g_spawn_sync(NULL, args, NULL,
                        G_SPAWN_STDERR_TO_DEV_NULL | G_SPAWN_STDOUT_TO_DEV_NULL,
                        NULL, NULL, NULL, NULL, &status, NULL) ||
          status) {
        message("Speaker control unavailable.");
        volume = read_volume();
        return;
      }
    }
  }
  volume = v;
}
static void volume_at(double px, bool commit) {
  for (int i = 0; i < nh; i++)
    if (hits[i].id == VOL_SLIDER) {
      volume = CLAMP((int)round((px - hits[i].x) * 100 / hits[i].w), 0, 100);
      if (commit)
        set_volume(volume);
      dirty = true;
      break;
    }
}
// Paint the menu once. A gesture moves a clipped window over this texture.
// No text shaping, icon decoding or full-frame upload in the scroll path.
enum { RAIL_TOP = 147, RAIL_FOOT = 47, RAIL_LEFT = 19 };
static struct {
  cairo_surface_t *image;
  int w, h, style, targets, revision;
  bool only;
  double speed, previous, origin;
  int64_t last, coasting;
} rail;
static int rail_width(void) { return side_width() - RAIL_LEFT - 6; }
static int rail_height(void) { return row_pos(COUNT(topics)); }
static bool menu_choice(int id) {
  return (id >= OPTION && id <= OPTION + APPS) ||
         (id >= OPTION + GENERAL && id < OPTION + SETTINGS_END);
}
static Color rail_color(void) { return dark ? 0x1c1c1e : 0xfcfcfd; }
static int selected_position(void) {
  for (int i = 0; i < COUNT(topics); i++)
    if (section == topics[i].id)
      return row_pos(i);
  return -100;
}
static void draw_menu_texture(void) {
  int w = rail_width(), h = rail_height();
  box(0, 0, w, h, 0, rail_color(), 1);
  int saved = icon_mode;
  icon_mode = 1;
  for (int i = 0; i < COUNT(topics); i++) {
    const struct section_entry *e = topics + i;
    int y = row_pos(i);
    if (i && !e->space)
      line(56, y, w - 9, y, .72, lettering(MUTED), dark ? .18 : .125);
    icon(e->art, 29, y + 26, 31);
    if (large_type && w < 250 &&
        (e->id == DISPLAY || e->id == HOME_SETTINGS)) {
      txt(55, y + 15, 16, 510, INK, L, w - 60,
          e->id == DISPLAY ? "Display &" : "Home Screen");
      txt(55, y + 37, 16, 510, INK, L, w - 60,
          e->id == DISPLAY ? "Brightness" : "& Dock");
    } else
      txt(55, y + 26, 16, 510, INK, L, w - 60, e->title);
  }
  icon_mode = saved;
  // Small overlay masks share the same texture. A neutral translucent
  // selection follows the chosen row, even halfway through a flick.
  box(2, h + 4, w - 6, 48, 23, dark ? 0xfafafa : 0x19191b, dark ? .115 : .070);
  box(w - 5, h + 58, 3, 120, 1.5, dark ? 0xeeeeef : 0x27272a, .25);
}
static void drop_rail(void) {
  discard(&rail.image);
  rail.coasting = rail.last = 0;
  rail.only = settings_drag = false;
  rail.speed = 0;
}
static void prepare_rail(void) {
  int w = rail_width(), h = rail_height() + 182;
  int style = dark | bold_type << 1 | large_type << 2 | contrast << 3;
  if (rail.image && rail.w == w && rail.h == h && rail.style == style)
    return;
  discard(&rail.image);
  rail.w = w;
  rail.h = h;
  rail.style = style;
  rail.revision++;
  rail.image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  cairo_t *parent = g;
  g = cairo_create(rail.image);
  cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
  if (!draw_plate("sidebar", W * 2 + dark, 0, 0, w, h))
    draw_menu_texture();
  cairo_destroy(g);
  g = parent;
}
static void menu_targets(void) {
  int side = side_width(), limit = H - RAIL_FOOT;
  hit(SET_SEARCH, 26, 90, side - 42, 44);
  for (int i = 0; i < COUNT(topics); i++) {
    int y = RAIL_TOP + row_pos(i) - settings_offset;
    int start = MAX(RAIL_TOP, y), end = MIN(limit, y + 51);
    if (end - start >= 15)
      hit(OPTION + topics[i].id, 21, start, side - 32, end - start);
  }
  hit(SCROLL_EARLIER, side * .34 - 34, H - 47, 68, 32);
  hit(SCROLL_LATER, side * .66 - 34, H - 47, 68, 32);
  rail.targets = nh;
}
static void retarget_rail(void) {
  if (!rail.targets || rail.targets > nh)
    return;
  struct Hit content[COUNT(hits)];
  int count = nh - rail.targets;
  memcpy(content, hits + rail.targets, count * sizeof *content);
  nh = 0;
  menu_targets();
  count = MIN(count, COUNT(hits) - nh);
  memcpy(hits + nh, content, count * sizeof *content);
  nh += count;
}
static int rail_thumb(void) {
  int size = H - RAIL_TOP - RAIL_FOOT;
  return MAX(24, size * size / rail_height());
}
static int thumb_top(void) {
  return RAIL_TOP + settings_offset *
                        (H - RAIL_TOP - RAIL_FOOT - rail_thumb()) /
                        MAX(1, sidebar_bottom());
}
static void software_menu(void) {
  int height = H - RAIL_TOP - RAIL_FOOT;
  int y = RAIL_TOP + selected_position() - settings_offset;
  cairo_save(g);
  cairo_rectangle(g, RAIL_LEFT, RAIL_TOP, rail.w, height);
  cairo_clip(g);
  cairo_set_source_surface(g, rail.image, RAIL_LEFT,
                           RAIL_TOP - settings_offset);
  cairo_rectangle(g, RAIL_LEFT, RAIL_TOP, rail.w,
                  MIN(height, rail_height() - settings_offset));
  cairo_fill(g);
  if (y + 52 > RAIL_TOP && y < H - RAIL_FOOT) {
    cairo_set_source_surface(g, rail.image, RAIL_LEFT, y - rail_height() - 2);
    cairo_rectangle(g, RAIL_LEFT, y + 2, rail.w, 48);
    cairo_fill(g);
  }
  if (sidebar_bottom())
    box(side_width() - 10, thumb_top(), 2.5, rail_thumb(), 1.25, MUTED, .33);
  cairo_restore(g);
}
static void settings_sidebar(void) {
  int side = side_width();
  box(12, 11, side - 14, H - 27, 29, rail_color(), 1);
  txt(32, 52, 30, 730, INK, L, side - 56, "Settings");
  box(26, 90, side - 42, 44, 22, dark ? 0x333335 : 0xeeeef2, 1);
  ring(48, 110, 7.3, 1.9, 1, lettering(MUTED), 1);
  line(53, 116, 59, 122, 2, lettering(MUTED), 1);
  txt(71, 112, 17, 440, MUTED, L, side - 96, "Search");
  prepare_rail();
  menu_targets();
  software_menu();
  for (int i = 0; i < 2; i++) {
    double x = side * (i ? .66 : .34), y = H - 31, sign = i ? 1 : -1;
    line(x - 5, y - sign * 2, x, y + sign * 2, 1.9, lettering(MUTED), .84);
    line(x, y + sign * 2, x + 5, y - sign * 2, 1.9, lettering(MUTED), .84);
  }
}
static void start_rail(double y, int64_t now) {
  settings_origin = settings_offset;
  settings_drag = false;
  rail.coasting = 0;
  rail.last = now;
  rail.previous = y;
  rail.speed = 0;
}
static void move_rail(double y, int64_t now) {
  double dt = CLAMP(now - rail.last, 5, 90);
  double current = CLAMP((rail.previous - y) / dt, -3.2, 3.2);
  rail.speed = rail.speed * .36 + current * .64;
  rail.last = now;
  rail.previous = y;
  pressed = -1;
  settings_drag = true;
  scroll_settings(settings_origin + round(press_y - y));
  rail.only = true;
}
static void end_rail(bool cancel, int64_t now) {
  settings_drag = false;
  if (!cancel && !reduce && now - rail.last < 95 && fabs(rail.speed) > .105) {
    rail.coasting = now;
    rail.origin = settings_offset;
  } else
    rail.coasting = 0;
  rail.only = true;
  dirty = true;
}
static void advance_rail(int64_t now) {
  if (!rail.coasting)
    return;
  if (page != SETTINGS || edit || locked || covered) {
    rail.coasting = 0;
    return;
  }
  int64_t elapsed = MAX(0, now - rail.coasting);
  double decay = exp(-elapsed / 215.);
  double dest = rail.origin + rail.speed * 215 * (1. - decay);
  if (fabs(rail.speed) * decay < .038 || dest < 0 || dest > sidebar_bottom())
    rail.coasting = 0;
  scroll_settings(round(dest));
  rail.only = true;
}
static void hint(double x, double y, double w, const char *s) {
  txt(x + 6, y, 14.3, 490, MUTED, L, w - 11, s);
}
static void group_row(int x, int y, int w, int id, const char *title,
                      const char *value, int pos, int count) {
  box(x, y, w, 55, 16, WHITE, 1);
  if (pos)
    box(x, y, w, 25, 0, WHITE, 1);
  if (pos + 1 < count)
    box(x, y + 30, w, 25, 0, WHITE, 1);
  if (pos)
    line(x + 18, y, x + w, y, 1, lettering(MUTED), .20);
  if (id)
    chevron(x + w - 23, y + 28, 1, lettering(MUTED));
  int end = x + w - (id ? 45 : 18);
  txt(x + 18, y + 28, 17, 490, INK, L, *value ? w * .47 : w - 71, title);
  txt(end, y + 28, 16, 475, MUTED, R, w * .45, value);
  if (id)
    hit(id, x, y, w, 55);
}
#include "pressure-settings.h"
static void section_header(int x, int w) {
  const char *title = "Settings";
  for (int i = 0; i < COUNT(topics); i++)
    if (topics[i].id == section) {
      title = topics[i].title;
      break;
    }
  txt(x + 5, 69, 30, 705, INK, L, w - 6, title);
  box(W / 2 - 70, H - 14, 140, 5, 3, lettering(INK), .77);
  hit(HOME, W / 2 - 100, H - 30, 200, 30);
}
static void wallpaper_thumb(int x, int y, int w, int h, int id, bool night) {
  cairo_save(g);
  path(x, y, w, h, 17);
  cairo_clip(g);
  cairo_translate(g, x, y);
  wallpaper_paint(g, w, h, id, night, dim);
  cairo_restore(g);
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 4; j++) {
      int a = MIN(w / 7, h / 7);
      box(x + w * .19 + j * .20 * w - a * .5,
          y + h * .18 + i * h * .21 - a * .5, a, a, a * .24,
          night ? 0x26262a : 0xfefefe, .81);
    }
  box(x + w * .09, y + h * .78, w * .82, h * .156, h * .07, 0xfafaff, .49);
}
static void appearance_select(int x, int y, int w) {
  int gap = 11, step = (w + gap) / 3;
  const char *modes[] = {"Light", "Dark", "Automatic"};
  for (int i = 0; i < 3; i++) {
    int u = x + i * step;
    box(u, y, step - gap, 150, 20, WHITE, 1);
    int dx = u + (step - gap) / 2, ww = MIN(99, step - 34);
    wallpaper_thumb(dx - ww / 2, y + 12, ww, 91, wallpaper, i == 1);
    if (i == 2) {
      cairo_save(g);
      cairo_rectangle(g, dx, y + 4, ww / 2 + 2, 100);
      cairo_clip(g);
      wallpaper_thumb(dx - ww / 2, y + 12, ww, 91, wallpaper, true);
      cairo_restore(g);
    }
    if (i == appearance) {
      path(u + 1.5, y + 1.5, step - gap - 3, 147, 19);
      src(lettering(BLUE), 1);
      cairo_set_line_width(g, 2.5);
      cairo_stroke(g);
    }
    txt(dx, y + 125, 16, appearance == i ? 640 : 490,
        appearance == i ? BLUE : INK, C, step - 24, modes[i]);
    hit(MODE_LIGHT + i, u, y, step - gap, 150);
  }
}
static void schedule_picker(int x, int y, int w, int hour, const char *name,
                            int less, int more) {
  box(x, y, w, 60, 16, WHITE, 1);
  txt(x + 18, y + 30, 17, 510, INK, L, w - 215, name);
  button(less, x + w - 200, y + 7, 46, 46, BG, BLUE, "−");
  txt(x + w - 111, y + 30, 17, 620, INK, C, 74, fmt("%02d:00", hour));
  button(more, x + w - 69, y + 7, 46, 46, BG, BLUE, "+");
}
