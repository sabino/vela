// A few system-wide counters only. No per-process scan or background worker.
// The full monitor already has these counters when either of its views is up.
typedef struct {
  PMCount total, rest, busy, completed;
  int64_t at;
  int ram;
  unsigned flight;
  int drive;
} BarCounters;
typedef struct {
  BarCounters last;
  int mask, ram, cpu, disk;
  int64_t due, waiting;
  bool stalled;
} BarPressure;
static BarPressure pressure = {.ram = -1, .cpu = -1, .disk = -1};
typedef struct {
  int running;
  bool paused;
} BarApps;
static BarApps bar_apps;

static int bar_percent(PMCount part, PMCount whole) {
  if (!whole)
    return -1;
  return (int)round(100. * MIN(part, whole) / whole);
}
static void bar_cpu_totals(BarCounters *c, const char *line) {
  PMCount n[8] = {0};
  int len = sscanf(line, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &n[0],
                   &n[1], &n[2], &n[3], &n[4], &n[5], &n[6], &n[7]);
  if (len < 4)
    return;
  for (int i = 0; i < len; i++)
    c->total += n[i];
  c->rest = n[3] + n[4];
}
static void bar_disk_totals(BarCounters *c, const char *raw) {
  // The P105 driver accounts for the root volume on the partition. Do
  // not add ftl0's counters to the partition's or use bytes as pressure.
  const char *names[] = {" ftl0p2 ", " ftl0 ",    " mmcblk0 ",
                         " sda ",    " nvme0n1 ", " vda "};
  for (int i = 0; i < COUNT(names); i++) {
    const char *p = strstr(raw, names[i]);
    if (!p)
      continue;
    p += strlen(names[i]);
    // Never consume values from the following line on kernels that
    // report only the abbreviated partition counters.
    char line[192];
    size_t size = MIN(sizeof line - 1, strcspn(p, "\n"));
    memcpy(line, p, size);
    line[size] = 0;
    PMCount reads, writes, busy;
    unsigned flight;
    if (sscanf(line, "%llu %*u %*u %*u %llu %*u %*u %*u %u %llu", &reads,
               &writes, &flight, &busy) != 4)
      continue;
    c->completed = reads + writes;
    c->busy = busy;
    c->flight = flight;
    c->drive = i + 1;
    return;
  }
}
static BarCounters bar_sample(int mask, int64_t now) {
  BarCounters c = {.at = now, .ram = -1};
  const PMSample *s = pm.data ? pm.data->snapshot : NULL;
  if (s && !s->failed && !pm.paused && s->time >= pressure.last.at + 500 &&
      now >= s->time && now - s->time < 3100) {
    c.at = s->time;
    c.total = s->total;
    c.rest = s->idle + s->wait;
    c.ram = bar_percent(s->memory - s->available, s->memory);
    c.busy = s->disk.busy;
    c.completed = s->disk.completed;
    c.flight = s->disk.flight;
    c.drive = !strcmp(s->disk.name, "ftl0p2") ? 1
              : !strcmp(s->disk.name, "ftl0") ? 2
              : *s->disk.name                 ? 7
                                              : 0;
    return c;
  }
  char raw[4096];
  if ((mask & BAR_RAM) && pm_read("/proc/meminfo", raw, 512) > 0 &&
      strstr(raw, "MemAvailable:")) {
    PMCount total = pm_kib(raw, "MemTotal:"),
            available = pm_kib(raw, "MemAvailable:");
    c.ram = bar_percent(total - MIN(total, available), total);
  }
  if ((mask & BAR_CPU) && pm_read("/proc/stat", raw, 256) > 0)
    bar_cpu_totals(&c, raw);
  if ((mask & BAR_DISK) && pm_read("/proc/diskstats", raw, sizeof raw) > 0)
    bar_disk_totals(&c, raw);
  return c;
}
static void bar_observe(BarPressure *p, BarCounters c, int mask) {
  BarCounters a = p->last;
  int64_t elapsed = c.at - a.at;
  bool delta = elapsed > 0 && elapsed < 15500;
  p->ram = mask & BAR_RAM ? c.ram : -1;
  p->cpu = p->disk = -1;
  if (delta && (p->mask & mask & BAR_CPU) && c.total > a.total &&
      c.rest >= a.rest) {
    PMCount total = c.total - a.total;
    p->cpu = bar_percent(total - MIN(total, c.rest - a.rest), total);
  }
  if (delta && (p->mask & mask & BAR_DISK) && c.drive && c.drive == a.drive &&
      c.busy >= a.busy) {
    p->disk = bar_percent(c.busy - a.busy, (PMCount)elapsed);
    if (c.flight && a.flight && c.completed == a.completed) {
      if (!p->waiting)
        p->waiting = a.at;
    } else
      p->waiting = 0;
  } else
    p->waiting = 0;
  p->stalled = p->waiting && c.at - p->waiting >= 3000;
  p->last = c;
  p->mask = mask;
}
// Window identities come from the compositor and Vela's launch catalog.
// Never count a launch request, a controller overlay, or a saved preview.
static const char *bar_window_key(const struct win *win) {
  if (win->closing)
    return NULL;
  const char *app = win->app_id;
  if (win->browser)
    return "browser";
  if (*app) {
    static const char *const system[] = {"screenpad",
                                         "cascadia-mini",
                                         "cascadia-lockscreen",
                                         "cascadia-idle-lock",
                                         "cascadia-osd-keys",
                                         "wvkbd-mobintl",
                                         "wvkbd",
                                         "swaybg",
                                         "waybar",
                                         "task-killer",
                                         "labwc",
                                         "catacomb",
                                         "vela-controls",
                                         "vela-keyboard",
                                         "vela-status",
                                         "mako"};
    for (int j = 0; j < COUNT(system); j++)
      if (!g_ascii_strcasecmp(app, system[j]))
        return NULL;
    for (int j = 1; j < PS_COUNT; j++)
      if (pm_units[j].name && !g_ascii_strcasecmp(app, pm_units[j].name))
        return NULL;
  }
  if (*win->key == '@')
    return NULL;
  if (other_tux_entry(win->key) || !g_ascii_strcasecmp(app, "supertux2") ||
      !g_ascii_strcasecmp(app, "supertux") ||
      !g_ascii_strcasecmp(app, "org.supertuxproject.supertux"))
    return "supertux";
  if (*win->key)
    return win->key;
  return *app ? app : NULL;
}
static BarApps bar_app_count(void) {
  BarApps count = {0};
  const char *seen[100];
  int n = 0;
  for (const struct win *w = wins; w && n < COUNT(seen); w = w->next) {
    const char *key = bar_window_key(w);
    if (!key)
      continue;
    int i = 0;
    while (i < n && g_ascii_strcasecmp(seen[i], key))
      i++;
    if (i != n)
      continue;
    seen[n++] = key;
    const char *other = other_tux_entry(w->key);
    if (game_paused(w->key) || (other && game_paused(other)))
      count.paused = true;
    else
      count.running++;
  }
  bool active[COUNT(ids)] = {0};
  if (!covered && native_task(page) && page != SETTINGS && page != TASKS &&
      page != WEB && page != TERMINAL)
    active[page] = true;
  if (chat.task || voice_installer)
    active[CODEX] = true;
  if (watch_at || clock_app.deadline || clock_app.ringing)
    active[CLOCK] = true;
  if (weather_job)
    active[WEATHER] = true;
  if (transfer >= 0 || shop.browser_job > 1)
    active[STORE] = true;
  if (codex_media_busy())
    active[CAMERA] = true;
  if (audio.pid && !audio.paused)
    active[audio.recording ? MEMOS : MUSIC] = true;
  for (int i = 1; i < COUNT(active); i++)
    count.running += active[i];
  return count;
}
static bool bar_should_sample(void) {
  return !locked && !offline && edge && bar_width && bar_height &&
         !fullscreen_media() && (bar_metrics & BAR_COUNTERS);
}
static int bar_metrics_timeout(int timeout, int64_t now) {
  if (!bar_should_sample()) {
    if (pressure.mask)
      pressure = (BarPressure){.ram = -1, .cpu = -1, .disk = -1};
    return timeout;
  }
  int wait = (int)CLAMP(pressure.due - now, 1, low_power ? 5000 : 2000);
  return timeout < 0 ? wait : MIN(timeout, wait);
}
static uint64_t bar_refresh(int64_t now) {
  int mask = bar_metrics & BAR_COUNTERS;
  if (bar_should_sample() && (mask != pressure.mask || pressure.due <= now)) {
    bool first = (mask & ~pressure.mask & (BAR_CPU | BAR_DISK)) != 0;
    bar_observe(&pressure, bar_sample(mask, now), mask);
    pressure.due = now + (low_power ? 5000 : first ? 950 : 2000);
  }
  bar_apps = (bar_metrics & BAR_APPS) && !fullscreen_media() ? bar_app_count()
                                                             : (BarApps){0};
  // Only a changed, visible integer or symbol needs a new Wayland buffer.
  return (uint64_t)bar_metrics | ((uint64_t)twelve_hour << 4) |
         ((uint64_t)(mask & BAR_RAM ? pressure.ram + 1 : 0) << 5) |
         ((uint64_t)(mask & BAR_CPU ? pressure.cpu + 1 : 0) << 12) |
         ((uint64_t)((mask & BAR_DISK) && !pressure.stalled ? pressure.disk + 1
                                                            : 0)
          << 19) |
         ((uint64_t)(mask & BAR_DISK && pressure.stalled) << 26) |
         ((uint64_t)MIN(100, bar_apps.running) << 27) |
         ((uint64_t)bar_apps.paused << 36);
}

typedef struct {
  int x, end, limit, clock_end, rows;
  bool stacked, narrow;
} BarLayout;
static int bar_slot(int metric, bool narrow) {
  return metric == BAR_APPS ? (narrow ? 36 : 41) : (narrow ? 48 : 56);
}
static int bar_span(int mask, bool narrow) {
  int w = 0;
  for (int i = BAR_RAM; i <= BAR_APPS; i <<= 1)
    if (mask & i)
      w += bar_slot(i, narrow) + (w ? (narrow ? 6 : 8) : 0);
  return w;
}
static BarLayout bar_layout(int width, bool opening) {
  int limit = meter.until   ? width / 2 - 111
              : opening     ? width / 2 - 99
              : compact_bar ? width - 189
                            : width / 2 - 78;
  bool date = show_date && !compact_bar;
  int left = date ? (twelve_hour ? 199 : 178) : (twelve_hour ? 111 : 79);
  BarLayout l = {.x = left, .limit = limit, .clock_end = left - 7, .rows = 1};
  int span = bar_span(bar_metrics, false);
  if (!span)
    return l;
  if (left + span > limit && date &&
      left + bar_span(bar_metrics, true) > limit) {
    l.stacked = true;
    l.x = width < 700 ? 99 : 104;
  }
  if (l.x + span > limit) {
    l.narrow = true;
    span = bar_span(bar_metrics, true);
  }
  if (l.x + span > limit) {
    // The temporary volume/launch capsule can occupy the center in portrait.
    // Split the readings, never the controls or their hit targets.
    l.rows = 2;
    span = MIN(124, limit - l.x);
    if (span < 99) {
      l.x = MAX(90, limit - 99);
      span = 99;
    }
  }
  l.end = l.x + span;
  l.clock_end = l.x - 7;
  return l;
}
static void bar_metric_label(int metric, int x, int y, int width, Color ink,
                             bool narrow) {
  int value = metric == BAR_RAM    ? pressure.ram
              : metric == BAR_CPU  ? pressure.cpu
              : metric == BAR_DISK ? pressure.disk
                                   : bar_apps.running;
  bool stalled = metric == BAR_DISK && pressure.stalled;
  Color accent = stalled ? (ink == WHITE ? 0xffbd65 : 0xb04117) : ink;
  int side = narrow ? 12 : 15;
  bar_glyph(metric, x + side * .5, y, side, accent,
            metric == BAR_APPS && bar_apps.paused);
  const char *text = stalled     ? "Wait"
                     : value < 0 ? "—"
                     : metric == BAR_APPS
                         ? (value > 99 ? "99+" : fmt("%d", value))
                         : fmt("%d%%", value);
  double font_size = narrow ? 12.4 : 14;
  if (metric == BAR_APPS && value > 99)
    font_size = narrow ? 11 : 12;
  txt(x + side + 3, y, font_size, 615, accent, L, width - side - 2, text);
}
static void bar_time_and_metrics(int width, int mid, Color ink) {
  BarLayout l = bar_layout(width, starting_app() != NULL);
  char date[40], clock[80];
  strftime(date, sizeof date, l.stacked && width < 700 ? "%a %e" : "%a %b %e",
           &tm);
  snprintf(clock, sizeof clock, "%s%s", when,
           twelve_hour ? (tm.tm_hour >= 12 ? " PM" : " AM") : "");
  int left = l.stacked ? 14 : 19;
  if (l.stacked) {
    txt(left, mid - 8, 14, 665, ink, L, l.clock_end - left - 6, clock);
    txt(left, mid + 9, 12.1, 540, ink, L, l.clock_end - left - 6, date);
  } else {
    int dx = twelve_hour ? 99 : 77;
    txt(left, mid, 15, 660, ink, L, dx - left - 3, clock);
    if (show_date && !compact_bar)
      txt(dx, mid, 14.5, 580, ink, L, l.clock_end - dx - 4, date);
  }
  if (!bar_metrics)
    return;
  int x = l.x, slot = 0;
  line(l.clock_end, mid - 7, l.clock_end, mid + 7, 1, ink, .24);
  for (int i = BAR_RAM; i <= BAR_APPS; i <<= 1) {
    if (!(bar_metrics & i))
      continue;
    int w = bar_slot(i, l.narrow), y = mid;
    if (l.rows == 2) {
      x = l.x + (slot % 2) * (l.end - l.x) / 2;
      y = mid + (slot < 2 ? -8 : 9);
      w = MIN(w, (l.end - l.x) / 2);
    }
    bar_metric_label(i, x, y, w, ink, l.narrow);
    x += w + (l.narrow ? 6 : 8);
    slot++;
  }
}
