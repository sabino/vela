// Disposable counters and an isolated child only. No service is started,
// stopped, reconfigured or contacted by this test.
#define main mini_entry
#include "mini.c"
#undef main
#include <assert.h>
static void pm_sample_test(void) {
  const char valid[] = "python3\0/usr/local/bin/screenpad-editor";
  const char wrong[] = "python3\0-c\0/usr/local/bin/screenpad-editor";
  const char other[] = "python3\0/usr/local/bin/screenpad-editor.py";
  assert(pm_editor_args(valid, sizeof valid));
  assert(!pm_editor_args(valid, sizeof valid - 1));
  assert(!pm_editor_args(wrong, sizeof wrong));
  assert(!pm_editor_args(other, sizeof other));
  PMRow editor = {.pid = 42145,
                  .parent = 1,
                  .birth = 34,
                  .screenpad_editor = true,
                  .name = "python3",
                  .state = 'S'};
  PMRow ordinary = editor;
  ordinary.screenpad_editor = false;
  assert(!pm_same(&editor, &ordinary));
  assert(pm_app(&editor) && !pm_app(&ordinary));
  assert(!pm_identify(&editor) && !strcmp(pm_title(&editor), "Screenpad"));
  PMRow r = {0};
  char line[] = "427 (two ) names) R 11 1 1 0 -1 4194304 0 0 0 0 80 10 0 0 20 "
                "-4 3 0 777 100000 12 0";
  assert(pm_stat(&r, line, 4096));
  assert(!strcmp(r.name, "two ) names") && r.parent == 11 && r.ticks == 90);
  assert(r.nice == -4 && r.threads == 3 && r.birth == 777 &&
         r.rss == 12 * 4096);
  PMSample *a = g_new0(PMSample, 1), *cur = g_new0(PMSample, 1);
  assert(pm_cpu(a, "cpu  100 0 50 200 10 0 0 0 3 1\ncpu0 1\ncpu1 23\n"));
  assert(a->total == 360 && a->cores == 2);
  assert(pm_cpu(cur, "cpu  110 0 70 260 20 0 0 0\ncpu0 2\ncpu1 38\n"));
  pm_memory(cur, "MemTotal: 480000 kB\nMemAvailable: 154000 kB\nDirty: 50 "
                 "kB\nWriteback: 4 kB\n");
  assert(cur->memory == 480000 * 1024 && cur->available == 154000 * 1024 &&
         cur->dirty == 54 * 1024);
  assert(!zram_kib(
      "Filename Type Size Used Priority\n/dev/zram01 partition 123 0 -1\n"));
  assert(!zram_kib("/dev/ftl0p2 partition 2000 0 -2\n"));
  assert(zram_kib("Filename Type Size Used Priority\n/dev/zram0 partition "
                  "262140 4 -2\n") == 262140);
  pm_zram(cur, "512 256");
  assert(!cur->has_zram);
  pm_zram(cur, "16777216 7043900 7077888 0 7340032 0 0");
  assert(cur->has_zram && cur->zram_bytes == 16777216 &&
         cur->zram_allocated == 7077888);
  pm_zram(cur, "0 0 0 0 0");
  assert(cur->has_zram && cur->zram_bytes == 0 && cur->zram_allocated == 0);
  char before[] = "251 0 ftl0 0 0 0 0 0 0 0 0 0 0 0\n251 2 ftl0p2 1 0 2 0 3 0 "
                  "4 0 1 80 120\n";
  char after[] = "251 2 ftl0p2 2 0 6 0 4 0 12 0 1 90 131\n251 0 ftl0 0 0 0 0 0 "
                 "0 0 0 0 0 0\n";
  pm_disk(a, before);
  pm_disk(cur, after);
  assert(!strcmp(cur->disk.name, "ftl0p2") && cur->disk.completed == 6);
  char net1[] = "lo: 123 0 0 0 0 0 0 0 123\n wlan0: 1024 0 0 0 0 0 0 0 128\n";
  char net2[] = "lo: 9000 0 0 0 0 0 0 0 9000\n wlan0: 3072 0 0 0 0 0 0 0 640\n";
  pm_network(a, net1);
  pm_network(cur, net2);
  a->time = 1000;
  cur->time = 3000;
  a->count = cur->count = 1;
  r.pid = 427;
  a->rows[0] = cur->rows[0] = r;
  cur->rows[0].ticks += 25;
  pm_delta(cur, a);
  assert(cur->cpu == 30 && cur->io_wait == 10 && cur->rows[0].cpu == 25);
  assert(cur->read_rate == 1024 && cur->write_rate == 2048 && cur->rx == 1024 &&
         cur->tx == 256);
  cur->rows[0].birth++;
  cur->rows[0].cpu = -1;
  cur->time = 5700;
  cur->disk.completed = a->disk.completed;
  pm_delta(cur, a);
  assert(cur->rows[0].cpu < 0 && cur->stall_since == 1000);
  Color color;
  assert(strstr(pm_health(cur, &color), "no completions"));
  cur->flash_wait = true;
  assert(strstr(pm_health(cur, &color), "FTL"));
  g_free(a);
  g_free(cur);
}
static PMSample *pm_fixture(int step) {
  static const char *const names_for_test[] = {
      "p105-stage2",     "supertux2",      "cascadia-mini",   "labwc",
      "codex",           "wpa_supplicant", "autorotate",      "wvkbd-mobintl",
      "cascadia-clock",  "dropbear",       "z2-boot",         "udhcpc",
      "dbus-daemon",     "seatd",          "p105-keys",       "demo-daemon",
      "task-killer",     "elogind-daemon", "cascadia-idle-l", "swayidle",
      "at-spi-bus-laun", "aevum"};
  PMSample *s = g_new0(PMSample, 1);
  s->total = 52000 + step * 300;
  s->wait = 300 + step * 15;
  s->idle = 32000 + step * 143;
  s->memory = 480000 * 1024;
  s->available = 192000 * 1024;
  s->time = 48000 + step * 1500;
  s->cores = 2;
  s->has_net = s->has_wait = true;
  s->hz = 100;
  s->uptime = 9700;
  s->received = step * 91000;
  s->sent = step * 32000;
  strcpy(s->disk.name, "ftl0p2");
  s->disk.busy = 800 + step * 360;
  s->disk.read = step * 1200000;
  s->disk.written = step * 72000;
  s->count = COUNT(names_for_test);
  for (int i = 0; i < s->count; i++) {
    PMRow *r = s->rows + i;
    r->pid = i ? 10001 + i : 1;
    r->parent = i ? 1 : 0;
    strcpy(r->name, names_for_test[i]);
    r->birth = i + 500;
    r->state = i == 1 ? 'R' : 'S';
    if (r->state == 'R')
      s->running++;
    r->threads = 1 + i % 4;
    r->rss = (PMCount)(i == 4   ? 102
                       : i == 1 ? 57
                       : i == 2 ? 31
                                : 18 - i % 17) *
             1024 * 1024;
    r->ticks = 19000 + step * (i > 0 && i < 6 ? 80 / i : 0);
    r->cpu = -1;
    r->service = pm_identify(r);
    s->threads += r->threads;
  }
  return s;
}
static void pm_snapshot(const char *label) {
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(surface);
  assert(nh > 0 && nh < COUNT(hits));
  for (int i = 0; i < nh; i++) {
    struct Hit target = hits[i];
    assert(target.x >= 0 && target.y >= 0 && target.w > 0 && target.h > 0);
    assert(target.x + target.w <= W + .5 && target.y + target.h <= H + .5);
    assert(at(target.x + target.w * .5, target.y + target.h * .5) == target.id);
  }
  if (label && getenv("PM_PREVIEW")) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s-%d-%s.png", getenv("PM_PREVIEW"), label,
             W, dark ? "dark" : "light");
    assert(!cairo_surface_write_to_png(surface, path));
  }
  cairo_surface_destroy(surface);
}
static void pm_fixture_view(int target) {
  page = target;
  if (page == SETTINGS) {
    section = SERVICES;
    reveal_section(SERVICES);
  }
  monitor_tick(ms());
  assert(pm.data && !pm.scan && !pm.live);
  pm_update(pm_fixture(0));
  pm_update(pm_fixture(1));
  pm.data->points = PM_HISTORY;
  for (int i = 0; i < PM_HISTORY; i++)
    pm.data->times[i] = 3000 + i * 1500;
  for (int k = 0; k < 4; k++) {
    pm.data->history[k][PM_HISTORY - 1] = pm_metric(pm.data->snapshot, k);
    for (int i = 0; i < PM_HISTORY - 1; i++)
      pm.data->history[k][i] =
          (k <= 1   ? 1.
           : k == 2 ? 21000.
                    : 2200.) *
          (48 + 19 * sin((i + 2 * k) * .36) + 11 * sin(i * 1.22));
  }
}
static void pm_controls(void) {
  pm.sort = 2;
  pm.desc = true;
  pm.filter = 0;
  pm.scope = 0;
  pm_fixture_view(TASKS);
  pm_snapshot("processes");
  assert(pm.data->order[0]->pid == 10002);
  assert(!pm_can_signal(pm.data->snapshot, pm_find(pm.data->snapshot, 10010)));
  assert(!pm_can_signal(pm.data->snapshot, pm_find(pm.data->snapshot, 10003)));
  assert(!pm_can_signal(pm.data->snapshot, pm_find(pm.data->snapshot, 10005)));
  assert(pm_can_signal(pm.data->snapshot, pm.data->order[0]));
  begin(150, 460);
  assert(monitor_busy());
  motion(150, 365);
  assert(lists.physics.drag);
  pm_snapshot(NULL);
  motion(150, 348);
  assert(lists.physics.drag);
  pm_snapshot(NULL);
  end(150, 348, false);
  monitor_cancel();
  assert(pm.scroll > 0);
  assert(!collection.view.capacity);
  assert(list_wheel(150, 460, -300) && !pm.scroll);
  assert(monitor_action(PM_ROW));
  pm_snapshot("process");
  assert(pm.view == PM_PROCESS);
  monitor_action(PM_END);
  assert(pm.confirm == PM_END);
  pm_snapshot(NULL);
  monitor_action(PM_CANCEL);
  monitor_action(PM_BACK);
  monitor_action(PM_SCOPE + 1);
  assert(pm.data->visible > 0 && pm.data->visible < pm.data->snapshot->count);
  pm_snapshot(NULL);
  monitor_action(PM_SCOPE + 2);
  for (int i = 0; i < pm.data->visible; i++)
    assert(!pm_app(pm.data->order[i]));
  monitor_action(PM_SCOPE);
  monitor_action(PM_SORT + 3);
  assert(pm.data->order[0]->pid == 10005);
  monitor_action(PM_UPDATE);
  assert(pm.paused);
  monitor_action(PM_UPDATE);
  assert(!pm.paused);
  for (int j = 0; j < 4; j++) {
    monitor_action(PM_METRIC + j);
    pm_snapshot(j == 2 ? "disk" : NULL);
    if (j == 1) {
      PMSample *s = pm.data->snapshot;
      s->swap = 256 * 1048576ULL;
      s->swap_free = 208 * 1048576ULL;
      pm_zram(s, "50331648 19069338 19660800 0 19660800 0 0");
      pm_snapshot("compressed");
      s->has_zram = false;
    }
  }
  monitor_action(PM_BACK);
  pm_fixture_view(SETTINGS);
  pm_snapshot("services");
  begin(W - 100, 465);
  motion(W - 100, 412);
  assert(lists.physics.drag);
  pm_snapshot(NULL);
  motion(W - 100, 402);
  assert(lists.physics.drag);
  pm_snapshot(NULL);
  end(W - 100, 402, true);
  monitor_cancel();
  pm.scroll = 0;
  assert(pm.data->units[PS_SSH - 1].count == 1);
  assert(!pm_request_service(PS_BUTTONS) && !pm_request_service(PS_SSH));
  assert(!pm_request_service(PS_WIFI) && !pm_request_service(PS_BOOT));
  assert(!pm_request_service(PS_DESKTOP) && !pm_request_service(PS_TOUCH));
  assert(pm.data->unit_count >= PS_COUNT);
  monitor_action(PM_FILTER + 2);
  assert(pm.data->service_count == 6);
  monitor_action(PM_ROW);
  pm_snapshot("service");
  monitor_action(PM_SERVICE_BACK);
  monitor_action(PM_TOGGLE + PS_ROTATE);
  assert(pm.confirm == PM_CHANGE_SERVICE);
  pm_snapshot(NULL);
  monitor_action(PM_CANCEL);
  monitor_action(PM_TOGGLE + PS_BLUE);
  assert(pm.turn_on);
  monitor_action(PM_CANCEL);
  monitor_action(PM_FILTER + 1);
  assert(pm.data->service_count == pm.data->running_services);
  // Dismissing the confirmation replaces the layer and its hit map.
  pm_snapshot(NULL);
  int range = MAX(0, pm.data->service_count * 68 - (H - 49 - 205));
  assert(list_wheel(W - 116, 340, 180) == (range > 0));
  assert(pm.scroll == MIN(range, 180));
  monitor_action(PM_FILTER);
  pm_snapshot(NULL);
  assert(list_wheel(W - 116, 340, 180) && pm.scroll > 0);
  pm_snapshot(NULL);
  page = HOME;
  monitor_tick(ms());
  assert(!pm.data && !pm.scan && !pm.active && monitor_timeout(-1, ms()) == -1);
}
static void pm_child_test(void) {
#if defined(SYS_pidfd_open) && defined(SYS_pidfd_send_signal)
  if (!getuid() || session_lock()) {
    puts("SKIP pidfd smoke requires an unlocked unprivileged test user");
    return;
  }
  int pipefd[2];
  assert(!pipe2(pipefd, O_CLOEXEC));
  pid_t parent = getpid(), child = fork();
  assert(child >= 0);
  if (!child) {
    close(pipefd[0]);
    if (setsid() < 0 || prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent)
      _exit(10);
    signal(SIGTERM, SIG_DFL);
    alarm(10);
    if (write(pipefd[1], "!", 1) != 1)
      _exit(11);
    close(pipefd[1]);
    for (;;)
      pause();
  }
  close(pipefd[1]);
  struct pollfd p = {pipefd[0], POLLIN, 0};
  assert(poll(&p, 1, 5000) > 0 && p.revents & POLLIN);
  close(pipefd[0]);
  int fd = (int)syscall(SYS_pidfd_open, child, 0);
  bool supported = fd >= 0 && !syscall(SYS_pidfd_send_signal, fd, 0, NULL, 0);
  if (fd >= 0)
    close(fd);
  if (!supported) {
    kill(child, SIGTERM);
    assert(waitpid(child, NULL, 0) == child);
    puts("SKIP pidfd unsupported by kernel or emulator");
    return;
  }
  pm_fixture_view(TASKS);
  PMRow row;
  assert(pm_process(child, &row, 4096) && row.parent == parent);
  PMRow stale = row;
  stale.birth++;
  assert(!pm_signal_exact(&stale, SIGTERM, 0));
  assert(!pm_signal_exact(&row, SIGTERM, PS_ROTATE));
  assert(waitpid(child, NULL, WNOHANG) == 0);
  assert(pm_signal_exact(&row, SIGSTOP, 0));
  int state;
  assert(waitpid(child, &state, WUNTRACED) == child && WIFSTOPPED(state));
  assert(pm_signal_exact(&row, SIGCONT, 0));
  assert(pm_signal_exact(&row, SIGTERM, 0));
  assert(waitpid(child, &state, 0) == child && WIFSIGNALED(state) &&
         WTERMSIG(state) == SIGTERM);
  page = HOME;
  monitor_tick(ms());
  puts("PASS owned child only, pidfd stale identity and service mismatch "
       "rejected, pause/resume/end");
#else
  puts("SKIP pidfd syscalls unavailable in build headers");
#endif
}
static void pm_async_test(void) {
  if (!getenv("PM_PROC_TEST"))
    return;
  page = TASKS;
  offline = false;
  int64_t until = ms() + 10000;
  do {
    monitor_tick(ms());
    if (pm.data && pm.data->points >= 2)
      break;
    usleep(20000);
  } while (ms() < until);
  assert(pm.data && pm.data->points >= 2);
  PMSample *s = pm.data->snapshot;
  if (s && (s->failed || !s->memory || s->cpu < 0 || s->cpu > 100))
    fprintf(stderr, "proc count=%d failed=%d memory=%llu total=%llu cpu=%.1f\n",
            s->count, (int)s->failed, s->memory, s->total, s->cpu);
  assert(s && !s->failed && s->memory > 0 && s->cpu >= 0 && s->cpu <= 100);
  assert(s->truncated || pm_find(s, getpid()));
  page = HOME;
  monitor_tick(ms());
  assert(!pm.active && !pm.data && !pm.scan);
  offline = true;
  puts("PASS asynchronous live proc sampler, delta and idle release");
}
int main(void) {
  offline = true;
  inter();
  tick();
  pm_sample_test();
  for (int i = 0; i < 2; i++) {
    W = i ? 768 : 1024;
    H = i ? 984 : 728;
    for (int j = 0; j < 2; j++) {
      dark = j;
      large_type = j;
      page = SETTINGS;
      settings_section(INFO);
      strcpy(about.kernel, "6.12.0-vela-p105");
      strcpy(about.swap, "LZ4 · 256 MiB limit");
      strcpy(about.free, "5.18 GiB");
      strcpy(motion_renderer, "PowerVR SGX543MP2");
      about.vxd = true;
      pm_snapshot("about");
      pm_controls();
    }
  }
  pm_child_test();
  pm_async_test();
  monitor_shutdown();
  puts("PASS CPU, memory, P105 disk and network rates, PID reuse, FTL wait, "
       "sorting, scrolling, details, service protections, light/dark touch "
       "targets and idle release");
  return 0;
}
