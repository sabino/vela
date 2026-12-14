// Spawn only from Vela's catalog. exec(), launcher validation and cold ELF
// faults run in the new process. A missed storage deadline cannot block input.
#include <sys/syscall.h>
struct app_job {
  pid_t pid;
  int fd;
  char key[196];
  bool game, controller, paused, has_window, pad_failed;
  int64_t due;
};
static struct app_job clients[24];
static struct app_job *client_for(const char *key) {
  if (!key || !*key)
    return NULL;
  for (int j = 0; j < COUNT(clients); j++)
    if (clients[j].pid > 1 && !strcmp(clients[j].key, key))
      return &clients[j];
  return NULL;
}
static bool browser_starting(void) {
  struct app_job *a = client_for("browser");
  return a && !a->has_window && !covered && !panel &&
         (page == HOME || page == STORE || page == LIBRARY || page == CODEX);
}
static int client_pidfd(pid_t p) {
#ifdef SYS_pidfd_open
  return syscall(SYS_pidfd_open, p, 0);
#else
  return -1;
#endif
}
static bool client_signal(struct app_job *a, int sig) {
  // These are private children until this table alone reaps them. Never
  // signal a desktop pid inferred from a title, a key or a process name.
  if (!a || a->pid <= 1)
    return false;
#ifdef SYS_pidfd_send_signal
  if (a->fd >= 0)
    return !syscall(SYS_pidfd_send_signal, a->fd, sig, NULL, 0);
#endif
  return !kill(a->pid, sig);
}
static const char *direct_game(const char *desktop) {
  if (!strcmp(desktop, "supertux-screenpad.desktop") ||
      !strcmp(desktop, "supertux2.desktop"))
    return "/usr/bin/supertux2";
  if (!strcmp(desktop, "neverball.desktop"))
    return "/usr/bin/neverball";
  if (!strcmp(desktop, "numptyphysics.desktop"))
    return "/usr/bin/numptyphysics";
  return NULL;
}
static int open_desktop_file(const char *file) {
  if (!desktop_name(file))
    return 2;
  for (int j = 0; j < COUNT(system_dirs); j++) {
    char *path = g_build_filename(system_dirs[j], file, NULL);
    bool exists = !access(path, F_OK);
    struct entry check = {0};
    bool ok = exists && read_launcher(path, file, &check);
    g_free(path);
    if (ok) {
      const char *game = direct_game(file);
      if (game)
        execl(game, game, (char *)NULL);
      else
        execl("/usr/bin/gtk-launch", "gtk-launch", file, (char *)NULL);
      return 126;
    }
    if (exists)
      break;
  }
  return 127;
}
static void launch(const char *prog, const char *arg) {
  if (offline) {
    message("External programs are disabled in preview.");
    return;
  }
  bool desktop = !strcmp(prog, "gtk-launch") && arg && desktop_name(arg);
  bool browser = !strcmp(prog, "vela-web");
  bool pad = !strcmp(prog, "/usr/local/bin/screenpad");
  bool game = desktop && direct_game(arg) != NULL;
  char key[196] = "";
  if (browser)
    strcpy(key, "browser");
  if (pad)
    strcpy(key, "@controller");
  if (desktop)
    snprintf(key, sizeof key, "desktop/%s", arg);
  if (!strcmp(prog, "vela-open") && arg)
    snprintf(key, sizeof key, "my/%s", arg);
  if ((browser || pad || game) && client_for(key)) {
    if (!pad)
      message("Already starting or closing…");
    return;
  }
  struct app_job *slot = NULL;
  for (int i = 0; i < COUNT(clients); ++i)
    if (!clients[i].pid) {
      slot = clients + i;
      break;
    }
  if (!slot) {
    message("Close an app to launch another.");
    return;
  }
  if (browser || game) {
    long k = available_memory_kib();
    if (k >= 0 && k < (browser ? 164 : 100) * 1024L) {
      message("Close an unused app to free memory.");
      return;
    }
  }
  char primary[256], fallback[256], extra[256];
  bool absolute = prog[0] == '/';
  snprintf(primary, sizeof primary, "%s%s", absolute ? "" : "/usr/local/bin/",
           prog);
  snprintf(fallback, sizeof fallback, "/usr/bin/%s", prog);
  snprintf(extra, sizeof extra, "/bin/%s", prog);
  char **env = application_environment();
  if (dark)
    env = g_environ_setenv(env, "GTK_THEME", "Adwaita:dark", true);
  const char *argv[] = {prog, arg, NULL};
  const char *delegate[] = {"cascadia-mini", "--open-desktop", arg, NULL};
  pid_t owner = getpid(), pid = fork();
  if (pid == 0) {
    if (setsid() < 0)
      _exit(126);
    signal(SIGPIPE, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    signal(SIGINT, SIG_DFL);
    signal(SIGCHLD, SIG_DFL);
    helper_close_extra();
    if (pad || game) {
      if (prctl(PR_SET_PDEATHSIG, pad ? SIGTERM : SIGCONT) ||
          getppid() != owner)
        _exit(126);
    }
    if (game || browser) {
      int adj = open("/proc/self/oom_score_adj", O_WRONLY | O_CLOEXEC);
      if (adj >= 0) {
        (void)!write(adj, "300", 3);
        close(adj);
      }
    }
    if (desktop)
      execve("/proc/self/exe", (char **)delegate, env);
    else {
      execve(primary, (char **)argv, env);
      if (!absolute && errno == ENOENT)
        execve(fallback, (char **)argv, env);
      if (!absolute && errno == ENOENT)
        execve(extra, (char **)argv, env);
    }
    _exit(127);
  }
  g_strfreev(env);
  if (pid < 0) {
    message("Couldn’t start the app.");
    return;
  }
  *slot = (struct app_job){
      .pid = pid, .fd = client_pidfd(pid), .game = game, .controller = pad};
  g_strlcpy(slot->key, key, sizeof slot->key);
}
