// Task Manager and Services share a single bounded, on-demand snapshot.
#include "process-sample.h"
enum {
  PM_UPDATE = 13000,
  PM_BACK,
  PM_SERVICES,
  PM_END,
  PM_FORCE,
  PM_STOP,
  PM_CANCEL,
  PM_APPLY,
  PM_CHANGE_SERVICE,
  PM_SERVICE_BACK,
  PM_INSPECT,
  PM_SCOPE = 13050,
  PM_FILTER = 13020,
  PM_SORT = 13030,
  PM_METRIC = 13040,
  PM_ROW = 13100,
  PM_TOGGLE = 14200,
  PM_LIMIT_ID = 15000
};
enum { PM_LIST, PM_PERFORMANCE, PM_PROCESS };
typedef struct {
  int id, count;
  const PMRow *representative;
  PMCount rss;
} PMUnitRow;
typedef struct {
  PMSample *snapshot;
  const PMRow *order[PM_LIMIT];
  PMUnitRow units[PM_LIMIT + 64], *service_order[PM_LIMIT + 64];
  int visible, unit_count, service_count, running_services, points;
  int64_t times[PM_HISTORY];
  double history[4][PM_HISTORY];
} PMData;
typedef struct {
  PMSample *snapshot;
  int ready, token;
} PMScan;
static struct {
  PMData *data;
  PMScan *scan;
  int active, token, view, metric, sort, filter, scope, confirm, service,
      detail, pending;
  bool desc, paused, turn_on, want_on, live;
  PMRow selected;
  int64_t due, confirm_at, term_at, check_until;
  int x, w, top, bottom, scroll, extent, origin;
  bool tracking, dragging;
  double first_y, last_y, speed;
  int64_t last, coast;
} pm = {.sort = 2, .desc = true};

// Cache only the rows crossing the viewport during a drag or momentum.
// Cached pixels live for the gesture, never for the life of the launcher.
typedef struct {
  cairo_surface_t *pixels;
  int index, w, h, style;
} PMStrip;
static PMStrip pm_strips[14];
static void pm_discard_rows(void) {
  for (int i = 0; i < COUNT(pm_strips); i++)
    if (pm_strips[i].pixels)
      g_clear_pointer(&pm_strips[i].pixels, cairo_surface_destroy);
}
static void pm_blit(PMStrip *strip, int x, int y) {
  cairo_save(g);
  cairo_set_source_surface(g, strip->pixels, x, y);
  cairo_rectangle(g, x, y, strip->w, strip->h);
  cairo_fill(g);
  cairo_restore(g);
}
static bool pm_prepare_row(int index, int x, int y, int w, int h,
                           cairo_t **dest) {
  *dest = NULL;
  if ((!pm.dragging && !pm.coast) ||
      (pm.data->snapshot->memory &&
       pm.data->snapshot->available < 72u * 1024 * 1024))
    return true;
  int count = (pm.bottom - pm.top + h - 1) / h + 1;
  if (count < 1 || count > COUNT(pm_strips) || w > 1024)
    return true;
  int style = dark | large_type << 1 | bold_type << 2 | contrast << 3 |
              icon_mode << 4 | tint_index << 8;
  PMStrip *strip = &pm_strips[index % count];
  if (strip->pixels && strip->index == index && strip->style == style &&
      strip->w == w && strip->h == h) {
    pm_blit(strip, x, y);
    return false;
  }
  if (strip->pixels && (strip->w != w || strip->h != h))
    g_clear_pointer(&strip->pixels, cairo_surface_destroy);
  if (!strip->pixels) {
    strip->pixels = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    if (cairo_surface_status(strip->pixels)) {
      g_clear_pointer(&strip->pixels, cairo_surface_destroy);
      return true;
    }
  }
  strip->index = index;
  strip->w = w;
  strip->h = h;
  strip->style = style;
  *dest = g;
  g = cairo_create(strip->pixels);
  cairo_translate(g, -x, -y);
  cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
  src(paper(WHITE), 1);
  cairo_paint(g);
  return true;
}
static void pm_finish_row(int index, int x, int y, int h, cairo_t *dest) {
  if (!dest)
    return;
  cairo_destroy(g);
  g = dest;
  int count = (pm.bottom - pm.top + h - 1) / h + 1;
  pm_blit(&pm_strips[index % count], x, y);
}
static void pm_note(int x, int y, int w, int align, const char *text) {
  int maxchars = w / (large_type ? 10 : 9);
  if ((int)g_utf8_strlen(text, -1) <= maxchars) {
    txt(x, y, 15, 510, MUTED, align, w, text);
    return;
  }
  char first[160];
  g_strlcpy(first, text, sizeof first);
  char *split = g_utf8_offset_to_pointer(first, maxchars);
  while (split > first && *split != ' ')
    split--;
  if (split == first) {
    txt(x, y, 15, 510, MUTED, align, w, text);
    return;
  }
  *split = 0;
  txt(x, y - 11, 15, 510, MUTED, align, w, first);
  txt(x, y + 12, 15, 510, MUTED, align, w, split + 1);
}
static void pm_viewport(int x, int w, int top, int bottom, int height) {
  pm.x = x;
  pm.w = w;
  pm.top = top;
  pm.bottom = bottom;
  pm.extent = MAX(0, height - (bottom - top));
  pm.scroll = CLAMP(pm.scroll, 0, pm.extent);
}
static void pm_hit(int id, int x, int y, int w, int h) {
  int a = MAX(y, pm.top), b = MIN(y + h, pm.bottom);
  if (b > a)
    hit(id, x, a, w, b - a);
}
static void pm_scrollbar(void) {
  if (!pm.extent)
    return;
  int area = pm.bottom - pm.top - 16;
  int length = MAX(25, area * area / (area + pm.extent));
  double y = pm.top + 8 + (area - length) * (double)pm.scroll / pm.extent;
  box(pm.x + pm.w - 6, y, 3, length, 1.5, lettering(MUTED),
      pm.dragging ? .65 : .29);
}
static void pm_segments(int x, int y, int w, const char *const *labels, int n,
                        int choice, int base) {
  box(x, y, w, 45, 22, dark ? 0x252529 : 0xe4e4e9, 1);
  for (int i = 0; i < n; i++) {
    int a = x + i * w / n, b = x + (i + 1) * w / n;
    if (choice == i)
      box(a + 3, y + 3, b - a - 6, 39, 20, dark ? 0x505055 : WHITE, 1);
    txt((a + b) / 2, y + 22, 16, choice == i ? 660 : 510, INK, C, b - a - 14,
        labels[i]);
    hit(base + i, a, y, b - a, 45);
  }
}
static const char *pm_size(double bytes, bool rate) {
  if (bytes < 0)
    return "—";
  const char *unit = "B";
  if (bytes >= 1073741824.) {
    bytes /= 1073741824.;
    unit = "GiB";
  } else if (bytes >= 1048576.) {
    bytes /= 1048576.;
    unit = "MiB";
  } else if (bytes >= 1024.) {
    bytes /= 1024.;
    unit = "KiB";
  }
  return fmt(bytes >= 10 || bytes == 0 ? "%.0f %s%s" : "%.1f %s%s", bytes, unit,
             rate ? "/s" : "");
}
static const char *pm_percent(double value) {
  if (value < 0)
    return "—";
  if (value > 0 && value < .05)
    return "<0.1%";
  return fmt(value >= 10 || value == 0 ? "%.0f%%" : "%.1f%%", value);
}
static const char *pm_state(char state) {
  switch (state) {
  case 'R':
    return "Running";
  case 'S':
    return "Sleeping";
  case 'D':
    return "Waiting on I/O";
  case 'T':
  case 't':
    return "Stopped";
  case 'Z':
    return "Exited";
  case 'I':
    return "Idle";
  default:
    return "Other";
  }
}
static bool pm_matches_managed(const PMRow *, int);
static bool pm_can_signal(const PMSample *, const PMRow *);
static bool pm_signal_exact(const PMRow *target, int sig, int unit) {
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
  if (!target || target->pid <= 1 || target->pid == getpid() ||
      target->kernel || !target->birth || target->state == 'D' ||
      target->state == 'Z')
    return false;
  int fd = (int)syscall(SYS_pidfd_open, target->pid, 0);
  if (fd < 0)
    return false;
  PMRow fresh;
  bool ok = pm_process(target->pid, &fresh, 4096) && pm_same(target, &fresh);
  if (ok) {
    fresh.service = pm_identify(&fresh);
    ok = unit ? sig == SIGTERM && pm_matches_managed(&fresh, unit)
              : pm.data && pm_can_signal(pm.data->snapshot, &fresh) &&
                    (sig == SIGTERM || sig == SIGKILL || sig == SIGSTOP ||
                     sig == SIGCONT);
  }
  // Do not fall back to kill(pid) if this kernel lacks pidfd support.
  if (ok)
    ok = !session_lock() && !syscall(SYS_pidfd_send_signal, fd, sig, NULL, 0);
  close(fd);
  return ok;
#else
  (void)target;
  (void)sig;
  (void)unit;
  return false;
#endif
}
static void pm_service_details(int, int);
#include "services.h"
static void stop_blue_owner(guint32 pid) {
  // The worker uses only a local sample. The managed-service path checks
  // executable, UID and start time before signalling the pinned process.
  PMRow r;
  if (pid <= 1 || pid > INT_MAX || !pm_process((int)pid, &r, 4096))
    return;
  r.service = pm_identify(&r);
  if (r.service != PS_BLUE || !pm_signal_exact(&r, SIGTERM, PS_BLUE))
    return;
  for (int i = 0; i < 24; i++) {
    PMRow check;
    if (!pm_process((int)pid, &check, 4096) || !pm_same(&r, &check) ||
        check.state == 'Z')
      break;
    g_usleep(50000);
  }
}
static bool pm_can_signal(const PMSample *s, const PMRow *r) {
  if (!s || !r || r->pid <= 1 || r->pid == getpid() || r->kernel ||
      r->service || r->terminal || !r->birth || r->state == 'D' ||
      r->state == 'Z')
    return false;
  // Most graphical apps run as root on P105. Allow only recognized user
  // applications there. Never guess that a new root daemon is disposable.
  if (!r->uid && !r->screenpad_editor && !pm_app_name(r->name))
    return false;
  static const char *const protected[] = {"sh",
                                          "ash",
                                          "bash",
                                          "busybox",
                                          "sudo",
                                          "su",
                                          "ssh",
                                          "sshd",
                                          "sshd-session",
                                          "dropbear",
                                          "login",
                                          "getty",
                                          "codex",
                                          "vela-dictate",
                                          "mini-check",
                                          "mini-session",
                                          "arecord",
                                          "aplay",
                                          "swayidle",
                                          "p105-keys",
                                          "task-killer",
                                          "cascadia-locksc",
                                          "cascadia-idle-l",
                                          "cascadia-osd-ke",
                                          "z2-boot"};
  const PMRow *p = r;
  for (int depth = 0; depth < 24; depth++) {
    for (int i = 0; i < COUNT(protected); i++)
      if (!strcmp(p->name, protected[i]))
        return false;
    if (p->parent <= 1 || p->parent == getpid())
      return true;
    p = pm_find(s, p->parent);
    if (!p)
      return false;
    if (p->service == PS_DESKTOP || p->service == PS_SHELL)
      return true;
    if (p->service == PS_SSH || p->service == PS_CONSOLE ||
        p->service == PS_RESCUE)
      return false;
  }
  return false;
}
static const PMRow *pm_current(void) {
  const PMRow *r = pm.data ? pm_find(pm.data->snapshot, pm.selected.pid) : NULL;
  return pm_same(r, &pm.selected) ? r : NULL;
}
static int pm_visible(void) {
  if (locked || panel || covered || edit)
    return 0;
  if (page == TASKS)
    return 1;
  return page == SETTINGS && section == SERVICES ? 2 : 0;
}
static bool pm_app(const PMRow *r) {
  return !r->kernel && (r->service == PS_SHELL || r->screenpad_editor ||
                        pm_app_name(r->name) || !strcmp(r->name, "codex") ||
                        (!r->service && r->uid != 0));
}
static const char *pm_title(const PMRow *r) {
  if (r->screenpad_editor)
    return "Screenpad";
  if (!strcmp(r->name, "vela-opaline"))
    return "YouTube";
  if (!strcmp(r->name, "librewolf"))
    return "LibreWolf";
  if (!strcmp(r->name, "codex"))
    return "Codex";
  if (!strcmp(r->name, "supertux2") || !strcmp(r->name, "supertux"))
    return "SuperTux";
  if (!strcmp(r->name, "neverball"))
    return "Neverball";
  if (!strcmp(r->name, "numptyphysics"))
    return "Numpty Physics";
  if (!strcmp(r->name, "vela-browser"))
    return "Browser";
  return r->service > 0 ? pm_units[r->service].title : r->name;
}
static int pm_badge(const PMRow *r) {
  if (!strcmp(r->name, "vela-opaline"))
    return OPALINE;
  if (!strcmp(r->name, "codex"))
    return CODEX;
  if (!strcmp(r->name, "supertux2") || !strcmp(r->name, "supertux") ||
      !strcmp(r->name, "neverball") || !strcmp(r->name, "numptyphysics"))
    return GAMES;
  if (!strcmp(r->name, "vela-browser") || !strcmp(r->name, "librewolf") ||
      !strcmp(r->name, "vela-gecko"))
    return WEB;
  if (r->screenpad_editor || !strcmp(r->name, "screenpad"))
    return GAMES;
  switch (r->service) {
  case PS_CLOCK:
  case PS_NTP:
    return CLOCK;
  case PS_WIFI:
  case PS_DHCP:
    return WIFI;
  case PS_BLUE:
    return BT;
  case PS_IDLE:
  case PS_LOCK:
  case PS_BUTTONS:
    return PADLOCK;
  case PS_SSH:
  case PS_CONSOLE:
    return TERMINAL;
  case PS_ALARMS:
  case PS_REMINDERS:
    return REMINDERS;
  case PS_SHELL:
    return TASKS;
  case PS_DESKTOP:
    return DISPLAY;
  case PS_BOOT:
    return SETTINGS;
  default:
    return -1;
  }
}
static int pm_compare(const void *left, const void *right) {
  const PMRow *a = *(const PMRow *const *)left,
              *b = *(const PMRow *const *)right;
  int cmp = 0;
  switch (pm.sort) {
  case 0:
    cmp = g_ascii_strcasecmp(pm_title(a), pm_title(b));
    break;
  case 1:
    cmp = pm_by_pid(a, b);
    break;
  case 2:
    cmp = (a->cpu > b->cpu) - (a->cpu < b->cpu);
    break;
  case 3:
    cmp = (a->rss > b->rss) - (a->rss < b->rss);
    break;
  case 4:
    cmp = strcmp(pm_state(a->state), pm_state(b->state));
    break;
  }
  if (cmp)
    return pm.desc ? -cmp : cmp;
  if (pm.sort == 2 && a->rss != b->rss)
    return a->rss > b->rss ? -1 : 1;
  return pm_by_pid(a, b);
}
static void pm_sort(void) {
  PMData *d = pm.data;
  if (!d || !d->snapshot)
    return;
  d->visible = 0;
  for (int i = 0; i < d->snapshot->count; i++) {
    const PMRow *r = d->snapshot->rows + i;
    if (!pm.scope || pm_app(r) == (pm.scope == 1))
      d->order[d->visible++] = r;
  }
  qsort(d->order, d->visible, sizeof *d->order, pm_compare);
}
static double pm_metric(const PMSample *s, int i) {
  switch (i) {
  case 0:
    return s->cpu;
  case 1:
    return s->memory ? (s->memory - s->available) * 100. / s->memory : -1;
  case 2:
    return s->read_rate >= 0 && s->write_rate >= 0
               ? s->read_rate + s->write_rate
               : -1;
  default:
    return s->rx >= 0 && s->tx >= 0 ? s->rx + s->tx : -1;
  }
}
static void pm_update(PMSample *sample) {
  PMData *d = pm.data;
  pm_discard_rows();
  pm_delta(sample, d->snapshot);
  if (d->snapshot && sample->time - d->snapshot->time > 15000)
    d->points = 0;
  g_free(d->snapshot);
  d->snapshot = sample;
  if (pm.active == 1)
    pm_sort();
  pm_service_list(d);
  for (int j = 0; j < 4; j++) {
    if (d->points == PM_HISTORY)
      memmove(d->history[j], d->history[j] + 1,
              (PM_HISTORY - 1) * sizeof(double));
    d->history[j][MIN(d->points, PM_HISTORY - 1)] = pm_metric(sample, j);
  }
  if (d->points == PM_HISTORY)
    memmove(d->times, d->times + 1, (PM_HISTORY - 1) * sizeof *d->times);
  d->points = MIN(d->points + 1, PM_HISTORY);
  d->times[d->points - 1] = sample->time;
  if (pm.pending && !sample->failed && !sample->truncated &&
      (d->units[pm.pending - 1].count > 0) == pm.want_on) {
    pm.pending = 0;
    if (pm.active == 2)
      message(pm.want_on ? "Service is running." : "Service stopped.");
  }
  dirty = true;
  rail.only = false;
}
static gpointer pm_worker(gpointer value) {
  PMScan *scan = value;
  pm_collect(scan->snapshot);
  g_atomic_int_set(&scan->ready, 1);
  return NULL;
}
static void pm_scan(int64_t now) {
  pm.due = now + (pm.pending ? 550 : pm.active == 1 ? 1500 : 3000);
  PMScan *scan = g_try_new0(PMScan, 1);
  if (!scan)
    return;
  scan->snapshot = g_try_new0(PMSample, 1);
  if (!scan->snapshot) {
    g_free(scan);
    return;
  }
  scan->token = pm.token;
  GThread *t = g_thread_try_new("vela-stats", pm_worker, scan, NULL);
  if (!t) {
    g_free(scan->snapshot);
    g_free(scan);
    return;
  }
  pm.scan = scan;
  g_thread_unref(t);
}
static void monitor_cancel(void) {
  pm_discard_rows();
  pm.tracking = pm.dragging = false;
  pm.coast = 0;
  pm.speed = 0;
}
static void pm_drop(void) {
  monitor_cancel();
  if (pm.data) {
    g_free(pm.data->snapshot);
    g_clear_pointer(&pm.data, g_free);
  }
  pm.selected = (PMRow){0};
  pm.token++;
  pm.active = pm.view = pm.scroll = pm.extent = pm.detail = pm.confirm = 0;
  pm.due = pm.term_at = 0;
  pm.paused = pm.live = false;
}
static void monitor_shutdown(void) {
  pm_drop();
  if (pm.scan && g_atomic_int_get(&pm.scan->ready)) {
    g_free(pm.scan->snapshot);
    g_clear_pointer(&pm.scan, g_free);
  }
  // A scanner still reading /proc owns its private buffer until process
  // exit. Never join it on the display thread, especially during shutdown.
}
static void monitor_tick(int64_t now) {
  pm_reap_services(now);
  int active = pm_visible();
  if (pm.active != active) {
    bool transfer = pm.active == 2 && active == 1 && pm.view == PM_PROCESS;
    PMRow keep = pm.selected;
    pm_drop();
    if (active) {
      pm.active = active;
      pm.data = g_try_new0(PMData, 1);
      if (transfer) {
        pm.view = PM_PROCESS;
        pm.selected = keep;
      }
      pm.live = !offline;
      dirty = true;
    }
  }
  if (pm.pending && now >= pm.check_until) {
    pm.pending = 0;
    if (pm.active == 2)
      message("Still waiting for Linux. Check service status.");
  }
  if (pm.confirm && now - pm.confirm_at > 20000) {
    pm.confirm = 0;
    dirty = true;
  }
  if (pm.coast && now - pm.coast >= 8) {
    double dt = CLAMP(now - pm.coast, 1, 80);
    pm.coast = now;
    int last = pm.scroll;
    pm.scroll = CLAMP(last + (int)round(dt * pm.speed), 0, pm.extent);
    pm.speed *= exp(-dt / 190.);
    if (last == pm.scroll || fabs(pm.speed) < .065) {
      pm.coast = 0;
      pm_discard_rows();
    }
    dirty = true;
  }
  bool moving = pm.tracking || pm.coast;
  if (pm.scan && g_atomic_int_get(&pm.scan->ready) && !moving) {
    if (pm.data && pm.scan->token == pm.token && !pm.paused)
      pm_update(pm.scan->snapshot);
    else
      g_free(pm.scan->snapshot);
    g_clear_pointer(&pm.scan, g_free);
  }
  if (pm.active && pm.data && !offline && !pm.paused && !pm.scan && !moving &&
      now >= pm.due && !settings_drag && !rail.coasting)
    pm_scan(now);
}
static int monitor_timeout(int timeout, int64_t now) {
  int wait = -1;
  if (pm.coast)
    wait = 28;
  else if (pm.scan && !pm.tracking)
    wait = 90;
  else if (pm.active && pm.data && !offline && !pm.paused && !pm.tracking)
    wait = (int)CLAMP(pm.due - now, 32, 3000);
  if (pm.confirm && (wait < 0 || wait > 1000))
    wait = 1000;
  if (wait < 0)
    return timeout;
  return timeout < 0 ? wait : MIN(timeout, wait);
}
static void monitor_down(double x, double y) {
  if (pm.coast)
    pm_discard_rows();
  pm.coast = 0;
  pm.speed = 0;
  pm.tracking = pm.dragging = false;
  if (!pm.active || !pm.data || !pm.data->snapshot || pm.confirm ||
      pm.view != PM_LIST || pm.detail)
    return;
  if (x < pm.x || x >= pm.x + pm.w || y < pm.top || y >= pm.bottom)
    return;
  pm.tracking = true;
  pm.origin = pm.scroll;
  pm.first_y = pm.last_y = y;
  pm.last = ms();
}
static bool monitor_dragging(void) { return pm.tracking; }
static bool monitor_move(double x, double y) {
  (void)x;
  if (!pm.tracking || (!pm.dragging && fabs(y - pm.first_y) < 8))
    return false;
  int64_t now = ms();
  double speed = (pm.last_y - y) / CLAMP(now - pm.last, 6, 90);
  pm.speed = .35 * pm.speed + .65 * CLAMP(speed, -3.5, 3.5);
  pm.last = now;
  pm.last_y = y;
  pm.dragging = true;
  pressed = -1;
  pm.scroll = CLAMP(pm.origin + (int)round(pm.first_y - y), 0, pm.extent);
  rail.only = false;
  dirty = true;
  return true;
}
static bool monitor_up(void) {
  bool handled = pm.dragging;
  if (handled && !reduce && ms() - pm.last < 90 && fabs(pm.speed) > .12)
    pm.coast = ms();
  pm.tracking = pm.dragging = false;
  if (handled && !pm.coast)
    pm_discard_rows();
  return handled;
}
static bool monitor_wheel(double x, double y, double delta) {
  if (!pm.active || pm.view || pm.detail || pm.confirm || x < pm.x ||
      x >= pm.x + pm.w || y < pm.top || y >= pm.bottom)
    return false;
  if (pm.coast)
    pm_discard_rows();
  pm.coast = 0;
  pm.scroll = CLAMP(pm.scroll + (int)round(delta), 0, pm.extent);
  rail.only = false;
  dirty = true;
  return true;
}

static const char *const pm_labels[] = {"CPU", "Memory", "Disk", "Network"};
static const Color pm_ink[] = {0x007aff, 0x9154e4, 0xef8721, 0x16a975};
static void pm_graph(int metric, int x, int y, int w, int h, bool large) {
  PMData *d = pm.data;
  const double *v = d->history[metric];
  Color ink = pm_ink[metric];
  double high = metric < 2 ? 100. : 1024.;
  if (metric >= 2)
    for (int i = 0; i < d->points; i++)
      high = MAX(high, v[i]);
  if (large)
    for (int i = 0; i <= 3; i++)
      line(x, y + h * i / 3., x + w, y + h * i / 3., 1, lettering(MUTED), .15);
  else
    line(x, y + h, x + w, y + h, 1, ink, .2);
  int i = 0;
  while (i < d->points) {
    while (i < d->points && v[i] < 0)
      i++;
    if (i == d->points)
      break;
    int start = i;
    double left = 0, last = 0, bottom = y + h, last_y = bottom;
    while (i < d->points && v[i] >= 0) {
      last = x + w - (d->points - 1 - i) * w / (PM_HISTORY - 1.);
      last_y = bottom - h * CLAMP(v[i] / high, 0., 1.);
      if (i == start) {
        left = last;
        cairo_move_to(g, last, last_y);
      } else
        cairo_line_to(g, last, last_y);
      i++;
    }
    cairo_set_line_width(g, large ? 2.7 : 2.1);
    src(ink, 1);
    cairo_stroke_preserve(g);
    cairo_line_to(g, last, bottom);
    cairo_line_to(g, left, bottom);
    cairo_close_path(g);
    src(ink, .12);
    cairo_fill(g);
    dot(last, last_y, large ? 3.5 : 2.3, ink, 1);
  }
}
static void pm_cards(void) {
  PMSample *s = pm.data->snapshot;
  for (int i = 0; i < 4; i++) {
    int x = 20 + i * (W - 29) / 4,
        w = (i + 1) * (W - 29) / 4 - i * (W - 29) / 4 - 11;
    box(x, 80, w, 119, 21, WHITE, 1);
    if (pm.view == PM_PERFORMANCE && i == pm.metric) {
      path(x + .8, 80.8, w - 1.6, 117.4, 21);
      src(pm_ink[i], .9);
      cairo_set_line_width(g, 1.8);
      cairo_stroke(g);
    }
    dot(x + 18, 103, 4.5, pm_ink[i], 1);
    txt(x + 30, 103, 15, 580, MUTED, L, w - 39, pm_labels[i]);
    double metric = pm_metric(s, i);
    txt(x + 13, 134, 22, 700, INK, L, w - 23,
        i < 2 ? pm_percent(metric) : pm_size(metric, true));
    pm_graph(i, x + 14, 155, w - 28, 30, false);
    hit(PM_METRIC + i, x, 80, w, 119);
  }
}
static const char *pm_health(const PMSample *s, Color *color) {
  *color = 0xee9226;
  if (s->flash_wait) {
    *color = 0xe34744;
    return "Flash storage is holding up a process in the FTL driver.";
  }
  if (s->stall_since && s->time - s->stall_since >= 3000) {
    *color = 0xe34744;
    return fmt("%s has pending I/O and no completions for %.0f s.",
               s->disk.name, (s->time - s->stall_since) / 1000.);
  }
  if (s->memory && s->available < s->memory / 10)
    return "Low memory. Close unused apps before starting another task.";
  if (s->io_wait >= 20)
    return "Processes are waiting for storage or other I/O.";
  if (s->cpu > 87)
    return "CPU usage is high. Sort by CPU to see what is running.";
  if (s->blocked)
    return fmt("%d in uninterruptible wait. Check Disk for progress.",
               s->blocked);
  if (s->truncated)
    return "Process limit reached. Some entries are hidden.";
  *color = s->cpu >= 0 ? GREEN : 0x929299;
  if (s->cpu < 0)
    return "Measuring activity…";
  return s->memory ? fmt("%d running  ·  %d threads  ·  %llu MiB available",
                         s->running, s->threads, (s->available + 524288) / 1048576)
                   : fmt("%d running  ·  %d threads", s->running, s->threads);
}
static void pm_pair(int x, int y, int w, const char *title, const char *value,
                    bool last) {
  txt(x + 18, y + 26, 17, 550, INK, L, w * .44, title);
  txt(x + w - 18, y + 26, 17, 510, MUTED, R, w * .52 - 10, value);
  if (!last)
    line(x + 18, y + 52, x + w, y + 52, 1, lettering(MUTED), .16);
}
static void pm_performance(void) {
  PMSample *s = pm.data->snapshot;
  bool compressed = pm.metric == 1 && s->has_zram;
  int reserve = compressed ? (H >= 920 ? 704 : 582) : 530;
  int x = 20, w = W - 40, h = CLAMP(H - reserve, compressed ? 96 : 142, 275), y = 221;
  box(x, y, w, h + 68, 23, WHITE, 1);
  txt(x + 19, y + 28, 19, 660, INK, L, w * .45, pm_labels[pm.metric]);
  char scale[80];
  double peak = -1;
  for (int i = 0; i < pm.data->points; i++)
    peak = MAX(peak, pm.data->history[pm.metric][i]);
  int seconds = pm.data->points > 1
                    ? (int)((pm.data->times[pm.data->points - 1] -
                             pm.data->times[0] + 500) /
                            1000)
                    : 0;
  snprintf(scale, sizeof scale, "Peak %s  ·  %d sec",
           pm.metric < 2 ? pm_percent(peak) : pm_size(peak, true), seconds);
  txt(x + w - 20, y + 28, 15, 540, MUTED, R, w * .65,
      pm.paused     ? "Updates paused"
      : seconds > 0 ? scale
                    : "Measuring…");
  pm_graph(pm.metric, x + 20, y + 48, w - 40, h - 3, true);
  y += h + 84;
  int step = 52;
  box(x, y, w, step * (3 + compressed), 19, WHITE, 1);
  if (pm.metric == 0) {
    pm_pair(x, y, w, "Logical processors", s->cores ? fmt("%d", s->cores) : "—",
            false);
    pm_pair(x, y + step, w, "I/O wait", pm_percent(s->io_wait), false);
    pm_pair(x, y + step * 2, w, "Processes and threads",
            fmt("%d processes · %d threads", s->count, s->threads), true);
  } else if (pm.metric == 1) {
    pm_pair(x, y, w, "Usable RAM", s->memory ? pm_size(s->memory, false) : "—",
            false);
    pm_pair(x, y + step, w,
            s->mem_estimate ? "Available (estimated)" : "Available",
            s->memory ? pm_size(s->available, false) : "—", false);
    pm_pair(x, y + step * 2, w, "Waiting for writeback",
            pm_size(s->dirty, false), !compressed);
    if (compressed) {
      pm_pair(x, y + step * 3, w, "Compressed swap",
              s->zram_bytes ? fmt("%.1f MiB in %.1f MiB of RAM",
                  s->zram_bytes / 1048576., s->zram_allocated / 1048576.)
                : "No compressed pages", true);
      y += step;
    }
  } else if (pm.metric == 2) {
    pm_pair(x, y, w, "Read", pm_size(s->read_rate, true), false);
    pm_pair(x, y + step, w, "Write", pm_size(s->write_rate, true), false);
    pm_pair(x, y + step * 2, w, "Requests in progress",
            *s->disk.name ? fmt("%u on %s", s->disk.flight, s->disk.name) : "—",
            true);
  } else {
    pm_pair(x, y, w, "Download", pm_size(s->rx, true), false);
    pm_pair(x, y + step, w, "Upload", pm_size(s->tx, true), false);
    pm_pair(x, y + step * 2, w, "Traffic source",
            s->has_net ? "Non-loopback interfaces" : "No active counters",
            true);
  }
  if (H >= 920) {
    y += step * 3 + 15;
    box(x, y, w, 2 * step, 19, WHITE, 1);
    if (pm.metric == 0) {
      pm_pair(x, y, w, "Running now", fmt("%d processes", s->running), false);
      pm_pair(x, y + step, w, "Uptime",
              fmt("%lluh %llum", s->uptime / 3600, s->uptime / 60 % 60), true);
    } else if (pm.metric == 1) {
      pm_pair(x, y, w, "In use",
              s->memory ? pm_size(s->memory - s->available, false) : "—",
              false);
      pm_pair(x, y + step, w, "Swap in use",
              s->swap ? pm_size(s->swap - MIN(s->swap, s->swap_free), false)
                      : "No swap",
              true);
    } else if (pm.metric == 2) {
      pm_pair(x, y, w, "Disk activity", pm_percent(s->disk_load), false);
      pm_pair(x, y + step, w, "Uninterruptible waits",
              fmt("%d processes", s->blocked), true);
    } else {
      pm_pair(x, y, w, "Received since startup",
              s->has_net ? pm_size(s->received, false) : "—", false);
      pm_pair(x, y + step, w, "Sent since startup",
              s->has_net ? pm_size(s->sent, false) : "—", true);
    }
    y -= step;
  }
  Color c;
  const char *note = pm_health(s, &c);
  dot(x + 11, y + 182, 4.6, c, 1);
  txt(x + 25, y + 182, 15, 510, MUTED, L, w - 31, note);
}
static void pm_table(void) {
  PMData *d = pm.data;
  PMSample *s = d->snapshot;
  Color color;
  const char *health = pm_health(s, &color);
  dot(31, 226, 5, pm.paused ? 0x929299 : color, 1);
  txt(45, 226, 15, 510, MUTED, L, W - 230,
      pm.paused ? "Updates paused. Tap Resume for live readings." : health);
  txt(W - 25, 226, 15, 580, MUTED, R, 166, fmt("%d processes", d->visible));
  int x = 20, w = W - 40, y = 252, top = y + 49, bottom = H - 42, h = 55;
  int cols[] = {x, x + w - 387, x + w - 313, x + w - 232, x + w - 119, x + w};
  const char *labels[] = {"Process", "PID", "CPU", "Memory", "State"};
  box(x, y, w, bottom - y, 22, WHITE, 1);
  for (int i = 0; i < 5; i++) {
    int width = cols[i + 1] - cols[i];
    bool active = pm.sort == i;
    int center = i == 0 ? x + 49 : (cols[i] + cols[i + 1]) / 2;
    txt(center - (active ? 6 : 0), y + 24, 14, 650, active ? BLUE : MUTED, C,
        width - 12, labels[i]);
    if (active) {
      int sign = pm.desc ? 1 : -1;
      int a = i == 0 ? x + 87 : cols[i + 1] - 13;
      line(a - 4, y + 24 - sign * 2, a, y + 24 + sign * 2, 1.7, lettering(BLUE),
           1);
      line(a, y + 24 + sign * 2, a + 4, y + 24 - sign * 2, 1.7, lettering(BLUE),
           1);
    }
    hit(PM_SORT + i, cols[i], y, i ? width : 96, 49);
  }
  int sx = x + 101, sw = MIN(248, cols[1] - sx - 8);
  int boundaries[] = {0, sw * 27 / 100, sw * 59 / 100, sw};
  const char *const groups[] = {"All", "Apps", "System"};
  box(sx, y + 6, sw, 37, 18, dark ? 0x303035 : 0xededf1, 1);
  for (int i = 0; i < 3; i++) {
    int a = sx + boundaries[i], b = sx + boundaries[i + 1];
    if (pm.scope == i)
      box(a + 3, y + 9, b - a - 6, 31, 16, dark ? 0x55555a : WHITE, 1);
    txt((a + b) / 2, y + 24, 14, pm.scope == i ? 620 : 510, INK, C, b - a - 7,
        groups[i]);
    hit(PM_SCOPE + i, a, y, b - a, 49);
  }
  pm_viewport(x, w, top, bottom, d->visible * h);
  if (!d->visible)
    txt(W / 2, (top + bottom) / 2, 17, 520, MUTED, C, w - 20,
        "No matching processes.");
  line(x, top, x + w, top, 1, lettering(MUTED), .18);
  cairo_save(g);
  path(x, top - 20, w, bottom - top + 20, 22);
  cairo_clip(g);
  cairo_rectangle(g, x, top, w, bottom - top);
  cairo_clip(g);
  for (int i = pm.scroll / h; i < d->visible; i++) {
    int at = top + i * h - pm.scroll;
    if (at >= bottom)
      break;
    pm_hit(PM_ROW + i, x, at, w, h);
    cairo_t *dest;
    if (!pm_prepare_row(i, x, at, w, h, &dest))
      continue;
    const PMRow *r = d->order[i];
    int cy = at + h / 2;
    Color tone = r->state == 'D'   ? 0xe1552f
                 : r->state == 'R' ? 0x13ae65
                 : r->state == 'T' ? 0xf5922a
                 : r->kernel       ? 0x9898a2
                 : r->service      ? 0x7662cd
                                   : BLUE;
    int symbol = pm_badge(r);
    if (symbol >= 0)
      icon(symbol, x + 29, cy, 31);
    else
      dot(x + 29, cy, 15, tone, .14);
    if (symbol < 0) {
      if (r->kernel) {
        ring(x + 29, cy, 6, 1.7, 1, tone, 1);
        dot(x + 29, cy, 2.1, tone, 1);
      } else if (r->service) {
        for (int k = -1; k <= 1; k++)
          line(x + 29 + k * 4, cy - 4 + (k ? 2 : 0), x + 29 + k * 4,
               cy + 4 - (k ? 2 : 0), 2.4, tone, 1);
      } else {
        box(x + 22, cy - 6, 14, 12, 3, tone, .95);
        line(x + 25, cy - 2, x + 33, cy - 2, 1.2, WHITE, 1);
      }
    }
    const char *title = pm_title(r);
    txt(x + 55, cy - 10, 17, 600, INK, L, cols[1] - x - 61, title);
    txt(x + 55, cy + 11, 13, 490, MUTED, L, cols[1] - x - 61,
        title != r->name ? r->name
        : r->kernel      ? "Kernel thread"
        : r->service     ? "Session process"
        : r->uid         ? "User process"
                         : "System process");
    txt((cols[1] + cols[2]) / 2, cy, 15, 490, MUTED, C, 70, fmt("%d", r->pid));
    txt((cols[2] + cols[3]) / 2, cy, 16, 590, r->cpu > 30 ? BLUE : INK, C, 78,
        pm_percent(r->cpu));
    txt((cols[3] + cols[4]) / 2, cy, 16, 510, INK, C, 109,
        r->kernel && !r->rss ? "—" : pm_size(r->rss, false));
    txt(cols[4] + 43, cy, 14, 520, r->state == 'D' ? 0xdc6027 : MUTED, C, 88,
        r->state == 'D' ? "I/O wait" : pm_state(r->state));
    chevron(x + w - 20, cy, 1, lettering(MUTED));
    if (i + 1 < d->visible)
      line(x + 53, at + h - .5, x + w, at + h - .5, 1, lettering(MUTED), .14);
    pm_finish_row(i, x, at, h, dest);
  }
  cairo_restore(g);
  pm_scrollbar();
}
static void pm_process_details(void) {
  const PMRow *r = pm_current();
  int w = MIN(760, W - 56), x = (W - w) / 2;
  if (!r) {
    txt(W / 2, 215, 21, 640, INK, C, w, "This process has ended.");
    txt(W / 2, 255, 16, 500, MUTED, C, w,
        "Return to Processes for the current list.");
    return;
  }
  PMSample *s = pm.data->snapshot;
  const char *title = pm_title(r);
  int symbol = pm_badge(r);
  if (symbol >= 0)
    icon(symbol, x + 26, 111, 46);
  int tx = x + (symbol >= 0 ? 62 : 4);
  txt(tx, title != r->name ? 103 : 111, 30, 710, INK, L, w - 235, title);
  if (title != r->name)
    txt(tx, 132, 14, 480, MUTED, L, w - 235, r->name);
  txt(x + w - 5, 111, 17, 570, MUTED, R, 175, fmt("PID %d", r->pid));
  box(x, 151, w, 260, 22, WHITE, 1);
  const PMRow *parent = pm_find(s, r->parent);
  pm_pair(x, 151, w, "State", pm_state(r->state), false);
  pm_pair(x, 203, w, "CPU share", pm_percent(r->cpu), false);
  pm_pair(x, 255, w, "Resident memory",
          r->kernel && !r->rss ? "—" : pm_size(r->rss, false), false);
  pm_pair(x, 307, w, "Parent",
          parent ? fmt("%s · %d", parent->name, parent->pid) : "—", false);
  pm_pair(x, 359, w, "Threads and priority",
          fmt("%d threads · nice %d", r->threads, r->nice), true);
  PMCount age =
      s->hz && s->uptime > r->birth / s->hz ? s->uptime - r->birth / s->hz : 0;
  txt(x + 6, 435, 15, 510, MUTED, L, w - 12,
      fmt("UID %u  ·  Running for %lluh %llum", (unsigned)r->uid, age / 3600,
          age / 60 % 60));
  if (pm.confirm) {
    txt(W / 2, 489, 19, 670, INK, C, w,
        pm.confirm == PM_STOP    ? "Pause this task?"
        : pm.confirm == PM_FORCE ? "Force quit this process?"
                                 : "End this task?");
    txt(W / 2, 525, 16, 520, MUTED, C, w,
        pm.confirm == PM_STOP
            ? "Its windows will stop responding until you resume it."
            : "Unsaved changes may be lost.");
    button(PM_CANCEL, x, 558, w / 2 - 7, 55, WHITE, INK, "Cancel");
    button(PM_APPLY, x + w / 2 + 7, 558, w / 2 - 7, 55, 0xd13549, WHITE,
           pm.confirm == PM_FORCE  ? "Force Quit"
           : pm.confirm == PM_STOP ? "Pause Task"
                                   : "End Task");
  } else if (!pm_can_signal(s, r)) {
    const char *why =
        r->state == 'D'
            ? "Linux is waiting on I/O. A signal cannot complete it now."
        : r->kernel ? "This is a protected Linux kernel thread."
        : r->service > 0
            ? pm_units[r->service].note
            : "Protected to preserve system access and active work.";
    txt(W / 2, 489, 18, 590, INK, C, w, "Protected process");
    txt(W / 2, 526, 16, 510, MUTED, C, w, why);
    if (r->service)
      button(PM_SERVICES, W / 2 - 104, 563, 208, 50, WHITE, BLUE,
             "View Services");
  } else if (pm.paused) {
    button(PM_UPDATE, W / 2 - 119, 510, 238, 56, WHITE, BLUE, "Resume Updates");
  } else {
    bool stopped = r->state == 'T' || r->state == 't';
    bool force = pm.term_at && ms() - pm.term_at >= 3000;
    button(PM_STOP, x, 493, w / 2 - 6, 57, WHITE, BLUE,
           stopped ? "Resume Task" : "Pause Task");
    button(force ? PM_FORCE : PM_END, x + w / 2 + 6, 493, w / 2 - 6, 57, WHITE,
           0xe13448, force ? "Force Quit…" : "End Task…");
    txt(W / 2, 583, 16, 500, MUTED, C, w,
        pm.term_at ? "Waiting for the process to exit."
                   : "End Task requests a normal exit first.");
  }
}
static void process_view(void) {
  header(pm.view == PM_PROCESS       ? "Process Details"
         : pm.view == PM_PERFORMANCE ? "Performance"
                                     : "Task Manager",
         BG, INK);
  if (pm.view != PM_LIST)
    button(PM_BACK, 20, 15, 137, 46, WHITE, BLUE, "‹  Processes");
  else
    button(PM_UPDATE, 20, 15, 110, 46, WHITE, BLUE,
           pm.paused ? "Resume" : "Pause");
  if (pm.view == PM_PERFORMANCE)
    button(PM_UPDATE, W - 133, 15, 113, 46, WHITE, BLUE,
           pm.paused ? "Resume" : "Pause");
  else
    button(PM_SERVICES, W - 143, 15, 123, 46, WHITE, BLUE, "Services");
  if (!pm.data || !pm.data->snapshot || pm.data->snapshot->failed) {
    txt(W / 2, H / 2, 19, 550, MUTED, C, W - 50,
        pm.data && pm.data->snapshot ? "System counters unavailable."
        : offline ? "Open Task Manager on iPad for live data."
                  : "Reading system counters…");
    return;
  }
  if (pm.view == PM_PROCESS) {
    pm_process_details();
    return;
  }
  pm_cards();
  if (pm.view == PM_PERFORMANCE)
    pm_performance();
  else
    pm_table();
}
static void pm_service_details(int x, int w) {
  int id = MAX(0, pm.detail);
  const PMUnitRow *group = id ? pm.data->units + id - 1 : NULL;
  const PMRow *r = group ? group->representative : pm_current();
  const PMService *unit = pm_units + id;
  const char *title = id ? unit->title : pm.selected.name;
  button(PM_SERVICE_BACK, x, 106, 123, 45, WHITE, BLUE, "‹  Services");
  txt(x + 5, 191, 23, 680, INK, L, w - 10, title);
  pm_note(x + 5, 225, w - 10, L,
          id ? unit->note : "Detected during this session.");
  box(x, 259, w, 208, 20, WHITE, 1);
  pm_pair(x, 259, w, "Status", r ? pm_state(r->state) : "Off", false);
  pm_pair(x, 311, w, "Process", r ? r->name : id ? unit->name : "—", false);
  pm_pair(x, 363, w, "Process ID", r ? fmt("%d", r->pid) : "—", false);
  pm_pair(x, 415, w, "Resident memory",
          r ? pm_size(group ? group->rss : r->rss, false) : "—", true);
  if (r)
    button(PM_INSPECT, x, 488, w, 49, WHITE, BLUE, "Show in Task Manager");
  if (unit->path && group && group->count <= 1) {
    if (pm.pending == id)
      txt(x + w / 2, 583, 17, 620, BLUE, C, w, "Applying change…");
    else
      button(PM_TOGGLE + id, x, 553, w, 50, WHITE, r ? 0xd23345 : BLUE,
             r ? "Stop Service…" : "Start Service…");
  } else {
    txt(x + w / 2, 573, 16, 570, MUTED, C, w, "Protected service");
    txt(x + w / 2, 603, 14, 510, MUTED, C, w,
        "Managed by the system or an active session.");
  }
}
static void pm_apply(void) {
  int kind = pm.confirm;
  if (!kind || ms() - pm.confirm_at < 450)
    return;
  pm.confirm = 0;
  if (ms() - pm.confirm_at > 20000 || !pm.live || offline || !pm.active ||
      pm.active != pm_visible() || session_lock()) {
    message("Confirmation expired. Check the current status.");
    return;
  }
  if (kind == PM_CHANGE_SERVICE) {
    pm_apply_service();
    return;
  }
  if (pm.active != 1 || pm.paused || pm.view != PM_PROCESS || !pm.data ||
      !pm.data->snapshot)
    return;
  const PMRow *r = pm_current();
  if (!r || !pm_can_signal(pm.data->snapshot, r)) {
    message("This process has changed. Select it again.");
    return;
  }
  int sig = kind == PM_STOP    ? SIGSTOP
            : kind == PM_END   ? SIGTERM
            : kind == PM_FORCE ? SIGKILL
                               : 0;
  if (!sig || (sig == SIGKILL && (!pm.term_at || ms() - pm.term_at < 3000)))
    return;
  if (pm_signal_exact(r, sig, 0)) {
    if (sig == SIGTERM)
      pm.term_at = ms();
    if (sig == SIGKILL)
      pm.term_at = 0;
    message(sig == SIGSTOP   ? "Pause requested."
            : sig == SIGTERM ? "Exit requested."
                             : "Force quit requested.");
    pm.due = ms() + 170;
  } else
    message("Process changed or safe process controls are unavailable.");
}
static bool monitor_action(int id) {
  if (id < PM_UPDATE || id >= PM_LIMIT_ID)
    return false;
  if (!pm.active || pm.active != pm_visible())
    return true;
  dirty = true;
  rail.only = false;
  pm.coast = 0;
  if (id == PM_APPLY) {
    pm_apply();
    return true;
  }
  if (id == PM_CANCEL) {
    pm.confirm = 0;
    return true;
  }
  if (id == PM_BACK) {
    pm.view = PM_LIST;
    pm.confirm = 0;
    pm.term_at = 0;
    return true;
  }
  if (id == PM_SERVICES) {
    pm.confirm = 0;
    go(SETTINGS);
    settings_section(SERVICES);
    return true;
  }
  if (pm.confirm || !pm.data || !pm.data->snapshot)
    return true;
  PMData *d = pm.data;
  if (pm.active == 2) {
    if (id == PM_SERVICE_BACK) {
      pm.detail = 0;
      return true;
    }
    if (id >= PM_FILTER && id < PM_FILTER + 3) {
      pm.filter = id - PM_FILTER;
      pm.scroll = 0;
      pm_service_list(d);
    } else if (id >= PM_ROW && id < PM_ROW + d->service_count) {
      PMUnitRow *slot = d->service_order[id - PM_ROW];
      pm.detail = slot->id ? slot->id : -1;
      pm.selected = slot->representative ? *slot->representative : (PMRow){0};
    } else if (id >= PM_TOGGLE && id < PM_TOGGLE + PS_COUNT) {
      if (!pm_request_service(id - PM_TOGGLE))
        message("Service busy. Refresh and try again.");
    } else if (id == PM_INSPECT && pm.detail) {
      const PMRow *r =
          pm.detail > 0 ? d->units[pm.detail - 1].representative : pm_current();
      if (r) {
        pm.selected = *r;
        pm.view = PM_PROCESS;
        go(TASKS);
      }
    }
    return true;
  }
  if (id == PM_UPDATE) {
    pm.paused = !pm.paused;
    if (!pm.paused)
      pm.due = 0;
  } else if (id >= PM_METRIC && id < PM_METRIC + 4) {
    pm.view = PM_PERFORMANCE;
    pm.metric = id - PM_METRIC;
  } else if (id >= PM_SCOPE && id < PM_SCOPE + 3) {
    pm.scope = id - PM_SCOPE;
    pm.scroll = 0;
    pm_sort();
  } else if (id >= PM_SORT && id < PM_SORT + 5) {
    int col = id - PM_SORT;
    pm.desc = pm.sort == col ? !pm.desc : col == 2 || col == 3;
    pm.sort = col;
    pm.scroll = 0;
    pm_sort();
  } else if (id >= PM_ROW && id < PM_ROW + d->visible) {
    pm.selected = *d->order[id - PM_ROW];
    pm.view = PM_PROCESS;
    pm.term_at = 0;
  } else if (pm.view == PM_PROCESS &&
             (id == PM_END || id == PM_STOP || id == PM_FORCE)) {
    const PMRow *r = pm_current();
    if (!r || !pm_can_signal(d->snapshot, r) || pm.paused)
      return true;
    if (id == PM_STOP && (r->state == 'T' || r->state == 't')) {
      if (!pm.live || offline || !pm_signal_exact(r, SIGCONT, 0))
        message("Cannot resume this process.");
      else {
        message("Resume requested.");
        pm.due = ms() + 140;
      }
    } else {
      pm.confirm = id;
      pm.confirm_at = ms();
    }
  }
  return true;
}
