// One opt-in sample in memory. No screenshots, app text, coordinates or
// persistent service. The control socket is the desktop user's private one.
enum { SAMPLE_BEGIN = -14901, SAMPLE_END = -14902, FRAME_LIMIT = 512 };
struct cadence_sample {
  gint64 first;
  int count;
  struct {
    uint32_t at;
    char kind;
  } frames[FRAME_LIMIT];
};
static struct cadence_sample *cadence;
static void stop_sample(void) { g_clear_pointer(&cadence, g_free); }
static void note_frame(void) {
  if (!cadence)
    return;
  gint64 at = g_get_monotonic_time() - cadence->first;
  if (at < 0 || at > 30000000) {
    stop_sample();
    return;
  }
  if (cadence->count >= FRAME_LIMIT)
    return;
  char kind = selection.view.magnifying ? 'X'
              : animation.kind          ? 'T'
              : page == SWITCHER        ? (tasks.dragging ? 'D'
                                           : tasks.coast  ? 'C'
                                                          : 'S')
              : page == HOME            ? (desk.swipe ? 'H' : 'P')
              : page == FREEFORM        ? 'F'
              : lists.physics.drag      ? 'L'
              : lists.physics.coast     ? 'I'
              : page == SETTINGS        ? 'M'
                                        : 'A';
  cadence->frames[cadence->count++] =
      (typeof(cadence->frames[0])){(uint32_t)at, kind};
}
static void control_requests(void) {
  for (;;) {
    int id;
    struct sockaddr_un peer = {0};
    socklen_t size = sizeof peer;
    if (recvfrom(sock, &id, sizeof id, 0, (void *)&peer, &size) != sizeof id)
      return;
    if (id != SAMPLE_BEGIN && id != SAMPLE_END) {
      handle_request(id);
      continue;
    }
    if (size <= offsetof(struct sockaddr_un, sun_path) || size > sizeof peer ||
        peer.sun_path[0])
      continue;
    if (id == SAMPLE_BEGIN) {
      stop_sample();
      if (!locked)
        cadence = g_try_new0(struct cadence_sample, 1);
      if (cadence)
        cadence->first = g_get_monotonic_time();
    }
    if (cadence && g_get_monotonic_time() - cadence->first > 30000000)
      stop_sample();
    const char *status = cadence ? "ok\n" : "inactive\n";
    GString *out = g_string_new(status);
    if (id == SAMPLE_END) {
      if (cadence)
        for (int i = 0; i < cadence->count; i++)
          g_string_append_printf(out, "%c %u\n", cadence->frames[i].kind,
                                 cadence->frames[i].at);
      stop_sample();
    }
    sendto(sock, out->str, out->len, MSG_DONTWAIT | MSG_NOSIGNAL, (void *)&peer,
           size);
    g_string_free(out, true);
  }
}
static int measure_request(bool start) {
  struct sockaddr_un server, local = {.sun_family = AF_UNIX};
  int fd = endpoint(&server);
  if (fd < 0)
    return 1;
  int id = start ? SAMPLE_BEGIN : SAMPLE_END;
  int result = 1;
  if (!bind(fd, (void *)&local, offsetof(struct sockaddr_un, sun_path)) &&
      !connect(fd, (void *)&server, sizeof server) &&
      send(fd, &id, sizeof id, MSG_NOSIGNAL) == sizeof id) {
    struct pollfd wait = {fd, POLLIN, 0};
    if (poll(&wait, 1, 2500) > 0) {
      char buf[FRAME_LIMIT * 16 + 32];
      ssize_t bytes = recv(fd, buf, sizeof buf, 0);
      if (bytes > 0) {
        fwrite(buf, 1, bytes, stdout);
        result = bytes < 3 || memcmp(buf, "ok\n", 3);
      }
    }
  }
  close(fd);
  return result;
}
