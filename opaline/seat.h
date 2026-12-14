// SPDX-License-Identifier: GPL-3.0-only
// One SDL window. Pass the already-connected Wayland fd to the app, then
// permanently drop root before opening the network, audio or library.
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <grp.h>
#include <pwd.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static bool private_directory(const char *path) {
  struct stat st;
  return (!mkdir(path, 0700) || errno == EEXIST) && !lstat(path, &st) &&
         S_ISDIR(st.st_mode) && st.st_uid == getuid() && !(st.st_mode & 077);
}
static bool enter_seat(void) {
  umask(077);
  struct rlimit no_core = {0, 0};
  setrlimit(RLIMIT_CORE, &no_core);
  if (!geteuid()) {
    const struct passwd *pw = getpwnam("opaline");
    if (!pw || !pw->pw_uid || !pw->pw_gid ||
        strcmp(pw->pw_dir, "/home/opaline"))
      return false;
    uid_t user = pw->pw_uid;
    gid_t group = pw->pw_gid;
    struct group *audio = getgrnam("audio");
    if (!audio || !audio->gr_gid)
      return false;
    gid_t sound = audio->gr_gid;
    const char *runtime = getenv("XDG_RUNTIME_DIR"),
               *name = getenv("WAYLAND_DISPLAY");
    if (!runtime || !*runtime || !name || !*name || strchr(name, '/'))
      return false;
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    struct sockaddr_un addr = {.sun_family = AF_UNIX};
    if (fd < 3 ||
        snprintf(addr.sun_path, sizeof addr.sun_path, "%s/%s", runtime, name) >=
            (int)sizeof addr.sun_path ||
        connect(fd, (void *)&addr, sizeof addr))
      return false;
    bool night = getenv("VELA_DARK") && !strcmp(getenv("VELA_DARK"), "1");
    if (setgroups(1, &sound) || setgid(group) || setuid(user) ||
        getuid() != user || prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0))
      return false;
    clearenv();
    char tmp[100], sock[24];
    snprintf(tmp, sizeof tmp, "/tmp/opaline-%u", (unsigned)user);
    snprintf(sock, sizeof sock, "%d", fd);
    if (!private_directory(tmp))
      return false;
    setenv("WAYLAND_SOCKET", sock, 1);
    setenv("XDG_RUNTIME_DIR", tmp, 1);
    setenv("XDG_CACHE_HOME", tmp, 1);
    setenv("SDL_VIDEODRIVER", "wayland", 1);
    setenv("SDL_AUDIODRIVER", "alsa", 1);
    setenv("HOME", "/home/opaline", 1);
    setenv("LANG", "C.UTF-8", 1);
    setenv("PATH", "/usr/bin:/bin", 1);
    setenv("VELA_DARK", night ? "1" : "0", 1);
    if (chdir("/home/opaline") || !private_directory("."))
      return false;
  } else {
    char *path = g_build_filename(g_get_user_data_dir(), "opaline", NULL);
    bool ok = !g_mkdir_with_parents(path, 0700) && private_directory(path) &&
              !chdir(path);
    g_free(path);
    if (!ok)
      return false;
  }
  // The same directory lock handles repeated taps as well as shell launches.
  int lock = open(".", O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
  if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB))
    return false;
  signal(SIGPIPE, SIG_IGN);
  return true;
}
