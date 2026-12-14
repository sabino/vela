// Network work runs in one bounded worker. Results are handed to the UI as
// immutable snapshots. No SSID, pairing token or password enters a shell.
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <dirent.h>
enum {
  RF_REFRESH = 1500,
  RF_POWER,
  RF_AUTO,
  RF_SAVED,
  RF_ALL,
  RF_BACK,
  RF_NEXT,
  RF_PREV,
  RF_CONNECT,
  RF_CHANGE,
  RF_FORGET,
  RF_CANCEL,
  RF_CHOOSE = 1540,
  RF_LIMIT = 80
};
struct peer {
  char name[112], address[48], security[16];
  bool known, connected;
  int signal, mhz;
};
struct radios {
  struct peer list[RF_LIMIT];
  int count;
  bool online, automatic;
  char ip[64], linked[112], adapter[96];
};
static struct radios wireless[2];
struct request {
  int which;
  char verb[28], target[112], password[80];
  bool scan, failed, cancel_on_lock;
  int ready;
  struct radios interim;
  struct radios result;
};
static struct request *job;
static int done_rf;
static int chosen = -1, radio_offset, confirm_rf;
static bool saved_only;
static int64_t scan_at[2];
static int quick_pending, requested_scan = -1;
static bool valid_label(const char *s) {
  if (!*s || strlen(s) > 110 || !g_utf8_validate(s, -1, NULL))
    return false;
  for (; *s; s++)
    if ((unsigned char)*s < 32 || *s == 127)
      return false;
  return true;
}
static bool valid_address(const char *a) {
  if (strlen(a) != 17)
    return false;
  for (int i = 0; i < 17; i++)
    if (i % 3 == 2 ? a[i] != ':' : !g_ascii_isxdigit(a[i]))
      return false;
  return true;
}
static struct peer *peer_entry(struct radios *r, const char *name,
                               const char *addr) {
  if (!valid_label(name) || (addr && !valid_address(addr)))
    return NULL;
  for (int i = 0; i < r->count; i++)
    if (addr ? !g_ascii_strcasecmp(r->list[i].address, addr)
             : !strcmp(r->list[i].name, name))
      return r->list + i;
  if (r->count >= RF_LIMIT)
    return NULL;
  struct peer *p = &r->list[r->count++];
  g_strlcpy(p->name, name, sizeof p->name);
  if (addr)
    g_strlcpy(p->address, addr, sizeof p->address);
  return p;
}
static bool tool_call(char **out, const char *pw, const char *path,
                      const char *a, const char *b, const char *c) {
  char *argv[] = {
      "timeout",
      out ? "13" : g_str_has_suffix(path, "/bt-pair") ? "100" : "48",
      (char *)path,
      (char *)a,
      (char *)b,
      (char *)c,
      NULL};
  GSpawnFlags flags = G_SPAWN_SEARCH_PATH | G_SPAWN_STDERR_TO_DEV_NULL;
  int status = 0;
  if (!out)
    flags |= G_SPAWN_STDOUT_TO_DEV_NULL;
  if (!pw)
    return g_spawn_sync(NULL, argv, NULL, flags, NULL, NULL, out, NULL, &status,
                        NULL) &&
           WIFEXITED(status) && WEXITSTATUS(status) == 0;
  GPid pid;
  int fd;
  if (!g_spawn_async_with_pipes(NULL, argv, NULL,
                                flags | G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL,
                                &pid, &fd, NULL, NULL, NULL))
    return false;
  bool ok = write(fd, pw, strlen(pw)) == (ssize_t)strlen(pw) &&
            write(fd, "\n", 1) == 1;
  close(fd);
  int rc;
  do
    rc = waitpid(pid, &status, 0);
  while (rc < 0 && errno == EINTR);
  g_spawn_close_pid(pid);
  return ok && rc > 0 && WIFEXITED(status) && !WEXITSTATUS(status);
}
static int sort_peer(const void *a, const void *b) {
  const struct peer *x = a, *y = b;
  if (x->connected != y->connected)
    return y->connected - x->connected;
  if (x->known != y->known)
    return y->known - x->known;
  if (!!x->signal != !!y->signal)
    return x->signal ? -1 : 1;
  return x->signal != y->signal ? y->signal - x->signal
                                : g_ascii_strcasecmp(x->name, y->name);
}
static void saved_wifi(struct radios *r) {
  DIR *dir = opendir("/etc/wifi/networks");
  if (!dir)
    return;
  struct dirent *de;
  while ((de = readdir(dir))) {
    if (!g_str_has_suffix(de->d_name, ".conf"))
      continue;
    int fd = openat(dirfd(dir), de->d_name, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
      continue;
    FILE *in = fdopen(fd, "r");
    if (in) {
      char s[120];
      if (fgets(s, sizeof s, in) && g_str_has_prefix(s, "# ssid: ")) {
        s[strcspn(s, "\r\n")] = 0;
        struct peer *p = peer_entry(r, s + 8, NULL);
        if (p)
          p->known = true;
      }
      fclose(in);
    } else
      close(fd);
  }
  closedir(dir);
}
static void wifi_link(struct radios *r, char *link) {
  char *start = strstr(link, "SSID: ");
  if (!start)
    return;
  char ssid[112] = {0};
  if (sscanf(start + 6, "%111[^\n]", ssid) != 1)
    return;
  struct peer *p = peer_entry(r, ssid, NULL);
  if (!p)
    return;
  p->connected = true;
  r->online = true;
  g_strlcpy(r->linked, ssid, sizeof r->linked);
  sscanf(link, "Connected to %47s", p->address);
  char *s = strstr(link, "freq:");
  if (s)
    p->mhz = atoi(s + 5);
  s = strstr(link, "signal:");
  if (s)
    p->signal = atoi(s + 7);
}
static void wifi_list(struct radios *r, char *text) {
  char *cursor;
  for (char *s = strtok_r(text, "\n", &cursor); s;
       s = strtok_r(NULL, "\n", &cursor)) {
    int db, freq, idx = 0;
    char auth[16] = {0};
    if (sscanf(s, "%d dBm %d MHz %15s %n", &db, &freq, auth, &idx) != 3 ||
        !idx || !strcmp(s + idx, "(hidden)"))
      continue;
    struct peer *p = peer_entry(r, s + idx, NULL);
    if (!p || (p->signal && p->signal >= db && *p->security))
      continue;
    if (!p->connected) {
      p->signal = db;
      p->mhz = freq;
    }
    g_strlcpy(p->security, auth, sizeof p->security);
  }
}
static void publish_status(struct request *q) {
  if (!q->scan)
    return;
  q->interim = q->result;
  g_atomic_int_set(&q->ready, 1);
}
static void read_wifi(struct request *q) {
  struct radios *r = &q->result;
  r->automatic = !access("/etc/wifi/auto", F_OK);
  char *link = NULL;
  if (tool_call(&link, NULL, "iw", "dev", "wlan0", "link"))
    wifi_link(r, link);
  g_free(link);
  struct ifaddrs *head = NULL;
  if (!getifaddrs(&head)) {
    for (struct ifaddrs *a = head; a; a = a->ifa_next)
      if (a->ifa_addr && !strcmp(a->ifa_name, "wlan0") &&
          a->ifa_addr->sa_family == AF_INET)
        inet_ntop(AF_INET, &((struct sockaddr_in *)a->ifa_addr)->sin_addr,
                  r->ip, sizeof r->ip);
    freeifaddrs(head);
  }
  saved_wifi(r);
  publish_status(q);
  if (q->scan) {
    char *text = NULL;
    if (tool_call(&text, NULL, "/usr/local/bin/wifi", "scan", NULL, NULL))
      wifi_list(r, text);
    else
      q->failed = true;
    g_free(text);
  }
}
#include "bluez.h"
// BlueZ can be completely off. Recover just the saved device name and
// address then, without loading the key sections or powering the radio.
static void saved_bt(struct radios *r) {
  DIR *root = opendir("/var/lib/bluetooth");
  if (!root)
    return;
  struct dirent *a, *e;
  while ((a = readdir(root))) {
    if (!valid_address(a->d_name))
      continue;
    int fd = openat(dirfd(root), a->d_name,
                    O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
      continue;
    DIR *d = fdopendir(fd);
    if (!d) {
      close(fd);
      continue;
    }
    while ((e = readdir(d))) {
      if (!valid_address(e->d_name))
        continue;
      int dev = openat(fd, e->d_name,
                       O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
      if (dev < 0)
        continue;
      int info = openat(dev, "info", O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
      close(dev);
      if (info < 0)
        continue;
      FILE *f = fdopen(info, "r");
      if (!f) {
        close(info);
        continue;
      }
      char line[180];
      bool general = false;
      while (fgets(line, sizeof line, f)) {
        if (line[0] == '[') {
          if (general)
            break;
          general = g_str_has_prefix(line, "[General]");
        }
        if (general && g_str_has_prefix(line, "Name=")) {
          line[strcspn(line, "\r\n")] = 0;
          struct peer *p = peer_entry(r, line + 5, e->d_name);
          if (p)
            p->known = true;
          break;
        }
      }
      fclose(f);
    }
    closedir(d);
  }
  closedir(root);
}
static void read_bt(struct request *q) {
  struct radios *r = &q->result;
  r->automatic = !access("/etc/bluetooth/auto", F_OK);
  if (!tool_call(NULL, NULL, "pidof", "bluetoothd", NULL, NULL)) {
    saved_bt(r);
    return;
  }
  if (!blue_discover(q))
    q->failed = true;
  if (!r->online)
    saved_bt(r);
}
static gpointer wireless_worker(gpointer arg) {
  struct request *q = arg;
  if (*q->verb) {
    bool secure = *q->password != 0;
    if (q->which && !strcmp(q->verb, "pair")) {
      q->failed = !valid_address(q->target) ||
                  !tool_call(NULL, NULL, "/usr/local/bin/bt-pair", q->target,
                             NULL, NULL);
      if (!q->failed)
        q->failed = !tool_call(NULL, NULL, "/usr/local/bin/bluetooth",
                               "connect", q->target, NULL);
    } else if (secure && !tool_call(NULL, NULL, "/usr/local/bin/wifi",
                                    "supports-connect-secure", NULL, NULL))
      q->failed = true;
    else
      q->failed = !tool_call(NULL, secure ? q->password : NULL,
                             q->which ? "/usr/local/bin/bluetooth"
                                      : "/usr/local/bin/wifi",
                             q->verb, *q->target ? q->target : NULL, NULL);
    explicit_bzero(q->password, sizeof q->password);
  }
  if (q->which)
    read_bt(q);
  else
    read_wifi(q);
  qsort(q->result.list, q->result.count, sizeof(struct peer), sort_peer);
  g_atomic_int_set(&done_rf, 1);
  return NULL;
}
static void rf_start(int which, bool scan, const char *verb, const char *target,
                     const char *password) {
  if (offline || job || locked)
    return;
  job = g_new0(struct request, 1);
  job->cancel_on_lock = true;
  job->which = which;
  job->scan = scan;
  if (verb)
    g_strlcpy(job->verb, verb, sizeof job->verb);
  if (target)
    g_strlcpy(job->target, target, sizeof job->target);
  if (password)
    g_strlcpy(job->password, password, sizeof job->password);
  g_atomic_int_set(&done_rf, 0);
  g_thread_unref(g_thread_new("vela-radios", wireless_worker, job));
  dirty = true;
}
static void rf_scan(int which) {
  quick_pending = 0;
  if (!job)
    rf_start(which, true, NULL, NULL, NULL);
  else
    // Expanding a radio and then opening its Settings page share one scan.
    requested_scan = job->scan && job->which == which ? -1 : which;
}
static void rf_open(int which) {
  chosen = -1;
  radio_offset = confirm_rf = 0;
  saved_only = false;
  rf_scan(which);
}
static void quick_status(void) {
  if (offline || job || (page == SETTINGS && chosen >= 0))
    return;
  quick_pending = ms() - scan_at[1] > 8000 || !scan_at[1];
  if (ms() - scan_at[0] > 8000 || !scan_at[0])
    rf_start(0, false, NULL, NULL, NULL);
  else if (quick_pending) {
    quick_pending = 0;
    rf_start(1, false, NULL, NULL, NULL);
  }
}
static void rf_replace(int w, const struct radios *data) {
  // Keep a confirmation or a password attached to the same identity if a
  // pending scan from Control Center finishes while details are on screen.
  if (page == SETTINGS && section == (w ? BT : WIFI) && chosen >= 0) {
    struct peer *old = wireless[w].list + chosen;
    int keep = -1;
    for (int i = 0; i < data->count; i++) {
      const struct peer *p = data->list + i;
      if (w ? !g_ascii_strcasecmp(p->address, old->address)
            : !strcmp(p->name, old->name)) {
        keep = i;
        break;
      }
    }
    if (keep < 0 && edit == PASSWORD)
      return;
    chosen = keep;
    confirm_rf = 0;
  }
  wireless[w] = *data;
  dirty = true;
}
static void rf_poll(void) {
  // Keep the list and all hit targets fixed until this contact is released.
  // rf_replace then follows the selected SSID or device address after sorting.
  if (!job || pressed >= 0)
    return;
  int w = job->which;
  if (!g_atomic_int_get(&done_rf)) {
    if (g_atomic_int_compare_and_exchange(&job->ready, 1, 0))
      rf_replace(w, &job->interim);
    return;
  }
  rf_replace(w, &job->result);
  scan_at[w] = ms();
  if (*job->verb && !locked)
    message(job->failed ? "Could not complete the change. Check the connection."
                        : "Updated");
  else if (job->failed && !locked)
    message("Scan unavailable. Try again.");
  explicit_bzero(job, sizeof *job);
  g_free(job);
  job = NULL;
  dirty = true;
  if (locked) {
    requested_scan = -1;
    quick_pending = 0;
    return;
  }
  if (requested_scan >= 0) {
    int next = requested_scan;
    requested_scan = -1;
    rf_start(next, true, NULL, NULL, NULL);
  } else if (quick_pending) {
    quick_pending = 0;
    rf_start(1, false, NULL, NULL, NULL);
  }
}
static void network_rows(int x, int w) {
  bool bt = section == BT;
  struct radios *r = &wireless[bt];
  int n = r->count;
  if (chosen >= 0 && chosen < n) {
    struct peer *p = &r->list[chosen];
    button(RF_BACK, x, 151, 106, 45, WHITE, BLUE, bt ? "Devices" : "Networks");
    txt(x + 120, 173, 19, 650, INK, L, w - 122, p->name);
    row(x, 208, w, "Status",
        p->connected ? "Connected"
        : p->known   ? (bt ? "Paired" : "Saved")
                     : "Nearby",
        0);
    row(x, 274, w, bt ? "Device address" : "Security",
        bt             ? p->address
        : *p->security ? p->security
                       : "Unknown",
        0);
    row(x, 340, w, bt ? "Adapter" : "Signal",
        bt          ? (*r->adapter ? r->adapter : "Bluetooth")
        : p->signal ? fmt("%d dBm  ·  %d MHz", p->signal, p->mhz)
                    : "Out of range",
        0);
    row(x, 406, w, bt ? "Pairing" : "IPv4 address",
        bt                       ? (p->known ? "Paired" : "Not paired")
        : p->connected && *r->ip ? r->ip
                                 : "—",
        0);
    if (bt && p->signal)
      txt(x + 5, 632, 15, 530, MUTED, L, w - 10,
          fmt("Signal    %d dBm", p->signal));
    const char *label = p->connected ? "Disconnect"
                        : bt ? (p->known ? "Connect" : "Pair and connect")
                             : "Join network";
    if (confirm_rf) {
      txt(x, 505, 17, 610, INK, L, w,
          confirm_rf == RF_FORGET ? "Forget this saved connection?"
          : p->connected          ? "Disconnect this device?"
                                  : "Switch to this connection?");
      button(RF_CANCEL, x, 544, w / 2 - 5, 52, WHITE, BLUE, "Cancel");
      button(confirm_rf, x + w / 2 + 5, 544, w / 2 - 5, 52, 0xd33546, WHITE,
             "Confirm");
    } else {
      button(RF_CONNECT, x, 489, w, 53, BLUE, WHITE, label);
      if (!bt && p->known)
        button(RF_CHANGE, x, 552, w / 2 - 5, 51, WHITE, BLUE, "New password");
      if (p->known)
        button(RF_FORGET, x + (bt ? 0 : w / 2 + 5), 552, bt ? w : w / 2 - 5, 51,
               WHITE, 0xdf3950, "Forget");
      if (!bt && *p->address)
        txt(x, 631, 14, 520, MUTED, L, w,
            fmt("Access point    %s", p->address));
    }
    return;
  }
  box(x, 151, w, 81, 18, WHITE, 1);
  icon(section, x + 34, 191, 43);
  txt(x + 70, 177, 18, 650, INK, L, w - 175,
      *r->linked ? r->linked
      : bt       ? (r->online ? "Bluetooth on" : "Bluetooth off")
                 : "Wi-Fi");
  txt(x + 70, 205, 14, 500, MUTED, L, w - 175,
      *r->linked ? bt ? "Connected" : fmt("Connected  ·  %s", r->ip)
      : job      ? (job->scan ? "Looking nearby…" : "Updating…")
      : bt       ? (r->online ? "Available" : "Off")
                 : "Not connected");
  button(RF_POWER, x + w - 103, 169, 91, 45, r->online ? BG : BLUE,
         r->online ? BLUE : WHITE,
         r->online ? (bt ? "Turn off" : "Leave")
                   : (bt ? "Turn on" : "Join saved"));
  if (confirm_rf == RF_POWER) {
    txt(x + 4, 273, 17, 620, INK, L, w - 4,
        bt ? "Turn off Bluetooth?" : "Disconnect from Wi-Fi?");
    button(RF_CANCEL, x, 316, w / 2 - 4, 50, WHITE, BLUE, "Cancel");
    button(RF_POWER, x + w / 2 + 4, 316, w / 2 - 4, 50, 0xd33546, WHITE,
           "Disconnect");
    return;
  }
  sw(x, 241, w, bt ? "Start at boot" : "Auto-join at boot", RF_AUTO,
     r->automatic);
  segment(RF_ALL, x, 319, w * .29, "All", !saved_only);
  segment(RF_SAVED, x + w * .29, 319, w * .36, bt ? "Paired" : "Known",
          saved_only);
  button(RF_REFRESH, x + w * .67, 319, w * .33, 46, WHITE, BLUE,
         job ? "Working…" : "Refresh");
  int rows = MAX(3, MIN(8, (H - 452) / 60)), count = 0, shown = 0;
  for (int i = 0; i < n; i++)
    if (!saved_only || r->list[i].known)
      count++;
  radio_offset =
      CLAMP(radio_offset, 0, count ? ((count - 1) / rows) * rows : 0);
  for (int i = 0, seen = 0; i < n && shown < rows; i++) {
    struct peer *p = &r->list[i];
    if (saved_only && !p->known)
      continue;
    if (seen++ < radio_offset)
      continue;
    int y = 378 + shown++ * 60;
    box(x, y, w, 56, 14, WHITE, 1);
    dot(x + 21, y + 28, 5,
        p->connected ? GREEN
        : p->known   ? BLUE
                     : 0xabb4c6,
        1);
    txt(x + 40, y + 18, 16, 610, INK, L, w - 80, p->name);
    const char *kind = p->connected   ? "Connected"
                       : p->known     ? (bt ? "Paired" : "Saved")
                       : bt           ? "Nearby"
                       : *p->security ? p->security
                                      : "Nearby";
    txt(x + 40, y + 39, 13, 510, MUTED, L, w - 82,
        p->signal
            ? (bt ? fmt("%s    %d dBm", kind, p->signal)
                  : fmt("%s    %d dBm    %d MHz", kind, p->signal, p->mhz))
            : kind);
    chevron(x + w - 21, y + 28, 1, MUTED);
    hit(RF_CHOOSE + i, x, y, w, 56);
  }
  if (!count)
    txt(x + w / 2, 438, 17, 540, MUTED, C, w - 12,
        job                ? "Checking nearby devices…"
        : bt && !r->online ? "Turn on Bluetooth to look nearby."
        : saved_only       ? "No saved connections."
                           : "Nothing nearby. Tap Refresh to retry.");
  int bottom = H - 84;
  if (radio_offset > 0)
    button(RF_PREV, x, bottom, 87, 43, WHITE, BLUE, "Back");
  if (radio_offset + rows < count)
    button(RF_NEXT, x + w - 87, bottom, 87, 43, WHITE, BLUE, "More");
  if (count)
    txt(x + w / 2, bottom + 21, 14, 550, MUTED, C, w - 178,
        fmt("%d – %d  of  %d", radio_offset + 1, radio_offset + shown, count));
}
static void enter_password(void) {
  edit = PASSWORD;
  reset_keys();
  explicit_bzero(input, sizeof input);
}
static void join_password(void) {
  if (job || chosen < 0 || chosen >= wireless[0].count || edit != PASSWORD)
    return;
  if (strlen(input) < 8 || strlen(input) > 63) {
    message("Wi-Fi passwords must be 8 to 63 bytes.");
    return;
  }
  rf_start(0, true, "connect-secure", wireless[0].list[chosen].name, input);
  explicit_bzero(input, sizeof input);
  edit = 0;
  chosen = -1;
  confirm_rf = 0;
}
static void password_screen(void) {
  header("Join Wi-Fi", BG, INK);
  button(CANCEL, W - 119, 14, 96, 49, WHITE, BLUE, "Cancel");
  int w = MIN(538, W - 70), x = (W - w) / 2;
  icon(WIFI, x + 29, 137, 54);
  txt(x + 75, 137, 25, 640, INK, L, w - 78,
      chosen >= 0 ? wireless[0].list[chosen].name : "Wi-Fi");
  box(x, 189, w, 63, 18, WHITE, 1);
  char hidden[256] = {0};
  for (int i = 0; i < MIN(62, g_utf8_strlen(input, -1)); i++)
    g_strlcat(hidden, "•", sizeof hidden);
  txt(x + 19, 220, 19, 510, *input ? INK : MUTED, L, w - 40,
      *input ? hidden : "Password");
  button(SAVE, x, 271, w, 53, BLUE, WHITE, "Join");
  keypad();
}
static void rf_action(int id) {
  int bt = section == BT;
  struct radios *r = &wireless[bt];
  int rows = MAX(3, MIN(8, (H - 452) / 60));
  if (id >= RF_CHOOSE && id < RF_CHOOSE + r->count) {
    chosen = id - RF_CHOOSE;
    return;
  }
  if (job && id != RF_BACK && id != RF_CANCEL && id != RF_SAVED &&
      id != RF_ALL && id != RF_NEXT && id != RF_PREV) {
    message("Waiting for the connection check…");
    return;
  }
  if (id == RF_REFRESH) {
    rf_open(bt);
    return;
  }
  if (id == RF_NEXT || id == RF_PREV) {
    radio_offset += id == RF_NEXT ? rows : -rows;
    return;
  }
  if (id == RF_ALL || id == RF_SAVED) {
    saved_only = id == RF_SAVED;
    radio_offset = 0;
    return;
  }
  if (id == RF_BACK) {
    chosen = -1;
    confirm_rf = 0;
    return;
  }
  if (id == RF_CANCEL) {
    confirm_rf = 0;
    return;
  }
  if (id == RF_AUTO) {
    rf_start(bt, true, "auto", r->automatic ? "off" : "on", NULL);
    return;
  }
  if (id == RF_POWER) {
    if (r->online && confirm_rf != id) {
      confirm_rf = id;
      return;
    }
    confirm_rf = 0;
    rf_start(bt, true,
             bt ? (r->online ? "off" : "on") : (r->online ? "down" : "up"),
             NULL, NULL);
    return;
  }
  if (chosen < 0 || chosen >= r->count)
    return;
  struct peer *p = &r->list[chosen];
  if (id == RF_CHANGE || (!bt && id == RF_CONNECT && !p->connected &&
                          !p->known && strcmp(p->security, "open"))) {
    if (!strcmp(p->security, "WEP")) {
      message("This network uses unsupported security.");
      return;
    }
    enter_password();
    return;
  }
  if (id != RF_FORGET && id != RF_CONNECT)
    return;
  if (confirm_rf != id &&
      (id == RF_FORGET || p->connected || (!bt && r->online))) {
    confirm_rf = id;
    return;
  }
  const char *verb = id == RF_FORGET   ? "forget"
                     : p->connected    ? (bt ? "disconnect" : "down")
                     : bt && !p->known ? "pair"
                                       : "connect";
  rf_start(bt, true, verb, bt ? p->address : p->name, NULL);
  chosen = -1;
  confirm_rf = 0;
}
