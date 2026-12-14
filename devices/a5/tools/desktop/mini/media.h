#include "capture.h"
#include "clips.h"
static struct {
  struct camera dev;
  int lens, turn, zoom, timer;
  bool grid, mirror, video, active;
  int64_t at, deadline, snap, flash;
  cairo_surface_t *last;
} cam = {.dev = {.fd = -1}};
struct media_file {
  char name[230];
  time_t time;
  bool movie, fav;
};
static struct {
  int count, offset, index, album, turn, frame;
  bool zoom, info, playing;
  int64_t next;
  struct media_file *files;
  cairo_surface_t *image, *thumb[20];
  int cache_from;
} photos = {.index = -1, .cache_from = -1};
static const char *picture_dir(void) {
  if (offline)
    return getenv("VELA_DEMO_PHOTOS");
  return "/root/Pictures";
}
static char *picture_path(const char *name, bool trash) {
  const char *d = picture_dir();
  if (!d || !*d || !name || strchr(name, '/') || *name == '.')
    return NULL;
  return g_build_filename(d, trash ? ".Recently Deleted" : "", name, NULL);
}
static bool picture_storage(void) {
  const char *root = picture_dir();
  struct statvfs fs;
  if (!root || !*root || g_mkdir_with_parents(root, 0700) ||
      statvfs(root, &fs) ||
      (uint64_t)fs.f_bavail * fs.f_frsize < 12 * 1024 * 1024) {
    message("Storage unavailable. Check free space.");
    return false;
  }
  return true;
}
static int open_media(char *file, size_t len, bool video) {
  if (!picture_storage())
    return -1;
  GDateTime *t = g_date_time_new_now_local();
  char *name = g_date_time_format(t, "%Y%m%d-%H%M%S-%f");
  snprintf(file, len, "%s/IMG_%s.%s", picture_dir(), name,
           video ? "avi" : "jpg");
  g_free(name);
  g_date_time_unref(t);
  return open(file, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
}
static bool save_photo(cairo_surface_t *s) {
  char file[640], *data = NULL;
  gsize len = 0;
  if (!encode_photo(s, &data, &len, "92")) {
    message("JPEG encoder unavailable.");
    return false;
  }
  int fd = open_media(file, sizeof file, false);
  bool ok = fd >= 0 && write(fd, data, len) == (ssize_t)len && !fsync(fd);
  if (fd >= 0) {
    close(fd);
    if (!ok)
      unlink(file);
  }
  g_free(data);
  if (!ok)
    message("Photo not saved. Check free space.");
  return ok;
}
static void camera_end(void) {
  if (movie.fd >= 0)
    finish_clip();
  camera_close(&cam.dev);
  cam.active = false;
  cam.snap = cam.at = cam.flash = 0;
}
static void camera_begin(void) {
  camera_end();
  if (offline || locked || covered)
    return;
  if (num(pref("camera-disabled"), 0)) {
    message("Allow Camera in Privacy & Security.");
    return;
  }
  if (!camera_open(&cam.dev, cam.lens, 640, 480)) {
    message("Camera unavailable. Close other camera apps.");
    return;
  }
  cam.at = ms();
  cam.deadline = cam.at + 6000;
  cam.active = true;
}
static void media_enter(int id) {
  if (id == CAMERA || id == MAGNIFIER) {
    cam.grid = num(pref("camera-grid"), 0);
    cam.mirror = num(pref("camera-mirror"), 0);
    cam.turn = 0;
    cam.video = false;
    cam.lens = 0;
    cam.zoom = id == MAGNIFIER ? 1 : 0;
    camera_begin();
  }
}
static void paint_crop(cairo_t *cr, cairo_surface_t *s, double x, double y,
                       double w, double h, int rotate, bool flip, double mag,
                       bool cover) {
  if (!s)
    return;
  int sw = cairo_image_surface_get_width(s),
      sh = cairo_image_surface_get_height(s);
  if (!sw || !sh)
    return;
  double sx = w / (rotate % 2 ? sh : sw), sy = h / (rotate % 2 ? sw : sh),
         zoom = mag * (cover ? MAX(sx, sy) : MIN(sx, sy));
  cairo_save(cr);
  cairo_rectangle(cr, x, y, w, h);
  cairo_clip(cr);
  cairo_translate(cr, x + w / 2, y + h / 2);
  cairo_scale(cr, flip ? -zoom : zoom, zoom);
  cairo_rotate(cr, rotate * M_PI_2);
  cairo_set_source_surface(cr, s, -sw * .5, -sh * .5);
  cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
  cairo_paint(cr);
  cairo_restore(cr);
}
static int lens_rotation(void) { return (cam.turn + (H > W ? 1 : 0)) % 4; }
static cairo_surface_t *capture_image(void) {
  int r = lens_rotation();
  int w = r % 2 ? cam.dev.h : cam.dev.w, h = r % 2 ? cam.dev.w : cam.dev.h;
  if (!r && !cam.zoom && !(cam.lens && cam.mirror))
    return cairo_surface_reference(cam.dev.buf);
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
  cairo_t *cr = cairo_create(s);
  paint_crop(cr, cam.dev.buf, 0, 0, w, h, r, cam.lens && cam.mirror,
             1 << cam.zoom, false);
  cairo_destroy(cr);
  return s;
}
static void camera_shutter(void) {
  if (movie.fd >= 0) {
    finish_clip();
    return;
  }
  if (!cam.dev.buf || !cam.dev.frames)
    return;
  cairo_surface_t *s = capture_image();
  if (cam.video) {
    int fd = open_media(movie.path, sizeof movie.path, true);
    if (fd >= 0) {
      movie.fd = fd;
      movie.count = movie.used = 0;
      movie.first = ms();
      movie.w = cairo_image_surface_get_width(s);
      movie.h = cairo_image_surface_get_height(s);
      if (lseek(fd, 224, SEEK_SET) < 0)
        finish_clip();
      else
        clip_frame(s);
    } else
      message("Could not start video.");
  } else if (save_photo(s)) {
    cam.flash = ms() + 145;
    discard(&cam.last);
    cam.last = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 64, 64);
    cairo_t *cr = cairo_create(cam.last);
    paint_crop(cr, s, 0, 0, 64, 64, 0, false, 1, true);
    cairo_destroy(cr);
    dirty = true;
  }
  cairo_surface_destroy(s);
}
static void camera_pump(int64_t now) {
  if (!cam.active || now < cam.at)
    return;
  if (locked || covered || panel || (page != CAMERA && page != MAGNIFIER)) {
    camera_end();
    return;
  }
  int result = camera_read(&cam.dev);
  if (result < 0 || now > cam.deadline) {
    camera_end();
    message("Camera stopped. Tap Resume to reconnect.");
    return;
  }
  cam.at = now + (result ? low_power ? 130 : 67 : 25);
  if (!result)
    return;
  cam.deadline = now + 4000;
  if (movie.fd >= 0) {
    cairo_surface_t *s = capture_image();
    clip_frame(s);
    cairo_surface_destroy(s);
  }
  if (cam.snap && now >= cam.snap) {
    cam.snap = 0;
    camera_shutter();
  }
  dirty = true;
}
static void camera_view(void) {
  bool prev = fixed_art;
  fixed_art = true;
  bool ready = cam.dev.frames > 0, recording = movie.fd >= 0;
  bool tall = H > W;
  int x = tall ? 0 : 14, y = tall ? 79 : 13, w = tall ? W : W - 160,
      h = tall ? H - 253 : H - 26;
  int cx = tall ? W / 2 : W - 75, cy = tall ? H - 76 : H / 2;
  box(0, 0, W, H, 0, 0x000000, 1);
  box(x, y, w, h, 18, 0x151517, 1);
  cairo_save(g);
  path(x, y, w, h, 18);
  cairo_clip(g);
  if (ready)
    paint_crop(g, cam.dev.buf, x, y, w, h, lens_rotation(), cam.lens,
               1 << cam.zoom, false);
  if (cam.grid && ready)
    for (int i = 1; i <= 2; i++) {
      line(x + w * i / 3, y, x + w * i / 3, y + h, 1, WHITE, .39);
      line(x, y + h * i / 3, x + w, y + h * i / 3, 1, WHITE, .39);
    }
  if (cam.flash > ms())
    box(x, y, w, h, 0, WHITE, .75);
  cairo_restore(g);
  if (!ready) {
    txt(x + w / 2, y + h / 2 - 35, 27, 620, WHITE, C, w - 64,
        offline      ? "Camera preview"
        : cam.active ? "Starting camera…"
                     : "Camera paused");
    if (!cam.active)
      button(CAM_START, x + w / 2 - 83, y + h / 2 + 8, 166, 50, 0x343438, WHITE,
             offline ? "Use on iPad" : "Resume");
  }
  if (!recording) {
    int t = tall ? 15 : 28;
    button(HOME, 27, t, 93, 45, 0x2c2c2f, WHITE, "Done");
    int left = tall ? W - 365 : W - 517;
    button(GRID_LINES, left, t, 90, 45, 0x2c2c2f, cam.grid ? 0xffd419 : WHITE,
           "Grid");
    button(ROTATE_LENS, left + 99, t, 105, 45, 0x2c2c2f, WHITE, "Rotate");
    button(TIMER_MODE, left + 214, t, 119, 45, 0x2c2c2f,
           cam.timer ? 0xffd419 : WHITE,
           cam.timer ? fmt("Timer  %ds", cam.timer) : "Timer off");
  }
  if (cam.snap)
    txt(x + w / 2, y + h / 2, 106, 600, WHITE, C, w - 30,
        fmt("%d", (int)MAX(1, (cam.snap - ms() + 999) / 1000)));
  if (recording) {
    box(x + w / 2 - 72, y + 16, 144, 46, 23, 0xff3b30, .96);
    txt(x + w / 2, y + 39, 19, 660, WHITE, C, 124,
        fmt("00:%02d", (int)((ms() - movie.first) / 1000)));
  }
  int top = y + h - 68;
  dot(x + w / 2, top, 23, 0x121214, .72);
  txt(x + w / 2, top, 17, 690, 0xffd417, C, 46, fmt("%d×", 1 << cam.zoom));
  hit(ZOOM, x + w / 2 - 26, top - 26, 52, 52);
  if (!recording && page == CAMERA) {
    int mx = tall ? W / 2 : cx, my = tall ? H - 148 : cy - 98;
    if (tall) {
      txt(mx - 54, my, 15, 640, cam.video ? WHITE : 0xffd423, C, 96, "PHOTO");
      hit(PHOTO_MODE, mx - 105, my - 23, 102, 46);
      txt(mx + 54, my, 15, 640, cam.video ? 0xffd423 : WHITE, C, 96, "VIDEO");
      hit(VIDEO_MODE, mx + 3, my - 23, 102, 46);
    } else {
      txt(mx, my, 15, 640, cam.video ? WHITE : 0xffd423, C, 119, "PHOTO");
      hit(PHOTO_MODE, mx - 57, my - 22, 114, 44);
      txt(mx, my - 52, 15, 640, cam.video ? 0xffd423 : WHITE, C, 119, "VIDEO");
      hit(VIDEO_MODE, mx - 57, my - 74, 114, 44);
    }
  }
  if (cam.video)
    txt(x + w / 2, y + h - 22, 14, 520, WHITE, C, w - 40,
        "Silent video  ·  Up to 60 seconds");
  if (recording)
    box(cx - 16, cy - 16, 32, 32, 7, 0xff3b30, 1);
  else
    dot(cx, cy, 34, cam.video ? 0xff3b30 : WHITE, ready ? 1 : .35);
  ring(cx, cy, 40, 4, 1, WHITE, .96);
  if (ready)
    hit(SHUTTER, cx - 47, cy - 47, 94, 94);
  if (!recording) {
    int bx = tall ? W - 70 : cx, by = tall ? cy : H - 69;
    dot(bx, by, 30, 0x2c2c2e, 1);
    for (int j = 0; j < 2; j++) {
      int sign = j ? -1 : 1;
      cairo_new_sub_path(g);
      cairo_arc(g, bx, by, 13, j * M_PI + .23, j * M_PI + 2.75);
      src(WHITE, 1);
      cairo_set_line_width(g, 2.5);
      cairo_stroke(g);
      line(bx - 12 * sign, by + 5 * sign, bx - 4 * sign, by + 7 * sign, 2.3,
           WHITE, 1);
      line(bx - 12 * sign, by + 5 * sign, bx - 15 * sign, by + 12 * sign, 2.3,
           WHITE, 1);
    }
    hit(LENS, bx - 34, by - 34, 68, 68);
    int ax = tall ? 66 : cx, ay = tall ? cy : 77;
    if (cam.last) {
      cairo_save(g);
      path(ax - 28, ay - 28, 56, 56, 11);
      cairo_clip(g);
      paint_crop(g, cam.last, ax - 28, ay - 28, 56, 56, 0, false, 1, true);
      cairo_restore(g);
    } else
      icon(PHOTOS, ax, ay, 53);
    hit(VIEW_PHOTOS, ax - 33, ay - 33, 66, 66);
  }
  fixed_art = prev;
}

static int by_recent(const void *aa, const void *bb) {
  const struct media_file *a = aa, *b = bb;
  return a->time < b->time   ? 1
         : a->time > b->time ? -1
                             : strcmp(b->name, a->name);
}
static void release_photos(void) {
  discard(&photos.image);
  for (int j = 0; j < COUNT(photos.thumb); j++)
    discard(&photos.thumb[j]);
  photos.playing = false;
  photos.cache_from = -1;
}
static void leave_media(void) {
  camera_end();
  discard(&cam.last);
  release_photos();
  g_clear_pointer(&photos.files, g_free);
  photos.count = 0;
}
static char *mark_path(const char *name) {
  char *hash = g_compute_checksum_for_string(G_CHECKSUM_SHA256, name, -1);
  char *p = g_strconcat(picture_dir(), "/.favorite-", hash, NULL);
  g_free(hash);
  return p;
}
static void scan_photos(void) {
  release_photos();
  g_clear_pointer(&photos.files, g_free);
  photos.count = 0;
  photos.index = -1;
  const char *root = picture_dir();
  if (!root)
    return;
  char *dir = g_build_filename(
      root, photos.album == 2 ? ".Recently Deleted" : "", NULL);
  int fd = open(dir, O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);
  g_free(dir);
  if (fd < 0)
    return;
  DIR *d = fdopendir(fd);
  if (!d) {
    close(fd);
    return;
  }
  GArray *a = g_array_new(FALSE, FALSE, sizeof(struct media_file));
  struct dirent *de;
  while ((de = readdir(d)) && a->len < 4096) {
    struct media_file f = {0};
    const char *s = de->d_name, *ext = strrchr(s, '.');
    if (!ext || *s == '.' || strlen(s) >= sizeof f.name ||
        !g_utf8_validate(s, -1, NULL))
      continue;
    f.movie = !g_ascii_strcasecmp(ext, ".avi");
    if (!f.movie && g_ascii_strcasecmp(ext, ".jpg") &&
        g_ascii_strcasecmp(ext, ".jpeg") && g_ascii_strcasecmp(ext, ".png"))
      continue;
    struct stat st;
    if (fstatat(fd, s, &st, AT_SYMLINK_NOFOLLOW) || !S_ISREG(st.st_mode) ||
        st.st_size <= 0 || st.st_size > (f.movie ? 105 : 32) * 1024 * 1024)
      continue;
    f.time = st.st_mtime;
    g_strlcpy(f.name, s, sizeof f.name);
    char *path = mark_path(s);
    f.fav = !access(path, F_OK);
    g_free(path);
    if (photos.album != 1 || f.fav)
      g_array_append_val(a, f);
  }
  closedir(d);
  g_array_sort(a, by_recent);
  photos.count = a->len;
  photos.files = (struct media_file *)g_array_free(a, FALSE);
  photos.offset = CLAMP(photos.offset, 0, MAX(0, (photos.count - 1) / 20 * 20));
}
#ifndef FAST_PHOTOS
static cairo_surface_t *read_pixbuf(const char *path, int edge) {
  if (!photo_codec())
    return NULL;
  void *pb = codecs.load(path, edge, edge, true, NULL);
  if (!pb)
    return NULL;
  void *rotated = codecs.orient(pb);
  g_object_unref(pb);
  if (!rotated)
    return NULL;
  int w = codecs.width(rotated), h = codecs.height(rotated),
      ch = codecs.channels(rotated), pitch = codecs.stride(rotated);
  unsigned char *pixels = codecs.pixels(rotated);
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
  if (!cairo_surface_status(s) && ch >= 3) {
    for (int y = 0; y < h; y++) {
      unsigned char *src = pixels + pitch * y;
      uint32_t *row = (uint32_t *)(cairo_image_surface_get_data(s) +
                                   y * cairo_image_surface_get_stride(s));
      for (int x = 0; x < w; x++, src += ch)
        row[x] = src[0] << 16 | src[1] << 8 | src[2];
    }
    cairo_surface_mark_dirty(s);
  }
  g_object_unref(rotated);
  return s;
}
#endif
static cairo_surface_t *read_photo(int index, int edge, int frame) {
  if (index < 0 || index >= photos.count)
    return NULL;
  struct media_file *file = &photos.files[index];
  char *path = picture_path(file->name, photos.album == 2);
  if (!path)
    return NULL;
  cairo_surface_t *s = NULL;
  int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  struct stat st;
  if (fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 32 &&
      st.st_size <= 105 * 1024 * 1024) {
    uint8_t head[224];
    ssize_t n = pread(fd, head, sizeof head, 0);
    if (n >= 24 && !memcmp(head, "\x89PNG", 4) && head[16] == 0 &&
        head[17] == 0 && head[20] == 0 && head[21] == 0 && head[18] < 16 &&
        head[22] < 16 &&
        ((head[18] * 256 + head[19]) * (head[22] * 256 + head[23]) <=
         5500000)) {
      cairo_surface_t *img = cairo_image_surface_create_from_png(path);
      if (!cairo_surface_status(img)) {
        int w = cairo_image_surface_get_width(img),
            h = cairo_image_surface_get_height(img);
        double scale = MIN(1., (double)edge / MAX(w, h));
        s = cairo_image_surface_create(CAIRO_FORMAT_RGB24,
                                       MAX(1, (int)(w * scale)),
                                       MAX(1, (int)(h * scale)));
        cairo_t *cr = cairo_create(s);
        cairo_scale(cr, scale, scale);
        cairo_set_source_surface(cr, img, 0, 0);
        cairo_paint(cr);
        cairo_destroy(cr);
      }
      cairo_surface_destroy(img);
    }
#ifdef FAST_PHOTOS
    else if (file->movie && n == 224 && !memcmp(head, "RIFF", 4) &&
             !memcmp(head + 108, "vidsMJPG", 8)) {
      uint32_t frames = unpack32(head + 48);
      if (frames > 0 && frames <= CLIP_FRAMES && frame >= 0 &&
          (unsigned)frame < frames) {
        off_t pos = st.st_size - 16 * frames + 16 * frame;
        uint8_t item[16];
        if (pread(fd, item, 16, pos) == 16 && !memcmp(item, "00dc", 4)) {
          off_t offset = 228 + (off_t)unpack32(item + 8);
          uint32_t size = unpack32(item + 12);
          if (size > 0 && size <= 4 * 1024 * 1024 &&
              offset + size <= st.st_size) {
            uint8_t *bytes = g_malloc(size);
            if (pread(fd, bytes, size, offset) == (ssize_t)size)
              s = load_jpeg(bytes, size, edge);
            g_free(bytes);
            if (frame >= 0 && photos.playing)
              photos.next = ms() + CLAMP(unpack32(head + 32) / 1000, 33, 1000);
          }
        }
      }
    } else if (st.st_size < 32 * 1024 * 1024 && n > 2 && head[0] == 0xff &&
               head[1] == 0xd8) {
      GMappedFile *map = g_mapped_file_new_from_fd(fd, FALSE, NULL);
      if (map) {
        s = load_jpeg(g_mapped_file_get_contents(map),
                      g_mapped_file_get_length(map), edge);
        g_mapped_file_unref(map);
      }
    }
#else
    else if (!file->movie)
      s = read_pixbuf(path, edge);
#endif
  }
  if (fd >= 0)
    close(fd);
  g_free(path);
  return s;
}
static void open_picture(int index) {
  if (index < 0 || index >= photos.count)
    return;
  release_photos();
  photos.index = index;
  photos.zoom = photos.info = false;
  photos.turn = photos.frame = 0;
  photos.image = read_photo(index, 1200, 0);
  if (!photos.image)
    message("This file format isn’t supported.");
}
static void movie_pump(int64_t now) {
  if (!photos.playing || now < photos.next)
    return;
  if (locked || covered || page != PHOTOS || panel) {
    photos.playing = false;
    return;
  }
  cairo_surface_t *f = read_photo(photos.index, 1200, ++photos.frame);
  if (!f) {
    photos.playing = false;
    photos.frame = 0;
  } else {
    discard(&photos.image);
    photos.image = f;
  }
  dirty = true;
}
static void album_view(void) {
  if (photos.index >= 0 && photos.index < photos.count) {
    struct media_file *f = photos.files + photos.index;
    box(0, 0, W, H, 0, 0x000000, 1);
    if (photos.image)
      paint_crop(g, photos.image, 0, 66, W, H - 159, photos.turn, false,
                 photos.zoom ? 2 : 1, false);
    button(PICTURE_BACK, 22, 13, 107, 46, 0x232327, WHITE, "‹  Photos");
    char t[80];
    struct tm dt;
    localtime_r(&f->time, &dt);
    strftime(t, sizeof t, "%b %e, %Y   ·   %H:%M", &dt);
    txt(W / 2, 37, 17, 600, WHITE, C, W - 347, photos.info ? f->name : t);
    button(PICTURE_INFO, W - 116, 13, 94, 46, 0x242428, WHITE, "Info");
    int y = H - 73;
    if (photos.index)
      button(PICTURE_PREV, 23, y, 60, 48, 0x2c2c2e, WHITE, "‹");
    if (photos.index + 1 < photos.count)
      button(PICTURE_NEXT, W - 83, y, 60, 48, 0x2c2c2e, WHITE, "›");
    int left = W / 2 - 265;
    if (photos.album != 2)
      button(PICTURE_FAV, left, y, 135, 48, 0x242427, f->fav ? 0xff5670 : WHITE,
             f->fav ? "♥  Favorite" : "♡  Favorite");
    button(PICTURE_ROTATE, left + 144, y, 107, 48, 0x242427, WHITE, "Rotate");
    button(f->movie ? PICTURE_PLAY : PICTURE_ZOOM, left + 260, y, 116, 48,
           0x242427, WHITE,
           f->movie      ? (photos.playing ? "Pause" : "Play")
           : photos.zoom ? "Fit"
                         : "Zoom");
    button(photos.album == 2 ? PICTURE_RESTORE : PICTURE_TRASH, left + 386, y,
           145, 48, 0x242427, photos.album == 2 ? WHITE : 0xff737b,
           photos.album == 2 ? "Restore" : "Move to Bin");
    return;
  }
  header("", WHITE, INK);
  txt(36, 110, 35, 730, INK, L, W - 370, "Photos");
  button(CAMERA, W - 150, 15, 126, 48, chat_fill(), BLUE, "Camera");
  const char *tabs[] = {"Library", "Favorites", "Bin"};
  for (int j = 0; j < 3; j++)
    segment(LIBRARY_ALL + j, W - 352 + j * 107, 89, 107, tabs[j],
            photos.album == j);
  if (!photos.count) {
    icon(PHOTOS, W / 2, H * .43, 91);
    txt(W / 2, H * .43 + 89, 25, 660, INK, C, W - 60,
        photos.album == 0   ? "No photos or videos"
        : photos.album == 1 ? "No favorites yet"
                            : "The bin is empty");
    if (photos.album == 0)
      button(CAMERA, W / 2 - 103, H * .43 + 135, 206, 54, BLUE, WHITE,
             "Open Camera");
    else
      txt(W / 2, H * .43 + 136, 17, 480, MUTED, C, W - 80,
          photos.album == 1
              ? "Mark a photo as a favorite to see it here."
              : "Photos you remove from this iPad can be restored here.");
    return;
  }
  if (photos.cache_from != photos.offset) {
    release_photos();
    photos.cache_from = photos.offset;
  }
  int cols = H > W ? 4 : 5, rows = 20 / cols;
  double dx = (W - 40.) / cols, dy = (H - 255.) / rows;
  for (int i = 0; i < 20 && photos.offset + i < photos.count; i++) {
    int index = photos.offset + i;
    if (!photos.thumb[i])
      photos.thumb[i] = read_photo(index, 206, 0);
    double x = 21 + i % cols * dx, y = 161 + i / cols * dy;
    box(x, y, dx - 3, dy - 3, 5, chat_fill(), 1);
    if (photos.thumb[i]) {
      cairo_save(g);
      path(x, y, dx - 3, dy - 3, 5);
      cairo_clip(g);
      paint_crop(g, photos.thumb[i], x, y, dx - 3, dy - 3, 0, false, 1, true);
      cairo_restore(g);
    } else
      txt(x + dx / 2, y + dy / 2, 14, 510, MUTED, C, dx - 15, "Unsupported");
    if (photos.files[index].fav)
      txt(x + 20, y + dy - 24, 21, 660, WHITE, C, 35, "♥");
    if (photos.files[index].movie)
      txt(x + dx - 21, y + dy - 24, 21, 660, WHITE, C, 35, "▶");
    hit(PICTURE_ITEM + i, x, y, dx - 3, dy - 3);
  }
  if (photos.offset)
    button(PICTURE_PREV, 29, H - 79, 121, 48, chat_fill(), BLUE, "Previous");
  if (photos.offset + 20 < photos.count)
    button(PICTURE_NEXT, W - 150, H - 79, 121, 48, chat_fill(), BLUE, "Next");
  txt(W / 2, H - 55, 16, 540, MUTED, C, W - 340,
      fmt("%d %s", photos.count, photos.count == 1 ? "item" : "items"));
}
static void media_action(int id) {
  if (id >= PICTURE_ITEM && id < PICTURE_ITEM + 20 && page == PHOTOS) {
    open_picture(photos.offset + id - PICTURE_ITEM);
    return;
  }
  if (id >= LIBRARY_ALL && id <= LIBRARY_TRASH) {
    photos.album = id - LIBRARY_ALL;
    photos.offset = 0;
    scan_photos();
    return;
  }
  if (id == PICTURE_BACK) {
    photos.offset = MAX(0, photos.index / 20 * 20);
    scan_photos();
    return;
  }
  if (id == PICTURE_NEXT || id == PICTURE_PREV) {
    int step = id == PICTURE_NEXT ? 1 : -1;
    if (photos.index >= 0)
      open_picture(photos.index + step);
    else if (photos.offset + step * 20 >= 0 &&
             photos.offset + step * 20 < photos.count)
      photos.offset += step * 20;
    return;
  }
  if (photos.index >= 0 && photos.index < photos.count && page == PHOTOS) {
    struct media_file *f = photos.files + photos.index;
    if (id == PICTURE_FAV) {
      char *p = mark_path(f->name);
      if (f->fav ? !unlink(p) : g_file_set_contents(p, "", 0, NULL))
        f->fav = !f->fav;
      else
        message("Could not change favorite.");
      g_free(p);
    }
    if (id == PICTURE_INFO)
      photos.info = !photos.info;
    if (id == PICTURE_ROTATE)
      photos.turn = (photos.turn + 1) % 4;
    if (id == PICTURE_ZOOM)
      photos.zoom = !photos.zoom;
    if (id == PICTURE_PLAY && f->movie) {
      photos.playing = !photos.playing;
      photos.next = ms();
    }
    if (id == PICTURE_TRASH || id == PICTURE_RESTORE) {
      bool restore = id == PICTURE_RESTORE;
      char *src = picture_path(f->name, restore),
           *dst = picture_path(f->name, !restore);
      char *dir = g_path_get_dirname(dst);
      if (g_mkdir_with_parents(dir, 0700) ||
          renameat2(AT_FDCWD, src, AT_FDCWD, dst, RENAME_NOREPLACE))
        message("Could not move this photo.");
      else {
        message(restore ? "Restored to Library." : "Moved to Bin.");
        scan_photos();
      }
      g_free(src);
      g_free(dst);
      g_free(dir);
    }
    return;
  }
  if (id == CAMERA_PERMISSION) {
    flip_switch("camera-disabled", num(pref("camera-disabled"), 0));
    return;
  }
  if (id == CAMERA_MIRROR) {
    flip_switch("camera-mirror", num(pref("camera-mirror"), 0));
    return;
  }
  if (id == GRID_LINES) {
    cam.grid = !num(pref("camera-grid"), 0);
    store("camera-grid", cam.grid ? "1" : "0");
    return;
  }
  if (id == CAM_START)
    camera_begin();
  if (id == LENS) {
    cam.lens = !cam.lens;
    camera_begin();
  }
  if (id == ROTATE_LENS)
    cam.turn = (cam.turn + 1) % 4;
  if (id == ZOOM)
    cam.zoom = (cam.zoom + 1) % (page == MAGNIFIER ? 4 : 3);
  if (id == TIMER_MODE) {
    cam.timer = cam.timer == 0 ? 3 : cam.timer == 3 ? 10 : 0;
    cam.snap = 0;
  }
  if (id == VIDEO_MODE || id == PHOTO_MODE) {
    cam.video = id == VIDEO_MODE;
    cam.snap = 0;
  }
  if (id == VIEW_PHOTOS)
    action(PHOTOS);
  if (id == SHUTTER) {
    if (cam.snap)
      cam.snap = 0;
    else if (cam.timer && movie.fd < 0)
      cam.snap = ms() + 1000 * cam.timer;
    else
      camera_shutter();
  }
}
