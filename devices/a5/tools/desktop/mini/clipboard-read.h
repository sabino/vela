// Reading a Wayland selection may involve a cold client or a stalled owner.
// Never block dispatch, never paste into a different field or a changed draft.
#ifndef VELA_WL_PASTE
#define VELA_WL_PASTE "/usr/bin/wl-paste"
#endif
static struct {
  pid_t pid;
  int fd, kind, view, panel, cursor;
  unsigned serial;
  int64_t until;
  size_t n;
  char *data;
} paste_job = {.fd = -1};
static void paste_stop(void) {
  if (paste_job.fd >= 0)
    close(paste_job.fd);
  if (paste_job.pid)
    retire_helper(paste_job.pid, false);
  if (paste_job.data) {
    explicit_bzero(paste_job.data, sizeof input);
    g_free(paste_job.data);
  }
  paste_job = (typeof(paste_job)){.fd = -1};
}
static void paste_key(void) {
  if (offline || locked || !edit || session_lock())
    return;
  paste_stop();
  char *args[] = {VELA_WL_PASTE, "--no-newline", "--type", "text", NULL};
  if (!launch_helper(args, NULL, &paste_job.fd, &paste_job.pid, false, false)) {
    message("Clipboard unavailable.");
    return;
  }
  paste_job.kind = edit;
  paste_job.view = page;
  paste_job.panel = panel;
  paste_job.serial = editor_revision;
  paste_job.cursor = note.cursor;
  paste_job.until = ms() + 1550;
  paste_job.data = g_malloc0(sizeof input);
}
static void paste_step(int64_t now) {
  if (!paste_job.pid)
    return;
  if (locked || session_lock() || paste_job.kind != edit ||
      paste_job.view != page || paste_job.panel != panel ||
      editor_revision != paste_job.serial ||
      (text_editing() && paste_job.cursor != note.cursor)) {
    paste_stop();
    return;
  }
  bool ok = false;
  if (now < paste_job.until) {
    size_t left = sizeof(input) - paste_job.n;
    ssize_t n = read(paste_job.fd, paste_job.data + paste_job.n, left);
    if (n < 0 && (errno == EINTR || errno == EAGAIN))
      return;
    if (n > 0) {
      paste_job.n += (size_t)n;
      if (paste_job.n < sizeof input)
        return;
    } else if (!n) {
      int status = 0;
      pid_t p = waitpid(paste_job.pid, &status, WNOHANG);
      if (!p || (p < 0 && errno == EINTR))
        return;
      paste_job.pid = 0;
      ok = p > 0 && WIFEXITED(status) && !WEXITSTATUS(status) && paste_job.n &&
           g_utf8_validate(paste_job.data, paste_job.n, NULL);
    }
  }
  if (ok) {
    remember_key();
    add(paste_job.data);
    dirty = true;
  } else
    message(paste_job.n >= sizeof input ? "Clipboard text is too long."
                                        : "No text on the clipboard.");
  paste_stop();
}
