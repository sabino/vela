// GUI-owned child processes. The parent never waits for exec (an executable
// page can be behind a long FTL reclaim), and never reaps unrelated children.
#include <sys/ioctl.h>
#include <sys/prctl.h>
#include <sys/resource.h>

enum { MAX_CLOSING_HELPERS = 12 };
static struct {
  pid_t pid;
  int64_t force_at;
} closing_helpers[MAX_CLOSING_HELPERS];
static int closing_count;
static pid_t draining_server;

static void helper_kill(pid_t pid) {
  if (pid <= 1)
    return;
  // The group is established before the child can launch descendants. Also
  // signal the direct child for cancellation racing setpgid/setsid.
  kill(-pid, SIGKILL);
  kill(pid, SIGKILL);
}
static void reap_helpers(int64_t now) {
  for (int i = 0; i < closing_count;) {
    pid_t pid = closing_helpers[i].pid;
    pid_t r = waitpid(pid, NULL, WNOHANG);
    if (r == pid || (r < 0 && errno == ECHILD)) {
      if (draining_server == pid)
        draining_server = 0;
      closing_helpers[i] = closing_helpers[--closing_count];
      continue;
    }
    if (closing_helpers[i].force_at && now >= closing_helpers[i].force_at) {
      helper_kill(pid);
      closing_helpers[i].force_at = 0;
    }
    i++;
  }
}
static bool helper_room(void) {
  reap_helpers(ms());
  // At most eight GUI-owned children can still be active (service, device
  // request, microphone, speaker, two clipboard clients, installer, WebRTC).
  // Reserve their retirement slots.
  return closing_count <= MAX_CLOSING_HELPERS - 8;
}
static void retire_helper(pid_t pid, bool graceful) {
  if (pid <= 1)
    return;
  if (!graceful)
    helper_kill(pid);
  pid_t r = waitpid(pid, NULL, WNOHANG);
  if (r == pid || (r < 0 && errno == ECHILD))
    return;
  // Every launch checks helper_room. Do not spin, wait, or install a
  // SIGCHLD handler while a process is stuck in uninterruptible I/O.
  if (closing_count < MAX_CLOSING_HELPERS) {
    closing_helpers[closing_count].pid = pid;
    closing_helpers[closing_count++].force_at = graceful ? ms() + 8000 : 0;
  }
}
static void helper_close_extra(void) {
#ifdef SYS_close_range
  if (!syscall(SYS_close_range, 3u, ~0u, 0u))
    return;
#endif
  struct rlimit limit;
  if (getrlimit(RLIMIT_NOFILE, &limit) < 0)
    _exit(126);
  for (rlim_t i = 3; i < limit.rlim_cur; i++)
    close((int)i);
}
static void enter_codex_user(pid_t owner);
// Ensure dup2 cannot accidentally overwrite another pipe end even if a
// headless shell was launched without all three standard descriptors.
static bool helper_lift_fd(int *fd) {
  if (*fd < 0)
    return false;
  if (*fd <= 2) {
    int moved = fcntl(*fd, F_DUPFD_CLOEXEC, 3);
    if (moved < 0)
      return false;
    close(*fd);
    *fd = moved;
  }
  return true;
}
static bool helper_pipe(int fds[2]) {
  if (pipe2(fds, O_CLOEXEC) < 0)
    return false;
  if (helper_lift_fd(&fds[0]) && helper_lift_fd(&fds[1]))
    return true;
  close(fds[0]);
  close(fds[1]);
  fds[0] = fds[1] = -1;
  return false;
}
static bool helper_output_pipe(int fds[2]) {
  if (!helper_pipe(fds))
    return false;
  if (fcntl(fds[0], F_SETFL, O_NONBLOCK) == 0)
    return true;
  close(fds[0]);
  close(fds[1]);
  fds[0] = fds[1] = -1;
  return false;
}
static bool launch_helper(char *const argv[], int *input, int *output,
                          pid_t *pid, bool service, bool microphone) {
  int tx[2] = {-1, -1}, rx[2] = {-1, -1};
  if (!helper_room())
    return false;
  if ((input && (!helper_pipe(tx) || fcntl(tx[1], F_SETFL, O_NONBLOCK) < 0)) ||
      (output && !helper_output_pipe(rx)))
    goto fail;
  pid_t owner = getpid();
  pid_t child = fork();
  if (child < 0)
    goto fail;
  if (!child) {
    if (setpgid(0, 0) < 0 || prctl(PR_SET_PDEATHSIG, SIGKILL) ||
        getppid() != owner)
      _exit(126);
    int devnull = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (!helper_lift_fd(&devnull) || dup2(input ? tx[0] : devnull, 0) < 0 ||
        dup2(output ? rx[1] : devnull, 1) < 0 || dup2(devnull, 2) < 0)
      _exit(126);
    helper_close_extra();
    signal(SIGPIPE, SIG_DFL);
    signal(SIGTERM, SIG_DFL);
    signal(SIGCHLD, SIG_DFL);
    sigset_t empty;
    sigemptyset(&empty);
    sigprocmask(SIG_SETMASK, &empty, NULL);
    if (service) {
      // Keep the compositor and PCM helpers ahead of a cold app-server.
      (void)!nice(4);
#ifndef VELA_SU
      // The on-device wrapper checks id -un and starts its own clean
      // environment. The host fixture runs under its private test user.
      char *env[] = {"HOME=/home/mini",
                     "USER=codexmini",
                     "LOGNAME=codexmini",
                     "LANG=C.UTF-8",
                     "SHELL=/bin/sh",
                     "PATH=/usr/local/bin:/usr/bin:/bin",
                     NULL};
      enter_codex_user(owner);
      execve(argv[0], argv, env);
      _exit(127);
#endif
    }
    if (microphone && !access(LOCK, F_OK))
      _exit(125);
    execv(argv[0], argv);
    _exit(127);
  }
  // The child also calls setpgid before exec. If exec won the race the
  // parent's call may report EACCES; the process group is already in place.
  setpgid(child, child);
  *pid = child;
  if (input) {
    close(tx[0]);
    *input = tx[1];
  }
  if (output) {
    close(rx[1]);
    *output = rx[0];
  }
  return true;
fail:
  for (int i = 0; i < 2; i++) {
    if (tx[i] >= 0)
      close(tx[i]);
    if (rx[i] >= 0)
      close(rx[i]);
  }
  return false;
}

// MemAvailable includes reclaimable cache. Do not count swap as RAM. A
// measured P105 server used ~204 MiB RSS, while a 28 MiB movie may also
// temporarily occupy 28 MiB of dirty page cache during its durable write.
static bool codex_media_busy(void);
static bool service_fits(long available_kib, bool saving) {
  return available_kib < 0 || available_kib >= (saving ? 248L : 192L) * 1024;
}
static long available_memory_kib(void) {
  char b[1024];
  int fd = open("/proc/meminfo", O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return -1;
  ssize_t n = read(fd, b, sizeof b - 1);
  close(fd);
  if (n <= 0)
    return -1;
  b[n] = 0;
  const char *s = strstr(b, "MemAvailable:");
  long amount = -1;
  if (s && sscanf(s, "MemAvailable: %ld", &amount) == 1)
    return amount;
  return -1;
}
