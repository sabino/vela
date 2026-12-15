// SPDX-License-Identifier: GPL-2.0-or-later
// A single-process GTK client needs one display connection. No relay,
// background tab service or credentials from the desktop process.
#include <errno.h>
#include <fcntl.h>
#include <fontconfig/fontconfig.h>
#include <grp.h>
#include <pwd.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static void lite_require(int ok) {
  if (!ok)
    _exit(2);
}
static void lite_start(int argc) {
  if (geteuid() == 0) {
    lite_require(argc == 1);
    struct passwd *pw = getpwnam("velaweb");
    lite_require(pw && pw->pw_uid && pw->pw_gid);
    uid_t uid = pw->pw_uid;
    gid_t gid = pw->pw_gid;
    bool night = !g_strcmp0(getenv("VELA_DARK"), "1");
    const char *base = getenv("XDG_RUNTIME_DIR");
    const char *name = getenv("WAYLAND_DISPLAY");
    if (!base)
      base = "/tmp/xdg-0";
    if (!name)
      name = "wayland-0";
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    int n = snprintf(addr.sun_path, sizeof addr.sun_path, "%s/%s", base, name);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    lite_require(*name != '/' && n > 0 && n < (int)sizeof addr.sun_path &&
                 fd >= 0 &&
                 !connect(fd, (struct sockaddr *)&addr, sizeof addr));
    lite_require(!setgroups(0, NULL) && !setgid(gid) && !setuid(uid) &&
                 getuid() == uid && getgid() == gid);
    lite_require(!prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0));
    umask(077);
    clearenv();
    char buf[32];
    snprintf(buf, sizeof buf, "%d", fd);
    lite_require(!setenv("WAYLAND_SOCKET", buf, 1));
    setenv("GDK_BACKEND", "wayland", 1);
    setenv("GTK_THEME", night ? "Adwaita:dark" : "Adwaita", 1);
    setenv("VELA_DARK", night ? "1" : "0", 1);
    setenv("HOME", "/home/velaweb", 1);
    setenv("LANG", "en_US.UTF-8", 1);
    setenv("PATH", "/usr/bin:/bin", 1);
    setenv("NO_AT_BRIDGE", "1", 1);
    setenv("GSETTINGS_BACKEND", "memory", 1);
    lite_require(!chdir("/home/velaweb"));
    const char *runtime = "/tmp/vela-lite";
    struct stat st;
    lite_require((!mkdir(runtime, 0700) || errno == EEXIST) &&
                 !lstat(runtime, &st) && S_ISDIR(st.st_mode) &&
                 st.st_uid == uid && !(st.st_mode & 077));
    setenv("XDG_RUNTIME_DIR", runtime, 1);
    setenv("XDG_CACHE_HOME", runtime, 1);
    setenv("XDG_STATE_HOME", runtime, 1);
    setenv("TMPDIR", runtime, 1);
    int lock = open("/tmp/vela-lite/window.lock",
                    O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    lite_require(lock >= 0 && !flock(lock, LOCK_EX | LOCK_NB));
  }
  g_set_prgname("vela-lite");
  g_set_application_name("Web Lite");
}
static void lite_style(void) {
  const char *font = "/usr/local/share/cascadia-mini/Inter.ttf";
  if (!access(font, R_OK))
    FcConfigAppFontAddFile(FcConfigGetCurrent(), (const FcChar8 *)font);
  GtkCssProvider *css = gtk_css_provider_new();
  const char *path = !g_strcmp0(getenv("VELA_DARK"), "1")
                         ? GTK_RESPATH "night.css"
                         : GTK_RESPATH "light.css";
  if (gtk_css_provider_load_from_path(css, path, NULL))
    gtk_style_context_add_provider_for_screen(
        gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
        GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  g_object_unref(css);
}
