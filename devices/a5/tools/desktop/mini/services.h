// P105 boots via p105-stage2 and a compositor session, without OpenRC.
// Only supported optional services have explicit, fixed start targets.
// Everything else is read-only, including newly discovered daemon processes.
enum {
  PS_NONE,
  PS_ROTATE,
  PS_CLOCK,
  PS_KEYS,
  PS_BLUE,
  PS_BOOT,
  PS_SSH,
  PS_RESCUE,
  PS_CONSOLE,
  PS_UDEV,
  PS_TOUCH,
  PS_BUTTONS,
  PS_RECOVERY,
  PS_WIFI,
  PS_DHCP,
  PS_BUS,
  PS_SEAT,
  PS_SESSION,
  PS_DESKTOP,
  PS_IDLE,
  PS_BLANK,
  PS_LOCK,
  PS_SHELL,
  PS_START,
  PS_ACCESS,
  PS_REGISTRY,
  PS_ALARMS,
  PS_REMINDERS,
  PS_REZZ,
  PS_FBKEYS,
  PS_NTP,
  PS_AGENT,
  PS_PANEL,
  PS_WALL,
  PS_COUNT
};
typedef struct {
  const char *title, *name, *note, *path, *arg;
} PMService;
static const PMService pm_units[PS_COUNT] = {
    [PS_ROTATE] = {"Auto-Rotate", "autorotate",
                   "Follows the iPad’s orientation when rotation is unlocked.",
                   "/usr/local/bin/autorotate", NULL},
    [PS_CLOCK] = {"Clock Sync", "cascadia-clock",
                  "Periodically checks the system clock.",
                  "/usr/local/sbin/cascadia-clock", "watch"},
    [PS_KEYS] = {"App Keyboard", "wvkbd-mobintl",
                 "Keyboard for Linux apps. Vela keeps its own keyboard.",
                 "/usr/local/bin/kbd-toggle", "--hidden"},
    [PS_BLUE] = {"Bluetooth", "bluetoothd",
                 "Connects paired devices, including keyboards.",
                 "/usr/local/bin/bluetooth", "on"},
    [PS_BOOT] = {"System Startup", "p105-stage2",
                 "Starts the system and supervises the local console.", NULL,
                 NULL},
    [PS_SSH] = {"Secure Shell", "dropbear",
                "Provides remote access and keeps active sessions connected.",
                NULL, NULL},
    [PS_RESCUE] = {"Recovery Watch", "nfswatch",
                   "Monitors the root volume from memory.", NULL, NULL},
    [PS_CONSOLE] = {"Console Login", "login",
                    "Keeps a local recovery shell available.", NULL, NULL},
    [PS_UDEV] = {"Hardware Discovery", "udevd",
                 "Detects peripherals and input devices.", NULL, NULL},
    [PS_TOUCH] = {"Touch Input", "z2-boot", "Initializes the touchscreen.",
                  NULL, NULL},
    [PS_BUTTONS] = {"Hardware Buttons", "p105-keys",
                    "Handles Home, volume, lock and wake.", NULL, NULL},
    [PS_RECOVERY] = {"App Recovery", "task-killer",
                     "Emergency recovery for an unresponsive app.", NULL, NULL},
    [PS_WIFI] = {"Wi-Fi", "wpa_supplicant", "Maintains the network connection.",
                 NULL, NULL},
    [PS_DHCP] = {"Network Address", "udhcpc",
                 "Renews the current network address.", NULL, NULL},
    [PS_BUS] = {"Message Bus", "dbus-daemon",
                "Carries messages between system components.", NULL, NULL},
    [PS_SEAT] = {"Seat Manager", "seatd",
                 "Provides access to display and input hardware.", NULL, NULL},
    [PS_SESSION] = {"Login Sessions", "elogind-daemon",
                    "Manages local sessions and permissions.", NULL, NULL},
    [PS_DESKTOP] = {"Window Manager", "labwc",
                    "Draws windows and routes touch input.", NULL, NULL},
    [PS_IDLE] = {"Auto-Lock", "cascadia-idle-l",
                 "Locks after the selected period of inactivity.",
                 "/usr/local/sbin/cascadia-idle-lock", "--watch"},
    [PS_BLANK] = {"Idle Detection", "swayidle",
                  "Detects inactivity for display sleep and locking.", NULL,
                  NULL},
    [PS_LOCK] = {"Lock Screen", "cascadia-locksc",
                 "Protects the current desktop when locked.", NULL, NULL},
    [PS_SHELL] = {"Vela", "cascadia-mini",
                  "Home, Settings and built-in apps share this process.", NULL,
                  NULL},
    [PS_START] = {"Home Recovery", "mini-start",
                  "Restarts Home after a session failure.", NULL, NULL},
    [PS_ACCESS] = {"Accessibility Bus", "at-spi-bus-laun",
                   "Connects assistive technology to running applications.",
                   NULL, NULL},
    [PS_REGISTRY] = {"Accessibility Registry", "at-spi2-registr",
                     "Supports assistive events and device input.", NULL, NULL},
    [PS_ALARMS] = {"Alarm Service", "aevum-cli",
                   "Keeps scheduled alarms available.",
                   "/opt/cascadia-catacomb/usr/bin/aevum-cli", "daemon"},
    [PS_REMINDERS] = {"Alarm Scheduler", "aevum",
                      "Handles timed reminders and wake events.", NULL, NULL},
    [PS_REZZ] = {"Session Helper", "rezz", "Supports the desktop session.",
                 NULL, NULL},
    [PS_FBKEYS] = {"Console Keyboard", "fbkeyboard",
                   "On-screen keyboard outside the desktop.", NULL, NULL},
    [PS_NTP] = {"Time Request", "ntpd",
                "Sets the clock when an internet route is available.", NULL,
                NULL},
    [PS_AGENT] = {"Session Bus", "dbus-run-sessio",
                  "Owns the message bus for this desktop session.", NULL, NULL},
    [PS_PANEL] = {"Desktop Panel", "waybar",
                  "Status panel for the desktop session.", NULL, NULL},
    [PS_WALL] = {"Desktop Background", "swaybg",
                 "Background for external windows.", NULL, NULL}};
static bool pm_match_arg(int pid, const char *argument, const char *next) {
  char path[64], data[256];
  snprintf(path, sizeof path, "/proc/%d/cmdline", pid);
  int n = pm_read(path, data, sizeof data);
  bool ok = false;
  for (int pos = 0; pos < n;) {
    const char *arg = data + pos;
    pos += (int)strlen(arg) + 1;
    if (pos <= n && !strcmp(arg, argument) &&
        (!next || (pos < n && !strcmp(data + pos, next)))) {
      ok = true;
      break;
    }
  }
  explicit_bzero(data, sizeof data);
  return ok;
}
static bool pm_app_name(const char *name) {
  static const char *const app[] = {
      "supertux",    "supertux2",       "neverball", "numptyphysics",
      "screenpad",   "vela-browser",    "vela-app",  "foot",
      "xterm",       "mousepad",        "leafpad",   "mpv",
      "firefox",     "chromium",        "gnumeric",  "librewolf",
      "firefox-esr", "screenpad-edito", "abiword",   "geany",
      "thunar",      "Thunar"};
  for (int i = 0; i < COUNT(app); i++)
    if (!strcmp(name, app[i]))
      return true;
  return false;
}
static int pm_identify(const PMRow *r) {
  if (r->kernel)
    return 0;
  if (r->pid == 1)
    return PS_BOOT;
  if (!r->uid && (!strcmp(r->name, "busybox") || !strcmp(r->name, "sh")) &&
      pm_match_arg(r->pid, "/run/rescue/nfswatch", NULL))
    return PS_RESCUE;
  for (int i = 1; i < PS_COUNT; i++)
    if (!strcmp(r->name, pm_units[i].name))
      return i;
  if (!strcmp(r->name, "sshd") || !strcmp(r->name, "sshd-session"))
    return PS_SSH;
  if (!strcmp(r->name, "getty"))
    return PS_CONSOLE;
  if (!strcmp(r->name, "catacomb"))
    return PS_DESKTOP;
  if (!strcmp(r->name, "dhcpcd"))
    return PS_DHCP;
  if (!strcmp(r->name, "systemd-udevd"))
    return PS_UDEV;
  // A newly installed daemon need not have an init script. Show detached
  // system children too, without guessing a start command from their name.
  if (r->parent == 1 && !r->terminal && !r->uid && !r->screenpad_editor &&
      !pm_app_name(r->name) && strcmp(r->name, "sleep") &&
      strcmp(r->name, "sh") && strcmp(r->name, "ash"))
    return -1;
  return 0;
}
static bool pm_matches_managed(const PMRow *r, int service) {
  if (!r || service <= 0 || service >= PS_COUNT || !pm_units[service].path ||
      r->uid != 0 || r->service != service || r->state == 'Z' ||
      r->state == 'D')
    return false;
  const PMService *unit = pm_units + service;
  if (service == PS_IDLE)
    return pm_match_arg(r->pid, unit->path, "--watch");
  if (service == PS_ALARMS)
    return pm_match_arg(r->pid, unit->path, "daemon");
  if (service == PS_CLOCK)
    return pm_match_arg(r->pid, unit->path, "watch");
  if (service == PS_ROTATE)
    return pm_match_arg(r->pid, unit->path, NULL);
  const char *binary = service == PS_BLUE ? "/usr/lib/bluetooth/bluetoothd"
                                          : "/usr/bin/wvkbd-mobintl";
  char path[64], exec[160];
  snprintf(path, sizeof path, "/proc/%d/exe", r->pid);
  ssize_t n = readlink(path, exec, sizeof exec - 1);
  if (n <= 0)
    return false;
  exec[n] = 0;
  return !strcmp(exec, binary) ||
         (service == PS_KEYS && !strcmp(exec, "/usr/local/bin/wvkbd-mobintl"));
}
static void pm_service_list(PMData *d) {
  d->unit_count = 0;
  memset(d->units, 0, sizeof d->units);
  for (int i = 1; i < PS_COUNT; i++)
    d->units[d->unit_count++].id = i;
  for (int i = 0; i < d->snapshot->count; i++) {
    const PMRow *r = d->snapshot->rows + i;
    if (!r->service || r->state == 'Z')
      continue;
    PMUnitRow *slot =
        r->service > 0 ? d->units + r->service - 1 : d->units + d->unit_count++;
    if (!slot->count)
      slot->representative = r;
    slot->count++;
    slot->rss += r->rss;
  }
  d->service_count = 0;
  d->running_services = 0;
  for (int i = 0; i < d->unit_count; i++) {
    PMUnitRow *slot = d->units + i;
    if (slot->count)
      d->running_services++;
    if (pm.filter == 1 && !slot->count)
      continue;
    if (pm.filter == 2 && !pm_units[slot->id].path)
      continue;
    d->service_order[d->service_count++] = slot;
  }
}
// A service start is an intentional session process. Never hand an
// executable, an argument or shell text from /proc to a root subprocess.
static pid_t pm_started[PS_COUNT];
static bool pm_trusted_file(const char *path) {
  struct stat st;
  return path && !lstat(path, &st) && S_ISREG(st.st_mode) && !st.st_uid &&
         !(st.st_mode & 022) && (st.st_mode & 0111);
}
static bool pm_start_service(int id) {
  if (id <= 0 || id >= PS_COUNT || !pm_units[id].path || pm_started[id] > 0)
    return false;
  const PMService *unit = pm_units + id;
  const PMRow *labwc = pm.data->units[PS_DESKTOP - 1].representative;
  if (id == PS_IDLE && pm.data->units[PS_BLANK - 1].count)
    return false;
  if ((id == PS_ROTATE || id == PS_IDLE) &&
      (!labwc || strcmp(labwc->name, "labwc")))
    return false;
  char labwc_pid[64];
  snprintf(labwc_pid, sizeof labwc_pid, "LABWC_PID=%d", labwc ? labwc->pid : 0);
  char *env[] = {
      "HOME=/root",
      "USER=root",
      "LANG=C.UTF-8",
      "SHELL=/bin/sh",
      "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
      "XDG_RUNTIME_DIR=/tmp/xdg-0",
      "WAYLAND_DISPLAY=wayland-0",
      labwc_pid,
      NULL};
  char *args[] = {(char *)unit->path, (char *)unit->arg, NULL};
  pid_t child = fork();
  if (child < 0)
    return false;
  if (!child) {
    int fd = open("/dev/null", O_RDWR);
    if (fd < 0 || setsid() < 0 || chdir("/") || dup2(fd, 0) < 0 ||
        dup2(fd, 1) < 0 || dup2(fd, 2) < 0)
      _exit(126);
    helper_close_extra();
    signal(SIGPIPE, SIG_DFL);
    if (!pm_trusted_file(unit->path))
      _exit(126);
    // The platform helper can install missing dependencies. A switch
    // must never implicitly install packages or change the boot policy.
    if (id == PS_BLUE && (access("/usr/lib/bluetooth/bluetoothd", X_OK) ||
                          access("/usr/bin/bluetoothctl", X_OK) ||
                          access("/usr/bin/dbus-daemon", X_OK)))
      _exit(126);
    if (!access(LOCK, F_OK))
      _exit(125);
    execve(unit->path, args, env);
    _exit(127);
  }
  pm_started[id] = child;
  return true;
}
static void pm_reap_services(int64_t now) {
  static int64_t next;
  if (now < next)
    return;
  next = now + 1000;
  for (int i = 1; i < PS_COUNT; i++)
    if (pm_started[i] > 1) {
      int status;
      pid_t r = waitpid(pm_started[i], &status, WNOHANG);
      if (r > 0 || (r < 0 && errno == ECHILD)) {
        pm_started[i] = 0;
        if (pm.pending == i && pm.want_on &&
            (r < 0 || !WIFEXITED(status) || WEXITSTATUS(status))) {
          pm.pending = 0;
          if (pm.active == 2)
            message("Service could not start. Check the installation.");
        }
      }
    }
}
static bool pm_request_service(int id) {
  if (id <= 0 || id >= PS_COUNT || !pm_units[id].path || pm.pending ||
      !pm.data || !pm.data->snapshot || pm.data->snapshot->failed ||
      pm.data->snapshot->truncated)
    return false;
  PMUnitRow *row = pm.data->units + id - 1;
  if (row->count > 1 || (id == PS_BLUE && job))
    return false;
  pm.service = id;
  pm.turn_on = !row->count;
  pm.selected = row->count ? *row->representative : (PMRow){0};
  pm.confirm = PM_CHANGE_SERVICE;
  pm.confirm_at = ms();
  dirty = true;
  return true;
}
static void pm_apply_service(void) {
  int id = pm.service;
  if (!pm.live || pm.active != 2 || !id || id >= PS_COUNT ||
      !pm_units[id].path || !pm.data || pm.pending || (id == PS_BLUE && job))
    return;
  PMUnitRow *row = pm.data->units + id - 1;
  bool same = pm.turn_on ? !row->count
                         : row->count == 1 &&
                               pm_same(&pm.selected, row->representative);
  if (!same || pm.data->snapshot->truncated || pm.data->snapshot->failed ||
      ms() - pm.data->snapshot->time > 6500) {
    message("The service changed. Refresh and try again.");
    return;
  }
  bool ok = pm.turn_on ? pm_start_service(id)
                       : pm_signal_exact(&pm.selected, SIGTERM, id);
  if (!ok) {
    message("Service unavailable or no longer the same process.");
    return;
  }
  pm.want_on = pm.turn_on;
  pm.pending = id;
  pm.check_until = ms() + 14000;
  pm.due = ms() + 250;
  message(pm.turn_on ? "Starting service…" : "Stopping service…");
}
static void pm_service_confirm(int x, int w) {
  int id = pm.service;
  const PMService *unit = pm_units + id;
  int y = MAX(130, H / 2 - 163);
  box(x, y, w, 290, 24, WHITE, 1);
  txt(x + w / 2, y + 50, 24, 700, INK, C, w - 30,
      fmt("%s %s?", pm.turn_on ? "Start" : "Stop", unit->title));
  const char *warning =
      pm.turn_on      ? unit->note
      : id == PS_IDLE ? "The screen will stay on until you press Power. Manual "
                        "locking still works."
      : id == PS_ALARMS
          ? "Scheduled alarms may not ring while this service is off."
      : id == PS_BLUE   ? "Bluetooth accessories will disconnect."
      : id == PS_KEYS   ? "External apps will lose their on-screen keyboard."
      : id == PS_ROTATE ? "The screen will keep its current orientation."
                        : "The clock will no longer sync automatically.";
  pm_note(x + w / 2, y + 97, w - 32, C, warning);
  txt(x + w / 2, y + 139, 15, 520, MUTED, C, w - 32,
      "The startup settings will stay the same.");
  button(PM_CANCEL, x + 18, y + 209, w / 2 - 24, 54, BG, INK, "Cancel");
  button(PM_APPLY, x + w / 2 + 6, y + 209, w / 2 - 24, 54,
         pm.turn_on ? BLUE : 0xd93345, WHITE,
         pm.turn_on ? "Start Service" : "Stop Service");
}
static void service_cell(const VelaCell *cell) {
  PMData *d = pm.data;
  int i = cell->index, y = cell->bounds.y, h = cell->bounds.height,
      x = cell->bounds.x, w = cell->bounds.width;
  if (!d || i >= d->service_count)
    return;
  const PMUnitRow *row = d->service_order[i];
  int id = row->id;
  const PMService *unit = pm_units + id;
  bool managed = unit->path && row->count <= 1;
  bool changing = id > 0 && pm.pending == id;
  hit(PM_ROW + i, x, y, managed ? w - 100 : w, h);
  if (managed && !changing)
    hit(PM_TOGGLE + id, x + w - 98, y, 98, h);
  const char *title = id ? unit->title : row->representative->name;
  dot(x + 21, y + 34, 5,
      changing     ? 0xff9300
      : row->count ? 0x27bd6b
                   : 0x96969d,
      1);
  txt(x + 39, y + 23, 17, 620, INK, L, w - 163, title);
  char description[160];
  if (row->count)
    snprintf(description, sizeof description, "%s  ·  PID %d%s",
             row->representative->name, row->representative->pid,
             row->count > 1 ? "  + more" : "");
  else
    snprintf(description, sizeof description, "%s  ·  Off", unit->name);
  txt(x + 39, y + 46, 14, 470, MUTED, L, w - 140, description);
  if (changing)
    txt(x + w - 19, y + 34, 15, 570, BLUE, R, 104,
        pm.want_on ? "Starting…" : "Stopping…");
  else if (managed) {
    int count = recording_actions ? recording_actions->count : nh;
    toggle(PM_TOGGLE + id, x + w - 20, y + 34, row->count > 0);
    if (recording_actions)
      recording_actions->count = count;
    else
      nh = count;
  } else {
    txt(x + w - 35, y + 34, 14, 510, MUTED, R, 98, "Protected");
    chevron(x + w - 19, y + 34, 1, lettering(MUTED));
  }
  if (i + 1 < d->service_count)
    line(x + 39, y + h - .5, x + w, y + h - .5, 1, lettering(MUTED), .16);
}
static void services_view(int x, int w) {
  PMData *d = pm.data;
  if (pm.confirm == PM_CHANGE_SERVICE && pm.service > 0) {
    pm_service_confirm(x, w);
    return;
  }
  button(TASKS, x + w - 160, 45, 160, 46, WHITE, BLUE, "Task Manager");
  if (!d || !d->snapshot || d->snapshot->failed) {
    txt(x + w / 2, 180, 17, 550, MUTED, C, w - 15,
        d && d->snapshot ? "Services unavailable."
        : offline        ? "Open on iPad to view services."
                         : "Reading services…");
    return;
  }
  if (pm.detail) {
    pm_service_details(x, w);
    return;
  }
  txt(x + 3, 118, 16, 530, MUTED, L, w - 4,
      fmt("%d running  ·  Changes last for this session", d->running_services));
  const char *filters[] = {"All", "Running", "Switches"};
  pm_segments(x, 143, w, filters, 3, pm.filter, PM_FILTER);
  int top = 205, bottom = H - 49, h = 68;
  box(x, top, w, bottom - top, 21, WHITE, 1);
  cairo_save(g);
  path(x, top, w, bottom - top, 21);
  cairo_clip(g);
  monitor_list((VelaRect){x, top, w, bottom - top}, d->service_count, h,
               service_cell);
  cairo_restore(g);
}
