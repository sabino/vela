// Each board has one newest snapshot. A worker gets its own immutable ref.
// Reading a different board, reopening Freeform or editing during a slow flash
// commit cannot replace the newer in-memory copy with stale disk contents.
struct board_copy {
  GBytes *data;
  int64_t since, due;
};
static struct board_copy drawings[3];
static struct drawing_request {
  GThread *thread;
  char *path;
  int tab;
  bool write;
  GBytes *bytes;
  gint result;
} drawing_io;

static GBytes *read_board_file(const char *path) {
  int fd = open(path, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0)
    return errno == ENOENT ? g_bytes_new(NULL, 0) : NULL;
  struct stat st;
  GBytes *bytes = NULL;
  if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 &&
      st.st_size <= 8192 * (off_t)sizeof(struct mark) &&
      !(st.st_size % sizeof(struct mark))) {
    size_t n = st.st_size;
    void *p = g_try_malloc(MAX(1, n));
    if (p && read(fd, p, n) == (ssize_t)n)
      bytes = g_bytes_new_take(p, n);
    else
      g_free(p);
  }
  close(fd);
  return bytes;
}
static void apply_drawing(GBytes *bytes) {
  gsize n = 0;
  const void *p = g_bytes_get_data(bytes, &n);
  if (n)
    memcpy(board.marks, p, n);
  board.count = board.total = n / sizeof(struct mark);
  board.loading = false;
  board.failed = false;
  discard_sheet();
  dirty = true;
}
static bool write_drawing(const char *path, GBytes *bytes) {
  gsize n;
  const char *p = g_bytes_get_data(bytes, &n);
  return g_file_set_contents_full(
      path, p ?: "", n,
      G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE, 0600, NULL);
}
static gpointer drawing_worker(gpointer arg) {
  struct drawing_request *q = arg;
  bool ok;
  if (q->write)
    ok = write_drawing(q->path, q->bytes);
  else
    ok = (q->bytes = read_board_file(q->path)) != NULL;
  g_atomic_int_set(&q->result, ok ? 1 : -1);
  return NULL;
}
static void queue_drawing(int tab, bool write) {
  struct drawing_request *q = &drawing_io;
  q->tab = tab;
  q->write = write;
  q->path = g_strdup(pref(fmt("drawing-%d", tab)));
  if (write) {
    q->bytes = g_bytes_ref(drawings[tab].data);
    drawings[tab].due = drawings[tab].since = 0;
  }
  q->thread = g_thread_try_new("vela-board", drawing_worker, q, NULL);
  if (!q->thread)
    g_atomic_int_set(&q->result, -1);
}
static void drawing_poll(int64_t now) {
  struct drawing_request *q = &drawing_io;
  int result = g_atomic_int_get(&q->result);
  if (result) {
    if (q->thread)
      g_thread_join(q->thread);
    struct board_copy *d = &drawings[q->tab];
    if (q->write) {
      if (result < 0 && !d->due)
        message("Drawing kept in memory. Check free space.");
    } else {
      if (result > 0 && !d->data)
        d->data = g_bytes_ref(q->bytes);
      if (board.marks && board.tab == q->tab && board.loading) {
        if (d->data)
          apply_drawing(d->data);
        else {
          board.failed = true;
          board.loading = false;
          message("Couldn’t open this board. Tap its number to retry.");
        }
      }
    }
    g_clear_pointer(&q->bytes, g_bytes_unref);
    g_free(q->path);
    *q = (struct drawing_request){0};
  }
  if (q->path)
    return;
  if (board.marks && board.loading) {
    queue_drawing(board.tab, false);
    return;
  }
  for (int i = 0; i < COUNT(drawings); ++i)
    if (drawings[i].due && now >= drawings[i].due) {
      queue_drawing(i, true);
      return;
    }
}
static int drawing_timeout(int timeout, int64_t now) {
  int64_t due = drawing_io.path ? now + (board.loading ? 20 : 250) : 0;
  if (!due)
    for (int i = 0; i < COUNT(drawings); i++)
      if (drawings[i].due && (!due || drawings[i].due < due))
        due = drawings[i].due;
  if (!due)
    return timeout;
  int left = CLAMP(due - now, 1, 20000);
  return timeout < 0 ? left : MIN(timeout, left);
}
static void finish_drawing_writes(void) {
  board.loading = false;
  for (;;) {
    drawing_poll(INT64_MAX);
    if (!drawing_io.path)
      break;
    if (drawing_io.thread) {
      g_thread_join(drawing_io.thread);
      drawing_io.thread = NULL;
    }
  }
  for (int i = 0; i < COUNT(drawings); i++)
    g_clear_pointer(&drawings[i].data, g_bytes_unref);
}
static void load_drawing(void) {
  if (offline) {
    GBytes *b = read_board_file(pref(fmt("drawing-%d", board.tab)));
    if (b) {
      apply_drawing(b);
      g_bytes_unref(b);
    }
    return;
  }
  if (drawings[board.tab].data)
    apply_drawing(drawings[board.tab].data);
  else {
    board.loading = true;
    drawing_poll(ms());
  }
}
static void save_board(void) {
  if (!board.marks || board.loading || board.failed)
    return;
  GBytes *bytes = g_bytes_new(board.marks, board.count * sizeof(struct mark));
  if (offline) {
    if (!strcmp(config, CONFIG) || g_mkdir_with_parents(config, 0700) ||
        !write_drawing(pref(fmt("drawing-%d", board.tab)), bytes))
      message("Drawing couldn’t be saved.");
    g_bytes_unref(bytes);
    return;
  }
  struct board_copy *d = drawings + board.tab;
  g_clear_pointer(&d->data, g_bytes_unref);
  d->data = bytes;
  int64_t now = ms();
  if (!d->since)
    d->since = now;
  // Coalesce nearby pen lifts, but also checkpoint during long sessions.
  d->due = MIN(d->since + 15000, now + 2400);
}
