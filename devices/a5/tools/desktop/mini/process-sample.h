// Linux counters are sampled only while Task Manager or Services is open.
// The scanner runs off the display thread. It never records command lines,
// file names, environment variables or network addresses.
#include <dirent.h>
#include <limits.h>
#include <sys/stat.h>
#include <sys/syscall.h>

enum { PM_LIMIT = 1024, PM_HISTORY = 32 };
typedef unsigned long long PMCount;
typedef struct {
  int pid, parent, threads, nice, service;
  uid_t uid;
  PMCount birth, ticks, rss;
  double cpu;
  bool kernel, terminal, screenpad_editor;
  char name[24], state;
} PMRow;
typedef struct {
  PMCount completed, read, written, busy;
  unsigned flight;
  char name[20];
} PMDisk;
typedef struct {
  int count, cores, blocked, running, threads, truncated;
  int64_t time, stall_since;
  PMCount total, idle, wait, memory, available, dirty, swap, swap_free;
  PMCount zram_bytes, zram_allocated;
  PMCount received, sent, uptime, hz;
  PMDisk disk;
  bool mem_estimate, has_net, has_wait, flash_wait, failed, has_zram;
  double cpu, io_wait, read_rate, write_rate, rx, tx, disk_load;
  PMRow rows[PM_LIMIT];
} PMSample;

static int pm_identify(const PMRow *r);
static int pm_read(const char *path, char *out, size_t size) {
  int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0)
    return -1;
  size_t len = 0;
  while (len < size - 1) {
    ssize_t n = read(fd, out + len, size - 1 - len);
    if (n < 0 && errno == EINTR)
      continue;
    if (n <= 0)
      break;
    len += (size_t)n;
  }
  close(fd);
  out[len] = 0;
  return (int)len;
}
static bool pm_stat(PMRow *r, char *line, long page_size) {
  // comm may contain spaces or ')' and is not necessarily UTF-8.
  char *left = strchr(line, '('), *right = strrchr(line, ')');
  if (!left || !right || right <= left + 1 || right[1] != ' ' || !right[2] ||
      right[3] != ' ')
    return false;
  int n = MIN((int)(right - left - 1), (int)sizeof r->name - 1);
  for (int i = 0; i < n; i++) {
    unsigned char c = (unsigned char)left[i + 1];
    r->name[i] = (c >= 32 && c < 127) ? (char)c : '?';
  }
  r->name[n] = 0;
  r->state = right[2];
  r->cpu = -1;
  char *v = right + 4;
  for (int i = 4; i <= 24; i++) {
    char *tail;
    PMCount value = strtoull(v, &tail, 10);
    if (tail == v)
      return false;
    v = tail;
    switch (i) {
    case 4:
      r->parent = (int)value;
      break;
    case 7:
      r->terminal = value != 0;
      break;
    case 9:
      r->kernel = (value & 0x00200000U) != 0;
      break; // PF_KTHREAD
    case 14:
      r->ticks = value;
      break;
    case 15:
      r->ticks += value;
      break;
    case 19:
      r->nice = (int)value;
      break;
    case 20:
      r->threads = (int)value;
      break;
    case 22:
      r->birth = value;
      break;
    case 24:
      r->rss = (long long)value > 0 ? value * (PMCount)page_size : 0;
      break;
    }
  }
  return true;
}
// The editor runs through a shebang. Match its interpreter and the exact
// script argument, never a substring from a Python command or a filename.
static bool pm_editor_args(const char *args, size_t n) {
  static const char path[] = "/usr/local/bin/screenpad-editor";
  const char *end = memchr(args, 0, n);
  if (!end || (strcmp(args, "python3") && strcmp(args, "/usr/bin/python3")))
    return false;
  size_t offset = (size_t)(end - args) + 1;
  return n - offset >= sizeof(path) &&
         !memcmp(args + offset, path, sizeof(path));
}
static bool pm_editor_process(int pid) {
  char path[64], args[128];
  snprintf(path, sizeof path, "/proc/%d/cmdline", pid);
  int n = pm_read(path, args, sizeof args);
  bool editor = n > 0 && pm_editor_args(args, n);
  explicit_bzero(args, sizeof args);
  if (!editor)
    return false;
  struct stat a, b;
  snprintf(path, sizeof path, "/proc/%d/exe", pid);
  return !stat(path, &a) && !stat("/usr/bin/python3", &b) &&
         a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}
static bool pm_process(int pid, PMRow *r, long page_size) {
  char path[64], line[1024];
  struct stat st;
  snprintf(path, sizeof path, "/proc/%d", pid);
  if (stat(path, &st))
    return false;
  snprintf(path, sizeof path, "/proc/%d/stat", pid);
  *r = (PMRow){.pid = pid, .uid = st.st_uid};
  if (pm_read(path, line, sizeof line) <= 0 || !pm_stat(r, line, page_size))
    return false;
  r->screenpad_editor = !strcmp(r->name, "python3") && pm_editor_process(pid);
  return true;
}
static bool pm_same(const PMRow *a, const PMRow *b) {
  return a && b && a->pid == b->pid && a->uid == b->uid &&
         a->birth == b->birth && a->screenpad_editor == b->screenpad_editor &&
         !strcmp(a->name, b->name);
}
static int pm_by_pid(const void *a, const void *b) {
  const PMRow *x = a, *y = b;
  return (x->pid > y->pid) - (x->pid < y->pid);
}
static const PMRow *pm_find(const PMSample *s, int pid) {
  if (!s || pid <= 0 || !s->count)
    return NULL;
  PMRow key = {.pid = pid};
  return bsearch(&key, s->rows, s->count, sizeof key, pm_by_pid);
}
static bool pm_cpu(PMSample *s, const char *raw) {
  PMCount a[8] = {0};
  int n = sscanf(raw, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", &a[0],
                 &a[1], &a[2], &a[3], &a[4], &a[5], &a[6], &a[7]);
  if (n < 4)
    return false;
  s->idle = a[3];
  s->wait = a[4];
  s->has_wait = n > 4;
  for (int i = 0; i < n; i++)
    s->total += a[i];
  for (const char *p = raw; (p = strstr(p, "\ncpu")); p += 4)
    if (g_ascii_isdigit(p[4]))
      s->cores++;
  return s->total != 0;
}
static PMCount pm_kib(const char *raw, const char *label) {
  const char *v = raw;
  size_t n = strlen(label);
  while ((v = strstr(v, label))) {
    if (v == raw || v[-1] == '\n')
      return strtoull(v + n, NULL, 10) * 1024;
    v += n;
  }
  return 0;
}
static void pm_memory(PMSample *s, const char *raw) {
  s->memory = pm_kib(raw, "MemTotal:");
  s->available = pm_kib(raw, "MemAvailable:");
  if (!strstr(raw, "MemAvailable:")) {
    s->mem_estimate = true;
    PMCount pool = pm_kib(raw, "MemFree:") + pm_kib(raw, "Buffers:") +
                   pm_kib(raw, "Cached:") + pm_kib(raw, "SReclaimable:");
    PMCount shared = pm_kib(raw, "Shmem:");
    s->available = pool > shared ? pool - shared : 0;
  }
  s->available = MIN(s->available, s->memory);
  s->dirty = pm_kib(raw, "Dirty:") + pm_kib(raw, "Writeback:");
  s->swap = pm_kib(raw, "SwapTotal:");
  s->swap_free = pm_kib(raw, "SwapFree:");
}
static void pm_zram(PMSample *s, const char *raw) {
  // mm_stat starts with original bytes, compressed payload and allocator
  // bytes. Only the third value counts the actual RAM used by the pool.
  PMCount original, compressed, allocated;
  if (sscanf(raw, "%llu %llu %llu", &original, &compressed, &allocated) != 3)
    return;
  s->has_zram = true;
  s->zram_bytes = original;
  s->zram_allocated = allocated;
}
static void pm_disk(PMSample *s, char *raw) {
  // P105 reports actual counters on ftl0p2. Its parent ftl0 may stay zero.
  // Select one device and never add a whole disk to its own partition.
  int rank = 0;
  char *line;
  while ((line = strsep(&raw, "\n"))) {
    char name[32];
    PMCount reads, writes, read_sectors, write_sectors, busy = 0;
    unsigned flight = 0;
    int n = sscanf(
        line, " %*u %*u %31s %llu %*u %llu %*u %llu %*u %llu %*u %u %llu", name,
        &reads, &read_sectors, &writes, &write_sectors, &flight, &busy);
    if (n < 5)
      continue;
    int score = !strcmp(name, "ftl0p2")    ? 6
                : !strcmp(name, "ftl0")    ? 5
                : !strcmp(name, "mmcblk0") ? 4
                : !strcmp(name, "sda")     ? 3
                : !strcmp(name, "nvme0n1") ? 2
                : !strcmp(name, "vda")     ? 1
                                           : 0;
    if (!score || score <= rank)
      continue;
    rank = score;
    s->disk = (PMDisk){reads + writes,
                       read_sectors * 512,
                       write_sectors * 512,
                       busy,
                       flight,
                       {0}};
    g_strlcpy(s->disk.name, name, sizeof s->disk.name);
  }
}
static void pm_network(PMSample *s, char *raw) {
  char *line;
  while ((line = strsep(&raw, "\n"))) {
    char *tail = strchr(line, ':');
    if (!tail)
      continue;
    *tail++ = 0;
    if (!strcmp(g_strstrip(line), "lo"))
      continue;
    PMCount in, out;
    if (sscanf(tail, " %llu %*u %*u %*u %*u %*u %*u %*u %llu", &in, &out) != 2)
      continue;
    s->received += in;
    s->sent += out;
    s->has_net = true;
  }
}
static double pm_rate(PMCount old, PMCount cur, int64_t span) {
  return span > 0 && cur >= old ? (cur - old) * 1000. / span : -1;
}
static void pm_delta(PMSample *cur, const PMSample *old) {
  cur->cpu = cur->io_wait = cur->write_rate = cur->read_rate = cur->rx =
      cur->tx = cur->disk_load = -1;
  if (!old || cur->time <= old->time || cur->time - old->time > 15000)
    return;
  int64_t span = cur->time - old->time;
  if (old->total && cur->total > old->total && cur->idle >= old->idle) {
    PMCount all = cur->total - old->total, idle = cur->idle - old->idle;
    PMCount wait = cur->wait >= old->wait ? cur->wait - old->wait : 0;
    cur->cpu = (all - MIN(all, idle + wait)) * 100. / all;
    if (cur->has_wait && old->has_wait)
      cur->io_wait = MIN(wait, all) * 100. / all;
    for (int i = 0; i < cur->count; i++) {
      PMRow *r = &cur->rows[i];
      const PMRow *before = pm_find(old, r->pid);
      if (pm_same(r, before) && r->ticks >= before->ticks)
        r->cpu = MIN(100., (r->ticks - before->ticks) * 100. / all);
    }
  }
  if (cur->has_net && old->has_net) {
    cur->rx = pm_rate(old->received, cur->received, span);
    cur->tx = pm_rate(old->sent, cur->sent, span);
  }
  if (*cur->disk.name && !strcmp(cur->disk.name, old->disk.name)) {
    cur->read_rate = pm_rate(old->disk.read, cur->disk.read, span);
    cur->write_rate = pm_rate(old->disk.written, cur->disk.written, span);
    if (cur->disk.busy >= old->disk.busy)
      cur->disk_load =
          MIN(100., (cur->disk.busy - old->disk.busy) * 100. / span);
    if (cur->disk.flight && old->disk.flight &&
        cur->disk.completed == old->disk.completed)
      cur->stall_since = old->stall_since ? old->stall_since : old->time;
  }
}
static void pm_collect(PMSample *s) {
  char raw[8192];
  s->time = ms();
  long pagesize = sysconf(_SC_PAGESIZE), hz = sysconf(_SC_CLK_TCK);
  s->hz = hz > 0 ? (PMCount)hz : 100;
  if (pm_read("/proc/stat", raw, sizeof raw) > 0)
    pm_cpu(s, raw);
  if (pm_read("/proc/meminfo", raw, sizeof raw) > 0)
    pm_memory(s, raw);
  if (s->swap && pm_read("/proc/swaps", raw, sizeof raw) > 0 &&
      zram_kib(raw) && pm_read("/sys/block/zram0/mm_stat", raw, sizeof raw) > 0)
    pm_zram(s, raw);
  if (pm_read("/proc/diskstats", raw, sizeof raw) > 0)
    pm_disk(s, raw);
  if (pm_read("/proc/net/dev", raw, sizeof raw) > 0)
    pm_network(s, raw);
  if (pm_read("/proc/uptime", raw, sizeof raw) > 0)
    s->uptime = strtoull(raw, NULL, 10);
  // Anchor enumeration to the same procfs as the current PID. With
  // qemu-user -L, a root image can contain an empty /proc mount point
  // even though its individual /proc/<pid>/stat paths are live.
  DIR *dir = opendir("/proc/self/..");
  if (!dir) {
    s->failed = true;
    return;
  }
  struct dirent *entry;
  while ((entry = readdir(dir))) {
    if (!g_ascii_isdigit(entry->d_name[0]))
      continue;
    int pid = atoi(entry->d_name);
    if (pid <= 0)
      continue;
    if (s->count == PM_LIMIT) {
      s->truncated++;
      continue;
    }
    PMRow *r = s->rows + s->count;
    if (!pm_process(pid, r, pagesize > 0 ? pagesize : 4096))
      continue;
    r->service = pm_identify(r);
    if (r->state == 'R')
      s->running++;
    if (r->state == 'D') {
      s->blocked++;
      if (!s->flash_wait) {
        char path[64], wait[80];
        snprintf(path, sizeof path, "/proc/%d/wchan", pid);
        s->flash_wait =
            pm_read(path, wait, sizeof wait) > 0 && strstr(wait, "ftl");
      }
    }
    s->threads += r->threads;
    s->count++;
  }
  closedir(dir);
  qsort(s->rows, s->count, sizeof *s->rows, pm_by_pid);
  s->failed = !s->count;
}
