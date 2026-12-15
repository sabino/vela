// Only Vela's own foreground games are frozen. A minimized browser may
// have a download, and a terminal may be running a long-lived command.
// Use the compositor's close protocol for every window, including games.
static bool game_paused(const char *key) {
  struct app_job *j = client_for(key);
  return j && j->paused;
}
static void resume_game(const char *key) {
  struct app_job *j = client_for(key);
  if (j && j->paused && client_signal(j, SIGCONT))
    j->paused = false;
  if (j)
    j->due = 0;
}
static void retire_clients(void) {
  for (int i = 0; i < COUNT(clients); i++) {
    struct app_job *a = clients + i;
    if (!a->pid)
      continue;
    int status = 0;
    pid_t p = waitpid(a->pid, &status, WNOHANG);
    if (!p || (p < 0 && errno != ECHILD))
      continue;
    if (a->fd >= 0)
      close(a->fd);
    if (a->game || !strcmp(a->key, "browser") ||
        !strcmp(a->key, "desktop/vela-lite.desktop") ||
        !strcmp(a->key, "opaline"))
      clear_launch(a->key);
    if (a->controller) {
      struct app_job *game = client_for("desktop/supertux-screenpad.desktop");
      if (game && a->due == 0)
        game->pad_failed = true;
    } else if (p > 0 && WIFEXITED(status) && WEXITSTATUS(status) != 0 &&
               (a->game || WEXITSTATUS(status) >= 126 ||
                !strcmp(a->key, "browser") ||
                !strcmp(a->key, "desktop/vela-lite.desktop") ||
                !strcmp(a->key, "opaline")))
      message("Couldn’t open the app.");
    *a = (struct app_job){0};
  }
}
static void background_step(int64_t now) {
  retire_clients();
  bool show_controls = false;
  for (int i = 0; i < COUNT(clients); i++) {
    struct app_job *a = clients + i;
    if (!a->pid || !a->game)
      continue;
    bool shown = false, alive = false, closing = false;
    for (struct win *w = wins; w; w = w->next)
      if (!strcmp(a->key, w->key)) {
        a->has_window = alive = true;
        shown |= !w->minimized;
        closing |= w->closing;
      }
    if (!a->has_window)
      continue;
    if ((shown && !locked) || closing || !alive) {
      if (a->paused)
        resume_game(a->key);
      a->due = 0;
      if (shown && !locked && !panel && !closing && !a->pad_failed &&
          !strcmp(a->key, "desktop/supertux-screenpad.desktop"))
        show_controls = true;
    } else if (!a->paused) {
      if (!a->due)
        a->due = now + 380; // let SDL release focus and drain sound
      if (now >= a->due) {
        a->paused = client_signal(a, SIGSTOP);
        a->due = a->paused ? 0 : now + 2000;
        if (page == SWITCHER)
          dirty = true;
      }
    }
  }
  // Run the preset separately. Stop it before exposing Home so it can
  // release the touch grab and hardware overlay even with the game asleep.
  struct app_job *pad = client_for("@controller");
  if (show_controls && !pad)
    launch("/usr/local/bin/screenpad", "supertux");
  if (!show_controls && pad && !pad->due) {
    client_signal(pad, SIGTERM);
    pad->due = now + 1500;
  } else if (pad && pad->due && now > pad->due) {
    client_signal(pad, SIGKILL);
    pad->due = now + 3000;
  }
}
static int client_poll(struct pollfd *fds, int wait, int64_t now) {
  for (int i = 0; i < COUNT(clients); ++i) {
    struct app_job *a = clients + i;
    fds[i] = (struct pollfd){.fd = a->pid ? a->fd : -1, .events = POLLIN};
    if (!a->pid)
      continue;
    if (a->due || a->fd < 0) {
      int next = a->due ? CLAMP(a->due - now, 1, 1200) : 1200;
      wait = wait < 0 ? next : MIN(wait, next);
    }
  }
  return wait;
}
static void close_clients(void) {
  for (int i = 0; i < COUNT(clients); ++i) {
    struct app_job *a = clients + i;
    if (!a->pid)
      continue;
    if (a->paused)
      client_signal(a, SIGCONT);
    if (a->controller)
      client_signal(a, SIGTERM);
    if (a->fd >= 0)
      close(a->fd);
  }
}
