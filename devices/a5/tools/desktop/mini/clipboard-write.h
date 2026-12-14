// wl-copy normally detaches a long-lived selection owner. Keep it in the
// foreground instead so that Vela can retire only its own selection on lock.
#ifndef VELA_WL_COPY
#define VELA_WL_COPY "/usr/bin/wl-copy"
#endif
static struct {
  pid_t pid;
  int fd;
  int64_t deadline;
  char *text;
  size_t n, sent;
} copy_job = {.fd = -1};
static void clipboard_stop(bool failed) {
  if (copy_job.fd >= 0)
    close(copy_job.fd);
  retire_helper(copy_job.pid, false);
  if (copy_job.text) {
    explicit_bzero(copy_job.text, copy_job.n);
    g_free(copy_job.text);
  }
  memset(&copy_job, 0, sizeof copy_job);
  copy_job.fd = -1;
  if (failed)
    message("Clipboard unavailable.");
}
static void clipboard_step(int64_t now) {
  if (!copy_job.pid)
    return;
  if (locked || session_lock()) {
    clipboard_stop(false);
    return;
  }
  pid_t r = waitpid(copy_job.pid, NULL, WNOHANG);
  if (r > 0 || (r < 0 && errno == ECHILD)) {
    copy_job.pid = 0;
    clipboard_stop(copy_job.fd >= 0);
    return;
  }
  if (copy_job.fd < 0)
    return;
  if (now >= copy_job.deadline) {
    clipboard_stop(true);
    return;
  }
  if (copy_job.sent < copy_job.n) {
    ssize_t n = write(copy_job.fd, copy_job.text + copy_job.sent,
                      copy_job.n - copy_job.sent);
    if (n > 0)
      copy_job.sent += (size_t)n;
    else if (n < 0 && errno != EINTR && errno != EAGAIN) {
      clipboard_stop(true);
      return;
    }
    if (copy_job.sent < copy_job.n)
      return;
  }
  // A successful write only puts bytes in the kernel. Check that wl-copy
  // actually read them so that a missing executable cannot report success.
  int buffered = 0;
  if (!ioctl(copy_job.fd, FIONREAD, &buffered) && buffered)
    return;
  close(copy_job.fd);
  copy_job.fd = -1;
  explicit_bzero(copy_job.text, copy_job.n);
  g_clear_pointer(&copy_job.text, g_free);
  message("Copied");
}
static void copy_text(const char *text) {
  if (offline || locked || !*text || session_lock())
    return;
  clipboard_stop(false);
  char *args[] = {VELA_WL_COPY, "--foreground", "--type",
                  "text/plain;charset=utf-8", NULL};
  if (!launch_helper(args, &copy_job.fd, NULL, &copy_job.pid, false, false)) {
    message("Clipboard unavailable.");
    return;
  }
  copy_job.text = g_strdup(text);
  copy_job.n = strlen(text);
  copy_job.deadline = ms() + 10000;
  clipboard_step(ms());
}
