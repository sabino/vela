// Vela. One event-driven Wayland client, no application runtime.
#define _GNU_SOURCE
#include "foreign.h"
#include "layer-shell.h"
#include "paint.h"
#include "residency.h"
#include "home-button.h"
#include <errno.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <wayland-client.h>
#include <xkbcommon/xkbcommon.h>

#define TOUCH_LIMIT 10
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define BL "/sys/class/backlight/apple-pmu-wled/"
#define BAT "/sys/class/power_supply/battery/"
#define LOCK "/run/cascadia-screen-locked"
#define CONFIG "/etc/cascadia"
#define VELA_SERIES "1.7"
#define VELA_VERSION VELA_SERIES ".0"
#define WHITE 0xffffff
#define INK 0x151518
#define MUTED 0x67676e
#define BLUE 0x007aff
#define GREEN 0x34c759
#define BG 0xf2f2f7
#define GOLD 0xd28a04
#define R 2
#define C 1
#define L 0
typedef unsigned Color;
enum {
  HOME,
  CALENDAR,
  CLOCK,
  NOTES,
  CALC,
  STORE,
  SETTINGS,
  CONTROL,
  LIBRARY,
  FILES,
  TERMINAL,
  CODEX,
  SEARCH,
  CONVERT,
  SKETCH,
  FOCUS,
  PAIRS,
  GLOW,
  TRIO,
  WEB,
  WIFI,
  BT,
  CAMERA,
  PHOTOS,
  MAGNIFIER,
  REMINDERS,
  CONTACTS,
  JOURNAL,
  MUSIC,
  MEMOS,
  BOOKS,
  WEATHER,
  FREEFORM,
  GAMES,
  TIPS,
  SHORTCUTS,
  MAPS,
  TASKS,
  OPALINE,
  BATTERY,
  DISPLAY,
  PADLOCK,
  INFO,
  APPS,
  BACK,
  ACT = 100,
  LOCK_NOW,
  KBD,
  ROTATE,
  BRIGHT,
  UP,
  DOWN,
  TODAY,
  TIMER,
  RESET,
  CODERUN,
  RESUME,
  LOGIN,
  PROJECT,
  CHECK,
  SIGNOUT,
  NAME,
  SAVE,
  CANCEL,
  DOUBLETAP,
  REDUCED,
  DARK,
  THEME,
  DESKTOP,
  NORMAL,
  CUSTOM_AUTO,
  CUSTOM_SLEEP,
  CHANGE,
  APPTAB,
  GAMETAB,
  POWER_OFF,
  PREVIEW_MOTION,
  STYLE = 160,
  KEY = 200,
  OPTION = 300,
  AUTO = 350,
  SLEEP = 400,
  PRICE = 450,
  REMOVE = 460,
  EDIT = 500,
  DAY = 600,
  BROWSE = 800
};
static const char *names[] = {
    "Home",      "Calendar",    "Clock",        "Notes",       "Calculator",
    "App Store", "Settings",    "Controls",     "App Library", "Files",
    "Terminal",  "Codex",       "Search",       "Convert",     "Sketch",
    "Focus",     "Pairs",       "Glow",         "Trio",        "Browser",
    "Wi-Fi",     "Bluetooth",   "Camera",       "Photos",      "Magnifier",
    "Reminders", "Contacts",    "Journal",      "Music",       "Voice Memos",
    "Books",     "Weather",     "Freeform",     "Games",       "Tips",
    "Shortcuts", "Maps",        "Task Manager", "YouTube",     "Battery",
    "Display",   "Lock Screen", "About",        "Apps",        "Back"};
static const char *ids[] = {
    "home",      "calendar",  "clock",    "notes",   "calculator",
    "store",     "settings",  "controls", "library", "files",
    "terminal",  "codex",     "search",   "convert", "sketch",
    "focus",     "pairs",     "glow",     "trio",    "browser",
    "wifi",      "bluetooth", "camera",   "photos",  "magnifier",
    "reminders", "contacts",  "journal",  "music",   "memos",
    "books",     "weather",   "freeform", "games",   "tips",
    "shortcuts", "maps",      "tasks",    "opaline"};
static const Color colors[] = {
    0x225ae3, 0xf63856, 0x272935, 0xe6aa16, 0xff9100, 0x0079fb, 0x818a9d,
    0x2f295d, 0x897cfa, 0x3692fe, 0x17191f, 0x101426, 0x3674ec, 0x14b28a,
    0xe94b65, 0xff7245, 0x4142c9, 0x095659, 0xe0258a, 0x1786ff, 0x137ffe,
    BLUE,     0x8997a4, 0xff5c64, 0x3f434d, 0x0092ff, 0x92949a, 0xa33ed8,
    0xfa3753, 0xfe4145, 0xff8a20, 0x2094fa, 0x478bff, 0xf43363, 0xffbc20,
    0x682aa3, 0x42ba68, 0x058d87, 0xf12243, 0x23b763, 0x3b8afe, 0x11a399,
    0x858da1, 0x5862ef, BLUE};
enum { LOCATION = 8500 };
enum {
  GENERAL = 5000,
  HOME_SETTINGS,
  ACCESSIBILITY,
  KEYBOARD,
  TIME_DATE,
  WALLPAPER,
  PRIVACY,
  BAR_SETTINGS,
  SEARCH_SETTINGS,
  SOUNDS,
  APPLICATIONS,
  STORAGE,
  CONTROL_SETTINGS,
  CAMERA_SETTINGS,
  CALENDAR_SETTINGS,
  DEVELOPER,
  SERVICES,
  SETTINGS_END,
  SCROLL_EARLIER,
  SCROLL_LATER,
  LAYOUT_CONFIRM,
  LAYOUT_CANCEL,
  APP_PREV,
  APP_NEXT,
  OPEN_ACCOUNT,
  OPEN_MODEL,
  GO_SETUP,
  GO_SYSTEM,
  CAMERA_APP,
  NOTE_APP,
  CONTROL_RESET,
  JUMP_CLOCK,
  JUMP_HOME,
  MIC_ACCESS,
  KEY_POPOUTS,
  DIRECT_ACCESS,
  ENABLE_DIRECT,
  CANCEL_DIRECT
};
enum {
  LENS = 4100,
  SHUTTER,
  VIEW_PHOTOS,
  ZOOM,
  GRID_LINES,
  ROTATE_LENS,
  CAM_START,
  TIMER_MODE,
  PHOTO_MODE,
  VIDEO_MODE,
  LIBRARY_ALL,
  LIBRARY_FAV,
  LIBRARY_TRASH,
  PICTURE_NEXT,
  PICTURE_PREV,
  PICTURE_BACK,
  PICTURE_TRASH,
  PICTURE_FAV,
  PICTURE_RESTORE,
  PICTURE_ROTATE,
  PICTURE_ZOOM,
  PICTURE_PLAY,
  PICTURE_INFO,
  CAMERA_PERMISSION,
  CAMERA_MIRROR,
  CAMERA_AUTO_RATE,
  CAMERA_BOOST,
  VIDEO_RATE,
  PICTURE_RETRY,
  PICTURE_FULL,
  PICTURE_DISMISS,
  CAMERA_RETURN,
  ZOOM_1,
  ZOOM_2,
  ZOOM_4,
  PICTURE_ITEM = 4150
};
struct Hit {
  int id;
  double x, y, w, h;
};
static struct Hit hits[180];
static double press_x, press_y;
static int nh, pressed = -1, key_focus = -1;
static bool dirty = true, live = true, offline, locked, covered;
static char motion_renderer[80];
_Static_assert(COUNT(names) == COUNT(colors), "Every surface needs a color");
_Static_assert(COUNT(ids) == BATTERY,
               "Launch names align with the built-in IDs");
_Static_assert(OPTION + APPS < AUTO,
               "Settings IDs must not overlap timer controls");
static int panel, layout_generation, widget_generation;
static bool notes_stale = true;
static struct {
  bool disabled, grid, mirror, boost, auto_rate, fast;
} camera_prefs;
static bool mic_disabled, key_popouts = true, direct_access;
static bool private_web_entry;
static int W, H, page = HOME, section = GENERAL, capacity, bright, blmax,
                 auto_sec, sleep_sec, mode, edit, month_delta, selected, book;
static bool charging, connected, rot, dtw, dim, reduce, catacomb, installed[6],
    codex_ok, logged_in;
static int64_t toast_until, watch_at, elapsed;
static char notice[192], owner[200], input[4097], notes[32][4097], when[64],
    day[32], mon[48], status[48], b[256];
static unsigned char note_flags[COUNT(notes)];
static const char *config = CONFIG;
static struct tm tm;
#include "appearance.h"
static cairo_t *g;
static PangoLayout *layout;
static PangoFontDescription *font;
static int64_t ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static void message(const char *s) {
  g_strlcpy(notice, s, sizeof notice);
  toast_until = ms() + 2400;
  dirty = true;
}
static const char *fmt(const char *f, ...) G_GNUC_PRINTF(1, 2);
static const char *fmt(const char *f, ...) {
  va_list args;
  va_start(args, f);
  vsnprintf(b, sizeof b, f, args);
  va_end(args);
  return b;
}
#include "preference-store.h"
static void load(const char *file, char *s, int len, const char *fallback) {
  if ((queued_prefs.count || current_prefs.count) && read_queued(file, s, len))
    return;
  int fd = open(file, O_RDONLY | O_CLOEXEC);
  ssize_t n = fd < 0 ? -1 : read(fd, s, len - 1);
  if (fd >= 0)
    close(fd);
  if (n < 0) {
    g_strlcpy(s, fallback, len);
    return;
  }
  s[n] = 0;
  if (n && s[n - 1] == '\n')
    s[--n] = 0;
  if (!g_utf8_validate(s, -1, NULL))
    g_strlcpy(s, fallback, len);
}
static const char *pref(const char *k) {
  static char path[512];
  snprintf(path, sizeof path, "%s/%s", config, k);
  return path;
}
static bool store(const char *k, const char *s) {
  if (!offline && visual_preference(k) && queue_preference(pref(k), s))
    return true;
  if (offline && !strcmp(config, CONFIG))
    return false;
  if (g_mkdir_with_parents(config, 0755))
    return false;
  GError *err = NULL;
  char *line = g_strconcat(s, "\n", NULL);
  bool ok = g_file_set_contents_full(
      pref(k), line, -1,
      G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, &err);
  g_clear_error(&err);
  g_free(line);
  if (!ok)
    message("Could not save. Check free space.");
  return ok;
}
static int num(const char *path, int alt) {
  char s[48];
  load(path, s, sizeof s, "");
  return *s ? atoi(s) : alt;
}
static void load_registry(void);
static void prefs(void) {
  load_registry();
  load(pref("lock-screen-name"), owner, sizeof owner, "Vela");
  auto_sec = CLAMP(num(pref("lock-timeout-seconds"), 30), 10, 3600);
  sleep_sec = CLAMP(num(pref("lock-screen-timeout-seconds"), 10), 3, 300);
  dtw = num(pref("double-tap-wake"), 1) != 0;
  low_power = num(pref("low-power"), 0) != 0;
  reduce = low_power || num(pref("reduce-motion"), 0) != 0;
  dim = num(pref("dim-wallpaper"), 0) != 0;
  appearance = CLAMP(num(pref("appearance"), 0), 0, 2);
  key_theme = CLAMP(num(pref("keyboard-theme"), 0), 0, 2);
  icon_mode = CLAMP(num(pref("icon-style"), 0), 0, 4);
  tint_index = CLAMP(num(pref("icon-tint"), 0), 0, 7);
  wallpaper = CLAMP(num(pref("wallpaper"), 1), 0, 3);
  hold_speed = CLAMP(num(pref("touch-duration"), 1), 0, 2);
  dark_from = CLAMP(num(pref("dark-from"), 19), 0, 23);
  dark_until = CLAMP(num(pref("dark-until"), 7), 0, 23);
  big_icons = num(pref("large-icons"), 0) != 0;
  bold_type = num(pref("bold-text"), 0) != 0;
  contrast = num(pref("increase-contrast"), 0) != 0;
  opaque_glass = num(pref("reduce-transparency"), 0) != 0;
  twelve_hour = num(pref("twelve-hour"), 0) != 0;
  show_percent = num(pref("battery-percent"), 1) != 0;
  show_date = num(pref("bar-date"), 1) != 0;
  compact_bar = num(pref("compact-bar"), 0) != 0;
  bar_metrics = num(pref("bar-metrics"), 15) & 15;
  private_notes = num(pref("exclude-notes"), 0) != 0;
  hide_apps = num(pref("exclude-apps"), 0) != 0;
  no_search_gesture = num(pref("disable-pull-search"), 0) != 0;
  no_edge_gesture = num(pref("disable-pull-controls"), 0) != 0;
  hide_search = num(pref("hide-search"), 0) != 0;
  monday_start = num(pref("monday-start"), 0) != 0;
  large_type = num(pref("larger-text"), 0) != 0;
  mic_disabled = num(pref("mic-disabled"), 0) != 0;
  camera_prefs.disabled = num(pref("camera-disabled"), 0);
  camera_prefs.grid = num(pref("camera-grid"), 0);
  camera_prefs.mirror = num(pref("camera-mirror"), 0);
  camera_prefs.boost = !num(pref("camera-raw-audio"), 0);
  camera_prefs.auto_rate = num(pref("camera-auto-rate"), 0);
  camera_prefs.fast = num(pref("camera-fps"), 15) == 30;
  key_popouts = num(pref("key-popouts"), 1) != 0;
  direct_access = num(pref("codex-direct"), 0) == 1;
  no_hints = num(pref("hide-key-hints"), 0) != 0;
  portuguese = num(pref("keyboard-pt"), 0) != 0;
  update_colors();
  mode = CLAMP(num(pref("lock-design"), 0), 0, 2);
  char tmp[32];
  load(pref("desktop-session"), tmp, sizeof tmp, "labwc");
  catacomb = !strcmp(tmp, "catacomb");
  static char previous_notes[512];
  if (notes_stale || strcmp(previous_notes, config)) {
    notes_stale = false;
    g_strlcpy(previous_notes, config, sizeof previous_notes);
    ++widget_generation;
    char flags[COUNT(notes) + 3] = {0};
    load(pref("note-state"), flags, sizeof flags, "");
    for (int j = 0; j < COUNT(notes); j++) {
      load(pref(fmt("mini-note-%d", j)), notes[j], sizeof notes[j], "");
      note_flags[j] =
          *notes[j] && flags[j] >= '0' && flags[j] <= '3' ? flags[j] - '0' : 0;
    }
  }
  for (int j = 0; j < 6; j++)
    installed[j] = !access(pref(fmt("mini-apps/%s", ids[CONVERT + j])), R_OK);
}
static void tick_time(void) {
  time_t now = time(NULL);
  localtime_r(&now, &tm);
  update_colors();
  strftime(when, sizeof when, twelve_hour ? "%I:%M" : "%H:%M", &tm);
  if (twelve_hour && *when == '0')
    memmove(when, when + 1, strlen(when));
  strftime(day, sizeof day, "%A", &tm);
  strftime(mon, sizeof mon, "%B", &tm);
}
static void refresh_account(void) {
  codex_ok = !access("/usr/local/bin/codex", X_OK);
  logged_in = !access("/home/mini/.codex/auth.json", R_OK);
}
static void tick(void) {
  tick_time();
  static int64_t last_battery;
  int64_t now_ms = ms();
  if (!last_battery || now_ms - last_battery >= 9000 || capacity < 0) {
    last_battery = now_ms;
    int level = num(BAT "capacity", -1);
    capacity = CLAMP(level, -1, 100);
    load(BAT "status", status, sizeof status, "Unknown");
    charging = !strcmp(status, "Charging");
  }
  blmax = MAX(1, num(BL "max_brightness", 2047));
  bright = num(BL "brightness", 0);
  connected = num("/sys/class/net/wlan0/carrier", 0) == 1;
  rot = !access("/run/rotation-lock", F_OK);
}
static const char *pct(void) {
  return capacity < 0 ? "—" : fmt("%d%%", capacity);
}
static void src(Color c, double a) {
  cairo_set_source_rgba(g, ((c >> 16) & 255) / 255., ((c >> 8) & 255) / 255.,
                        (c & 255) / 255., a);
}
static void path(double x, double y, double w, double h, double r) {
  r = MIN(r, MIN(w, h) / 2);
  cairo_new_sub_path(g);
  cairo_arc(g, x + w - r, y + r, r, -M_PI_2, 0);
  cairo_arc(g, x + w - r, y + h - r, r, 0, M_PI_2);
  cairo_arc(g, x + r, y + h - r, r, M_PI_2, M_PI);
  cairo_arc(g, x + r, y + r, r, M_PI, 3 * M_PI_2);
  cairo_close_path(g);
}
static void box(double x, double y, double w, double h, double r, Color c,
                double a) {
  path(x, y, w, h, r);
  src(paper(c), a);
  cairo_fill(g);
}
static void line(double x, double y, double u, double v, double w, Color c,
                 double a) {
  cairo_move_to(g, x, y);
  cairo_line_to(g, u, v);
  src(c, a);
  cairo_set_line_width(g, w);
  cairo_stroke(g);
}
static void dot(double x, double y, double r, Color c, double a) {
  cairo_new_sub_path(g);
  cairo_arc(g, x, y, r, 0, 2 * M_PI);
  src(c, a);
  cairo_fill(g);
}
static void ring(double x, double y, double r, double thick, double t, Color c,
                 double a) {
  cairo_new_sub_path(g);
  cairo_arc(g, x, y, r, -M_PI_2, -M_PI_2 + 2 * M_PI * t);
  src(c, a);
  cairo_set_line_width(g, thick);
  cairo_stroke(g);
}
static void stop(cairo_pattern_t *p, double t, Color c, double a) {
  cairo_pattern_add_color_stop_rgba(p, t, ((c >> 16) & 255) / 255.,
                                    ((c >> 8) & 255) / 255., (c & 255) / 255.,
                                    a);
}
static void grad(double x, double y, double w, double h, double r, Color c,
                 Color d) {
  cairo_pattern_t *p = cairo_pattern_create_linear(x, y, x + w * .24, y + h);
  stop(p, 0, c, 1);
  stop(p, 1, d, 1);
  path(x, y, w, h, r);
  cairo_set_source(g, p);
  cairo_fill(g);
  cairo_pattern_destroy(p);
}
static void glass(double x, double y, double w, double h, double r,
                  double light) {
  if (opaque_glass) {
    box(x, y, w, h, r, dark ? 0x25252a : 0x42546b, 1);
    return;
  }
  box(x, y + 4, w, h, r, 0x0c0c37, .12);
  box(x, y, w, h, r, 0x191745, .22);
  cairo_pattern_t *p = cairo_pattern_create_linear(x, y, x + w * .2, y + h);
  stop(p, 0, WHITE, light);
  stop(p, .56, WHITE, light * .42);
  stop(p, 1, WHITE, light * .68);
  path(x + .5, y + .5, w - 1, h - 1, r);
  cairo_set_source(g, p);
  cairo_fill_preserve(g);
  cairo_pattern_destroy(p);
  src(WHITE, .38);
  cairo_set_line_width(g, 1);
  cairo_stroke(g);
}
static void txt(double x, double y, double size, int weight, Color c, int align,
                double max, const char *s) {
  if (!fixed_art && !key_paint) {
    if (large_type && size >= 14 && size < 22)
      size += 1.5;
    if (bold_type)
      weight = MIN(790, weight + 100);
  }
  // Each variable font instance is costly on the A5. Share body sizes
  // and weights across the shell while retaining large display typography.
  if (!key_paint && size <= 36) {
    weight = weight > 645 ? 700 : weight >= 570 ? 600 : 500;
    if (size >= 15.5 && size <= 19)
      size = large_type && !fixed_art ? 19 : 17;
    else if (size >= 13 && size < 15.5)
      size = 14;
    else if (size > 19 && size <= 23)
      size = 21;
    else if (size >= 27 && size <= 32)
      size = 30;
  }
  pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
  if (layer_paint && !key_paint)
    weight = weight < 570 ? 520 : 610;
  pango_font_description_set_weight(font, (PangoWeight)weight);
  pango_layout_set_font_description(layout, font);
  pango_layout_set_width(layout, -1);
  pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_NONE);
  pango_layout_set_text(layout, s, -1);
  int w, h;
  pango_layout_get_pixel_size(layout, &w, &h);
  if (max > 0 && w > max) {
    pango_layout_set_width(layout, max * PANGO_SCALE);
    pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    pango_layout_get_pixel_size(layout, &w, &h);
  }
  cairo_move_to(g, round(x - align * w * .5), round(y - h * .5));
  src(lettering(c), 1);
  pango_cairo_show_layout(g, layout);
}
static void hit(int id, double x, double y, double w, double h) {
  if (nh < COUNT(hits))
    hits[nh++] = (struct Hit){id, x, y, w, h};
}
static int at(double x, double y) {
  for (int i = nh - 1; i >= 0; i--) {
    struct Hit a = hits[i];
    if (x >= a.x && y >= a.y && x < a.x + a.w && y < a.y + a.h)
      return a.id;
  }
  return -1;
}
static void button(int id, double x, double y, double w, double h, Color fill,
                   Color c, const char *s) {
  box(x, y, w, h, h * .5, fill, 1);
  txt(x + w / 2, y + h / 2, 16, 620, c, C, w - 12, s);
  hit(id, x, y, w, h);
}
static void chevron(double x, double y, int sign, Color c) {
  line(x - 3 * sign, y - 6, x + 3 * sign, y, 2.4, c, 1);
  line(x + 3 * sign, y, x - 3 * sign, y + 6, 2.4, c, 1);
}
static void header(const char *label, Color bg, Color ink) {
  box(0, 0, W, H, 0, bg, 1);
  txt(W / 2., 39, 21, 700, ink, C, W - 295, label);
  if (edit)
    return;
  box(W / 2. - 71, H - 14, 142, 5, 3, ink == WHITE ? 0xfefefe : lettering(ink),
      .76);
  hit(HOME, W / 2. - 120, H - 33, 240, 33);
}
static void toggle(int id, int x, int y, bool on) {
  box(x - 54, y - 16, 54, 32, 16, on ? GREEN : 0xc9cdd6, 1);
  dot(x - 54 + (on ? 38 : 16), y + 1, 14, 0x000000, .09);
  dot(x - 54 + (on ? 38 : 16), y, 13.5, WHITE, 1);
  hit(id, x - 72, y - 25, 88, 50);
}
#include "scroll-list.h"
#include "addin.h"
#include "calculator.h"
static char draft[4097];
static void icon(int, double, double, double);
static void action(int);
static bool weather_search_name(const char *name);
#include "edit.h"
#include "shelf.h"
static bool codex_media_busy(void);
static bool session_lock(void);
static bool begin_external(const char *);
static void clear_launch(const char *key);
static void go(int);
static void forget_touches(void);
#include "assistant.h"
#include "catalog.h"
#include "forecast.h"
static bool weather_search_name(const char *name) {
  return weather_search(name, NULL);
}
#include "icons.h"
#include "home.h"
static void services_view(int x, int w);
#include "settings.h"
#include "process-view.h"
#include "tools.h"
#include <dlfcn.h>
#include <limits.h>
#include <stddef.h>
static void *plugins[6];
#include "store.h"
static bool refreshing;
static const char *package(int i) {
  return pref(fmt("mini-apps/%s", ids[CONVERT + i]));
}
static bool extra(int i, int id, double x, double y) {
  if (i < 0 || i >= 6 || !installed[i])
    return false;
  if (!plugins[i] && trusted_path(package(i), i))
    plugins[i] = dlopen(package(i), RTLD_NOW | RTLD_LOCAL);
  App app = plugins[i] ? (App)dlsym(plugins[i], "run") : NULL;
  if (!app) {
    message("Cannot open app. Reinstall it in App Store.");
    page = STORE;
    return false;
  }
  Mini a = {W, H, ms(), NULL, txt, button, box, line, dot, ring, hit, message};
  return app(&a, id, x, y);
}
static void get_app(int i, bool remove) {
  if (i < 0 || i > 5)
    return;
  if (!strcmp(config, CONFIG) && offline)
    return;
  if (transfer >= 0) {
    message("An installation is in progress.");
    return;
  }
  if (remove) {
    if (pending_remove != i) {
      pending_remove = i;
      return;
    }
    if (unlink(package(i))) {
      message("Could not remove app.");
      return;
    }
    if (plugins[i]) {
      dlclose(plugins[i]);
      plugins[i] = NULL;
    }
    pending_remove = -1;
    message("App removed.");
  } else if (installed[i]) {
    go(CONVERT + i);
    return;
  } else {
    transfer = i;
    if (offline || !connected || i < 3) {
      finish_get();
    } else {
      message("Contacting Vela Store…");
      g_thread_unref(
          g_thread_new("vela-store", fetch_package, GINT_TO_POINTER(i)));
    }
  }
  prefs();
}
static bool launcher_texture_mode;
static char **application_environment(void) {
  char **env = g_get_environ();
  if (launcher_texture_mode)
    env = g_environ_unsetenv(env, "SGX_LINEAR_TEX");
  return g_environ_setenv(env, "VELA_DARK", dark ? "1" : "0", true);
}
#include "app-jobs.h"
static void flip_switch(const char *key, bool val) {
  if (store(key, val ? "0" : "1"))
    prefs();
}
static void set_brightness(double px) {
  for (int i = 0; i < nh; i++)
    if (hits[i].id == BRIGHT) {
      int z = CLAMP((int)(blmax * (px - hits[i].x) / hits[i].w),
                    MAX(1, blmax / 32), blmax);
      if (offline) {
        bright = z;
        return;
      }
      int fd = open(BL "brightness", O_WRONLY | O_CLOEXEC);
      if (fd >= 0 && dprintf(fd, "%d\n", z) > 0)
        bright = z;
      else
        message("Brightness control unavailable.");
      if (fd >= 0) {
        close(fd);
      }
      return;
    }
}
static bool show_browser(void);
static void open_browser(const char *mode) {
  if (offline)
    return;
  if (show_browser()) {
    if (mode)
      launch("vela-web", mode);
    return;
  }
  if (!begin_external("browser"))
    return;
  launch("vela-web", mode);
  if (!client_for("browser"))
    clear_launch("browser");
}
#include "chat.h"
#include "media.h"
static bool codex_media_busy(void) {
  if (movie || finishing)
    return true;
  for (int i = 0; i < COUNT(stills); ++i)
    if (stills[i])
      return true;
  return false;
}
#include "sound.h"
#include "documents.h"
#include "weather-view.h"
#include "canvas.h"
static void resume_game(const char *key);
static bool game_paused(const char *key);
#include "switcher.h"
#include "background.h"
static int game_page, shortcut_edit = -1;
static bool recorder_in_use(void) { return audio.recording || cam.active; }
static void note_launch(int id);
// Preserve unfinished editors when the user locks, switches apps or uses Home.
// Passwords and searches are never stored as tasks.
static struct paused_editor {
  char *text;
  int kind, cursor, index, day, month;
} paused[COUNT(ids)];
static void park_editor(void) {
  if (!edit)
    return;
  if (edit == CODEX) {
    g_strlcpy(draft, input, sizeof draft);
    cancel_edit();
    return;
  }
  if (edit != PASSWORD && edit != QUERY && page > HOME && page < COUNT(ids)) {
    struct paused_editor *d = paused + page;
    g_free(d->text);
    *d = (struct paused_editor){
        g_strdup(input), edit,
        note.cursor,     page == NOTES ? book : records.which,
        selected,        month_delta};
  }
  cancel_edit();
}
static void return_editor(int id) {
  if (id <= HOME || id >= COUNT(ids) || !paused[id].text)
    return;
  struct paused_editor *d = paused + id;
  if (id == NOTES)
    book = d->index;
  if (d->kind == RECORD_EDIT)
    records.which = d->index;
  if (d->kind == DAY_EVENT) {
    selected = d->day;
    month_delta = d->month;
  }
  edit = d->kind;
  g_strlcpy(input, d->text, sizeof input);
  note.cursor = CLAMP(d->cursor, 0, (int)strlen(input));
  g_clear_pointer(&d->text, g_free);
}
static int library_source, shelf_source;
static void go(int id) {
  forget_touches();
  list_reset();
  int source = page;
  int serial = covered ? foreground_serial() : 0;
  if (page == SWITCHER && id == SWITCHER && !serial) {
    dismiss_switcher();
    return;
  }
  if (page != id)
    finish_recent();
  if (id > HOME && id < COUNT(ids) && !registered(id))
    id = STORE;
  if (id == HOME || id == SWITCHER)
    park_editor();
  if (page == SWITCHER && id != SWITCHER) {
    leave_tasks();
    if (tasks.parked) {
      tasks.parked = false;
      page = tasks.origin;
      if (id == page && !tasks.origin_closed && !locked) {
        // No second view, reload or scroll reset when cancelling the grid.
        recent_visit(id);
        if (id == CAMERA || id == MAGNIFIER)
          camera_begin();
        return_editor(id);
        key_focus = -1;
        dirty = true;
        return;
      }
    }
  }
  if (id != CODEX) {
    clear_metrics();
    interrupt_audio();
  }
  if (!offline)
    tick_time();
  if (edit && !commit_edit())
    return;
  if (id == SWITCHER) {
    tasks.origin = source;
    tasks.origin_serial = serial;
    tasks.origin_closed = false;
    tasks.parked = !serial && source != HOME && source != SWITCHER;
    if (tasks.parked) {
      if (source == FREEFORM)
        finish_stroke(false);
      if (source == SETTINGS)
        drop_rail();
      if (source == MUSIC || source == MEMOS)
        sound_stop();
      if (source == CAMERA || source == MAGNIFIER)
        camera_end();
      if (source == PHOTOS)
        pause_movie();
      if (source == STORE)
        shop_clear();
      page = SWITCHER;
      leave_tasks();
      tasks.first = 0;
      rebuild_tasks();
      target_card(source, 0);
      key_focus = -1;
      dirty = true;
      return;
    }
  }
  if (id == LIBRARY && source != MY_APPS && source != LIBRARY)
    library_source = native_task(source) ? source : HOME;
  if (id == MY_APPS && source != MY_APPS)
    shelf_source = native_task(source) || source == LIBRARY ? source : HOME;
  if (id >= CONVERT && id <= TRIO && !installed[id - CONVERT])
    id = STORE;
  if (page == HOME) {
    if (id != HOME)
      note_launch(id);
    home_cancel();
  }
  if (page == SETTINGS && id != SETTINGS) {
    confirm_direct = false;
    drop_rail();
  }
  if (page == FREEFORM) {
    finish_stroke(false);
    free_board();
  }
  if (page == FILES || page == BOOKS)
    clear_files();
  if (page == MEMOS || page == MUSIC) {
    sound_stop();
    release_tracks();
  }
  if (page == CAMERA || page == MAGNIFIER || page == PHOTOS)
    leave_media();
  if (page == STORE && id != STORE)
    *notice = 0;
  if (page == STORE || id == STORE) {
    shop_clear();
    shop.drag = false;
    if (id == STORE)
      shop.offset = 0;
  }
  page = id;
  if (page == SWITCHER) {
    leave_tasks();
    tasks.first = 0;
    rebuild_tasks();
    if (source != SWITCHER || serial)
      target_card(source, serial);
  } else
    recent_visit(page);
  if (id == CAMERA || id == MAGNIFIER)
    media_enter(id);
  if (id == FILES || id == BOOKS) {
    files.place = id == BOOKS ? 6 : 0;
    files.depth = 0;
    browse_files();
  }
  if (id == FREEFORM)
    open_board(board.tab);
  if (id == GAMES)
    game_page = 0;
  if (id == SHORTCUTS)
    shortcut_edit = -1;
  if (id == MUSIC || id == MEMOS)
    refresh_tracks();
  if (id == REMINDERS || id == JOURNAL || id == CONTACTS)
    load_records(id);
  if (id == PHOTOS) {
    photos.from_camera = photos.open_latest = false;
    photos.offset = photos.scroll = photos.album = 0;
    scan_photos();
  }
  pending_remove = pending_desktop = -1;
  if ((id == HOME || id == LIBRARY || id == GAMES) && catalog_watch < 0 &&
      !offline)
    catalog_stale = true;
  if (id == LIBRARY && source != MY_APPS)
    library_page = 0;

  if (id == SETTINGS) {
    reveal_section(section);
    if (section == SOUNDS)
      volume = read_volume();
  }
  if (id == CALENDAR) {
    month_delta = 0;
    selected = tm.tm_mday;
  }
  return_editor(id);
  key_focus = -1;
  dirty = true;
}
static void preview_motion(void);
static void action(int id);
#include "dash.h"
#include "collections.h"
#include "frost.h"
static void action(int id) {
  dirty = true;
  if (id == SWITCHER) {
    go(SWITCHER);
    return;
  }
  if (monitor_action(id) || store_action(id))
    return;
  if (!panel && !edit && id > HOME && id < COUNT(ids) && !registered(id)) {
    go(STORE);
    shop_jump(id);
    return;
  }
  if (page == SWITCHER && id >= SWITCH_CLEAR) {
    switcher_action(id);
    return;
  }
  if (id == HOME && !panel) {
    if (page == HOME && !covered)
      home_shortcut(ms());
    else if (page == SWITCHER)
      dismiss_switcher();
    else if (page == LIBRARY)
      go(library_source);
    else if (page == MY_APPS)
      go(shelf_source);
    else
      go(HOME);
    return;
  }
  key_focus = -1;
  if (id >= WORLD_TIME && id < TIMER_PRESET + 5) {
    clock_action(id);
    return;
  }
  if (panel && panel_action(id))
    return;
  if (page == CODEX && device.key && !device.project && id != ALLOW_DEVICE &&
      id != DENY_DEVICE && id != HOME)
    return;
  if (id >= ICON_AUTO && id <= ICON_TINT) {
    if (store("icon-style", fmt("%d", id - ICON_AUTO)))
      prefs();
    return;
  }
  if (id == ICON_SIZE) {
    flip_switch("large-icons", big_icons);
    return;
  }
  if (id >= CHOOSE_TINT && id <= CHOOSE_TINT_END) {
    if (store("icon-tint", fmt("%d", id - CHOOSE_TINT)) &&
        store("icon-style", "4"))
      prefs();
    return;
  }
  if (page == HOME) {
    if (folder_action(id))
      return;
    if (id == ADD_WIDGET || id == CUSTOMIZE_HOME || id == CLOSE_GALLERY) {
      desk.arranging = true;
      desk.gallery = id == CLOSE_GALLERY ? 0 : id;
      desk.entrance = desk.settle = desk.drop = 0;
      return;
    }
    if (id >= WIDGET_EDIT && id < WIDGET_EDIT + WIDGET_COUNT) {
      desk.gallery = WIDGET + id - WIDGET_EDIT;
      return;
    }
    for (int op = WIDGET_ADD; op <= WIDGET_SIZE; op += 20) {
      if (id >= op && id < op + WIDGET_COUNT) {
        modify_widget(WIDGET + id - op, op);
        return;
      }
    }
    if (id >= NEXT_SHEET && id < NEXT_SHEET + MAX_PAGES) {
      turn_page(id - NEXT_SHEET, ms());
      return;
    }
    if (id == PAGE_ONE || id == PAGE_TWO) {
      turn_page(id - PAGE_ONE, ms());
      return;
    }
    if (!desk.arranging && !reduce &&
        (id == WEB || id == OPALINE || id == TERMINAL ||
         (id >= EXTERNAL && id < EXTERNAL + catalog_count))) {
      desk.launching = id;
      desk.pulse = ms();
    }
    if (id == FINISH_EDIT || (desk.arranging && id != HOME)) {
      home_cancel();
      return;
    }
  }
  if (is_widget(id)) {
    if (id == W_STORAGE) {
      section = STORAGE;
      go(SETTINGS);
      return;
    }
    if (id == W_CODEX) {
      int i = find_slot(id);
      bool talk = i >= 0 && press_x > slots[i].x + slots[i].w * .2 &&
                  press_y > slots[i].y + slots[i].h * .11;
      go(CODEX);
      if (!chat.task && !device.key)
        chat_action(talk ? RECORD_INFO : WRITE_CHAT);
      return;
    }
    action(widget_dest[id - WIDGET]);
    return;
  }
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count) {
    launch_entry(catalog[id - EXTERNAL].key);
    return;
  }
  if (page == WEATHER && !edit && id >= LOCATION && id < LOCATION_PICK + 6) {
    weather_action(id);
    return;
  }
  if (id == MY_APPS) {
    shelf_page = 0;
    go(MY_APPS);
    return;
  }
  if ((page == NOTES || writing_text()) && id >= NOTE_NEW && id < RECORD_EDIT) {
    if (id == NOTE_FIND) {
      show_panel(SEARCH, false);
      notes_search = true;
      build_index();
      return;
    }
    notebook_action(id);
    return;
  }
  if (!edit && id >= RECORD_EDIT && id <= ERASE_EVENT) {
    record_action(id);
    return;
  }
  if (page == FREEFORM && id >= STROKE && id < BOARD_TAB + 3) {
    board_action(id);
    return;
  }
  if ((page == TIPS || page == GAMES || page == SHORTCUTS) && id >= ADD_GAME &&
      id <= SHORTCUT_CLOSE) {
    collection_action(id);
    return;
  }
  if (page == CODEX && ((id >= NEW_CHAT && id < PICK_CHAT + 5) ||
                        (id >= MODEL_MENU && id < CHAT_MAX))) {
    chat_action(id);
    return;
  }
  if (page == SETTINGS && !edit) {
    if (id == SET_SEARCH) {
      show_panel(SEARCH, false);
      settings_search = true;
      build_index();
      return;
    }
    if (id == OPEN_MODEL || id == OPEN_ACCOUNT || id == GO_SETUP ||
        id == GO_SYSTEM) {
      go(CODEX);
      chat_action(id == OPEN_MODEL     ? MODEL_MENU
                  : id == OPEN_ACCOUNT ? SHOW_ACCOUNT
                  : id == GO_SETUP     ? SHOW_SETUP
                                       : START_BUILD);
      return;
    }
    if (id == REDUCED && low_power) {
      message("Turn off Low Power Mode first in Battery.");
      return;
    }
    if (preference_action(id))
      return;
  }
  if (page == SETTINGS && !edit && id >= RF_REFRESH &&
      id < RF_CHOOSE + RF_LIMIT) {
    rf_action(id);
    return;
  }
  if ((page == FILES || page == BOOKS) && id >= DOC_PLACE &&
      id < DOC_CHOOSE + 1024) {
    file_action(id);
    return;
  }
  if ((page == MUSIC || page == MEMOS) && id >= AUDIO_TOGGLE &&
      id < AUDIO_ITEM + 512) {
    sound_action(id);
    return;
  }
  if (id >= LENS && id < PICTURE_ITEM + 20) {
    media_action(id);
    return;
  }
  if (id == KBD && H < 680) {
    launch("mini-hide-keyboard", NULL);
    return;
  }
  if (id >= MODE_LIGHT && id <= KEYS_DARK) {
    bool keys = id >= KEYS_FOLLOW;
    if (store(keys ? "keyboard-theme" : "appearance",
              fmt("%d", id - (keys ? KEYS_FOLLOW : MODE_LIGHT))))
      prefs();
    return;
  }
  if (edit) {
    if (id >= EDIT && id < K_LAST)
      edit_key(id - EDIT);
    if (id == SAVE) {
      if (edit == PASSWORD)
        join_password();
      else
        commit_edit();
    }
    if (id == CANCEL)
      cancel_edit();
    if (id == HOME)
      go(HOME);
    return;
  }
  if (id < REMOVE || id >= REMOVE + 6)
    pending_remove = -1;
  if (id < 0)
    return;
  if (id >= OPTION && id <= OPTION + APPS) {
    settings_section(id - OPTION);
    return;
  }
  if (page == CALC && id >= SCI && id < SCI + 10) {
    scientific(id);
    return;
  }
  if (id >= KEY && id <= KEY + 18) {
    digit(id - KEY);
    return;
  }
  if (id >= DAY && id <= DAY + 31) {
    selected = id - DAY;
    return;
  }
  if (id >= BROWSE && id < BROWSE + COUNT(notes)) {
    select_note(id - BROWSE);
    return;
  }
  if (id >= PRICE && id < PRICE + 6) {
    get_app(id - PRICE, false);
    return;
  }
  if (id >= REMOVE && id < REMOVE + 6) {
    get_app(id - REMOVE, true);
    return;
  }
  if (id >= 920 && page >= CONVERT && page <= TRIO) {
    extra(page - CONVERT, id, 0, 0);
    return;
  }
  if (id >= STYLE && id < STYLE + 3) {
    if (store("lock-design", fmt("%d", id - STYLE)))
      prefs();
    return;
  }
  if ((id >= AUTO && id < AUTO + 6) || (id >= SLEEP && id < SLEEP + 6)) {
    bool first = id < SLEEP;
    if (store(first ? "lock-timeout-seconds" : "lock-screen-timeout-seconds",
              fmt("%d", first ? atimes[id - AUTO] : stimes[id - SLEEP]))) {
      prefs();
      int pid = num("/run/cascadia-idle-watch.pid", -1);
      if (first && !offline && pid > 1)
        kill(pid, SIGHUP);
    }
    return;
  }
  switch (id) {
  case PREVIEW_MOTION:
    preview_motion();
    break;
  case POWER_OFF:
    launch("shutdown-menu", NULL);
    break;
  case MAPS:
    open_browser("maps");
    break;
  case OPALINE:
    if (begin_external("opaline"))
      launch("vela-opaline", NULL);
    break;
  case WEB:
    open_browser(NULL);
    break;
  case FILES:
    go(FILES);
    break;
  case TERMINAL:
    if (begin_external("terminal"))
      launch("foot", NULL);
    break;
  case SEARCH:
  case CONTROL:
  case KBD:
    show_panel(id == KBD ? SYSTEM_KEYS : id, false);
    break;
  case WIFI:
  case BT:
    section = id;
    go(SETTINGS);
    rf_open(id == BT);
    break;
  case DISMISS:
    go(HOME);
    break;
  case ROTATE:
    launch("rotation-lock", "toggle");
    rot = !rot;
    break;
  case LOCK_NOW:
    launch("/usr/local/sbin/cascadia-idle-lock", "--lock");
    break;
  case CUSTOM_AUTO:
  case CUSTOM_SLEEP:
    edit = id;
    reset_keys();
    symbol = true;
    *input = 0;
    break;
  case NAME:
    start_edit();
    break;
  case DOUBLETAP:
    flip_switch("double-tap-wake", dtw);
    break;
  case DARK:
    flip_switch("dim-wallpaper", dim);
    break;
  case REDUCED:
    flip_switch("reduce-motion", reduce);
    break;
  case NORMAL:
  case DESKTOP:
    pending_desktop = (id == DESKTOP);
    break;
  case CHANGE:
    if (pending_desktop == 1 && !offline &&
        access("/usr/local/bin/desktop-catacomb", X_OK)) {
      message("Catacomb is unavailable.");
      break;
    }
    if (pending_desktop >= 0 &&
        store("desktop-session", pending_desktop ? "catacomb" : "labwc")) {
      prefs();
      message("Saved for next boot.");
    }
    pending_desktop = -1;
    break;
  case BATTERY:
    section = id;
    go(SETTINGS);
    break;
  case TIMER:
    if (watch_at) {
      elapsed += ms() - watch_at;
      watch_at = 0;
    } else
      watch_at = ms();
    break;
  case RESET:
    clock_app.lap_count = 0;
    elapsed = watch_at = 0;
    break;
  case UP:
  case DOWN:
    month_delta += id == UP ? 1 : -1;
    selected = 0;
    break;
  case TODAY:
    month_delta = 0;
    selected = tm.tm_mday;
    break;
  case SIGNOUT:
    if (logged_in)
      launch("mini-codex", "logout");
    break;
  case CODERUN:
  case LOGIN:
  case CHECK:
  case RESUME:
  case PROJECT:
    if (id == PROJECT) {
      go(FILES);
      return;
    }
    if (id != PROJECT && !codex_ok) {
      message("Install Codex CLI first.");
      break;
    }
    launch("mini-codex", id == CODERUN   ? "new"
                         : id == RESUME  ? "resume"
                         : id == LOGIN   ? "login"
                         : id == PROJECT ? "files"
                                         : "status");
    break;
  default:
    if (id >= 0 && id < COUNT(ids))
      go(id);
    break;
  }
}
static void draw_start(cairo_surface_t *surface) {
  if (!edit && key_cache.surface)
    clear_keyboard();
  g = cairo_create(surface);
  cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
  layout = pango_cairo_create_layout(g);
  font = pango_font_description_from_string("Inter");
  pango_layout_set_single_paragraph_mode(layout, true);
  nh = 0;
}
static void draw_end(void) {
  pango_font_description_free(font);
  g_object_unref(layout);
  cairo_destroy(g);
}
static void draw(cairo_surface_t *surface) {
  draw_start(surface);
  lists.count = 0;
  nh = 0;
  dirty = refreshing = false;
  if (panel || page == CONTROL || page == SEARCH) {
    int kind = panel ? panel : page;
    if (panel && page == HOME) {
      home_screen();
      nh = 0;
    } else
      silk(g, W, H, .18);
    backdrop(g, W, H, kind);
    layer_paint = true;
    if (kind == CONTROL)
      control();
    if (kind == SEARCH)
      spotlight();
    if (kind != CONTROL && !hide_keys)
      keypad();
    layer_paint = false;
  } else if (H < 680) {
    silk(g, W, H, .4);
    txt(W / 2., H / 2. - 51, 26, 620, WHITE, C, W - 50, "Cascadia");
    button(KBD, W / 2. - 121, H / 2., 242, 55, WHITE, BLUE, "Hide keyboard");
  } else if (edit == CODEX)
    chat_view();
  else if (edit == PASSWORD)
    password_screen();
  else if (edit)
    editor();
  else
    switch (page) {
    case TASKS:
      process_view();
      break;
    case SWITCHER:
      switcher_view();
      break;
    case HOME:
      home_screen();
      break;
    case FREEFORM:
      board_view();
      break;
    case GAMES:
      games_view();
      break;
    case TIPS:
      tips_view();
      break;
    case SHORTCUTS:
      shortcuts_view();
      break;
    case WEATHER:
      weather_view();
      break;
    case BOOKS:
    case FILES:
      files_view();
      break;
    case MUSIC:
    case MEMOS:
      sound_view();
      break;
    case REMINDERS:
    case CONTACTS:
    case JOURNAL:
      record_view();
      break;
    case CAMERA:
    case MAGNIFIER:
      camera_view();
      break;
    case PHOTOS:
      album_view();
      break;
    case MY_APPS:
      shelf();
      break;
    case LIBRARY:
      library();
      break;
    case SETTINGS:
      settings();
      break;
    case CALC:
      calculator();
      break;
    case CALENDAR:
      calendar_view();
      break;
    case CLOCK:
      clock_view();
      break;
    case CODEX:
      chat_view();
      break;
    case STORE:
      appstore();
      break;
    case NOTES:
      notes_view();
      break;
    case CONVERT:
    case SKETCH:
    case PAIRS:
    case GLOW:
    case TRIO:
    case FOCUS:
      header(names[page], BG, INK);
      refreshing = extra(page - CONVERT, PAINT, 0, 0);
      break;
    default:
      home_screen();
      break;
    }
  if (pressed >= 0 && !menu_choice(pressed) &&
      !(pressed >= EDIT && pressed < K_LAST) &&
      !(page == HOME && desk.held >= 0) && pressed != TOUCH &&
      pressed != STROKE && pressed != BRIGHT && pressed != PICTURE_FULL) {
    for (int i = nh - 1; i >= 0; --i) {
      struct Hit h = hits[i];
      if (h.id == pressed && press_x >= h.x && press_x < h.x + h.w &&
          press_y >= h.y && press_y < h.y + h.h) {
        box(h.x + 3, h.y + 3, h.w - 6, h.h - 6, MIN(25, h.h * .41),
            dark ? 0xe2ebff : 0x142243, .09);
        break;
      }
    }
  }
  if (clock_app.ringing && !panel && !device.key && !edit)
    clock_alert();
  if (key_focus >= 0 && key_focus < nh) {
    struct Hit h = hits[key_focus];
    path(h.x, h.y, h.w, h.h, 14);
    src(0x00bfff, 1);
    cairo_set_line_width(g, 4);
    cairo_stroke(g);
  }
  if (*notice && ms() < toast_until) {
    int y = H - (edit ? keyboard_height() + 68 : 93);
    if (!panel && (page == CAMERA || page == MAGNIFIER))
      y = lens_area().y + 86;
    if (!panel && page == PHOTOS)
      y = H - 191;
    if (!panel && page == FREEFORM)
      y = H - 175;
    box(W / 2 - 218, y, 436, 54, 27, INK, .96);
    txt(W / 2, y + 27, 16, 560, WHITE, C, 403, notice);
  }
  if (offline && preview_visible())
    preview_paint();
  draw_end();
  cairo_surface_flush(surface);
  recent_snapshot(surface);
}
#include "preview.h"
#include "navigation.h"
static int64_t erase_at;
static bool erased;
static void repeat_erase(int64_t now) {
  if (!erase_at || now < erase_at)
    return;
  if (locked || pressed != EDIT + 31 || (covered && !panel)) {
    erase_at = 0;
    return;
  }
  if (panel == SYSTEM_KEYS)
    external_key(EDIT + 31, false);
  else if (edit)
    edit_key(31);
  erased = true;
  erase_at = now + 78;
  dirty = true;
}
static void begin(double x, double y) {
  stop_tour();
  press_x = x;
  press_y = y;
  // External keyboards have their own bottom-anchored surface. Its input
  // coordinates start at the top of the keyboard, not the desktop.
  int bottom = panel == SYSTEM_KEYS ? keyboard_height() : H;
  if (y >= bottom - FLOOR_BAND && start_navigation(NAV_BOTTOM, x, y, ms()))
    return;
  if (x < SIDE_BAND && start_navigation(NAV_LEFT, x, y, ms()))
    return;
  pressed = at(x, y);
  list_down(x, y, ms());
  preview_begin(pressed);
  erased = false;
  erase_at = pressed == EDIT + 31 ? ms() + 410 : 0;
  key_focus = -1;
  if (panel) {
    panel_down();
    return;
  }
  if (page == HOME && inside.id && !edit) {
    folder_down(x, y);
    return;
  }
  if (page == SWITCHER) {
    begin_task(x, pressed, ms());
    return;
  }
  if (page == STORE) {
    shop.drag = false;
    shop.origin = shop.offset;
  }
  monitor_down(x, y);
  note.dragging = false;
  note.origin = note.scroll;
  start_rail(y, ms());
  if (page == SETTINGS && !edit && menu_choice(pressed))
    return;
  if (pressed == VOL_SLIDER)
    volume_at(x, false);
  chat_scrolling = false;
  if (page == CODEX && !chat.view && !device.key && y >= conversation_y &&
      y < conversation_bottom)
    scroll_origin = chat.offset;

  if (page == HOME && H >= 680 && !edit && !inside.id && !clock_app.ringing &&
      !desk.gallery &&
      !(pressed >= WIDGET_REMOVE && pressed < WIDGET_REMOVE + WIDGET_COUNT))
    home_down(x, y, ms());
  if (pressed == BRIGHT)
    set_brightness(x);
  if (pressed == STROKE) {
    board_point(x, y, true);
    return;
  }
  if (pressed == TOUCH)
    extra(SKETCH - CONVERT, TOUCH, x, y);
  dirty = true;
}
static void motion(double x, double y) {
  if (navigation.edge) {
    navigation_move(x, y, ms());
    return;
  }
  preview_motion_key(x, y);
  if (erase_at && at(x, y) != EDIT + 31)
    erase_at = 0;
  if (list_move(y, ms()))
    return;
  if (panel || edge_pending) {
    panel_move(x, y);
    return;
  }
  if (inside.down && page == HOME) {
    folder_move(x, y);
    return;
  }
  if (page == SWITCHER) {
    move_task(x, y);
    return;
  }
  if (monitor_move(x, y) || (page == STORE && store_drag(y)))
    return;
  if (page == NOTES && !edit && press_x > notes_side() && press_y > 104 &&
      press_y < H - 54 && (note.dragging || fabs(y - press_y) > 9)) {
    pressed = -1;
    note.dragging = true;
    note.scroll = CLAMP(note.origin + (int)(press_y - y), 0, note.max_scroll);
    dirty = true;
    return;
  }
  if (pressed == VOL_SLIDER) {
    volume_at(x, false);
    return;
  }
  if (page == SETTINGS && !edit && press_x < side_width() && press_y >= 145 &&
      (settings_drag || fabs(y - press_y) > 9)) {
    move_rail(y, ms());
    return;
  }
  if (page == CODEX && !chat.view && !device.key && chat.max_offset &&
      press_y >= conversation_y && press_y < conversation_bottom &&
      (chat_scrolling || fabs(y - press_y) > 8)) {
    pressed = -1;
    chat_scrolling = true;
    chat.offset = CLAMP(scroll_origin + (int)(press_y - y), 0, chat.max_offset);
    chat.follow = chat.offset >= chat.max_offset;
    dirty = true;
    return;
  }
  if (desk.tracking && page == HOME && !no_search_gesture && !desk.arranging &&
      !desk.swipe && y - press_y > 20 &&
      y - press_y > fabs(x - press_x) * 1.3) {
    show_panel(press_y < 18 ? CONTROL : SEARCH, true);
    panel_move(x, y);
    return;
  }
  if (desk.tracking && page == HOME)
    home_move(x, y, ms());
  if (pressed == BRIGHT) {
    set_brightness(x);
    dirty = true;
  }
  if (pressed == STROKE)
    board_point(x, y, false);
  if (pressed == TOUCH) {
    extra(SKETCH - CONVERT, MOVE, x, y);
    dirty = true;
  }
}
static void end(double x, double y, bool cancel) {
  if (navigation.edge) {
    navigation_end(x, y, cancel, ms());
    return;
  }
  preview_lift(x, y, cancel);
  erase_at = 0;
  if (erased) {
    cancel = true;
    erased = false;
    dirty = true;
  }
  if (panel || edge_pending) {
    panel_end(x, y, cancel);
    return;
  }
  int a = pressed;
  pressed = -1;
  if (list_up(cancel, ms())) {
    dirty = true;
    return;
  }
  if (inside.down && page == HOME) {
    folder_up(x, y, a, cancel);
    return;
  }
  if (page == SWITCHER) {
    release_task(x, y, a, cancel);
    return;
  }
  if (cancel)
    monitor_cancel();
  else if (monitor_up())
    return;
  if (page == STORE && shop.drag) {
    shop.drag = false;
    dirty = true;
    return;
  }
  if (a == STROKE) {
    finish_stroke(cancel);
    return;
  }
  if (note.dragging) {
    note.dragging = false;
    return;
  }
  if (settings_drag) {
    end_rail(cancel, ms());
    return;
  }
  if (a == VOL_SLIDER) {
    if (!cancel)
      volume_at(x, true);
    else
      volume = read_volume();
    dirty = true;
    return;
  }
  if (chat_scrolling) {
    chat_scrolling = false;
    return;
  }
  if (!cancel && edit && flick_key(a, x, y))
    return;
  if (home_up(x, y, cancel, ms())) {
    dirty = true;
    return;
  }
  dirty = true;
  if (cancel)
    return;
  if (a != BRIGHT && a != TOUCH && press_y > H - 47 && press_y - y > 56 &&
      fabs(press_x - x) < 115) {
    go(HOME);
    return;
  }
  double dx = x - press_x, dy = y - press_y;
  if (!edit && fabs(dx) > 54 && fabs(dx) > fabs(dy) * 1.3) {
    if (page == PHOTOS && photos.index >= 0)
      media_action(dx < 0 ? PICTURE_NEXT : PICTURE_PREV);
    else if (page == TIPS)
      collection_action(dx < 0 ? TIP_NEXT : TIP_BACK);
    else if (page == CALENDAR)
      action(dx < 0 ? UP : DOWN);
    else if (a == TOUCH)
      extra(SKETCH - CONVERT, RELEASE, x, y);
    return;
  }
  if (!edit && fabs(dy) > 54 && fabs(dy) > fabs(dx) * 1.3) {
    if (page == CODEX && chat.view == SHOW_RECENT && !chat.task)
      chat_action(dy < 0 ? HISTORY_OLDER : HISTORY_NEWER);
    else if (page == CALENDAR)
      action(dy < 0 ? UP : DOWN);
    else if (page == TIPS)
      collection_action(dy < 0 ? TIP_NEXT : TIP_BACK);
    else if (a == TOUCH)
      extra(SKETCH - CONVERT, RELEASE, x, y);
    return;
  }
  if (a == TOUCH) {
    extra(SKETCH - CONVERT, RELEASE, x, y);
    return;
  }
  if (a == at(x, y) && a != BRIGHT && hypot(x - press_x, y - press_y) < 34)
    action(a);
}
static void keypress(xkb_keysym_t sym, const char *s) {
  stop_tour();
  dirty = true;
  if (panel && sym == XKB_KEY_Escape) {
    dismiss_panel();
    return;
  }
  if (panel && panel != SEARCH)
    return;
  if (!panel && page == HOME && (sym == XKB_KEY_Left || sym == XKB_KEY_Right)) {
    turn_page(desk.sheet + (sym == XKB_KEY_Right ? 1 : -1), ms());
    return;
  }
  if (sym == XKB_KEY_Escape) {
    if (page == CODEX && chat.view && !edit) {
      chat_action(SHOW_CHAT);
      return;
    }
    if (inside.id && !edit) {
      close_folder();
      return;
    }
    if (desk.gallery) {
      desk.gallery = 0;
      return;
    }
    if (desk.arranging) {
      home_cancel();
      return;
    }
    if (edit)
      cancel_edit();
    else
      action(HOME);
    return;
  }
  if (sym == XKB_KEY_Tab) {
    if (nh)
      key_focus = (key_focus + 1) % nh;
    return;
  }
  if (sym == XKB_KEY_Return && key_focus >= 0 && key_focus < nh) {
    action(hits[key_focus].id);
    return;
  }
  if (edit) {
    if (writing_text() && (sym == XKB_KEY_Left || sym == XKB_KEY_Right))
      notebook_action(sym == XKB_KEY_Left ? NOTE_LEFT : NOTE_RIGHT);
    else if (sym == XKB_KEY_BackSpace)
      edit_key(31);
    else if (sym == XKB_KEY_Return)
      edit_key(34);
    else if (*s && (unsigned char)*s >= 32) {
      remember_key();
      add(s);
    }
    return;
  }
  if (page == CALC) {
    const char *map = "c_%/789*456-123+0.=";
    const char *p = sym == XKB_KEY_Return ? map + 18
                    : *s                  ? strchr(map, *s)
                                          : NULL;
    if (p)
      digit(p - map);
    else if (sym == XKB_KEY_BackSpace) {
      int n = strlen(calc.entry);
      if (n > 1 && !calc.newnum)
        calc.entry[n - 1] = 0;
      else
        digit(0);
    }
  }
}
static int lookup(const char *s) {
  if (!strcmp(s, "youtube"))
    return OPALINE;
  if (!strcmp(s, "switcher"))
    return SWITCH_REQUEST;
  if (!strcmp(s, "keyboard"))
    return SYSTEM_KEYS;
  if (!strcmp(s, "show-keyboard"))
    return SHOW_KEYS;
  if (!strcmp(s, "hide-keyboard"))
    return HIDE_KEYS;
  for (int i = 0; i < COUNT(ids); i++)
    if (!strcmp(ids[i], s))
      return i;
  return -1;
}
#include "transitions.h"
#include "session.h"
#include "gpu.h"
#include "layers.h"
int main(int argc, char **argv) {
  config = getenv("MINI_CONFIG") ?: CONFIG;
  offline = argc > 1 && !strcmp(argv[1], "--render");
  umask(0077);
  signal(SIGPIPE, SIG_IGN);
  if (argc == 3 && !strcmp(argv[1], "--open-desktop"))
    return open_desktop_file(argv[2]);
  if (argc == 2 &&
      (!strcmp(argv[1], "--frames-start") || !strcmp(argv[1], "--frames-stop")))
    return measure_request(!strcmp(argv[1], "--frames-start"));
  if (!offline && argc > 1)
    return send_request(!strcmp(argv[1], "motion") ? PREVIEW_MOTION
                                                   : lookup(argv[1]));
  if (!offline)
    retain_controls();
  // P105 Mesa can sample the native, clamped, single-level RGBA surfaces
  // directly. Set this before font or driver startup, never in a drawing
  // callback. Honor explicit settings and do not change other applications.
  if (!offline && !getenv("SGX_LINEAR_TEX") && !getenv("VELA_SOFTWARE"))
    launcher_texture_mode = setenv("SGX_LINEAR_TEX", "1", 0) == 0;
  inter();
  if (!offline) {
    refresh_account();
    codex_device_init();
  }
  load_model_choice();
  load_weather();
  prefs();
  tick();
  if (!offline)
    return session();
  if (argc < 6 || lookup(argv[2]) < 0)
    return 2;
  W = atoi(argv[3]);
  H = atoi(argv[4]);
  if (W < 640 || H < 480 || W > 2048 || H > 2048)
    return 3;
  int dest = lookup(argv[2]);
  if (dest == SEARCH || dest == CONTROL || dest == SYSTEM_KEYS)
    show_panel(dest, false);
  else if (dest == WIFI || dest == BT)
    action(dest);
  else
    go(dest);
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(s);
  for (int i = 6; i < argc; i++) {
    int x, y, k;
    if (sscanf(argv[i], "%d,%d", &x, &y) == 2) {
      begin(x, y);
      end(x, y, false);
    } else if (sscanf(argv[i], "key%d", &k) == 1)
      action(k);
    else if (!strncmp(argv[i], "type=", 5))
      add(argv[i] + 5);
    else if (!strncmp(argv[i], "show=", 5))
      go(lookup(argv[i] + 5));
    else if (!strcmp(argv[i], "settle")) {
      toast_until = 0;
      home_advance(ms() + 2000);
    } else if (!strcmp(argv[i], "status")) {
      cairo_surface_t *full =
          cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H + STATUS_HEIGHT);
      draw_start(full);
      status_paint(W, STATUS_HEIGHT);
      cairo_set_source_surface(g, s, 0, STATUS_HEIGHT);
      cairo_rectangle(g, 0, STATUS_HEIGHT, W, H);
      cairo_fill(g);
      draw_end();
      cairo_surface_destroy(s);
      s = full;
      break;
    } else if (!strcmp(argv[i], "list")) {
      for (int j = 0; j < nh; j++)
        printf("%d %g %g\n", hits[j].id, hits[j].x + hits[j].w / 2,
               hits[j].y + hits[j].h / 2);
    } else
      return 4;
    draw(s);
  }
  int rc = cairo_surface_write_to_png(s, argv[5]);
  cairo_surface_destroy(s);
  return rc;
}
