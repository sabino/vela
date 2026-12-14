// Local Music and Voice Memos. No idle audio process. A recording always
// ends on lock, overlay, loss of visibility or exit from Voice Memos.
#include <sys/prctl.h>
enum {
  AUDIO_TOGGLE = 6500,
  AUDIO_NEXT,
  AUDIO_PREVIOUS,
  AUDIO_STOP,
  MEMO_TOGGLE,
  MUSIC_NEXT_PAGE,
  MUSIC_PREV_PAGE,
  MUSIC_OPEN_FOLDER,
  AUDIO_SEEK,
  MUSIC_REFRESH,
  AUDIO_ITEM = 6520
};
typedef struct {
  int64_t frames;
  int rate, channels, format, sections, seekable;
} WaveInfo;
static struct {
  void *library;
  void *(*open)(int, int, WaveInfo *, int);
  int64_t (*read)(void *, int16_t *, int64_t);
  int64_t (*seek)(void *, int64_t, int);
  int (*close)(void *);
} soundfile;
struct track {
  char *name;
};
static struct {
  int start, selected, count;
  GPid pid;
  bool recording, paused;
  int64_t since, position, duration;
  char directory[480], record_name[100];
  struct track *list;
} audio;
static bool music_codec(void) {
  if (soundfile.library)
    return true;
  void *lib = dlopen("libsndfile.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!lib)
    return false;
  soundfile.open = dlsym(lib, "sf_open_fd");
  soundfile.read = dlsym(lib, "sf_readf_short");
  soundfile.seek = dlsym(lib, "sf_seek");
  soundfile.close = dlsym(lib, "sf_close");
  if (!soundfile.open || !soundfile.read || !soundfile.close ||
      !soundfile.seek) {
    dlclose(lib);
    return false;
  }
  soundfile.library = lib;
  return true;
}
static int compare_tracks(const void *p, const void *q) {
  return g_ascii_strcasecmp(((const struct track *)p)->name,
                            ((const struct track *)q)->name);
}
static int audio_rows(void) { return MAX(3, (H - 260) / 63); }
static void release_tracks(void) {
  for (int i = 0; i < audio.count; i++)
    g_free(audio.list[i].name);
  g_clear_pointer(&audio.list, g_free);
  audio.count = 0;
}
static void refresh_tracks(void) {
  release_tracks();
  audio.start = audio.selected = 0;
  const char *root = offline ? getenv("VELA_DEMO_AUDIO") : "/root";
  if (!root)
    return;
  snprintf(audio.directory, sizeof audio.directory, "%s/%s", root,
           page == MEMOS ? "Recordings" : "Music");
  int fd =
      open(audio.directory, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0)
    return;
  DIR *d = fdopendir(fd);
  if (!d) {
    close(fd);
    return;
  }
  struct dirent *de;
  GArray *files = g_array_new(false, false, sizeof(struct track));
  while (files->len < 512 && (de = readdir(d))) {
    const char *name = de->d_name, *dot = strrchr(name, '.');
    if (*name == '.' || !dot || !g_utf8_validate(name, -1, NULL))
      continue;
    const char *ext[] = {".wav", ".ogg", ".flac", ".mp3", ".opus", ".aiff"};
    bool supported = false;
    for (int i = 0; i < COUNT(ext); i++)
      supported |= !g_ascii_strcasecmp(dot, ext[i]);
    struct stat st;
    if (!supported || fstatat(fd, name, &st, AT_SYMLINK_NOFOLLOW) ||
        !S_ISREG(st.st_mode) || st.st_size <= 44)
      continue;
    struct track item = {g_strdup(name)};
    g_array_append_val(files, item);
  }
  closedir(d);
  g_array_sort(files, compare_tracks);
  audio.count = files->len;
  audio.list = (struct track *)g_array_free(files, FALSE);
  if (page == MEMOS && audio.count)
    audio.selected = audio.count - 1;
  audio.start = audio.selected / audio_rows() * audio_rows();
}
static void sound_child(void) {
  prctl(PR_SET_PDEATHSIG, SIGTERM);
  signal(SIGPIPE, SIG_DFL);
  signal(SIGINT, SIG_DFL);
  signal(SIGTERM, SIG_DFL);
}
static void sound_stop(void) {
  if (audio.pid > 0) {
    if (audio.paused)
      kill(audio.pid, SIGCONT);
    kill(audio.pid, audio.recording ? SIGINT : SIGTERM);
    int status;
    // Give arecord a chance to finish the WAV header on normal exits.
    for (int i = 0; i < 18; i++) {
      pid_t p = waitpid(audio.pid, &status, WNOHANG);
      if (p == audio.pid || (p < 0 && errno == ECHILD))
        break;
      if (i == 17) {
        kill(audio.pid, SIGKILL);
        waitpid(audio.pid, &status, 0);
        break;
      }
      g_usleep(8000);
    }
  }
  bool rec = audio.recording;
  audio.pid = 0;
  audio.paused = audio.recording = false;
  audio.duration = audio.position = audio.since = 0;
  if (rec && page == MEMOS)
    refresh_tracks();
  dirty = true;
}
static void start_memo(void) {
  if (offline || page != MEMOS || locked || covered || panel || mic_disabled) {
    message(mic_disabled ? "Allow voice input in Privacy & Security."
                         : "Recording unavailable.");
    return;
  }
  sound_stop();
  if (g_mkdir_with_parents(audio.directory, 0700)) {
    message("Recordings folder unavailable.");
    return;
  }
  struct statvfs fs;
  if (statvfs(audio.directory, &fs) ||
      (uint64_t)fs.f_bavail * fs.f_frsize < 35 * 1024 * 1024) {
    message("Free 35 MB to record a voice memo.");
    return;
  }
  time_t wall = time(NULL);
  struct tm local;
  localtime_r(&wall, &local);
  strftime(audio.record_name, sizeof audio.record_name,
           "Memo %Y-%m-%d %H.%M.%S.wav", &local);
  char *p = g_build_filename(audio.directory, audio.record_name, NULL);
  int fd = open(p, O_WRONLY | O_EXCL | O_NOFOLLOW | O_CREAT | O_CLOEXEC, 0600);
  if (fd < 0) {
    g_free(p);
    message("Could not create recording.");
    return;
  }
  pid_t pid = fork();
  if (!pid) {
    sound_child();
    if (dup2(fd, STDOUT_FILENO) < 0)
      _exit(126);
    execl(VELA_MIC, "arecord", "-q", "-D", "plughw:iPadMiniMic,0", "-f",
          "S16_LE", "-r", "16000", "-c", "1", "-t", "wav", "-d", "900",
          (char *)NULL);
    _exit(127);
  }
  close(fd);
  if (pid < 0) {
    unlink(p);
    message("Microphone unavailable.");
  } else {
    audio.pid = pid;
    audio.since = ms();
    audio.recording = true;
  }
  g_free(p);
}
static bool play_data(void *source, WaveInfo info, int64_t start) {
  int fds[2];
  if (pipe2(fds, O_CLOEXEC))
    return false;
  if (start && soundfile.seek(source, info.rate * start / 1000, SEEK_SET) < 0) {
    close(fds[0]);
    close(fds[1]);
    return false;
  }
  pid_t pid = fork();
  if (pid == 0) {
    sound_child();
    char rate[16], channels[4];
    snprintf(rate, sizeof rate, "%d", info.rate);
    snprintf(channels, sizeof channels, "%d", info.channels == 1 ? 1 : 2);
    if (dup2(fds[0], STDIN_FILENO) < 0)
      _exit(127);
    execl(VELA_PLAYER, "aplay", "-q", "-D", "default", "-t", "raw", "-f",
          "S16_LE", "-c", channels, "-r", rate, (char *)NULL);
    _exit(127);
  }
  close(fds[0]);
  if (pid < 0) {
    close(fds[1]);
    return false;
  }
  int16_t data[4096];
  int64_t frames = 0;
  while ((frames = soundfile.read(source, data, 2048)) > 0) {
    int bytes = frames * info.channels * 2, n = 0;
    while (n < bytes) {
      ssize_t sent = write(fds[1], (uint8_t *)data + n, bytes - n);
      if (sent < 0 && errno == EINTR)
        continue;
      if (sent <= 0)
        break;
      n += sent;
    }
    if (n != bytes)
      break;
  }
  close(fds[1]);
  int status = 0;
  return waitpid(pid, &status, 0) == pid && status == 0 && frames == 0;
}
static void play_track(int i, int64_t start) {
  if (i < 0 || i >= audio.count || audio.recording)
    return;
  if (!music_codec()) {
    message("Install libsndfile for local playback.");
    return;
  }
  sound_stop();
  audio.selected = i;
  char *path = g_build_filename(audio.directory, audio.list[i].name, NULL);
  int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  g_free(path);
  WaveInfo info = {0};
  void *source = fd >= 0 ? soundfile.open(fd, 0x10, &info, 0) : NULL;
  if (!source || info.frames < 1 || info.frames > INT64_MAX / 1000 ||
      info.channels < 1 || info.channels > 2 || info.rate < 8000 ||
      info.rate > 192000) {
    if (source)
      soundfile.close(source);
    if (fd >= 0)
      close(fd);
    message("This audio file can’t be played.");
    return;
  }
  audio.duration = info.frames * 1000 / info.rate;
  start = CLAMP(start, 0, MAX(0, audio.duration - 1));
  if (!offline) {
    pid_t pid = fork();
    if (!pid) {
      sound_child();
      _exit(play_data(source, info, start) ? 0 : 1);
    }
    if (pid > 0) {
      audio.pid = pid;
      audio.since = ms() - start;
    } else
      message("Player unavailable.");
  }
  audio.position = start;
  soundfile.close(source);
  close(fd);
  audio.start = i / audio_rows() * audio_rows();
}
static void sound_tick(int64_t now) {
  if (!audio.pid)
    return;
  if (audio.recording && (locked || covered || panel || page != MEMOS)) {
    sound_stop();
    return;
  }
  int status;
  if (waitpid(audio.pid, &status, WNOHANG) == audio.pid) {
    bool rec = audio.recording;
    audio.pid = 0;
    sound_stop();
    if (status)
      message(rec ? "Recording stopped. Check the microphone."
                  : "Audio stopped. Check speaker output.");
    else if (!rec && page == MUSIC && audio.selected + 1 < audio.count)
      play_track(audio.selected + 1, 0);
    return;
  }
  if (!audio.paused && audio.position / 1000 != (now - audio.since) / 1000)
    dirty = true;
  if (!audio.paused)
    audio.position = now - audio.since;
}
static void sound_action(int id) {
  if (id == MEMO_TOGGLE && page == MEMOS) {
    if (audio.recording)
      sound_stop();
    else
      start_memo();
    return;
  }
  if (audio.recording)
    return;
  if (id == MUSIC_OPEN_FOLDER) {
    if (!offline && !g_mkdir_with_parents(audio.directory, 0700))
      launch("pcmanfm", audio.directory);
  } else if (id == MUSIC_REFRESH) {
    sound_stop();
    refresh_tracks();
  } else if (id == AUDIO_TOGGLE) {
    if (!audio.pid)
      play_track(audio.selected, 0);
    else {
      audio.paused = !audio.paused;
      if (!audio.paused)
        audio.since = ms() - audio.position;
      kill(audio.pid, audio.paused ? SIGSTOP : SIGCONT);
    }
  } else if (id == AUDIO_NEXT || id == AUDIO_PREVIOUS)
    play_track(audio.selected + (id == AUDIO_NEXT ? 1 : -1), 0);
  else if (id == AUDIO_STOP)
    sound_stop();
  else if (id == MUSIC_NEXT_PAGE || id == MUSIC_PREV_PAGE)
    audio.start += (id == MUSIC_NEXT_PAGE ? 1 : -1) * audio_rows();
  else if (id == AUDIO_SEEK) {
    for (int i = 0; i < nh; i++)
      if (hits[i].id == AUDIO_SEEK) {
        play_track(
            audio.selected,
            (int64_t)(audio.duration * (press_x - hits[i].x) / hits[i].w));
        break;
      }
  } else if (id >= AUDIO_ITEM && id < AUDIO_ITEM + audio.count)
    play_track(id - AUDIO_ITEM, 0);
}
static const char *minutes_ms(int64_t span) {
  return fmt("%02d:%02d", (int)(span / 60000), (int)(span / 1000) % 60);
}
static void sound_view(void) {
  bool memo = page == MEMOS;
  header("", WHITE, INK);
  int side = MIN(395, W * .45), x = side + 27, w = W - x - 29,
      rows = audio_rows();
  Color accent = 0xf43555;
  txt(32, 108, 31, 710, INK, L, side - 28, names[page]);
  if (!audio.recording) {
    button(MUSIC_OPEN_FOLDER, W - 162, 16, 139, 46, chat_fill(), BLUE,
           "Open folder");
    button(MUSIC_REFRESH, W - 289, 16, 116, 46, chat_fill(), BLUE, "Refresh");
  }
  if (!audio.count) {
    txt(32, 195, 21, 650, INK, L, side - 59,
        memo ? "No recordings" : "Your music library");
    paragraph(32, 234, side - 67, 132,
              memo ? "Tap the red button to record a voice memo on this iPad. "
                     "Recording stops when you leave the app."
                   : "Place MP3, WAV, FLAC or Ogg files in the Music folder, "
                     "then tap Refresh.",
              17);
  }
  audio.start = CLAMP(audio.start, 0, MAX(0, (audio.count - 1) / rows * rows));
  for (int j = 0; j < rows && j + audio.start < audio.count; j++) {
    int i = j + audio.start, y = 151 + j * 63;
    if (i == audio.selected && !audio.recording)
      box(16, y, side - 19, 59, 14, 0xffeef2, 1);
    txt(36, y + 29, 16, 560, i == audio.selected ? 0xcd2d40 : INK, L, side - 69,
        audio.list[i].name);
    if (!audio.recording)
      hit(AUDIO_ITEM + i, 16, y, side - 19, 59);
  }
  if (!audio.recording) {
    if (audio.start)
      button(MUSIC_PREV_PAGE, 26, H - 78, 121, 45, chat_fill(), BLUE,
             "Previous");
    if (audio.start + rows < audio.count)
      button(MUSIC_NEXT_PAGE, side - 116, H - 78, 113, 45, chat_fill(), BLUE,
             "Next");
  }
  int cy = H / 2 - 54, cx = x + w / 2;
  box(x, 90, w, H - 137, 29, chat_fill(), 1);
  if (audio.recording || !audio.count) {
    if (!audio.recording)
      icon(page, cx, cy - 106, 96);
    else {
      dot(cx, cy - 126, 13, 0xff3b30, 1);
      txt(cx, cy - 60, 27, 650, INK, C, w - 50, "Recording");
    }
    txt(cx, cy + 30, 42, 570, INK, C, w - 32,
        audio.recording ? minutes_ms(audio.position)
        : memo          ? "00:00"
                        : "Music");
    if (memo) {
      txt(cx, cy + 93, 15, 480, MUTED, C, w - 38,
          "Local WAV  ·  Up to 15 minutes");
      ring(cx, cy + 184, 40, 3, 1, lettering(MUTED), .65);
      if (audio.recording)
        box(cx - 15, cy + 169, 30, 30, 6, 0xff3b30, 1);
      else
        dot(cx, cy + 184, 34, 0xff3b30, 1);
      hit(MEMO_TOGGLE, cx - 46, cy + 138, 92, 92);
    }
    return;
  }
  icon(page, cx, cy - 108, 119);
  txt(cx, cy - 3, 20, 646, INK, C, w - 55, audio.list[audio.selected].name);
  double frac = audio.duration
                    ? CLAMP(audio.position / (double)audio.duration, 0., 1.)
                    : 0;
  box(x + 36, cy + 43, w - 72, 6, 3, 0xc9cdd6, 1);
  if (frac > 0)
    box(x + 36, cy + 43, (w - 72) * frac, 6, 3, accent, 1);
  dot(x + 36 + (w - 72) * frac, cy + 46, 7, accent, 1);
  if (audio.duration)
    hit(AUDIO_SEEK, x + 36, cy + 25, w - 72, 44);
  txt(x + 36, cy + 81, 15, 530, MUTED, L, 132, minutes_ms(audio.position));
  txt(x + w - 36, cy + 81, 15, 530, MUTED, R, 132, minutes_ms(audio.duration));
  if (audio.selected > 0)
    button(AUDIO_PREVIOUS, cx - 153, cy + 110, 79, 49, WHITE, INK, "‹‹");
  button(AUDIO_TOGGLE, cx - 65, cy + 109, 130, 51, accent, WHITE,
         audio.paused ? "Resume"
         : audio.pid  ? "Pause"
                      : "Play");
  if (audio.selected + 1 < audio.count)
    button(AUDIO_NEXT, cx + 74, cy + 110, 79, 49, WHITE, INK, "››");
  if (memo)
    button(MEMO_TOGGLE, cx - 99, cy + 196, 198, 52, WHITE, 0xcd2d40,
           "New recording");
  else if (audio.pid)
    button(AUDIO_STOP, cx - 71, cy + 196, 142, 52, WHITE, 0xcd2d40, "Stop");
}
