// Immutable job inputs. Only this event loop publishes a decoded image or
// changes the current selection. A slow scan can never redraw an old album.
enum library_operation {
  LOOKUP_LIST,
  LOOKUP_THUMB,
  LOOKUP_FULL,
  LOOKUP_LATEST,
  CHANGE_FAV,
  CHANGE_TRASH,
  CHANGE_RESTORE
};
struct photo_work {
  GThread *thread;
  gint done;
  enum library_operation op;
  unsigned epoch;
  int index, album, count, fd;
  char *root, *path, *destination;
  struct media_file file, *files;
  cairo_surface_t *decoded;
  bool ok;
};
static struct photo_work *photo_reader, *photo_writer, *photo_fast;
static bool inline_library(void) {
#ifdef VELA_ASYNC_LIBRARY_TEST
  return false;
#else
  return offline;
#endif
}
static struct {
  struct media_file *all;
  int count;
  bool scan, latest;
  char root[512];
  struct cached_icon {
    struct media_file file;
    cairo_surface_t *image;
    unsigned touched;
  } cache[20];
  unsigned age;
} library_io;

static void release_library_cache(void) {
  g_free(library_io.all);
  for (int i = 0; i < COUNT(library_io.cache); i++)
    discard(&library_io.cache[i].image);
  library_io = (typeof(library_io)){0};
}
static void check_library_root(void) {
  const char *root = picture_dir() ?: "";
  if (strcmp(library_io.root, root)) {
    release_library_cache();
    discard(&cam.last);
    *cam.latest = 0;
    g_strlcpy(library_io.root, root, sizeof library_io.root);
  }
}
static void cache_thumbnail(struct media_file file, cairo_surface_t *image) {
  if (!image)
    return;
  struct cached_icon *slot = library_io.cache;
  for (int i = 0; i < COUNT(library_io.cache); i++) {
    struct cached_icon *c = library_io.cache + i;
    if (!strcmp(c->file.name, file.name)) {
      slot = c;
      break;
    }
    if (c->touched < slot->touched)
      slot = c;
  }
  cairo_surface_reference(image);
  discard(&slot->image);
  slot->file = file;
  slot->image = image;
  slot->touched = ++library_io.age;
}
static cairo_surface_t *thumbnail_for(struct media_file *file) {
  struct media_save *s = find_capture(file->name);
  if (s && s->poster) {
    if (g_atomic_int_get(&s->ready)) {
      file->bytes = s->bytes;
      file->seconds = s->seconds;
    }
    return cairo_surface_reference(s->poster);
  }
  for (int i = 0; i < COUNT(library_io.cache); ++i) {
    struct cached_icon *c = &library_io.cache[i];
    if (c->image && !strcmp(c->file.name, file->name) &&
        c->file.time == file->time &&
        (!c->file.bytes || !file->bytes || c->file.bytes == file->bytes)) {
      c->touched = ++library_io.age;
      if (!file->seconds)
        file->seconds = c->file.seconds;
      return cairo_surface_reference(c->image);
    }
  }
  return NULL;
}
static void set_latest(struct media_file f, cairo_surface_t *s) {
  if (!s)
    return;
  cairo_surface_reference(s);
  discard(&cam.last);
  cam.last = s;
  g_strlcpy(cam.latest, f.name, sizeof cam.latest);
  cam.latest_at = f.time;
  cam.latest_video = f.movie;
  if (page == CAMERA)
    dirty = true;
}
static struct media_file captured_item(struct media_save *s) {
  struct media_file f = {.time = s->created, .movie = s->video};
  g_strlcpy(f.name, s->name, sizeof f.name);
  if (g_atomic_int_get(&s->ready)) {
    f.bytes = s->bytes;
    f.seconds = s->seconds;
  }
  return f;
}
static void remember_shot(struct media_save *s, cairo_surface_t *image, int r,
                          bool flip, double zoom) {
  check_library_root();
  if (image)
    memory_poster(s, image, r, flip, zoom);
  struct media_file item = captured_item(s);
  if (page == CAMERA) {
    ++photos.epoch;
    library_io.scan = true;
  }
  library_io.latest = false;
  cache_thumbnail(item, s->poster);
  int i = 0;
  while (i < library_io.count && strcmp(library_io.all[i].name, item.name))
    ++i;
  if (i == library_io.count) {
    library_io.count = MIN(library_io.count + 1, 4101);
    library_io.all =
        g_renew(struct media_file, library_io.all, library_io.count);
    i = library_io.count - 1;
  }
  library_io.all[i] = item;
  qsort(library_io.all, library_io.count, sizeof item, by_recent);
  if (!cam.last || item.time > cam.latest_at ||
      (item.time == cam.latest_at && strcmp(item.name, cam.latest) >= 0))
    set_latest(item, s->poster);
}
static void merge_captures(struct media_file **items, int *count) {
  for (int i = 0; i < COUNT(stills) + 2; ++i) {
    struct media_save *s = capture_at(i);
    if (!s || !s->poster || (movie && s == &movie->save && recording_clip()))
      continue;
    int k = 0;
    while (k < *count && strcmp((*items)[k].name, s->name))
      ++k;
    if (k < *count)
      continue;
    *items = g_renew(struct media_file, *items, *count + 1);
    (*items)[(*count)++] = captured_item(s);
  }
  if (*count > 1)
    qsort(*items, *count, sizeof(struct media_file), by_recent);
}
static void replace_album(struct media_file *files, int count) {
  release_photos();
  g_free(photos.files);
  photos.files = files;
  photos.count = count;
  photos.index = -1;
  photos.offset = CLAMP(photos.offset, 0, MAX(0, count - 1));
  photos.cache_from = photos.offset;
  photos.loading = false;
  dirty = true;
}
static void open_picture(int index);
static void accept_list(struct photo_work *q) {
  if (q->album == 0) {
    merge_captures(&q->files, &q->count);
    g_free(library_io.all);
    library_io.count = q->count;
    library_io.all = g_memdup2(q->files, sizeof(struct media_file) * q->count);
    if (q->count) {
      cairo_surface_t *s = thumbnail_for(q->files);
      if (s) {
        set_latest(*q->files, s);
        cairo_surface_destroy(s);
      } else
        library_io.latest = true;
    } else {
      discard(&cam.last);
      *cam.latest = 0;
      cam.latest_at = 0;
      library_io.latest = false;
    }
  }
  if (page == PHOTOS && photos.index < 0 && q->album == photos.album) {
    replace_album(g_steal_pointer(&q->files), q->count);
    if (!q->count)
      photos.opening = false;
    if (photos.open_latest) {
      photos.open_latest = false;
      if (q->count)
        open_picture(0);
    }
  }
}
static void photo_change_file(struct photo_work *q) {
  g_mutex_lock(&media_writer);
  if (q->op == CHANGE_FAV) {
    q->ok = q->file.fav
                ? unlink(q->path) == 0
                : g_file_set_contents_full(q->path, "", 0,
                                           G_FILE_SET_CONTENTS_CONSISTENT, 0600,
                                           NULL);
  } else {
    char *dir = g_path_get_dirname(q->destination);
    q->ok = !g_mkdir_with_parents(dir, 0700) &&
            !renameat2(AT_FDCWD, q->path, AT_FDCWD, q->destination,
                       RENAME_NOREPLACE);
    g_free(dir);
  }
  g_mutex_unlock(&media_writer);
}
static gpointer photo_worker(gpointer arg) {
  struct photo_work *q = arg;
  if (q->op == LOOKUP_LIST) {
    q->files = read_library(q->root, q->album, &q->count);
  } else if (q->op >= CHANGE_FAV)
    photo_change_file(q);
  else {
    q->decoded = decode_picture(q->path, &q->file,
                                q->op == LOOKUP_FULL ? 1200 : 216, 0, q->fd);
    q->fd = -1;
  }
  g_atomic_int_set(&q->done, 1);
  return NULL;
}
static void free_photo_work(struct photo_work *q) {
  if (q->thread)
    g_thread_join(q->thread);
  if (q->fd >= 0)
    close(q->fd);
  discard(&q->decoded);
  g_free(q->root);
  g_free(q->path);
  g_free(q->destination);
  g_free(q->files);
  g_free(q);
}
static struct photo_work *new_photo_work(enum library_operation op, int album) {
  struct photo_work *q = g_new0(struct photo_work, 1);
  q->root = g_strdup(picture_dir());
  q->album = album;
  q->op = op;
  q->epoch = photos.epoch;
  q->fd = -1;
  return q;
}
static void complete_picture(struct photo_work *q) {
  if (q->op == LOOKUP_LIST) {
    accept_list(q);
    return;
  }
  if (q->op == LOOKUP_LATEST) {
    if (q->decoded) {
      cache_thumbnail(q->file, q->decoded);
      if (!cam.last || q->file.time > cam.latest_at ||
          (q->file.time == cam.latest_at &&
           strcmp(q->file.name, cam.latest) >= 0))
        set_latest(q->file, q->decoded);
    }
    return;
  }
  if (q->index < 0 || q->index >= photos.count ||
      strcmp(photos.files[q->index].name, q->file.name))
    return;
  struct media_file *f = photos.files + q->index;
  f->bytes = q->file.bytes;
  f->seconds = q->file.seconds;
  if (q->op == LOOKUP_FULL) {
    if (photos.index != q->index)
      return;
    photos.opening = false;
    if (q->decoded) {
      if (!photos.playing) {
        discard(&photos.image);
        photos.image = g_steal_pointer(&q->decoded);
        clamp_photo();
        media_frame = true;
      }
      if (photos.image) {
        photos.pixels_w = cairo_image_surface_get_width(photos.image);
        photos.pixels_h = cairo_image_surface_get_height(photos.image);
      }
    } else if (!find_capture(f->name))
      message("This format isn’t supported.");
  } else {
    int i = q->index - photos.offset;
    if (i < 0 || i >= 20 || photos.index >= 0)
      return;
    discard(&photos.thumb[i]);
    photos.thumb[i] = g_steal_pointer(&q->decoded);
    cache_thumbnail(*f, photos.thumb[i]);
    list_reload_item(&photos.scroll, q->index);
    if (!q->index && !q->album && photos.thumb[i])
      set_latest(*f, photos.thumb[i]);
  }
  dirty = true;
}
static bool launch_photo_job(struct photo_work *q) {
  if (!q->root) {
    free_photo_work(q);
    return false;
  }
  bool write = q->op >= CHANGE_FAV;
  if (!write && inline_library()) {
    photo_worker(q);
    complete_picture(q);
    free_photo_work(q);
    return true;
  }
  bool fast = q->op == LOOKUP_FULL && q->fd >= 0;
  q->thread = g_thread_try_new(write ? "vela-library-op" : "vela-library",
                               photo_worker, q, NULL);
  if (!q->thread) {
    free_photo_work(q);
    message("Photos is low on memory.");
    return false;
  }
  if (write)
    photo_writer = q;
  else if (fast)
    photo_fast = q;
  else
    photo_reader = q;
  return true;
}
static void load_picture(enum library_operation op, int index) {
  struct photo_work *q =
      new_photo_work(op, op == LOOKUP_LATEST ? 0 : photos.album);
  q->index = index;
  q->file = op == LOOKUP_LATEST ? library_io.all[0] : photos.files[index];
  q->path = picture_path(q->file.name, q->album == 2);
  q->fd = capture_fd(q->file.name);
  if (q->fd < 0 && find_capture(q->file.name)) {
    free_photo_work(q);
    return;
  }
  if (!q->path) {
    free_photo_work(q);
    photos.opening = false;
    return;
  }
  if (!launch_photo_job(q))
    photos.opening = false;
}
static cairo_surface_t *cached_thumbnail(int index) {
  int i = index - photos.offset;
  if (index < 0 || index >= photos.count || i < 0 || i >= 20)
    return NULL;
  cairo_surface_t *s = thumbnail_for(photos.files + index);
  if (!s && inline_library() && !photos.tried[i]) {
    photos.tried[i] = true;
    load_picture(LOOKUP_THUMB, index);
    s = g_steal_pointer(&photos.thumb[i]);
  }
  return s;
}
static void library_refresh(void) {
  check_library_root();
  if (!picture_dir()) {
    photos.loading = false;
    return;
  }
  if (inline_library()) {
    struct photo_work *q = new_photo_work(LOOKUP_LIST, photos.album);
    launch_photo_job(q);
    return;
  }
  library_io.scan = true;
  if (page == PHOTOS && photos.index < 0 && !photos.album) {
    int n = library_io.count;
    struct media_file *list =
        g_memdup2(library_io.all, n * sizeof(struct media_file));
    merge_captures(&list, &n);
    replace_album(list, n);
    photos.loading = true;
  }
}
static void warm_library(void) {
  ++photos.epoch;
  check_library_root();
  library_io.scan = true;
}
static void scan_photos(void) {
  ++photos.epoch;
  release_photos();
  g_clear_pointer(&photos.files, g_free);
  photos.count = 0;
  photos.index = -1;
  photos.loading = true;
  photos.immersive = photos.opening = photos.open_latest = false;
  library_refresh();
}
static void open_picture(int index) {
  if (index < 0 || index >= photos.count)
    return;
  ++photos.epoch;
  release_photos();
  photos.index = index;
  photos.zoom = 1;
  photos.pan_x = photos.pan_y = 0;
  photos.info = photos.playing = photos.loading = false;
  photos.immersive = false;
  photos.open_latest = false;
  photos.turn = photos.frame = 0;
  photos.opening = true;
  photos.pixels_w = photos.pixels_h = 0;
  photos.image = thumbnail_for(photos.files + index);
  media_frame = photos.image != NULL;
  if (inline_library())
    load_picture(LOOKUP_FULL, index);
  dirty = true;
}
static void complete_change(struct photo_work *q) {
  if (!q->ok) {
    message("Couldn’t update the library.");
    return;
  }
  if (q->op == CHANGE_FAV) {
    for (int i = 0; i < photos.count; i++)
      if (!strcmp(photos.files[i].name, q->file.name))
        photos.files[i].fav = !q->file.fav;
    for (int i = 0; i < library_io.count; i++)
      if (!strcmp(library_io.all[i].name, q->file.name))
        library_io.all[i].fav = !q->file.fav;
    dirty = true;
  } else {
    if (q->op == CHANGE_TRASH && !strcmp(cam.latest, q->file.name)) {
      discard(&cam.last);
      *cam.latest = 0;
      cam.latest_at = 0;
    }
    g_clear_pointer(&library_io.all, g_free);
    library_io.count = 0;
    message(q->op == CHANGE_RESTORE ? "Restored to Library." : "Moved to Bin.");
    if (page == PHOTOS && q->epoch == photos.epoch)
      scan_photos();
    else if (page == CAMERA)
      warm_library();
  }
}
static void photo_change(int id, struct media_file *f) {
  if (find_capture(f->name)) {
    message("Wait for the save to finish.");
    return;
  }
  if (photo_writer) {
    message("Finishing the previous change…");
    return;
  }
  struct photo_work *q = new_photo_work(id == PICTURE_FAV       ? CHANGE_FAV
                                        : id == PICTURE_RESTORE ? CHANGE_RESTORE
                                                                : CHANGE_TRASH,
                                        photos.album);
  q->file = *f;
  if (id == PICTURE_FAV)
    q->path = library_mark(q->root, f->name);
  else {
    pause_movie();
    q->path = picture_path(f->name, photos.album == 2);
    q->destination = picture_path(f->name, photos.album != 2);
  }
  if (inline_library()) {
    photo_worker(q);
    complete_change(q);
    free_photo_work(q);
  } else
    launch_photo_job(q);
}
static int library_tick(void) {
  if (photo_writer && g_atomic_int_get(&photo_writer->done)) {
    struct photo_work *done = g_steal_pointer(&photo_writer);
    complete_change(done);
    free_photo_work(done);
  }
  if (photo_reader && g_atomic_int_get(&photo_reader->done)) {
    struct photo_work *done = g_steal_pointer(&photo_reader);
    if (photos.epoch == done->epoch)
      complete_picture(done);
    free_photo_work(done);
  }
  if (photo_fast && g_atomic_int_get(&photo_fast->done)) {
    struct photo_work *done = g_steal_pointer(&photo_fast);
    if (photos.epoch == done->epoch)
      complete_picture(done);
    free_photo_work(done);
  }
  if (!inline_library() && !locked && !covered && !panel) {
    if (page == PHOTOS && photos.index >= 0 && photos.opening && !photo_fast) {
      // A stale filesystem read cannot hold a newly captured, sealed frame.
      if (!photo_reader || find_capture(photos.files[photos.index].name))
        load_picture(LOOKUP_FULL, photos.index);
    } else if (!photo_reader && (page == PHOTOS || page == CAMERA) &&
               library_io.scan) {
      library_io.scan = false;
      launch_photo_job(
          new_photo_work(LOOKUP_LIST, page == PHOTOS ? photos.album : 0));
    } else if (!photo_reader && page == CAMERA && library_io.latest &&
               library_io.count) {
      library_io.latest = false;
      load_picture(LOOKUP_LATEST, 0);
    } else if (!photo_reader && page == PHOTOS && photos.index < 0 &&
               !lists.physics.drag && !lists.physics.coast) {
      for (int i = 0; i < 20 && i + photos.offset < photos.count; i++)
        if (!photos.thumb[i] && !photos.tried[i]) {
          photos.tried[i] = true;
          photos.thumb[i] = cached_thumbnail(photos.offset + i);
          if (photos.thumb[i]) {
            list_reload_item(&photos.scroll, photos.offset + i);
            dirty = true;
            continue;
          }
          load_picture(LOOKUP_THUMB, photos.offset + i);
          break;
        }
    }
  }
  return photo_fast     ? 15
         : photo_reader ? (page == PHOTOS ? 28 : 160)
         : photo_writer ? 140
                        : 0;
}
static void library_shutdown(void) {
  if (photo_fast)
    free_photo_work(g_steal_pointer(&photo_fast));
  if (photo_writer)
    free_photo_work(g_steal_pointer(&photo_writer));
  if (photo_reader)
    free_photo_work(g_steal_pointer(&photo_reader));
  release_library_cache();
  discard(&cam.last);
}
