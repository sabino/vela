// Vela. One event-driven Wayland client, no application runtime.
#define _GNU_SOURCE
#include "foreign.h"
#include "layer-shell.h"
#include "paint.h"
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

#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define BL "/sys/class/backlight/apple-pmu-wled/"
#define BAT "/sys/class/power_supply/battery/"
#define LOCK "/run/cascadia-screen-locked"
#define CONFIG "/etc/cascadia"
#define WHITE 0xffffff
#define INK 0x111525
#define MUTED 0x596177
#define BLUE 0x0769ea
#define GREEN 0x28c765
#define BG 0xf3f4fa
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
    "Home",      "Calendar",  "Clock",    "Notes",       "Calculator",
    "App Store", "Settings",  "Controls", "App Library", "Files",
    "Terminal",  "Codex",     "Search",   "Convert",     "Sketch",
    "Focus",     "Pairs",     "Glow",     "Trio",        "Browser",
    "Wi-Fi",     "Bluetooth", "Battery",  "Display",     "Lock Screen",
    "About",     "Apps",      "Back"};
static const char *ids[] = {"home",       "calendar", "clock",    "notes",
                            "calculator", "store",    "settings", "controls",
                            "library",    "files",    "terminal", "codex",
                            "search",     "convert",  "sketch",   "focus",
                            "pairs",      "glow",     "trio",     "browser", "wifi", "bluetooth"};
static const Color colors[] = {
    0x225ae3, 0xf63856, 0x272935, 0xe6aa16, 0xff9100, 0x0079fb, 0x818a9d,
    0x2f295d, 0x897cfa, 0x3692fe, 0x17191f, 0x101426, 0x3674ec, 0x14b28a,
    0xe94b65, 0xff7245, 0x4142c9, 0x095659, 0xe0258a, 0x1786ff, 0x137ffe,
    BLUE,     0x23b763, 0x3b8afe, 0x11a399, 0x858da1, 0x5862ef, BLUE};
struct Hit {
  int id;
  double x, y, w, h;
};
static struct Hit hits[180];
static double press_x, press_y;
static int nh, pressed = -1, key_focus = -1;
static bool dirty = true, live = true, offline, locked, covered;
static int W, H, page = HOME, section = PADLOCK, capacity, bright, blmax,
                 auto_sec, sleep_sec, mode, edit, month_delta, selected, book;
static bool charging, connected, rot, dtw, dim, reduce, catacomb, installed[6],
    codex_ok, logged_in;
static int64_t toast_until, watch_at, elapsed;
static char notice[192], owner[200], input[4097], notes[5][4097], when[64],
    day[32], mon[48], status[48], b[256];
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
static void load(const char *file, char *s, int len, const char *fallback) {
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
static void prefs(void) {
  load(pref("lock-screen-name"), owner, sizeof owner, "Vela");
  auto_sec = CLAMP(num(pref("lock-timeout-seconds"), 30), 10, 3600);
  sleep_sec = CLAMP(num(pref("lock-screen-timeout-seconds"), 10), 3, 300);
  dtw = num(pref("double-tap-wake"), 1) != 0;
  reduce = num(pref("reduce-motion"), 0) != 0;
  dim = num(pref("dim-wallpaper"), 0) != 0;
  appearance=CLAMP(num(pref("appearance"),0),0,2);
  key_theme=CLAMP(num(pref("keyboard-theme"),2),0,2);
  portuguese=num(pref("keyboard-pt"),0)!=0;
  update_colors();
  mode = CLAMP(num(pref("lock-design"), 0), 0, 2);
  char tmp[32];
  load(pref("desktop-session"), tmp, sizeof tmp, "labwc");
  catacomb = !strcmp(tmp, "catacomb");
  for (int j = 0; j < 5; j++)
    load(pref(fmt("mini-note-%d", j)), notes[j], sizeof notes[j], "");
  for (int j = 0; j < 6; j++)
    installed[j] = !access(pref(fmt("mini-apps/%s", ids[CONVERT + j])), R_OK);
}
static void tick(void) {
  time_t now = time(NULL);
  localtime_r(&now, &tm);
  update_colors();
  strftime(when, sizeof when, "%H:%M", &tm);
  strftime(day, sizeof day, "%A", &tm);
  strftime(mon, sizeof mon, "%B", &tm);
  capacity = CLAMP(num(BAT "capacity", -1), -1, 100);
  load(BAT "status", status, sizeof status, "Unknown");
  charging = !strcmp(status, "Charging");
  blmax = MAX(1, num(BL "max_brightness", 2047));
  bright = num(BL "brightness", 0);
  connected = num("/sys/class/net/wlan0/carrier", 0) == 1;
  rot = !access("/run/rotation-lock", F_OK);
  codex_ok = !access("/usr/local/bin/codex", X_OK);
  logged_in = !access("/home/mini/.codex/auth.json", R_OK);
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
  pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
  if(layer_paint && !key_paint)weight=weight<570?520:610;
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
  Color c = ink == WHITE ? WHITE : BLUE;
  chevron(32, 39, -1, c);
  txt(46, 39, 18, 540, c, L, 0, "Home");
  hit(HOME, 10, 11, 108, 57);
  txt(W / 2., 39, 21, 700, ink, C, W - 295, label);
  if (edit)
    return;
  box(W / 2. - 71, H - 14, 142, 5, 3, ink, .76);
  hit(HOME, W / 2. - 120, H - 33, 240, 33);
}
static void toggle(int id, int x, int y, bool on) {
  box(x - 54, y - 16, 54, 32, 16, on ? GREEN : 0xc9cdd6, 1);
  dot(x - 54 + (on ? 38 : 16), y + 1, 14, 0x000000, .09);
  dot(x - 54 + (on ? 38 : 16), y, 13.5, WHITE, 1);
  hit(id, x - 72, y - 25, 88, 50);
}
#include "addin.h"
#include "calculator.h"
static char draft[4097];
#include "edit.h"
#include "shelf.h"
#include "assistant.h"
#include "icons.h"
#include "home.h"
#include "settings.h"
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
    page = CONVERT + i;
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
static void launch(const char *prog, const char *arg) {
  if (offline) {
    message("External programs are disabled in preview.");
    return;
  }
  const char *argv[] = {prog, arg, NULL};
  GError *err = NULL;
  char **env=dark?g_environ_setenv(g_get_environ(),"GTK_THEME","Adwaita:dark",true):NULL;
  bool ok=g_spawn_async(NULL,(char **)argv,env,G_SPAWN_SEARCH_PATH,NULL,NULL,NULL,&err);
  g_strfreev(env);
  if(!ok){
    message("This program isn't installed.");
    g_clear_error(&err);
  }
}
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
      launch("vela-web",mode);
    return;
  }
  message("Opening Vela Web…");
  launch("vela-web", mode);
}
#include "chat.h"
static void note_launch(int id);
static void go(int id) {
  if (id != CODEX)
    interrupt_audio();
  if (!offline)
    tick();
  if (edit && !commit_edit())
    return;
  if (id >= CONVERT && id <= TRIO && !installed[id - CONVERT])
    id = STORE;
  if (page == HOME) {
    if (id != HOME)
      note_launch(id);
    home_cancel();
    if (id == HOME)
      turn_page(0, ms());
  }
  page = id;
  pending_remove = pending_desktop = -1;
  if (id == SETTINGS || id == CODEX)
    prefs();
  if (id == CALENDAR) {
    month_delta = 0;
    selected = tm.tm_mday;
  }
  key_focus = -1;
  dirty = true;
}
static void preview_motion(void);
static void action(int id);
#include "dash.h"
#include "frost.h"
static void action(int id) {
  dirty = true;
  key_focus = -1;
  if (panel && panel_action(id)) return;
  if(page==CODEX && device.key && !device.project && id!=ALLOW_DEVICE && id!=DENY_DEVICE && id!=HOME) return;
  if (page == HOME) {
    if (id == PAGE_ONE || id == PAGE_TWO) {
      turn_page(id - PAGE_ONE, ms());
      return;
    }
    if (!desk.arranging && !reduce && (id == WEB || id == TERMINAL ||
        id == FILES)) {
      desk.launching = id;
      desk.pulse = ms();
    }
    if (id == FINISH_EDIT || (desk.arranging && id != HOME)) {
      home_cancel();
      return;
    }
  }
  if(id==MY_APPS){shelf_page=0;go(MY_APPS);return;}
  if(page==MY_APPS && id>=LOCAL_APP && id<LOCAL_APP+12){
    if(local_installed(on_shelf[id-LOCAL_APP]))launch("vela-open",on_shelf[id-LOCAL_APP]);
    else message("App unavailable. Reinstall from Projects.");
    return;
  }
  if(page==MY_APPS && (id==PREV_APPS || id==NEXT_APPS)){shelf_page+=id==NEXT_APPS?1:-1;return;}
  if (page == CODEX && id >= NEW_CHAT && id < PICK_CHAT + 5) {
    chat_action(id);
    return;
  }
  if (page==SETTINGS && !edit && id>=RF_REFRESH && id<RF_CHOOSE+RF_LIMIT) {
    rf_action(id);
    return;
  }
  if (id == KBD && H < 680) {
    launch("mini-hide-keyboard", NULL);
    return;
  }
  if(id>=MODE_LIGHT && id<=KEYS_DARK){
    bool keys=id>=KEYS_FOLLOW;
    if(store(keys?"keyboard-theme":"appearance",fmt("%d",id-(keys?KEYS_FOLLOW:MODE_LIGHT))))prefs();
    return;
  }
  if (edit) {
    if (id >= EDIT && id < K_LAST)
      edit_key(id - EDIT);
    if (id == SAVE) {
      if(edit==PASSWORD)join_password();
      else commit_edit();
    }
    if (id == CANCEL) cancel_edit();
    if (id == HOME)
      go(HOME);
    return;
  }
  if (id < REMOVE || id >= REMOVE + 6)
    pending_remove = -1;
  if (id < 0)
    return;
  if (id >= OPTION && id <= OPTION + APPS) {
    if (!offline)
      tick();
    section = id - OPTION;
    if (section==WIFI || section==BT) rf_open(section==BT);
    pending_desktop = -1;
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
  if (id >= BROWSE && id < BROWSE + 5) {
    book = id - BROWSE;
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
  case WEB:
    open_browser(NULL);
    break;
  case APPTAB:
  case GAMETAB:
    game_tab = id == GAMETAB;
    break;
  case FILES:
    launch("pcmanfm", NULL);
    break;
  case TERMINAL:
    launch("foot", NULL);
    break;
  case SEARCH:
  case CONTROL:
  case KBD:
    show_panel(id==KBD?SYSTEM_KEYS:id,false);
    break;
  case WIFI:
  case BT:
    section=id;
    go(SETTINGS);
    rf_open(id==BT);
    break;
  case DISMISS: go(HOME); break;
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
  if(!edit && key_cache.surface)clear_keyboard();
  g = cairo_create(surface);
  cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
  layout = pango_cairo_create_layout(g);
  font = pango_font_description_from_string("Inter");
  pango_layout_set_single_paragraph_mode(layout, true);
  nh = 0;
}
static void draw_end(void){
  pango_font_description_free(font);
  g_object_unref(layout);
  cairo_destroy(g);
 }
static void draw(cairo_surface_t *surface) {
  draw_start(surface);
  nh = 0;
  dirty = refreshing = false;
  if (panel || page==CONTROL || page==SEARCH) {
    int kind=panel?panel:page;
    if (panel && page==HOME) { home_screen(); nh=0; }
    else silk(g,W,H,.18);
    backdrop(g,W,H,kind);
    layer_paint=true;
    if(kind==CONTROL)control();
    if(kind==SEARCH)spotlight();
    if(kind!=CONTROL && !hide_keys)keypad();
    layer_paint=false;
  } else if (H < 680) {
    silk(g, W, H, .4);
    txt(W / 2., H / 2. - 51, 26, 620, WHITE, C, W - 50, "Cascadia");
    button(KBD, W / 2. - 121, H / 2., 242, 55, WHITE, BLUE, "Hide keyboard");
  } else if (edit == CODEX)
    chat_view();
  else if (edit==PASSWORD) password_screen();
  else if (edit)
    editor();
  else
    switch (page) {
    case HOME:
      home_screen();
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
  if (pressed >= 0 && !(pressed>=EDIT && pressed<K_LAST) && !(page == HOME && desk.held >= 0) && pressed != TOUCH && pressed != BRIGHT) {
    for (int i = nh - 1; i >= 0; --i) {
      struct Hit h = hits[i];
      if (h.id == pressed && press_x >= h.x && press_x < h.x + h.w &&
          press_y >= h.y && press_y < h.y + h.h) {
        box(h.x + 3, h.y + 3, h.w - 6, h.h - 6, MIN(25,h.h*.41), dark?0xe2ebff:0x142243, .09);
        break;
      }
    }
  }
  if (key_focus >= 0 && key_focus < nh) {
    struct Hit h = hits[key_focus];
    path(h.x, h.y, h.w, h.h, 14);
    src(0x00bfff, 1);
    cairo_set_line_width(g, 4);
    cairo_stroke(g);
  }
  if (*notice && ms() < toast_until) {
    int y = H - (edit ? keyboard_height()+68 : 93);
    box(W / 2 - 218, y, 436, 54, 27, INK, .96);
    txt(W / 2, y + 27, 16, 560, WHITE, C, 403, notice);
  }
  draw_end();
  cairo_surface_flush(surface);
}
#include "preview.h"
static int64_t erase_at;
static bool erased;
static void repeat_erase(int64_t now){
  if(!erase_at || now<erase_at)return;
  if(locked || pressed!=EDIT+31 || (covered && !panel)){erase_at=0;return;}
  if(panel==SYSTEM_KEYS)external_key(EDIT+31,false);
  else if(edit)edit_key(31);
  erased=true;erase_at=now+78;dirty=true;
}
static void begin(double x, double y) {
  stop_tour();
  press_x = x;
  press_y = y;
  pressed = at(x, y);
  erased=false;erase_at=pressed==EDIT+31?ms()+410:0;
  key_focus = -1;
  if (panel) { panel_down(); return; }
  if (page == HOME && H >= 680)
    home_down(x, y, ms());
  if (pressed == BRIGHT)
    set_brightness(x);
  if (pressed == TOUCH)
    extra(SKETCH - CONVERT, TOUCH, x, y);
  dirty = true;
}
static void motion(double x, double y) {
  if(erase_at && at(x,y)!=EDIT+31)erase_at=0;
  if(panel || edge_pending){panel_move(x,y);return;}
  if (desk.tracking && page==HOME && !desk.arranging && !desk.swipe &&
      y-press_y>20 && y-press_y>fabs(x-press_x)*1.3) {
    show_panel(press_y<18?CONTROL:SEARCH,true);
    panel_move(x,y);
    return;
  }
  if (desk.tracking && page == HOME)
    home_move(x, y, ms());
  if (pressed == BRIGHT) {
    set_brightness(x);
    dirty = true;
  }
  if (pressed == TOUCH) {
    extra(SKETCH - CONVERT, MOVE, x, y);
    dirty = true;
  }
}
static void end(double x, double y, bool cancel) {
  erase_at=0;
  if(erased){cancel=true;erased=false;dirty=true;}
  if(panel || edge_pending){panel_end(x,y,cancel);return;}
  int a = pressed;
  pressed = -1;
  if(!cancel && edit && flick_key(a,x,y))return;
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
  if(panel && sym==XKB_KEY_Escape){dismiss_panel();return;}
  if(panel && panel!=SEARCH)return;
  if (!panel && page == HOME && (sym == XKB_KEY_Left || sym == XKB_KEY_Right)) {
    turn_page(desk.sheet + (sym == XKB_KEY_Right ? 1 : -1), ms());
    return;
  }
  if (sym == XKB_KEY_Escape) {
    if (edit)
      cancel_edit();
    else
      go(HOME);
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
    if (sym == XKB_KEY_BackSpace)
      edit_key(31);
    else if (sym == XKB_KEY_Return)
      edit_key(34);
    else if (*s && (unsigned char)*s >= 32) { remember_key();add(s); }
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
  if(!strcmp(s,"keyboard"))return SYSTEM_KEYS;
  if(!strcmp(s,"show-keyboard"))return SHOW_KEYS;
  if(!strcmp(s,"hide-keyboard"))return HIDE_KEYS;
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
  if (!offline && argc > 1)
    return send_request(!strcmp(argv[1], "motion") ? PREVIEW_MOTION : lookup(argv[1]));
  inter();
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
  int dest=lookup(argv[2]);
  if(dest==SEARCH || dest==CONTROL || dest==SYSTEM_KEYS)show_panel(dest,false);
  else if(dest==WIFI || dest==BT)action(dest);
  else go(dest);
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
    else if (!strcmp(argv[i], "settle"))
      toast_until = 0;
    else if (!strcmp(argv[i], "list")) {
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
