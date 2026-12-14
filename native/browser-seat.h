// Open a private Wayland relay and drop the desktop account before
// starting either engine. Unprivileged desktop previews retain their seat.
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
#ifndef VELA_SKIP_WEBKIT_HOME
  if (chdir("/home/velaweb") || (mkdir(".run", 0700) < 0 && errno != EEXIST))
    exit(2);
#endif
}
