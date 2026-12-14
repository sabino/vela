// Only the player owns the file, decoder and optional speaker child. The GUI
// consumes a single most recent picture. Pause cancels without waiting on I/O.
#include <sys/eventfd.h>
struct movie_player {
  GThread *thread;
  GMutex lock;
  GCond wake;
  char *path;
  const char *error;
  cairo_surface_t *image;
  int current, start, wake_fd, memory;
  gint stop, done;
};
static struct movie_player *player;
static void pause_movie(void) {
  photos.playing = false;
  if (player) {
    g_mutex_lock(&player->lock);
    g_atomic_int_set(&player->stop, 1);
    g_cond_signal(&player->wake);
    g_mutex_unlock(&player->lock);
  }
}
#ifdef FAST_PHOTOS
static void movie_ready(struct movie_player *p) {
  if (p->wake_fd >= 0) {
    uint64_t value = 1;
    while (write(p->wake_fd, &value, sizeof value) < 0 && errno == EINTR) {
    }
  }
}
static bool write_sound(struct movie_player *p, int fd, const uint8_t *data,
                        int n) {
  int64_t until = ms() + 1500;
  while (n > 0 && !g_atomic_int_get(&p->stop) && ms() < until) {
    struct pollfd out = {fd, POLLOUT, 0};
    int events = poll(&out, 1, 25);
    if (events < 0 && errno == EINTR)
      continue;
    if (events < 0)
      return false;
    if (!events)
      continue;
    ssize_t sent = write(fd, data, n);
    if (sent < 0 && (errno == EAGAIN || errno == EINTR))
      continue;
    if (sent <= 0)
      return false;
    data += sent;
    n -= sent;
  }
  return n == 0;
}
static gpointer play_movie_worker(gpointer arg) {
  struct movie_player *p = arg;
  struct avi_reader v = {.fd = -1};
  GPid speaker = 0;
  int out = -1;
  struct stat st;
  int fd = p->memory >= 0
               ? p->memory
               : open(p->path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  bool valid = fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode) &&
               avi_open(&v, fd, st.st_size);
  if (fd >= 0)
    close(fd);
  p->memory = -1;
  if (!valid) {
    p->error = "This video isn’t supported.";
    goto done;
  }
  if (v.audio && !pcm_pipe(false, &speaker, &out, true)) {
    p->error = "Speaker unavailable.";
    goto done;
  }
  int64_t clock = 0;
  for (int i = p->start; i < v.frames && !g_atomic_int_get(&p->stop); i++) {
    uint8_t pcm[CLIP_PCM];
    cairo_surface_t *image = avi_image(&v, i, 1200);
    if (!image ||
        (v.audio && avi_read(&v, i, true, pcm, sizeof pcm) != v.block)) {
      if (image)
        cairo_surface_destroy(image);
      p->error = "Incomplete video.";
      break;
    }
    int64_t now = g_get_monotonic_time();
    if (!clock || now > clock + 2 * v.us)
      clock = now;
    g_mutex_lock(&p->lock);
    while (!g_atomic_int_get(&p->stop) && g_get_monotonic_time() < clock)
      g_cond_wait_until(&p->wake, &p->lock, clock);
    cairo_surface_t *old = p->image;
    p->image = image;
    p->current = i;
    g_mutex_unlock(&p->lock);
    movie_ready(p);
    if (old)
      cairo_surface_destroy(old);
    if (v.audio && !write_sound(p, out, pcm, v.block)) {
      p->error = "Audio playback stopped.";
      break;
    }
    clock += v.us;
  }
  if (!g_atomic_int_get(&p->stop)) {
    // Let aplay drain the final block. Do not cut off the end of a sentence.
    if (out >= 0) {
      close(out);
      out = -1;
    }
    int64_t until = ms() + 650;
    while (speaker > 0 && !g_atomic_int_get(&p->stop) && ms() < until) {
      int status = 0;
      if (waitpid(speaker, &status, WNOHANG) == speaker) {
        if (status)
          p->error = "Audio playback stopped.";
        g_spawn_close_pid(speaker);
        speaker = 0;
        break;
      }
      g_usleep(8000);
    }
  }
done:
  close_audio_pipe(&out, &speaker);
  avi_close(&v);
  g_atomic_int_set(&p->done, 1);
  movie_ready(p);
  return NULL;
}
#endif
static void free_player(void) {
  if (player->thread)
    g_thread_join(player->thread);
  if (player->wake_fd >= 0)
    close(player->wake_fd);
  discard(&player->image);
  g_mutex_clear(&player->lock);
  g_cond_clear(&player->wake);
  if (player->memory >= 0)
    close(player->memory);
  g_free(player->path);
  g_clear_pointer(&player, g_free);
}
static void start_movie(void) {
#ifdef FAST_PHOTOS
#ifndef VELA_TEST_MEDIA
  if (offline)
    return;
#endif
  if (player || locked || covered || panel || !photo_codec() ||
      photos.index < 0 || photos.index >= photos.count)
    return;
  const char *name = photos.files[photos.index].name;
  char *file = picture_path(name, photos.album == 2);
  if (!file)
    return;
  player = g_new0(struct movie_player, 1);
  g_mutex_init(&player->lock);
  g_cond_init(&player->wake);
  player->start = photos.frame;
  player->wake_fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
  player->path = file;
  player->memory = capture_fd(name);
  player->thread =
      g_thread_try_new("vela-play", play_movie_worker, player, NULL);
  if (!player->thread) {
    free_player();
    message("Cannot start playback.");
    return;
  }
  photos.playing = true;
  photos.next = ms();
#else
  message("Video playback needs libjpeg-turbo.");
#endif
}
static void movie_pump(int64_t now) {
  if (!player)
    return;
  if (photos.playing && (locked || covered || panel || page != PHOTOS))
    pause_movie();
  if (player->wake_fd >= 0) {
    uint64_t value;
    if (read(player->wake_fd, &value, sizeof value) < 0 &&
        !g_atomic_int_get(&player->done))
      return;
  } else if (photos.playing && now < photos.next)
    return;
  bool done = g_atomic_int_get(&player->done);
  if (photos.playing) {
    g_mutex_lock(&player->lock);
    cairo_surface_t *image = g_steal_pointer(&player->image);
    if (image)
      photos.frame = player->current;
    g_mutex_unlock(&player->lock);
    if (image) {
      discard(&photos.image);
      photos.image = image;
      media_frame = true;
    }
    photos.next = now + (image ? 22 : 8);
  }
  if (done) {
    if (photos.playing) {
      if (player->error)
        message(player->error);
      photos.playing = false;
      photos.frame = 0;
      dirty = true;
    }
    free_player();
  }
}
