// An active timer or alarm contributes one deadline to the normal poll loop.
// Time zones use the system zoneinfo database. No background timer service.
enum {
  WORLD_TIME = 7100,
  ALARM_TAB,
  STOPWATCH_TAB,
  COUNTDOWN_TAB,
  TIME_EARLIER,
  TIME_LATER,
  HOUR_LESS,
  HOUR_MORE,
  MIN_LESS,
  MIN_MORE,
  SEC_LESS,
  SEC_MORE,
  START_TIMER,
  STOP_TIMER,
  SAVE_ALARM,
  ALARM_CANCEL,
  SNOOZE,
  DISMISS_ALARM,
  LAP,
  TIMER_PRESET = 7140
};
static struct {
  int tab, start, alarm_hour, alarm_min, remaining, amount, lap_count;
  int64_t deadline, ring_until, ring_at, laps[5];
  time_t alarm;
  bool ringing;
} clock_app = {.tab = STOPWATCH_TAB, .alarm_hour = 7, .amount = 300};
static int seconds_left(void) {
  if (clock_app.deadline)
    return MAX(0, (int)((clock_app.deadline - ms() + 999) / 1000));
  return clock_app.remaining ? clock_app.remaining : clock_app.amount;
}
static bool recorder_in_use(void);
static void sound_bell(void) {
  if (offline)
    return;
  int fd = memfd_create("timer", MFD_CLOEXEC);
  if (fd < 0)
    return;
  int16_t samples[24000];
  for (int i = 0; i < COUNT(samples); i++) {
    double t = (i % 8000) / 16000.;
    samples[i] = (int16_t)(2300 * sin(2 * M_PI * (i >= 16000 ? 880 : 660) * t) *
                           MIN(1., t * 90) * exp(-t * 6));
  }
  if (write(fd, samples, sizeof samples) == sizeof samples &&
      lseek(fd, 0, SEEK_SET) >= 0) {
    pid_t child = fork();
    if (!child) {
      if (!fork()) {
        if (dup2(fd, STDIN_FILENO) < 0)
          _exit(126);
        execl(VELA_PLAYER, "aplay", "-q", "-t", "raw", "-r", "16000", "-f",
              "S16_LE", "-c", "1", (char *)NULL);
      }
      _exit(0);
    }
    if (child > 0)
      waitpid(child, NULL, 0);
  }
  close(fd);
}
static void clock_update(int64_t now) {
  if ((clock_app.deadline && clock_app.deadline <= now) ||
      (clock_app.alarm && clock_app.alarm <= time(NULL))) {
    if (clock_app.deadline && clock_app.deadline <= now)
      clock_app.deadline = 0;
    else
      clock_app.alarm = 0;
    clock_app.ringing = true;
    clock_app.ring_at = now;
    clock_app.ring_until = now + 30000;
    dirty = true;
  }
  if (clock_app.ringing && now >= clock_app.ring_until) {
    clock_app.ringing = false;
    dirty = true;
  }
  if (clock_app.ringing && now >= clock_app.ring_at) {
    if (!recorder_in_use() && !voice.active && chat.task != CAPTURE)
      sound_bell();
    clock_app.ring_at = now + 4500;
  }
}
static int clock_timeout(int timeout, int64_t now) {
  int64_t next = clock_app.deadline;
  if (clock_app.alarm) {
    int64_t t = now + ((int64_t)clock_app.alarm - time(NULL)) * 1000;
    if (!next || t < next)
      next = t;
  }
  if (clock_app.ringing)
    next = MIN(clock_app.ring_at, clock_app.ring_until);
  if (!next)
    return timeout;
  return MIN(timeout < 0 ? INT_MAX : timeout, CLAMP(next - now, 1, 86400000));
}
static const char *hours_text(int64_t elapsed) {
  return fmt("%02lld:%02d:%02d", (long long)(elapsed / 3600),
             (int)(elapsed / 60) % 60, (int)(elapsed % 60));
}
static void clock_alert(void) {
  nh = 0;
  int x = W / 2 - 198, y = H / 2 - 106;
  box(0, 0, W, H, 0, 0x000000, .36);
  box(x, y, 396, 212, 33, 0x242428, .98);
  txt(W / 2, y + 54, 31, 655, WHITE, C, 370, "Time’s up");
  txt(W / 2, y + 95, 18, 490, 0xdddddf, C, 370, when);
  button(SNOOZE, x + 18, y + 134, 172, 56, 0x444448, WHITE, "Snooze 5 min");
  button(DISMISS_ALARM, x + 205, y + 134, 173, 56, 0xff9500, WHITE, "Stop");
}
static void clock_action(int id) {
  if (id >= WORLD_TIME && id <= COUNTDOWN_TAB) {
    clock_app.tab = id;
    return;
  }
  if (id == TIME_EARLIER || id == TIME_LATER) {
    clock_app.start = clock_app.start ? 0 : 4;
    return;
  }
  if (id == DISMISS_ALARM || id == SNOOZE) {
    clock_app.ringing = false;
    if (id == SNOOZE)
      clock_app.alarm = time(NULL) + 300;
    return;
  }
  if (id == SAVE_ALARM) {
    time_t now = time(NULL);
    struct tm t;
    localtime_r(&now, &t);
    t.tm_sec = 0;
    t.tm_hour = clock_app.alarm_hour;
    t.tm_min = clock_app.alarm_min;
    t.tm_isdst = -1;
    time_t target = mktime(&t);
    if (target <= now) {
      t.tm_mday++;
      t.tm_isdst = -1;
      target = mktime(&t);
    }
    clock_app.alarm = target;
    message("Alarm set for this session.");
    return;
  }
  if (id == ALARM_CANCEL) {
    clock_app.alarm = 0;
    return;
  }
  if (id >= HOUR_LESS && id <= SEC_MORE) {
    int sign = (id - HOUR_LESS) % 2 ? 1 : -1, k = (id - HOUR_LESS) / 2;
    if (clock_app.tab == ALARM_TAB) {
      if (k == 0)
        clock_app.alarm_hour = (clock_app.alarm_hour + sign + 24) % 24;
      if (k == 1)
        clock_app.alarm_min = (clock_app.alarm_min + sign + 60) % 60;
    } else {
      clock_app.remaining = 0;
      clock_app.amount =
          CLAMP(clock_app.amount + sign * ((int[]){3600, 60, 1}[k]), 0, 86399);
    }
    return;
  }
  if (id >= TIMER_PRESET && id < TIMER_PRESET + 5) {
    clock_app.remaining = 0;
    clock_app.amount = (int[]){60, 180, 300, 600, 1500}[id - TIMER_PRESET];
    return;
  }
  if (id == START_TIMER) {
    if (clock_app.deadline) {
      clock_app.remaining = seconds_left();
      clock_app.deadline = 0;
    } else if (seconds_left()) {
      clock_app.deadline = ms() + seconds_left() * 1000;
      clock_app.remaining = 0;
    } else
      message("Set a duration first.");
    return;
  }
  if (id == STOP_TIMER) {
    clock_app.deadline = clock_app.remaining = 0;
    return;
  }
  if (id == LAP && watch_at) {
    memmove(clock_app.laps + 1, clock_app.laps,
            sizeof clock_app.laps - sizeof clock_app.laps[0]);
    clock_app.laps[0] = elapsed + ms() - watch_at;
    clock_app.lap_count++;
  }
}
static void clock_view(void) {
  static const char *titles[] = {"World Clock", "Alarm", "Stopwatch", "Timers"};
  header("", 0x000000, WHITE);
  int w = MIN(W - 84, 740), x = (W - w) / 2, tab = clock_app.tab;
  txt(x, 108, 34, 710, WHITE, L, w - 230, titles[tab - WORLD_TIME]);
  txt(x + w, 108, 18, 530, 0x9d9da5, R, 208,
      twelve_hour ? fmt("%s %s", when, tm.tm_hour >= 12 ? "PM" : "AM") : when);
  int cy = H * .46;
  if (tab == WORLD_TIME) {
    static const char *zones[] = {"America/Sao_Paulo", "America/New_York",
                                  "Europe/London",     "Asia/Tokyo",
                                  "Europe/Paris",      "Asia/Dubai",
                                  "Asia/Singapore",    "Australia/Sydney"};
    static const char *cities[] = {"São Paulo", "New York", "London",
                                   "Tokyo",     "Paris",    "Dubai",
                                   "Singapore", "Sydney"};
    GDateTime *now = g_date_time_new_now_utc();
    for (int i = 0; i < 4; i++) {
      int index = i + clock_app.start, y = 159 + i * MIN(118, (H - 323) / 4);
      GTimeZone *tz = g_time_zone_new_identifier(zones[index]);
      if (!tz)
        continue;
      GDateTime *time = g_date_time_to_timezone(now, tz);
      char *h = g_date_time_format(time, twelve_hour ? "%I:%M %p" : "%H:%M"),
           *date = g_date_time_format(time, "%a, %b %e");
      txt(x + 3, y + 14, 15, 510, 0x99999f, L, w - 275, date);
      txt(x + 3, y + 47, 25, 570, WHITE, L, w - 248, cities[index]);
      txt(x + w - 7, y + 31, 41, 390, WHITE, R, 234, h);
      line(x, y + 76, x + w, y + 76, 1, WHITE, .18);
      g_free(date);
      g_free(h);
      g_date_time_unref(time);
      g_time_zone_unref(tz);
    }
    g_date_time_unref(now);
    button(clock_app.start ? TIME_EARLIER : TIME_LATER, W / 2 - 89, H - 169,
           178, 45, 0x28282a, 0xffa321,
           clock_app.start ? "Previous cities" : "More cities");
  } else if (tab == STOPWATCH_TAB) {
    int64_t total = elapsed + (watch_at ? ms() - watch_at : 0);
    txt(W / 2, cy - 91, MIN(95, w * .14), 310, WHITE, C, w,
        hours_text(total / 1000));
    int r = 42;
    for (int i = 0; i < 2; i++) {
      int cx = W / 2 + (i ? 1 : -1) * MIN(221, w / 3), y = cy + 29;
      Color fill = i ? (watch_at ? 0x401515 : 0x10391e) : 0x29292b;
      dot(cx, y, r, fill, 1);
      ring(cx, y, r + 3, 2, 1, fill, 1);
      txt(cx, y, 17, 580, i ? (watch_at ? 0xff554e : 0x31e568) : WHITE, C, 81,
          !i         ? (watch_at ? "Lap" : "Reset")
          : watch_at ? "Stop"
          : elapsed  ? "Resume"
                     : "Start");
      hit(i ? TIMER : watch_at ? LAP : RESET, cx - r, y - r, r * 2, r * 2);
    }
    for (int j = 0;
         j < MIN(5, clock_app.lap_count) && cy + 125 + 44 * j < H - 122; j++) {
      line(x, cy + 99 + j * 44, x + w, cy + 99 + j * 44, 1, WHITE, .21);
      txt(x + 9, cy + 122 + 44 * j, 17, 530, WHITE, L, 143,
          fmt("Lap %d", clock_app.lap_count - j));
      txt(x + w - 9, cy + 122 + 44 * j, 17, 530, WHITE, R, 228,
          hours_text(clock_app.laps[j] / 1000));
    }
  } else {
    bool alarm = tab == ALARM_TAB, running = !alarm && clock_app.deadline;
    int t = alarm ? clock_app.alarm_hour * 3600 + clock_app.alarm_min * 60
                  : seconds_left();
    if (running) {
      ring(W / 2, cy - 45, 127, 7, 1, 0x333337, 1);
      ring(W / 2, cy - 45, 127, 7, t / (double)MAX(1, clock_app.amount),
           0xff9f0a, 1);
      txt(W / 2, cy - 45, 47, 410, WHITE, C, 242, hours_text(t));
    } else
      for (int i = 0; i < (alarm ? 2 : 3); i++) {
        int cx = W / 2 + (i - (alarm ? .5 : 1)) * 170;
        button(HOUR_MORE + 2 * i, cx - 38, cy - 145, 76, 49, 0x222224, 0xffa422,
               "+");
        txt(cx, cy - 45, 59, 390, WHITE, C, 153,
            fmt("%02d", i == 0   ? t / 3600
                        : i == 1 ? t / 60 % 60
                                 : t % 60));
        button(HOUR_LESS + 2 * i, cx - 38, cy + 6, 76, 49, 0x222224, 0xffa422,
               "−");
        txt(cx, cy + 81, 15, 540, 0xb8b8bd, C, 124,
            (const char *[]){"hours", "minutes", "seconds"}[i]);
      }
    if (alarm || running) {
      if (alarm) {
        char buf[110] = "Alarm only rings while Vela is running.";
        if (clock_app.alarm) {
          struct tm d;
          localtime_r(&clock_app.alarm, &d);
          strftime(buf, sizeof buf, "Alarm set for %A at %H:%M", &d);
        }
        txt(W / 2, cy + 123, 16, 490, 0xbebec5, C, w, buf);
      }
    } else
      for (int i = 0; i < 5; i++)
        button(
            TIMER_PRESET + i, W / 2 - 249 + 101 * i, cy + 104, 93, 44, 0x252526,
            WHITE,
            (const char *[]){"1 min", "3 min", "5 min", "10 min", "25 min"}[i]);
    button(alarm ? ALARM_CANCEL : STOP_TIMER, W / 2 - 207, cy + 175, 193, 54,
           0x303033, WHITE, alarm ? "Cancel alarm" : "Cancel");
    button(alarm ? SAVE_ALARM : START_TIMER, W / 2 + 14, cy + 175, 193, 54,
           0x123b24, 0x57eb82,
           alarm                 ? "Set alarm"
           : running             ? "Pause"
           : clock_app.remaining ? "Resume"
                                 : "Start");
  }
  int dw = MIN(636, W - 90);
  box((W - dw) / 2, H - 96, dw, 62, 31, 0x202022, 1);
  for (int i = 0; i < 4; i++) {
    int left = (W - dw) / 2 + i * dw / 4;
    bool sel = tab == WORLD_TIME + i;
    if (sel)
      box(left + 4, H - 92, dw / 4 - 8, 54, 27, 0x373738, 1);
    txt(left + dw / 8, H - 65, 16, 600, sel ? 0xffa625 : WHITE, C, dw / 4 - 9,
        titles[i]);
    hit(WORLD_TIME + i, left, H - 96, dw / 4, 62);
  }
}
