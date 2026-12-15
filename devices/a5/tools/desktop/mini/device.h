#include <grp.h>
#include <pwd.h>
#include <sys/stat.h>
// The app server is an ordinary user. Only a new request on this connection
// can propose an operation, and only Vela's local UI can approve a root shell.
static void action(int id);
static int lookup(const char *);
static bool registered(int id);
static bool game_request(GString *status, const char *id);
static void launch(const char *, const char *);
static bool session_lock(void);
static void end_voice(void);
static struct {
  J *key;
  char command[161], output[65537];
  size_t n;
  int fd, pid;
  int64_t ready, expires;
  bool clipped, project;
} device = {.fd = -1};

static int skill_count(void) {
  const char *names[] = {"vela-app-builder", "vela-icon", "vela-device",
                         "vela-voice"};
  int count = 0;
  for (int i = 0; i < COUNT(names); i++)
    if (!access(fmt("/etc/codex/skills/%s/SKILL.md", names[i]), R_OK))
      count++;
  return count;
}
static bool mic_driver(void) {
  char *cards = NULL;
  bool present =
      g_file_get_contents("/proc/asound/cards", &cards, NULL, NULL) &&
      strstr(cards, "iPadMiniMic");
  g_free(cards);
  return present;
}
// Prime file-backed setup probes before the Wayland loop. Do not reread
// /etc/passwd or the preferences on every realtime device status request.
static struct {
  uid_t uid;
  gid_t gid;
  int skills, projects;
  bool ready, builder, recorder, player;
} codex_device = {.projects = -1};
static void codex_device_init(void) {
  if (codex_device.ready)
    return;
  codex_device.ready = true;
  struct passwd *user = getpwnam("codexmini");
  if (user && user->pw_uid && user->pw_gid && user->pw_dir &&
      !strcmp(user->pw_dir, "/home/mini")) {
    codex_device.uid = user->pw_uid;
    codex_device.gid = user->pw_gid;
  }
  codex_device.skills = skill_count();
  codex_device.builder = !access("/usr/local/bin/vela-app", X_OK);
  codex_device.recorder = !access("/usr/bin/arecord", X_OK);
  codex_device.player = !access("/usr/bin/aplay", X_OK);
  codex_device.projects = open(VELA_PROJECTS, O_PATH | O_DIRECTORY | O_CLOEXEC);
}
// Child only. Linux clears the parent-death signal on a UID or GID
// change. Re-arm it after dropping all credentials, then check for a
// concurrent parent exit before touching any user-controlled path.
static void enter_codex_user(pid_t owner) {
  uid_t uid = codex_device.uid;
  gid_t gid = codex_device.gid;
  if (!uid || !gid || setgroups(0, NULL) || setgid(gid) || setuid(uid) ||
      getuid() != uid || geteuid() != uid || getgid() != gid ||
      getegid() != gid || getgroups(0, NULL) != 0 ||
      prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != owner ||
      chdir(VELA_PROJECTS))
    _exit(126);
  umask(077);
}
static J *device_tools(void) {
  return json_tokener_parse(
      "[{\"type\":\"function\",\"name\":\"vela_device\","
      "\"description\":\"Operate the iPad. status with empty value returns "
      "device state and available apps. open takes a listed ID or my/ID from "
      "vela-app list. run requests one visible owner-approved root shell "
      "command, printable ASCII up to 160 bytes, 30s, output shared here. "
      "Never request secrets. Use workspace tools for project files.\","
      "\"inputSchema\":{\"type\":\"object\",\"additionalProperties\":false,"
      "\"properties\":{\"action\":{\"type\":\"string\",\"enum\":[\"status\","
      "\"open\",\"run\"]},"
      "\"value\":{\"type\":\"string\"}},\"required\":[\"action\",\"value\"]}}"
      ",{\"type\":\"function\",\"name\":\"vela_app\","
      "\"description\":\"On-device touch apps. Use example to get a complete "
      "Lua template, list to list IDs, read for installed source, create or "
      "update with complete Lua code in value to test and install. Use a "
      "lowercase slug id up to 32 chars. Use empty id and value for list or "
      "the default example. Use vitals for network or fingertips for "
      "multi-touch. Use components for kinetic lists, grids and selectable or "
      "editable text. Prefer ui.list and ui.textView to manual interaction. "
      "Define title, icon(), draw(w,h), test() and either tap(x,y,w,h) or "
      "touch(phase,id,x,y,w,h) for begin/move/end/cancel and 10 simultaneous "
      "contacts. Includes ui, saved state, device.status(), json and "
      "asynchronous net.get and net.post from tap or end with "
      "response(tag,status,body,err). Test offline. "
      "Then open my/id with vela_device. Works without a shell.\","
      "\"inputSchema\":{\"type\":\"object\",\"additionalProperties\":false,"
      "\"properties\":{"
      "\"action\":{\"type\":\"string\",\"enum\":[\"example\",\"list\",\"read\","
      "\"create\",\"update\"]},"
      "\"id\":{\"type\":\"string\"},\"value\":{\"type\":\"string\"}},"
      "\"required\":[\"action\",\"id\",\"value\"]}}]");
}
static void device_result(J *key, bool ok, const char *text) {
  J *o = obj(), *result = obj(), *items = json_object_new_array(),
    *content = obj();
  json_object_object_add(o, "id", json_object_get(key));
  put_s(content, "type", "inputText");
  put_s(content, "text", text);
  json_object_array_add(items, content);
  json_object_object_add(result, "contentItems", items);
  json_object_object_add(result, "success", json_object_new_boolean(ok));
  json_object_object_add(o, "result", result);
  emit_json(o);
}
static void device_clear(void) {
  retire_helper(device.pid, false);
  if (device.fd >= 0)
    close(device.fd);
  if (device.key)
    json_object_put(device.key);
  memset(&device, 0, sizeof device);
  device.fd = -1;
  dirty = true;
}
static void device_cancel(void) {
  if (!device.key)
    return;
  device_result(device.key, false,
                "Device request cancelled. Do not retry without asking.");
  device_clear();
  status_line("Device request cancelled.");
}
static bool foreground_chat(void) {
  return !offline && !locked && !covered && !session_lock() && page == CODEX &&
         !chat.quit && (chat.task == ASK || chat.task == LIVE_VOICE);
}
// Data crosses as stdin. Neither the Lua source nor the ID is passed to
// a command interpreter. Drop groups and UID before opening project files.
static void build_app(J *key, const char *op, const char *id,
                      const char *source) {
  bool input = !strcmp(op, "create") || !strcmp(op, "update");
  if ((!input && strcmp(op, "list") && strcmp(op, "read") &&
       strcmp(op, "example")) ||
      ((input || !strcmp(op, "read")) && !vela_id(id)) || strlen(id) > 32 ||
      strlen(source) > VELA_CODE_MAX || (input != !!*source)) {
    device_result(key, false, "Check the action, ID and source.");
    return;
  }
  codex_device_init();
  int fd = memfd_create("vela-source", MFD_CLOEXEC), pipefd[2];
  if (!helper_room() || !codex_device.uid || !codex_device.gid ||
      !helper_lift_fd(&fd) ||
      write(fd, source, strlen(source)) != (ssize_t)strlen(source) ||
      lseek(fd, 0, SEEK_SET) < 0 || !helper_output_pipe(pipefd)) {
    if (fd >= 0)
      close(fd);
    device_result(key, false, "App builder unavailable.");
    return;
  }
  char *env[] = {"HOME=/home/mini", "USER=codexmini", "LANG=C.UTF-8",
                 "PATH=/usr/local/bin:/usr/bin:/bin", NULL};
  pid_t owner = getpid();
  pid_t child = fork();
  if (!child) {
    if (setsid() < 0 || dup2(fd, 0) < 0 || dup2(pipefd[1], 1) < 0 ||
        dup2(pipefd[1], 2) < 0)
      _exit(126);
    helper_close_extra();
    enter_codex_user(owner);
    signal(SIGPIPE, SIG_DFL);
    execle("/usr/local/bin/vela-app", "vela-app", op, id, (char *)NULL, env);
    _exit(127);
  }
  close(fd);
  close(pipefd[1]);
  if (child < 0) {
    close(pipefd[0]);
    device_result(key, false, "Could not start builder.");
    return;
  }
  device.key = json_object_get(key);
  device.pid = child;
  device.fd = pipefd[0];
  device.project = true;
  device.expires = ms() + 30000;
  status_line(input ? "Checking the icon, layouts and tests…"
                    : "Reading the app library…");
}
static void device_call(J *key, J *p) {
  J *args = field(p, "arguments");
  const char *op = str(args, "action"), *value = str(args, "value");
  bool app = !strcmp(str(p, "tool"), "vela_app");
  if ((!app && strcmp(str(p, "tool"), "vela_device")) || !*chat.thread ||
      strcmp(str(p, "threadId"), chat.thread) || !foreground_chat() ||
      device.key || (*chat.turn && strcmp(str(p, "turnId"), chat.turn)) ||
      !json_object_is_type(field(args, "value"), json_type_string) ||
      strlen(value) !=
          (size_t)json_object_get_string_len(field(args, "value"))) {
    device_result(
        key, false,
        "Return to unlocked Codex before requesting one device action.");
    return;
  }
  if (app) {
    build_app(key, op, str(args, "id"), value);
    return;
  }
  if (!strcmp(op, "status")) {
    codex_device_init();
    tick();
    GString *s = g_string_new(NULL);
    g_string_append_printf(
        s,
        "Alpine ARMv7, %dx%d. Battery %s, charging %s, "
        "Wi-Fi link %s, brightness %d%%, auto-lock %ds, "
        "locked sleep %ds, double tap %s. Skills %d/4, "
        "microphone card %s, workspace test %s. Open IDs:",
        W, H, pct(), charging ? "yes" : "no", connected ? "up" : "down",
        bright * 100 / MAX(1, blmax), auto_sec, sleep_sec, dtw ? "on" : "off",
        codex_device.skills, mic_driver() ? "detected" : "absent",
        shell_check > 0   ? "passed"
        : shell_check < 0 ? "failed"
                          : "not run");
    struct statvfs fs;
    if (codex_device.projects >= 0 && !fstatvfs(codex_device.projects, &fs))
      g_string_append_printf(s, " (Projects volume has %llu MiB available)",
                             (unsigned long long)fs.f_bavail * fs.f_frsize /
                                 (1024 * 1024));
    for (int i = 0; i < COUNT(ids); i++)
      if (registered(i) && i != CAMERA && i != MAGNIFIER &&
          (i < CONVERT || i > TRIO || installed[i - CONVERT]))
        g_string_append_printf(s, " %s", ids[i]);
    game_request(s, NULL);
    device_result(key, true, s->str);
    g_string_free(s, TRUE);
    return;
  }
  if (!strcmp(op, "open")) {
    int id = lookup(value);
    if (id == CAMERA || id == MAGNIFIER) {
      device_result(key, false, "Open Camera on the screen to use a lens.");
      return;
    }
    if (game_request(NULL, value)) {
      device_result(key, true,
                    "Submitted game launch. Confirm the result on screen.");
      return;
    }
    if (g_str_has_prefix(value, "my/") && local_installed(value + 3)) {
      device_result(key, true,
                    "Submitted launch to Vela. Check the window before "
                    "claiming visual success.");
      launch("vela-open", value + 3);
    } else if (id >= 0 && id < COUNT(ids) && registered(id) &&
               (id < CONVERT || id > TRIO || installed[id - CONVERT])) {
      device_result(key, true, fmt("Opening %s.", names[id]));
      action(id);
    } else
      device_result(
          key, false,
          "Unknown or uninstalled app. Check status and vela-app list.");
    return;
  }
  if (strcmp(op, "run") || !*value || strlen(value) >= sizeof device.command ||
      !g_str_is_ascii(value) || strspn(value, " ") == strlen(value)) {
    device_result(key, false, "Use one short, printable ASCII command.");
    return;
  }
  for (const char *c = value; *c; c++)
    if (!g_ascii_isprint(*c)) {
      device_result(key, false, "Control character rejected.");
      return;
    }
  device.key = json_object_get(key);
  g_strlcpy(device.command, value, sizeof device.command);
  device.ready = ms() + 650;
  device.expires = ms() + 30000;
  pressed = key_focus = -1;
  status_line("Review the system request.");
}
static void device_allow(void) {
  if (!device.key || device.pid || ms() < device.ready)
    return;
  if (!foreground_chat() || ms() >= device.expires) {
    device_cancel();
    return;
  }
  int pipefd[2];
  if (!helper_room() || !helper_output_pipe(pipefd)) {
    device_cancel();
    return;
  }
  char *env[] = {
      "HOME=/root",
      "USER=root",
      "LANG=C.UTF-8",
      "SHELL=/bin/sh",
      "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin",
      "XDG_RUNTIME_DIR=/tmp/xdg-0",
      "WAYLAND_DISPLAY=wayland-0",
      NULL};
  pid_t owner = getpid();
  pid_t child = fork();
  if (!child) {
    if (setsid() < 0 || prctl(PR_SET_PDEATHSIG, SIGKILL) ||
        getppid() != owner || chdir("/") || dup2(pipefd[1], 1) < 0 ||
        dup2(pipefd[1], 2) < 0)
      _exit(126);
    int null = open("/dev/null", O_RDONLY);
    if (null < 0 || dup2(null, 0) < 0)
      _exit(126);
    helper_close_extra();
    signal(SIGPIPE, SIG_DFL);
    execle("/bin/sh", "sh", "-c", device.command, (char *)NULL, env);
    _exit(127);
  }
  close(pipefd[1]);
  if (child < 0) {
    close(pipefd[0]);
    device_cancel();
    return;
  }
  device.fd = pipefd[0];
  device.pid = child;
  device.expires = ms() + 30000;
  status_line("Running the approved command…");
}
static void device_poll(void) {
  if (!device.key)
    return;
  if (locked || session_lock() || ms() >= device.expires ||
      (!device.pid && !foreground_chat())) {
    device_cancel();
    return;
  }
  if (!device.pid)
    return;
  char buf[2048];
  for (int i = 0; i < 8; i++) {
    ssize_t n = read(device.fd, buf, sizeof buf);
    if (n <= 0)
      break;
    size_t copy = MIN((size_t)n, (device.project ? 65536 : 4096) - device.n);
    memcpy(device.output + device.n, buf, copy);
    device.n += copy;
    if (copy != (size_t)n)
      device.clipped = true;
    if (i == 7)
      return;
  }
  int status = 0;
  pid_t r = waitpid(device.pid, &status, WNOHANG);
  if (r == 0 || (r < 0 && errno == EINTR))
    return;
  device.pid = 0;
  int code = r > 0 && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  char *out = g_utf8_make_valid(device.output, device.n);
  char *response = g_strdup_printf(
      "Exit %d%s\n%s", code, device.clipped ? " (output clipped)" : "", out);
  device_result(device.key, code == 0, response);
  g_free(response);
  g_free(out);
  if (code == 0 && !device.project) {
    notes_stale = true;
    tick();
    prefs();
  }
  bool app = device.project;
  device_clear();
  if (app) {
    status_line(code == 0 ? "App builder finished." : "App check failed.");
    return;
  }
  status_line(code == 0 ? "Approved command finished."
                        : "Approved command failed.");
}
