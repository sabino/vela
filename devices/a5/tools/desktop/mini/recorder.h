// No background services. There is one microphone/encoder job per recording
// and at most three outstanding stills. The draw thread never waits on storage.
struct media_save {
  char *root, *name;
  int memory;
  gint ready;
  bool video, renamed, reported;
  size_t bytes;
  int seconds;
  time_t created;
  cairo_surface_t *poster;
  int rotation;
  double zoom;
  bool flip;
  cairo_surface_t *image;
  GThread *thread;
  gint done;
  bool saved;
};
static struct media_save *stills[3];
static struct recording {
  struct media_save save;
  GMutex exchange;
  int turn, width, height;
  double zoom;
  bool flip, fresh, boost, fast;
  gint stop, frames, saving;
  int encoded;
  const char *error;
} *movie, *finishing;
static GMutex media_writer;
static void remember_shot(struct media_save *s, cairo_surface_t *surface,
                          int turn, bool mirror, double zoom);
static void library_refresh(void);
static void memory_poster(struct media_save *s, cairo_surface_t *source,
                          int turn, bool flip, double zoom) {
  if (!source)
    return;
  int w = cairo_image_surface_get_width(source),
      h = cairo_image_surface_get_height(source);
  if (!w || !h)
    return;
  if (turn % 2) {
    int t = w;
    w = h;
    h = t;
  }
  double ratio = MIN(1., 252. / MAX(w, h));
  w = MAX(1, (int)(w * ratio));
  h = MAX(1, (int)(h * ratio));
  discard(&s->poster);
  s->poster = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
  cairo_t *cr = cairo_create(s->poster);
  paint_crop(cr, source, 0, 0, w, h, turn, flip, exp2(zoom), true);
  cairo_destroy(cr);
}

static bool recording_clip(void) {
  return movie && !g_atomic_int_get(&movie->stop) &&
         !g_atomic_int_get(&movie->saving) &&
         !g_atomic_int_get(&movie->save.done);
}
static bool init_save(struct media_save *s, bool video) {
  s->memory = -1;
  const char *dir = picture_dir();
  if (!dir || !*dir || !photo_codec())
    return false;
  s->memory = memfd_create("vela-capture", MFD_CLOEXEC | MFD_ALLOW_SEALING);
  if (s->memory < 0)
    return false;
  s->created = time(NULL);
  s->video = video;
  GDateTime *t = g_date_time_new_now_local();
  char *stamp = g_date_time_format(t, "%Y%m%d-%H%M%S-%f");
  s->root = g_strdup(dir);
  s->name = g_strdup_printf("IMG_%s.%s", stamp, video ? "avi" : "jpg");
  g_free(stamp);
  g_date_time_unref(t);
  return true;
}
static void drop_save(struct media_save *s) {
  if (s->thread)
    g_thread_join(s->thread);
  if (s->image)
    cairo_surface_destroy(s->image);
  discard(&s->poster);
  if (s->memory >= 0)
    close(s->memory);
  g_free(s->root);
  g_free(s->name);
}
static bool write_media(struct media_save *s, const void *data, size_t n) {
  if (!n || g_mkdir_with_parents(s->root, 0700))
    return false;
  int dir = open(s->root, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (dir < 0)
    return false;
  if (s->renamed) {
    bool ok = !fsync(dir);
    close(dir);
    return ok;
  }
  char *tmp = g_strdup_printf(".%s.part", s->name);
  struct statvfs fs;
  int fd = -1;
  if (!fstatvfs(dir, &fs) &&
      (uint64_t)fs.f_bavail * fs.f_frsize >= n + 12 * 1024 * 1024)
    fd = openat(dir, tmp, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                0600);
  bool ok = false;
  if (fd >= 0) {
    size_t at = 0;
    while (at < n) {
      ssize_t w =
          write(fd, (const uint8_t *)data + at, MIN(n - at, 512 * 1024));
      if (w < 0 && errno == EINTR)
        continue;
      if (w <= 0)
        break;
      at += w;
    }
    ok = at == n && !fdatasync(fd);
    if (close(fd))
      ok = false;
    ok = ok && !renameat2(dir, tmp, dir, s->name, RENAME_NOREPLACE);
    if (!ok)
      unlinkat(dir, tmp, 0);
    else {
      s->renamed = true;
      ok = !fsync(dir);
    }
  }
  close(dir);
  g_free(tmp);
  return ok;
}
// A finalized capture is readable before storage acknowledges it. Serial
// writes bound dirty page pressure. The UI never opens an incomplete file.
static bool persist_capture(struct media_save *s) {
  // P105 rejects shared mappings of a write-sealed descriptor. A private,
  // read-only view shares the page cache and cannot make new dirty pages.
  void *data = mmap(NULL, s->bytes, PROT_READ, MAP_PRIVATE, s->memory, 0);
  if (data == MAP_FAILED)
    return false;
  g_mutex_lock(&media_writer);
  bool ok = write_media(s, data, s->bytes);
  g_mutex_unlock(&media_writer);
  munmap(data, s->bytes);
  return ok;
}
static bool publish_capture(struct media_save *s, size_t bytes) {
  if (!bytes || ftruncate(s->memory, bytes))
    return false;
  s->bytes = bytes;
  // No mapping remains writable. The app and worker hold independent fds.
  if (fcntl(s->memory, F_ADD_SEALS,
            F_SEAL_WRITE | F_SEAL_GROW | F_SEAL_SHRINK | F_SEAL_SEAL) < 0 &&
      errno != EINVAL)
    return false;
  g_atomic_int_set(&s->ready, 1);
  return persist_capture(s);
}
static gpointer retry_capture(gpointer arg) {
  struct media_save *s = arg;
  s->saved = persist_capture(s);
  g_atomic_int_set(&s->done, 1);
  return NULL;
}
static struct media_save *capture_at(int index) {
  if (index < COUNT(stills))
    return stills[index];
  if (index == COUNT(stills))
    return finishing ? &finishing->save : NULL;
  return movie ? &movie->save : NULL;
}
static struct media_save *find_capture(const char *name) {
  for (int i = 0; i < COUNT(stills) + 2; ++i) {
    struct media_save *s = capture_at(i);
    if (s && s->name && !strcmp(name, s->name))
      return s;
  }
  return NULL;
}
static int capture_fd(const char *name) {
  struct media_save *s = find_capture(name);
  return s && g_atomic_int_get(&s->ready) ? fcntl(s->memory, F_DUPFD_CLOEXEC, 3)
                                          : -1;
}
static bool failed_capture(struct media_save *s) {
  return s && g_atomic_int_get(&s->done) && !s->saved &&
         g_atomic_int_get(&s->ready);
}
static void retry_save(struct media_save *s) {
  if (!failed_capture(s))
    return;
  if (s->thread)
    g_thread_join(s->thread);
  g_atomic_int_set(&s->done, 0);
  s->reported = false;
  s->thread = g_thread_try_new("vela-retry", retry_capture, s, NULL);
  if (!s->thread)
    g_atomic_int_set(&s->done, 1);
  dirty = true;
}
static gpointer still_worker(gpointer arg) {
  struct media_save *s = arg;
  char *jpeg_data = NULL;
  gsize bytes = 0;
  cairo_surface_t *temp = NULL;
  cairo_surface_t *photo =
      camera_pixels(s->image, s->rotation, s->flip, s->zoom, &temp);
  bool ok = photo && encode_photo(photo, &jpeg_data, &bytes, "92");
  if (temp)
    cairo_surface_destroy(temp);
  cairo_surface_destroy(s->image);
  s->image = NULL;
  ok = ok && pwrite(s->memory, jpeg_data, bytes, 0) == (ssize_t)bytes;
  g_free(jpeg_data);
  s->saved = ok && publish_capture(s, bytes);
  g_atomic_int_set(&s->done, 1);
  return NULL;
}
static void frame_copy(cairo_surface_t *dst, cairo_surface_t *src) {
  cairo_surface_flush(src);
  cairo_surface_flush(dst);
  int stride = cairo_image_surface_get_stride(dst);
  int h = cairo_image_surface_get_height(dst);
  for (int i = 0; i < h; i++)
    memcpy(cairo_image_surface_get_data(dst) + stride * i,
           cairo_image_surface_get_data(src) +
               cairo_image_surface_get_stride(src) * i,
           stride);
  cairo_surface_mark_dirty(dst);
}
static bool save_photo(cairo_surface_t *s) {
  if (!s || cairo_surface_status(s))
    return false;
  for (int i = 0; i < COUNT(stills); i++) {
    if (stills[i])
      continue;
    struct media_save *job = g_new0(struct media_save, 1);
    if (init_save(job, false)) {
      if (s == cam.dev.buf) {
        job->rotation = lens_rotation();
        job->flip = cam.lens && cam.mirror;
        job->zoom = cam.zoom;
      }
      job->image = cairo_image_surface_create(
          CAIRO_FORMAT_RGB24, cairo_image_surface_get_width(s),
          cairo_image_surface_get_height(s));
      if (!cairo_surface_status(job->image)) {
        frame_copy(job->image, s);
        memory_poster(job, s, job->rotation, job->flip, job->zoom);
        job->thread = g_thread_try_new("vela-photo", still_worker, job, NULL);
        if (job->thread) {
          stills[i] = job;
          remember_shot(job, NULL, 0, false, 0);
          return true;
        }
      }
    }
    drop_save(job);
    g_free(job);
    message("Could not prepare photo.");
    return false;
  }
  message("Finishing previous photos…");
  return false;
}
static void finish_clip(void) {
  cam.dev.before_reuse = NULL;
  if (movie) {
    g_atomic_int_set(&movie->stop, 1);
    if (g_atomic_int_get(&movie->frames) > 0 && cam.dev.buf)
      remember_shot(&movie->save, cam.dev.buf, movie->turn, movie->flip,
                    cam.zoom);
  }
  dirty = true;
}
// Hand off the completed preview just before its pixels would be overwritten.
// Each surface always has exactly one owner (display, mailbox or encoder).
// A late encoder skips stale pictures without blocking the Wayland thread.
static void offer_camera_frame(struct camera *c) {
  if (!recording_clip() || !c->frames || !g_mutex_trylock(&movie->exchange))
    return;
  cairo_surface_t *available = movie->save.image;
  movie->save.image = c->buf;
  c->buf = available;
  movie->zoom = cam.zoom;
  movie->fresh = true;
  g_mutex_unlock(&movie->exchange);
}
static bool pcm_read_block(int fd, gint *stop, uint8_t *data, int length) {
  int received = 0;
  int64_t until = ms() + 2500;
  while (received < length) {
    if (g_atomic_int_get(stop) || ms() > until)
      return false;
    struct pollfd readfd = {fd, POLLIN, 0};
    int events = poll(&readfd, 1, 30);
    if (events < 0 && errno == EINTR)
      continue;
    if (events < 0)
      return false;
    if (!events)
      continue;
    ssize_t n = read(fd, data + received, length - received);
    if (n < 0 && (errno == EINTR || errno == EAGAIN))
      continue;
    if (n <= 0)
      return false;
    received += n;
  }
  return true;
}
static gpointer record_worker(gpointer arg) {
  struct recording *m = arg;
  int fd = -1;
  GPid child = 0;
  uint8_t pcm[CLIP_PCM];
  struct avi *a = g_new0(struct avi, 1);
  a->fast = m->fast;
  int w = m->width, h = m->height;
  a->w = m->turn % 2 ? h : w;
  a->h = m->turn % 2 ? w : h;
  cairo_surface_t *temp = NULL;
  cairo_surface_t *image = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
  char *jpeg_data = NULL;
  gsize n = 0;
  // Reserve virtual address space, faulting in only the actual compressed
  // bytes. No writes to NAND while the microphone is running.
  a->data = ftruncate(m->save.memory, CLIP_LIMIT)
                ? MAP_FAILED
                : mmap(NULL, CLIP_LIMIT, PROT_READ | PROT_WRITE, MAP_SHARED,
                       m->save.memory, 0);
  if (a->data == MAP_FAILED || cairo_surface_status(image)) {
    m->error = "Not enough memory for video.";
    goto done;
  }
  if (g_atomic_int_get(&m->stop))
    goto done;
  if (!pcm_pipe(true, &child, &fd, true)) {
    m->error = "Could not start the microphone.";
    goto done;
  }
  while (a->frames < 60 * movie_rate(m->fast) && !g_atomic_int_get(&m->stop)) {
    if (!pcm_read_block(fd, &m->stop, pcm, audio_bytes(m->fast))) {
      if (!g_atomic_int_get(&m->stop))
        m->error = "Microphone stopped.";
      break;
    }
    // Recover from an overloaded encoder without pairing an earlier block
    // of audio with a future picture. Preserve all microphone samples.
    int buffered = 0;
    bool behind = jpeg_data && ioctl(fd, FIONREAD, &buffered) == 0 &&
                  buffered >= audio_bytes(m->fast);
    g_mutex_lock(&m->exchange);
    bool fresh = m->fresh && !behind;
    double zoom = m->zoom;
    if (fresh) {
      cairo_surface_t *prev = image;
      image = m->save.image;
      m->save.image = prev;
      m->fresh = false;
    }
    g_mutex_unlock(&m->exchange);
    if (fresh) {
      cairo_surface_t *frame =
          camera_pixels(image, m->turn, m->flip, zoom, &temp);
      g_clear_pointer(&jpeg_data, g_free);
      n = 0;
      int avg = a->used / MAX(1, a->frames);
      bool encoded = frame && encode_photo(frame, &jpeg_data, &n,
                                           avg > 30000   ? "58"
                                           : avg > 26500 ? "68"
                                                         : "78");
      if (!encoded) {
        m->error = "Video encoder stopped.";
        break;
      }
      m->encoded++;
    }
    if (!avi_pair(a, jpeg_data, n, pcm)) {
      m->error = "Video size limit reached.";
      break;
    }
    g_atomic_int_set(&m->frames, a->frames);
  }
done:
  g_atomic_int_set(&m->saving, 1);
  close_audio_pipe(&fd, &child);
  g_free(jpeg_data);
  explicit_bzero(pcm, sizeof pcm);
  cairo_surface_destroy(image);
  if (temp)
    cairo_surface_destroy(temp);
  if (m->boost && a->frames)
    adjust_movie_gain(a);
  int bytes = avi_finish(a);
  int rate = movie_rate(m->fast);
  m->save.seconds = MAX(1, (a->frames + rate / 2) / rate);
  if (a->data != MAP_FAILED)
    munmap(a->data, CLIP_LIMIT);
  g_free(a);
  if (bytes)
    m->save.saved = publish_capture(&m->save, bytes);
  g_atomic_int_set(&m->save.done, 1);
  return NULL;
}
static void start_clip(void) {
  if (movie) {
    message("Finishing the previous video…");
    return;
  }
  long memory = offline ? -1 : available_memory_kib();
  if (memory >= 0 && memory < (finishing ? 128 : 92) * 1024L) {
    message("Close another app to make room for video.");
    return;
  }
  if (mic_disabled) {
    message("Allow Microphone in Camera settings.");
    return;
  }
  if (locked || covered || panel || page != CAMERA || !cam.dev.buf)
    return;
#ifndef VELA_TEST_MEDIA
  if (offline)
    return;
#endif
  struct recording *m = g_new0(struct recording, 1);
  if (init_save(&m->save, true)) {
    m->turn = lens_rotation();
    m->boost = cam.boost;
    m->fast = cam.fast;
    m->width = cam.dev.w;
    m->height = cam.dev.h;
    m->save.image =
        cairo_image_surface_create(CAIRO_FORMAT_RGB24, cam.dev.w, cam.dev.h);
    if (!cairo_surface_status(m->save.image)) {
      m->flip = cam.lens && cam.mirror;
      m->zoom = cam.zoom;
      memory_poster(&m->save, cam.dev.buf, m->turn, m->flip, cam.zoom);
      // Seed the first picture even if the sensor stalls before the next frame.
      frame_copy(m->save.image, cam.dev.buf);
      m->fresh = true;
      g_mutex_init(&m->exchange);
      movie = m;
      m->save.thread = g_thread_try_new("vela-video", record_worker, m, NULL);
      if (m->save.thread) {
        cam.dev.before_reuse = offer_camera_frame;
        *notice = 0;
        dirty = true;
        return;
      }
      movie = NULL;
      g_mutex_clear(&m->exchange);
    }
  }
  drop_save(&m->save);
  g_free(m);
  message("Cannot start video.");
}
static bool poll_media_saves(bool wait) {
  bool pending = false, changed = false;
  if (!wait && movie && !finishing && g_atomic_int_get(&movie->save.ready)) {
    cam.dev.before_reuse = NULL;
    finishing = movie;
    movie = NULL;
    if (finishing->save.poster)
      remember_shot(&finishing->save, NULL, 0, false, 0);
    changed = dirty = true;
  }
  for (int i = 0; i < COUNT(stills) + 2; i++) {
    struct media_save *s = capture_at(i);
    if (!s)
      continue;
    if (!wait && !g_atomic_int_get(&s->done)) {
      pending = true;
      continue;
    }
    if (s->thread) {
      g_thread_join(s->thread);
      s->thread = NULL;
    }
    if (failed_capture(s) && !wait) {
      if (!s->reported) {
        message("Storage unavailable. Retry in Photos.");
        s->reported = true;
      }
      continue;
    }
    bool ok = s->saved;
    if (s->video) {
      struct recording *r = i == COUNT(stills) ? finishing : movie;
      if (r == movie)
        cam.dev.before_reuse = NULL;
      if (!ok)
        message(r->error ?: "No video saved. Check the microphone.");
      else if (r->error)
        message("Short clip saved.");
      drop_save(&r->save);
      g_mutex_clear(&r->exchange);
      if (r == movie)
        movie = NULL;
      else
        finishing = NULL;
      g_free(r);
    } else {
      if (!ok)
        message("Could not save photo.");
      else if (page == FREEFORM)
        message("Saved a copy to Photos.");
      drop_save(s);
      g_free(s);
      stills[i] = NULL;
    }
    changed = dirty = true;
  }
  if (changed && !wait && page == PHOTOS && photos.index < 0 && !locked &&
      !covered)
    library_refresh();
  return pending;
}
