// Vela Web. A single ephemeral web view. The launcher connects to the current
// Wayland seat and drops privileges before loading any WebKit code.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <gtk/gtk.h>
#include <pwd.h>
#include <signal.h>
#include <stdbool.h>
#include "style.h"
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
static GtkWidget *window, *address, *view;
static void *wk;
#define LOAD(name, ret, args) static ret(*name) args
LOAD(webkit_web_context_new_ephemeral, void *, (void));
LOAD(webkit_web_context_set_cache_model, void, (void *, int));
LOAD(webkit_web_view_new_with_context, GtkWidget *, (void *));
LOAD(webkit_web_view_load_uri, void, (void *, const char *));
LOAD(webkit_web_view_load_html, void, (void *, const char *, const char *));
LOAD(webkit_web_view_go_back, void, (void *));
LOAD(webkit_web_view_go_forward, void, (void *));
LOAD(webkit_web_view_reload, void, (void *));
LOAD(webkit_web_view_get_uri, const char *, (void *));
LOAD(webkit_web_view_set_zoom_level, void, (void *, double));
#define RESOLVE(name)                                                          \
  if (!(name = dlsym(wk, #name)))                                              \
  return FALSE
static gboolean runtime(void) {
  wk = dlopen("libwebkit2gtk-4.1.so.0", RTLD_LAZY | RTLD_LOCAL);
  if (!wk)
    return FALSE;
  RESOLVE(webkit_web_context_new_ephemeral);
  RESOLVE(webkit_web_context_set_cache_model);
  RESOLVE(webkit_web_view_new_with_context);
  RESOLVE(webkit_web_view_load_uri);
  RESOLVE(webkit_web_view_load_html);
  RESOLVE(webkit_web_view_go_back);
  RESOLVE(webkit_web_view_go_forward);
  RESOLVE(webkit_web_view_reload);
  RESOLVE(webkit_web_view_get_uri);
  RESOLVE(webkit_web_view_set_zoom_level);
  return TRUE;
}
static void info(const char *msg) {
  GtkWidget *d =
      gtk_message_dialog_new(GTK_WINDOW(window), GTK_DIALOG_MODAL,
                             GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE, "%s", msg);
  gtk_dialog_run(GTK_DIALOG(d));
  gtk_widget_destroy(d);
}
static void terminated(GtkWidget *w, int reason, gpointer data) {
  fprintf(stderr, "Browser renderer terminated (%d).\n", reason);
  info("The page stopped. Close other apps, then reload. For device sign-in, "
       "you can use the link and code on another browser.");
}
static void load_url(GtkWidget *w, gpointer data) {
  const char *text = gtk_entry_get_text(GTK_ENTRY(address));
  if (!*text)
    return;
  if (!g_str_has_prefix(text, "https://") && strchr(text, ':')) {
    info("Enter an HTTPS address.");
    return;
  }
  gchar *url = g_str_has_prefix(text, "https://")
                   ? g_strdup(text)
                   : g_strconcat("https://", text, NULL);
  webkit_web_view_load_uri(view, url);
  g_free(url);
}
static void updated(GObject *o, GParamSpec *spec, gpointer data) {
  const char *url = webkit_web_view_get_uri(view);
  if (url)
    gtk_entry_set_text(GTK_ENTRY(address), url);
}
static void navigate(GtkButton *b, gpointer data) {
  switch (GPOINTER_TO_INT(data)) {
  case 1:
    webkit_web_view_go_back(view);
    break;
  case 2:
    webkit_web_view_go_forward(view);
    break;
  case 3:
    webkit_web_view_reload(view);
    break;
  case 4:
    gtk_main_quit();
    break;
  }
}
static void control(GtkWidget *bar, const char *name, int key) {
  GtkWidget *b = gtk_button_new_with_label(name);
  gtk_widget_set_size_request(b, 58, 48);
  g_signal_connect(b, "clicked", G_CALLBACK(navigate), GINT_TO_POINTER(key));
  gtk_box_pack_start(GTK_BOX(bar), b, FALSE, FALSE, 0);
}
#include "seat.h"
static void user_seat(void) {
  if (geteuid())
    return;
  struct passwd *user = getpwnam("velaweb");
  if (!user)
    exit(2);
  uid_t uid = user->pw_uid;
  gid_t gid = user->pw_gid;
  int fd = socket(AF_UNIX, SOCK_STREAM, 0);
  const char *dir = getenv("XDG_RUNTIME_DIR") ?: "/tmp/xdg-0";
  const char *name = getenv("WAYLAND_DISPLAY") ?: "wayland-0";
  struct sockaddr_un path = {.sun_family = AF_UNIX};
  if (*name == '/' ||
      snprintf(path.sun_path, sizeof path.sun_path, "%s/%s", dir, name) >=
          (int)sizeof path.sun_path ||
      fd < 0 || connect(fd, (void *)&path, sizeof path))
    exit(2);
  int spare[SPARES];
  for (int i = 0; i < SPARES; i++) {
    spare[i] = socket(AF_UNIX, SOCK_CLOEXEC | SOCK_STREAM, 0);
    if (spare[i] < 0 || connect(spare[i], (void *)&path, sizeof path))
      exit(2);
  }
  if (!uid || !gid || setgroups(0, NULL) || setgid(gid) || setuid(uid))
    exit(2);
  umask(077);
  clearenv();
  char buf[24];
  snprintf(buf, sizeof buf, "%d", fd);
  setenv("WAYLAND_SOCKET", buf, 1);
  setenv("GDK_BACKEND", "wayland", 1);
  setenv("LANG", "C.UTF-8", 1);
  setenv("PATH", "/usr/bin:/bin", 1);
  setenv("HOME", "/home/velaweb", 1);
  web_seat(fd, spare);
  if (chdir("/home/velaweb") || (mkdir(".run", 0700) < 0 && errno != EEXIST))
    exit(2);
}
int main(int argc, char **argv) {
  int preview = argc > 1 && !strcmp(argv[1], "preview");
  int maps = argc > 1 && !strcmp(argv[1], "maps");
  int login = argc > 1 && !strcmp(argv[1], "login");
  bool night = !g_strcmp0(getenv("VELA_DARK"), "1");
  user_seat();
  setenv("WEBKIT_DISABLE_COMPOSITING_MODE", "1", 1);
  setenv("WEBKIT_DISABLE_DMABUF_RENDERER", "1", 1);
  setenv("NO_AT_BRIDGE", "1", 1);
  setenv("JSC_useJIT", "false", 1);
  setenv("JSC_useConcurrentGC", "false", 1);
  gtk_init(NULL, NULL);
  style_window(night);
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(window), "Vela Web");
  gtk_window_maximize(GTK_WINDOW(window));
  g_signal_connect(window, "destroy", G_CALLBACK(gtk_main_quit), NULL);
  if (!runtime()) {
    info("WebKit is unavailable. Run vela-install-web from the desktop "
         "Terminal, then open Browser again.");
    return 3;
  }
  GtkWidget *pane = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0),
            *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_style_context_add_class(gtk_widget_get_style_context(bar), "toolbar");
  gtk_container_set_border_width(GTK_CONTAINER(bar), 8);
  control(bar, "‹", 1);
  control(bar, "›", 2);
  control(bar, "Reload", 3);
  address = gtk_entry_new();
  gtk_entry_set_placeholder_text(GTK_ENTRY(address), "Enter an HTTPS address");
  gtk_box_pack_start(GTK_BOX(bar), address, TRUE, TRUE, 0);
  g_signal_connect(address, "activate", G_CALLBACK(load_url), NULL);
  GtkWidget *go = gtk_button_new_with_label("Go");
  gtk_style_context_add_class(gtk_widget_get_style_context(go),
                              "suggested-action");
  gtk_widget_set_size_request(go, 58, 48);
  gtk_box_pack_start(GTK_BOX(bar), go, FALSE, FALSE, 0);
  g_signal_connect(go, "clicked", G_CALLBACK(load_url), NULL);
  control(bar, "Close", 4);
  gtk_container_add(GTK_CONTAINER(window), pane);
  gtk_box_pack_start(GTK_BOX(pane), bar, FALSE, FALSE, 0);
  void *context = webkit_web_context_new_ephemeral();
  // WEBKIT_CACHE_MODEL_DOCUMENT_VIEWER keeps no back-forward page cache.
  webkit_web_context_set_cache_model(context, 0);
  view = webkit_web_view_new_with_context(context);
  g_signal_connect(view, "web-process-terminated", G_CALLBACK(terminated),
                   NULL);
  g_object_unref(context);
  gtk_box_pack_start(GTK_BOX(pane), view, TRUE, TRUE, 0);
  g_signal_connect(view, "notify::uri", G_CALLBACK(updated), NULL);
  webkit_web_view_set_zoom_level(view, 1.06);
  gtk_widget_show_all(window);
  if (preview) {
    char *buf = g_malloc(1048577);
    size_t n = fread(buf, 1, 1048576, stdin);
    buf[n] = 0;
    if (n)
      webkit_web_view_load_html(view, buf, NULL);
    else
      info("Create a self-contained index.html in Projects, then tap Preview "
           "site.");
    g_free(buf);
  } else
    webkit_web_view_load_uri(view, maps ? "https://www.openstreetmap.org/"
                                   : login
                                       ? "https://auth.openai.com/codex/device"
                                       : "https://sabino.pro/vela/");
  gtk_main();
  return 0;
}
