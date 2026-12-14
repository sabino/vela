// Launch Alpine's unmodified LibreWolf in its own account. Keep frequent
// SQLite, shader and session writes on tmpfs. The touch UI and desktop
// browser use separate profiles and never run at the same time.
// No profile or content is shared with the system desktop or Codex.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <linux/loop.h>
#include <pwd.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>
#define VELA_SKIP_WEBKIT_HOME
#define SPARES 8
#include "browser-seat.h"
#ifndef VELA_WEB_FILES
#define VELA_WEB_FILES "/usr/local/share/vela/browser"
#endif
#ifndef VELA_WEB_MOUNT
#define VELA_WEB_MOUNT "/run/vela-wolf"
#endif
#define PROFILE "profile"
#define TOUCH "touch"
#ifndef VELA_WEB_SAVE
#define VELA_WEB_SAVE "/home/velaweb/.vela-browser"
#endif
#define MARKER TOUCH "/desktop-request"
// A buffered loop can evict live code by caching the same pages in both
// compressed and decoded form. Configure only our own fresh read-only loop,
// before the mount. Other kernels can continue using ordinary buffered I/O.
static int direct_image(const char *device, const char *cli) {
  char path[128] = "/usr/local/share/vela/librewolf-armv7.sqfs";
  if (cli) {
    if (strlen(cli) != 16 || strspn(cli, "0123456789abcdef") != 16)
      return 2;
    snprintf(path, sizeof path, "/usr/local/share/vela/codex-%s.sqfs", cli);
  }
  if (getuid() || geteuid() || strncmp(device, "/dev/loop", 9) || !device[9] ||
      device[9 + strspn(device + 9, "0123456789")])
    return 2;
  int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  int loop = open(device, O_RDONLY | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
  struct stat image, dev;
  struct loop_info64 info = {0};
  int rc = 1;
  if (fd < 0 || loop < 0 || fstat(fd, &image) || fstat(loop, &dev) ||
      !S_ISREG(image.st_mode) || image.st_uid ||
      (image.st_mode & 0777) != 0600 || image.st_size <= 0 ||
      image.st_size % 4096 || !S_ISBLK(dev.st_mode) ||
      major(dev.st_rdev) != 7 || ioctl(loop, LOOP_GET_STATUS64, &info) ||
      !(info.lo_flags & LO_FLAGS_READ_ONLY) || info.lo_device != image.st_dev ||
      info.lo_inode != image.st_ino || info.lo_offset || info.lo_sizelimit)
    goto done;
  FILE *mounts = fopen("/proc/self/mountinfo", "re");
  if (!mounts)
    goto done;
  bool mounted = false;
  char line[1024];
  while (fgets(line, sizeof line, mounts)) {
    unsigned a, b;
    if (sscanf(line, "%*u %*u %u:%u", &a, &b) == 2 && a == 7 &&
        b == (unsigned)minor(dev.st_rdev))
      mounted = true;
  }
  mounted |= ferror(mounts) != 0;
  fclose(mounts);
  if (!mounted && !ioctl(loop, LOOP_SET_BLOCK_SIZE, 4096UL) &&
      !ioctl(loop, LOOP_SET_DIRECT_IO, 1UL)) {
    (void)posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED);
    rc = 0;
  }
done:
  if (loop >= 0)
    close(loop);
  if (fd >= 0)
    close(fd);
  return rc;
}
static void require(bool v) {
  if (!v)
    exit(2);
}
static void secure_dir(const char *name) {
  struct stat st;
  require(!mkdir(name, 0700) || errno == EEXIST);
  require(!lstat(name, &st) && S_ISDIR(st.st_mode) && !(st.st_mode & 077) &&
          st.st_uid == geteuid());
}
static int read_small(const char *name, char *data, size_t cap) {
  int fd = open(name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0)
    return -1;
  struct stat st;
  int len = -1;
  if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size > 0 &&
      st.st_size <= (off_t)cap) {
    ssize_t k = read(fd, data, cap);
    if (k == st.st_size)
      len = (int)k;
  }
  close(fd);
  return len;
}
static bool copy_changed(const char *in, const char *out, bool replace,
                         bool durable) {
  struct stat st;
  if (!replace && !lstat(out, &st))
    return true;
  enum { LIMIT = 768 * 1024 };
  char *data = malloc(2 * LIMIT);
  if (!data)
    return false;
  int n = read_small(in, data, LIMIT);
  bool ok = n > 0;
  if (ok && (read_small(out, data + LIMIT, LIMIT) != n ||
             memcmp(data, data + LIMIT, n))) {
    char tmp[512];
    int z = snprintf(tmp, sizeof tmp, "%s.XXXXXX", out);
    int fd = z > 0 && z < (int)sizeof tmp ? mkstemp(tmp) : -1;
    ok = fd >= 0;
    if (ok) {
      ok = write(fd, data, n) == n && (!durable || !fdatasync(fd));
      if (close(fd) || !ok || rename(tmp, out)) {
        unlink(tmp);
        ok = false;
      }
    }
  }
  free(data);
  return ok;
}
static const char *site(int argc, char **argv) {
  const char *mode = argc == 2 ? argv[1] : "home";
  if (!strcmp(mode, "desktop") || !strcmp(mode, "home"))
    return "file://" VELA_WEB_FILES "/start.html";
  if (!strcmp(mode, "maps"))
    return "https://www.openstreetmap.org/";
  if (!strcmp(mode, "login"))
    return "https://auth.openai.com/codex/device";
#ifdef VELA_GECKO_TEST
  if (!strcmp(mode, "test"))
    return "file://" VELA_WEB_FILES "/check.html";
#endif
  return NULL;
}
static volatile sig_atomic_t browser_child;
static void interrupted(int sig) {
  if (browser_child > 1)
    kill(browser_child, SIGTERM);
}
static bool run_window(const char *app, const char *profile, const char *url,
                       bool touch) {
  pid_t me = getpid();
  pid_t child = fork();
  if (child < 0)
    return false;
  if (!child) {
    if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != me)
      _exit(2);
    if (touch)
      execl(app, app, "-app", VELA_WEB_FILES "/touch/application.ini",
            "--no-remote", "--profile", profile, (char *)NULL);
    else
      execl(app, app, "--no-remote", "--profile", profile, "--url", url,
            (char *)NULL);
    _exit(2);
  }
  browser_child = child;
  int status;
  while (waitpid(child, &status, 0) < 0)
    if (errno != EINTR)
      return false;
  browser_child = 0;
  return WIFEXITED(status) && !WEXITSTATUS(status);
}
// Checkpoint changes after the window closes. The next launch reads the RAM
// profile immediately, even if the previous flash write is still draining.
static void checkpoint(int lock, bool touch) {
  const char *source =
      touch ? TOUCH "/favorites.json" : PROFILE "/bookmarks.html";
  if (access(source, R_OK))
    return;
  pid_t child = fork();
  if (child != 0)
    return;
  close(lock);
  int gate =
      open("save.lock", O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (gate < 0 || flock(gate, LOCK_EX))
    _exit(0);
  secure_dir(VELA_WEB_SAVE);
  if (touch)
    copy_changed(source, VELA_WEB_SAVE "/favorites.json", true, true);
  else {
    copy_changed(source, VELA_WEB_SAVE "/bookmarks.html", true, true);
    copy_changed(PROFILE "/prefs.js", VELA_WEB_SAVE "/prefs.js", true, true);
  }
  _exit(0);
}
int main(int argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "--direct-image"))
    return direct_image(argv[2], NULL);
  if (argc == 4 && !strcmp(argv[1], "--direct-cli"))
    return direct_image(argv[2], argv[3]);
  if (argc > 2)
    return 2;
  const char *url = site(argc, argv);
  require(url != NULL);
  bool night = getenv("VELA_DARK") && !strcmp(getenv("VELA_DARK"), "1");
  umask(077);
  // This is the browser supervisor, never the session shell or the SSH daemon.
  int adj = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
  if (adj >= 0) {
    (void)!write(adj, "400", 3);
    close(adj);
  }
  (void)!nice(3);
  user_seat();
  require(geteuid() && getegid() &&
          prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0);
  if (getenv("WAYLAND_SOCKET")) {
    int fd = atoi(getenv("WAYLAND_SOCKET"));
    if (fd >= 3)
      close(fd);
    unsetenv("WAYLAND_SOCKET");
  }
  char cache[128];
#ifdef VELA_GECKO_TEST
  strcpy(cache, "/tmp/vela-gecko-check.XXXXXX");
  require(mkdtemp(cache) != NULL);
#else
  snprintf(cache, sizeof cache, "/tmp/vela-gecko-%u", (unsigned)geteuid());
#endif
  secure_dir(cache);
  require(chdir(cache) == 0);
  secure_dir(TOUCH);
  int lock = open("seat.lock", O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
  require(lock >= 0 && !flock(lock, LOCK_EX | LOCK_NB));
  const char *app = VELA_WEB_MOUNT "/librewolf/librewolf";
  const char *libs =
      VELA_WEB_MOUNT "/lib:" VELA_WEB_MOUNT
                     "/librewolf:/usr/local/lib/sgx-mesa/lib:/usr/lib:/lib";
  if (access(app, X_OK)) {
    app = VELA_WEB_MOUNT "/usr/lib/librewolf/librewolf";
    libs = VELA_WEB_MOUNT
        "/usr/lib:" VELA_WEB_MOUNT
        "/usr/lib/librewolf:/usr/local/lib/sgx-mesa/lib:/usr/lib:/lib";
  }
  require(access(app, X_OK) == 0);
  char profile[184];
  setenv("HOME", cache, 1);
  setenv("TMPDIR", cache, 1);
  setenv("XDG_CACHE_HOME", cache, 1);
  setenv("XDG_CONFIG_HOME", cache, 1);
  setenv("XDG_DATA_HOME", cache, 1);
  setenv("XDG_STATE_HOME", cache, 1);
  setenv("MOZ_ENABLE_WAYLAND", "1", 1);
  setenv("GDK_BACKEND", "wayland", 1);
  setenv("MOZ_USE_XINPUT2", "1", 1);
  setenv("NO_AT_BRIDGE", "1", 1);
  setenv("GTK_THEME", night ? "Adwaita:dark" : "Adwaita", 1);
  setenv("LD_LIBRARY_PATH", libs, 1);
  signal(SIGTERM, interrupted);
  signal(SIGINT, interrupted);
  signal(SIGHUP, interrupted);
  bool full = argc == 2 && !strcmp(argv[1], "desktop");
  if (!full) {
    snprintf(profile, sizeof profile, "%s/" TOUCH, cache);
    copy_changed(VELA_WEB_SAVE "/favorites.json", TOUCH "/favorites.json",
                 false, false);
    unlink(MARKER);
    int fd = open(TOUCH "/user.js",
                  O_WRONLY | O_CREAT | O_CLOEXEC | O_TRUNC | O_NOFOLLOW, 0600);
    require(fd >= 0);
    int mode = argc == 2 && !strcmp(argv[1], "maps")    ? 1
               : argc == 2 && !strcmp(argv[1], "login") ? 2
                                                        : 0;
    int written = dprintf(
        fd,
        "user_pref(\"ui.systemUsesDarkTheme\", %d);\n"
        "user_pref(\"layout.css.prefers-color-scheme.content-override\", %d);\n"
        "user_pref(\"vela.startMode\", %d);\n",
        night, night ? 0 : 1, mode);
    require(written > 0 && !close(fd));
    if (!run_window(app, profile, url, true))
      return 3;
    checkpoint(lock, true);
    char request[32];
    // A fixed marker can only open the separate browser's own start page.
    // No page text, URLs, paths or commands cross between the profiles.
    full = read_small(MARKER, request, sizeof request) == 7 &&
           !memcmp(request, "desktop", 7);
    unlink(MARKER);
    if (!full)
      return 0;
    url = "file://" VELA_WEB_FILES "/start.html";
  }
  secure_dir(PROFILE);
  secure_dir(PROFILE "/chrome");
  snprintf(profile, sizeof profile, "%s/" PROFILE, cache);
  copy_changed(VELA_WEB_SAVE "/prefs.js", PROFILE "/prefs.js", false, false);
  bool restore = access(PROFILE "/places.sqlite", F_OK) != 0 &&
                 copy_changed(VELA_WEB_SAVE "/bookmarks.html",
                              PROFILE "/bookmarks.html", true, false);
  require(
      copy_changed(VELA_WEB_FILES "/user.js", PROFILE "/user.js", true, false));
  require(copy_changed(VELA_WEB_FILES "/userChrome.css",
                       PROFILE "/chrome/userChrome.css", true, false));
  int fd =
      open(PROFILE "/user.js", O_WRONLY | O_APPEND | O_CLOEXEC | O_NOFOLLOW);
  require(fd >= 0);
  int rc = dprintf(
      fd,
      "\nuser_pref(\"browser.places.importBookmarksHTML\", %s);\n"
      "user_pref(\"layout.css.prefers-color-scheme.content-override\", %d);\n"
      "user_pref(\"ui.systemUsesDarkTheme\", %d);\n",
      restore ? "true" : "false", night ? 0 : 1, night);
  require(rc > 0 && !close(fd));
  if (!run_window(app, profile, url, false))
    return 3;
  checkpoint(lock, false);
  return 0;
}
