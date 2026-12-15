// Vela's on-device touch SDK. No user code runs in the desktop process.
#define _GNU_SOURCE
#include "package.h"
#include <errno.h>
#include <fontconfig/fontconfig.h>
#include <grp.h>
#include <gtk/gtk.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <math.h>
#include <pwd.h>
#include <sys/socket.h>
#include <sys/un.h>

static char source[VELA_CODE_MAX + 1], state[16385], project[48], statefile[64];
static VelaTile tile;
static lua_State *vm;
static cairo_t *cr;
static int budget, shapes;
static size_t used;
static bool running, accepts_touch, night, reduced_motion;

static void fail(const char *reason) {
  fprintf(stderr, "vela-app: %s\n", reason);
  exit(1);
}
static void *alloc_lua(void *data, void *p, size_t old, size_t n) {
  if (!p)
    old = 0;
  if (!n) {
    used -= old;
    free(p);
    return NULL;
  }
  if (n > 8 * 1024 * 1024 || used - old + n > 8 * 1024 * 1024)
    return NULL;
  void *q = realloc(p, n);
  if (q)
    used = used - old + n;
  return q;
}
static void guard(lua_State *L, lua_Debug *unused) {
  if (--budget < 0)
    luaL_error(L, "Frame budget exceeded");
}
static double number(lua_State *L, int i) {
  double n = luaL_checknumber(L, i);
  if (!isfinite(n) || fabs(n) > 16384)
    luaL_error(L, "Invalid coordinate");
  return n;
}
static void color(lua_State *L, int i) {
  if (!cr || ++shapes > 4096)
    luaL_error(L, "Draw only inside icon or draw, at most 4096 shapes");
  unsigned c = luaL_checkinteger(L, i);
  cairo_set_source_rgb(cr, ((c >> 16) & 255) / 255., ((c >> 8) & 255) / 255.,
                       (c & 255) / 255.);
}
static int rectangle(lua_State *L) {
  double x = number(L, 1), y = number(L, 2), w = number(L, 3), h = number(L, 4),
         r = number(L, 5);
  if (w < 0 || h < 0 || r < 0)
    return luaL_error(L, "Negative size");
  color(L, 6);
  r = MIN(r, MIN(w, h) / 2);
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - r, y + r, r, -M_PI_2, 0);
  cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI_2);
  cairo_arc(cr, x + r, y + h - r, r, M_PI_2, M_PI);
  cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI_2);
  cairo_close_path(cr);
  cairo_fill(cr);
  return 0;
}
static int circle(lua_State *L) {
  color(L, 4);
  cairo_arc(cr, number(L, 1), number(L, 2), MAX(0, number(L, 3)), 0, 2 * M_PI);
  cairo_fill(cr);
  return 0;
}
static int line(lua_State *L) {
  color(L, 6);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_width(cr, CLAMP(number(L, 5), .1, 512));
  cairo_move_to(cr, number(L, 1), number(L, 2));
  cairo_line_to(cr, number(L, 3), number(L, 4));
  cairo_stroke(cr);
  return 0;
}
static int polygon(lua_State *L) {
  luaL_checktype(L, 1, LUA_TTABLE);
  size_t count = lua_rawlen(L, 1);
  if (count < 6 || count > 256 || count % 2)
    return luaL_error(L, "Use 3 to 128 points");
  shapes += count / 8;
  color(L, 2);
  for (size_t i = 1; i < count; i += 2) {
    lua_rawgeti(L, 1, i);
    lua_rawgeti(L, 1, i + 1);
    double x = number(L, -2), y = number(L, -1);
    lua_pop(L, 2);
    if (i == 1)
      cairo_move_to(cr, x, y);
    else
      cairo_line_to(cr, x, y);
  }
  cairo_close_path(cr);
  cairo_fill(cr);
  return 0;
}
static int text(lua_State *L) {
  size_t len;
  const char *s = luaL_checklstring(L, 1, &len);
  if (len > 1024 || !g_utf8_validate(s, len, NULL))
    return luaL_error(L, "Invalid label");
  double x = number(L, 2), y = number(L, 3), size = CLAMP(number(L, 4), 6, 192);
  int weight = CLAMP(luaL_optinteger(L, 6, 500), 100, 900);
  const char *align = luaL_optstring(L, 7, "center");
  int maximum = lua_isnoneornil(L, 8) ? 0 : CLAMP((int)number(L, 8), 1, 4096);
  int alignment = !strcmp(align, "left") ? 0 : !strcmp(align, "right") ? 2 : 1;
  color(L, 5);
  PangoLayout *layout = pango_cairo_create_layout(cr);
  PangoFontDescription *font =
      pango_font_description_from_string("Inter, Sans");
  pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
  pango_font_description_set_weight(font, weight);
  pango_layout_set_font_description(layout, font);
  pango_layout_set_alignment(layout, PANGO_ALIGN_CENTER);
  pango_layout_set_text(layout, s, len);
  int w, h;
  pango_layout_get_pixel_size(layout, &w, &h);
  if (maximum && w > maximum) {
    pango_layout_set_width(layout, maximum * PANGO_SCALE);
    pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    pango_layout_set_single_paragraph_mode(layout, true);
    pango_layout_get_pixel_size(layout, &w, &h);
  }
  cairo_move_to(cr, x - alignment * w * .5, y - h * .5);
  pango_cairo_show_layout(cr, layout);
  pango_font_description_free(font);
  g_object_unref(layout);
  return 0;
}
// The source file is authoritative. Publish regenerated launcher data by
// atomic rename, without forcing a separate flash checkpoint for each icon.
static bool publish_artwork(const char *file, const void *data, size_t n) {
  char *tmp = g_strconcat(file, ".XXXXXX", NULL);
  int fd = g_mkstemp_full(tmp, O_RDWR | O_CLOEXEC, 0600);
  if (fd < 0) {
    g_free(tmp);
    return false;
  }
  size_t off = 0;
  while (off < n) {
    ssize_t written = write(fd, (const char *)data + off, n - off);
    if (written < 0 && errno == EINTR)
      continue;
    if (written <= 0)
      break;
    off += written;
  }
  bool ok = close(fd) == 0 && off == n && rename(tmp, file) == 0;
  if (!ok)
    unlink(tmp);
  g_free(tmp);
  return ok;
}
// One checkpoint per burst of taps. The app window can be dismissed while
// the last saved state is being committed. Workers never touch the Lua VM.
static struct {
  char *next;
  GThread *thread;
  guint timer;
  gint result;
} checkpoint;
static gpointer write_state(gpointer arg) {
  bool ok = g_file_set_contents_full(
      statefile, arg, -1, G_FILE_SET_CONTENTS_CONSISTENT, 0600, NULL);
  g_free(arg);
  g_atomic_int_set(&checkpoint.result, ok ? 1 : -1);
  return NULL;
}
static gboolean flush_state(gpointer unused) {
  if (checkpoint.thread) {
    if (running && !g_atomic_int_get(&checkpoint.result))
      return G_SOURCE_CONTINUE;
    g_thread_join(checkpoint.thread);
    checkpoint.thread = NULL;
    if (checkpoint.result < 0)
      fail("Could not save");
  }
  if (checkpoint.next) {
    char *s = g_steal_pointer(&checkpoint.next);
    if (!running) {
      write_state(s);
      if (checkpoint.result < 0)
        fail("Could not save");
    } else {
      g_atomic_int_set(&checkpoint.result, 0);
      checkpoint.thread = g_thread_try_new("vela-state", write_state, s, NULL);
      if (!checkpoint.thread) {
        g_free(s);
        fail("Could not save");
      }
      return G_SOURCE_CONTINUE;
    }
  }
  checkpoint.timer = 0;
  return G_SOURCE_REMOVE;
}
static int save(lua_State *L) {
  size_t n;
  const char *s = luaL_checklstring(L, 1, &n);
  if (n > sizeof state - 1 || !g_utf8_validate(s, n, NULL))
    return luaL_error(L, "State must be UTF-8 up to 16 KiB");
  if (running) {
    g_free(checkpoint.next);
    checkpoint.next = g_strndup(s, n);
    if (!checkpoint.timer)
      checkpoint.timer = g_timeout_add(1200, flush_state, NULL);
  }
  return 0;
}
static void call(int arguments) {
  budget = 1500;
  shapes = 0;
  if (lua_pcall(vm, arguments, 0, 0) != LUA_OK)
    fail(lua_tostring(vm, -1) ?: "Lua error");
}
#include "connection.h"
#include "style.h"
#include "touch-components.h"
#include "touch-ui.h"
static void prepare(int n) {
  static bool fonts;
  if (!fonts) {
    // Use the shell's own typeface without changing the system font list.
    const char *dir = getenv("MINI_ART") ?: "/usr/local/share/cascadia-mini";
    char *path = g_build_filename(dir, "Inter.ttf", NULL);
    FcConfigAppFontAddFile(FcConfigGetCurrent(), (const FcChar8 *)path);
    g_free(path);
    fonts = true;
  }
  vm = lua_newstate(alloc_lua, NULL);
  if (!vm)
    fail("Memory");
  luaL_requiref(vm, "_G", luaopen_base, 1);
  lua_pop(vm, 1);
  luaL_requiref(vm, "math", luaopen_math, 1);
  lua_pop(vm, 1);
  luaL_requiref(vm, "string", luaopen_string, 1);
  lua_pop(vm, 1);
  luaL_requiref(vm, "table", luaopen_table, 1);
  lua_pop(vm, 1);
  luaL_requiref(vm, "utf8", luaopen_utf8, 1);
  lua_pop(vm, 1);
  const char *excluded[] = {"load",  "loadfile", "dofile",
                            "print", "warn",     "collectgarbage",
                            "pcall", "xpcall",   "setmetatable"};
  for (size_t i = 0; i < G_N_ELEMENTS(excluded); i++) {
    lua_pushnil(vm);
    lua_setglobal(vm, excluded[i]);
  }
  lua_register(vm, "rect", rectangle);
  lua_register(vm, "circle", circle);
  lua_register(vm, "line", line);
  lua_register(vm, "polygon", polygon);
  lua_register(vm, "text", text);
  lua_register(vm, "save", save);
  lua_pushstring(vm, state);
  lua_setglobal(vm, "state");
  lua_sethook(vm, guard, LUA_MASKCOUNT, 1000);
  register_controls();
  register_components();
  register_connections();
  if (luaL_loadbufferx(vm, source, n, "app", "t"))
    fail(lua_tostring(vm, -1));
  call(0);
  lua_getglobal(vm, "title");
  const char *title = lua_tostring(vm, -1);
  if (!title || lua_rawlen(vm, -1) >= sizeof tile.title ||
      strlen(title) != lua_rawlen(vm, -1))
    fail("Set a short title");
  g_strlcpy(tile.title, title, sizeof tile.title);
  lua_pop(vm, 1);
  if (!vela_title(tile.title))
    fail("Title must be 1 to 24 printable characters");
  lua_getglobal(vm, "touch");
  accepts_touch = lua_isfunction(vm, -1);
  lua_pop(vm, 1);
  lua_getglobal(vm, "tap");
  if (!accepts_touch && !lua_isfunction(vm, -1))
    fail("Define tap(x,y,w,h) or touch(phase,id,x,y,w,h)");
  lua_pop(vm, 1);
}
static void render(cairo_t *ctx, int w, int h, bool icon) {
  cr = ctx;
  cairo_set_source_rgb(cr, 1, 1, 1);
  cairo_paint(cr);
  lua_getglobal(vm, icon ? "icon" : "draw");
  if (!icon) {
    lua_pushinteger(vm, w);
    lua_pushinteger(vm, h);
  }
  if (!icon)
    controls_frame(w, h);
  call(icon ? 0 : 2);
  if (!icon)
    controls_finish();
  if (!shapes || cairo_status(cr) != CAIRO_STATUS_SUCCESS)
    fail("Empty or failed drawing");
  cr = NULL;
}
static gboolean draw(GtkWidget *widget, cairo_t *ctx, gpointer unused) {
  if (redraw_component(ctx, widget))
    return TRUE;
  render(ctx, gtk_widget_get_allocated_width(widget),
         gtk_widget_get_allocated_height(widget), false);
  return TRUE;
}
#include "touch-input.h"
static void show(void) {
  g_set_prgname("vela-app");
  gtk_init(NULL, NULL);
  style_window(night);
  GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(win), tile.title);
  gtk_window_maximize(GTK_WINDOW(win));
  // The system bar, Home button and edge gestures own navigation.
  // Leave the entire work area to the app, including its own title.
  gtk_window_set_decorated(GTK_WINDOW(win), FALSE);
  GtkWidget *canvas = gtk_drawing_area_new();
  gtk_container_add(GTK_CONTAINER(win), canvas);
  gtk_widget_set_can_focus(canvas, TRUE);
  g_signal_connect(win, "key-press-event", G_CALLBACK(control_key), NULL);
  g_signal_connect(canvas, "scroll-event", G_CALLBACK(control_wheel), NULL);
  gtk_widget_add_events(canvas, GDK_BUTTON_PRESS_MASK |
                                    GDK_BUTTON_RELEASE_MASK | GDK_TOUCH_MASK |
                                    GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK |
                                    GDK_BUTTON1_MOTION_MASK);
  g_signal_connect(canvas, "draw", G_CALLBACK(draw), NULL);
  g_signal_connect(canvas, "touch-event", G_CALLBACK(finger_event), NULL);
  g_signal_connect(canvas, "button-press-event", G_CALLBACK(pointer_event),
                   NULL);
  g_signal_connect(canvas, "button-release-event", G_CALLBACK(pointer_event),
                   NULL);
  g_signal_connect(canvas, "motion-notify-event", G_CALLBACK(pointer_event),
                   NULL);
  g_signal_connect(canvas, "unmap", G_CALLBACK(hide_canvas), NULL);
  g_signal_connect(canvas, "map", G_CALLBACK(map_canvas), NULL);
  g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
  app_canvas = canvas;
  g_object_add_weak_pointer(G_OBJECT(canvas), (gpointer *)&app_canvas);
  gtk_widget_show_all(win);
  gtk_main();
  controls_reset();
  running = false;
  if (checkpoint.timer)
    g_source_remove(checkpoint.timer);
  flush_state(NULL);
}
// Preconnect once as the seat owner. Lower privileges before touching project
// data.
static void seat(void) {
  struct passwd *u = getpwnam("codexmini");
  if (!u || !u->pw_uid || !u->pw_gid)
    fail("Missing project user");
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  struct sockaddr_un path = {.sun_family = AF_UNIX};
  const char *dir = getenv("XDG_RUNTIME_DIR") ?: "/tmp/xdg-0",
             *name = getenv("WAYLAND_DISPLAY") ?: "wayland-0";
  if (fd < 0 || *name == '/' ||
      snprintf(path.sun_path, sizeof path.sun_path, "%s/%s", dir, name) >=
          (int)sizeof path.sun_path ||
      connect(fd, (void *)&path, sizeof path) || setgroups(0, NULL) ||
      setgid(u->pw_gid) || setuid(u->pw_uid))
    fail("Seat unavailable");
  clearenv();
  char buf[24];
  snprintf(buf, sizeof buf, "%d", fd);
  setenv("WAYLAND_SOCKET", buf, 1);
  setenv("HOME", "/home/mini", 1);
  setenv("GDK_BACKEND", "wayland", 1);
  setenv("LANG", "C.UTF-8", 1);
  setenv("NO_AT_BRIDGE", "1", 1);
  setenv("XDG_RUNTIME_DIR", "/home/mini/.run", 1);
  if (chdir(VELA_PROJECTS) ||
      (mkdir("/home/mini/.run", 0700) && errno != EEXIST))
    fail("Projects unavailable");
}
static int read_regular(const char *path, char *buf, size_t cap) {
  int fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0)
    return -1;
  struct stat st;
  int n = -1;
  if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 &&
      st.st_size < (off_t)cap && read(fd, buf, st.st_size) == st.st_size) {
    n = st.st_size;
    buf[n] = 0;
  }
  close(fd);
  return n;
}
int main(int argc, char **argv) {
  umask(077);
  const char *op = argc > 1 ? argv[1] : "help", *id = argc > 2 ? argv[2] : "";
  running = !strcmp(op, "open");
  night = !g_strcmp0(getenv("VELA_DARK"), "1");
  reduced_motion=!g_strcmp0(getenv("VELA_REDUCE_MOTION"),"1");
  char sidecar[64];
  snprintf(sidecar, sizeof sidecar, VELA_APPS "/%s.night", id);
  if (!geteuid()) {
    if (!running || !vela_id(id))
      fail("Run development commands as the project user");
    seat();
  }
  if (!strcmp(op, "example")) {
    const char *file=!strcmp(id,"components")?"/usr/local/share/vela/components.lua":
                     !strcmp(id,"fingertips")?"/usr/local/share/vela/fingertips.lua":
                   !strcmp(id,"vitals")?"/usr/local/share/vela/vitals.lua":
                     getenv("VELA_TEMPLATE")?:"/usr/local/share/vela/counter.lua";
    int n = read_regular(file, source, sizeof source);
    if (n <= 0)
      fail("Template unavailable");
    fwrite(source, 1, n, stdout);
    return 0;
  }
  if (!strcmp(op, "list")) {
    GDir *dir = g_dir_open(VELA_APPS, 0, NULL);
    if (!dir)
      return 0;
    const char *file;
    while ((file = g_dir_read_name(dir)))
      if (g_str_has_suffix(file, ".vela") && strlen(file) <= 37) {
        char name[40];
        g_strlcpy(name, file, strlen(file) - 4);
        if (vela_id(name))
          puts(name);
      }
    g_dir_close(dir);
    return 0;
  }
  if (!vela_id(id) || argc != 3)
    fail("Usage: vela-app new|check|install|open|remove ID, or vela-app list");
  snprintf(project, sizeof project, "%s.lua", id);
  snprintf(statefile, sizeof statefile, VELA_APPS "/%s.state", id);
  char bundle[64];
  snprintf(bundle, sizeof bundle, VELA_APPS "/%s.vela", id);
  if (!strcmp(op, "new")) {
    const char *template =
        getenv("VELA_TEMPLATE") ?: "/usr/local/share/vela/counter.lua";
    int n = read_regular(template, source, sizeof source);
    if (n <= 0)
      fail("Missing template");
    int fd = open(project, O_CREAT | O_EXCL | O_WRONLY | O_CLOEXEC, 0600);
    if (fd < 0 || write(fd, source, n) != n || close(fd))
      fail("Cannot create project, check for an existing file");
    puts(project);
    return 0;
  }
  if (!strcmp(op, "remove")) {
    if (unlink(bundle))
      fail("App not removed");
    unlink(sidecar);
    puts("App removed. Source and state retained.");
    return 0;
  }
  if (running) {
    int dir = open(VELA_APPS, O_DIRECTORY | O_NOFOLLOW | O_RDONLY | O_CLOEXEC);
    int n = vela_read(dir, id, &tile, source);
    if (n <= 0)
      fail("Invalid or missing app");
    close(dir);
    read_regular(statefile, state, sizeof state);
    prepare(n);
    show();
    return 0;
  }
  bool create = !strcmp(op, "create"), update = !strcmp(op, "update");
  if (update || !strcmp(op, "read")) {
    int fd = open(VELA_APPS, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    int len = vela_read(fd, id, &tile, source);
    if (len < 1)
      fail("No installed app by that ID");
    close(fd);
    if (!update) {
      fwrite(source, 1, len, stdout);
      return 0;
    }
    // Keep hand edits made since the last install.
    char *old = g_malloc(VELA_CODE_MAX + 1);
    if (read_regular(project, old, VELA_CODE_MAX + 1) != len ||
        memcmp(old, source, len))
      fail("Source changed. Review your project before updating.");
    g_free(old);
  }
  bool install = create || update || !strcmp(op, "install");
  if (!install && strcmp(op, "check"))
    fail("Unknown operation");
  int n;
  if (create || update) {
    n = fread(source, 1, sizeof source, stdin);
    if (n > VELA_CODE_MAX || ferror(stdin) || !g_utf8_validate(source, n, NULL))
      fail("Invalid source");
  } else
    n = read_regular(project, source, sizeof source);
  if (n < 1)
    fail("Expected ID.lua up to 256 KiB");
  VelaArtwork artwork;
  char light_title[sizeof tile.title];
  for (int scheme = 0; scheme < 2; scheme++) {
    night = scheme != 0;
    prepare(n);
    if (!scheme)
      g_strlcpy(light_title, tile.title, sizeof light_title);
    else if (strcmp(light_title, tile.title))
      fail("Use the same title in both themes");
    memcpy(tile.magic, "VELA01\0", 8);
    for (int i = 0; i < 3; i++) {
      int w = i == 0   ? 80
              : i == 1 ? 1024
                       : 768,
          h = i == 0   ? 80
              : i == 1 ? 670
                       : 926;
      cairo_surface_t *surface =
          i ? cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h)
            : cairo_image_surface_create_for_data((unsigned char *)tile.pixels,
                                                  CAIRO_FORMAT_RGB24, 80, 80,
                                                  320);
      cairo_t *ctx = cairo_create(surface);
      render(ctx, w, h, i == 0);
      cairo_destroy(ctx);
      cairo_surface_flush(surface);
      if (!install) {
        char png[72];
        snprintf(png, sizeof png, "%s-%s%s.png", id, night ? "dark-" : "",
                 i == 0   ? "icon"
                 : i == 1 ? "landscape"
                          : "portrait");
        if (cairo_surface_write_to_png(surface, png) != CAIRO_STATUS_SUCCESS)
          fail("Could not write preview");
      }
      cairo_surface_destroy(surface);
    }
    lua_getglobal(vm, "test");
    call(0);
    controls_reset();
    lua_close(vm);
    memcpy(night ? artwork.dark : artwork.light, tile.pixels,
           sizeof tile.pixels);
  }
  memcpy(tile.pixels, artwork.light, sizeof tile.pixels);
  puts("Passed icon, landscape, portrait and test() in light and dark");
  if (install) {
    if (mkdir(VELA_APPS, 0700) < 0 && errno != EEXIST)
      fail("Cannot create VelaApps");
    if (create) {
      struct stat st;
      if (!lstat(bundle, &st))
        fail("ID already installed");
      int fd = open(project,
                    O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
      if (fd < 0)
        fail("Choose an unused ID");
      if (write(fd, source, n) != n || close(fd))
        fail("Could not save project");
    } else if (update && !g_file_set_contents_full(
                             project, source, n, G_FILE_SET_CONTENTS_CONSISTENT,
                             0600, NULL))
      fail("Could not update project");
    size_t size = sizeof tile + n;
    char *bytes = g_malloc(size);
    memcpy(bytes, &tile, sizeof tile);
    memcpy(bytes + sizeof tile, source, n);
    if (!publish_artwork(bundle, bytes, size))
      fail("Install failed");
    g_free(bytes);
    if (memcmp(artwork.light, artwork.dark, sizeof tile.pixels)) {
      if (!publish_artwork(sidecar, &artwork, sizeof artwork)) {
        unlink(sidecar);
        fprintf(stderr, "Using the generated dark icon.\n");
      }
    } else
      unlink(sidecar);
    printf("Installed %s in App Library / My apps\n", id);
  }
  return 0;
}
