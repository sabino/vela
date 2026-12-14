#include "capture.h"
#include "clips.h"
static struct {
  struct camera dev;
  int lens, turn, zoom, timer;
  bool grid, mirror, video, active, waiting, boost, auto_rate, fast;
  int stamp;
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
static bool media_frame, media_layer;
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
// A quarter-turn without zoom is just a permutation of pixels. Work in
// small tiles to keep both the read and the write side in the A5 cache.
// Retain the destination for a recording instead of reallocating per frame.
static cairo_surface_t *camera_pixels(cairo_surface_t *src, int r, bool flip,
                                      int zoom, cairo_surface_t **scratch) {
  if (!r && !flip && !zoom)
    return src;
  int a = cairo_image_surface_get_width(src),
      b = cairo_image_surface_get_height(src);
  int w = r % 2 ? b : a, h = r % 2 ? a : b;
  if (!*scratch)
    *scratch = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
  cairo_surface_t *out = *scratch;
  if (cairo_surface_status(out) || cairo_surface_status(src))
    return NULL;
  if (zoom || cairo_image_surface_get_format(src) != CAIRO_FORMAT_RGB24) {
    cairo_t *cr = cairo_create(out);
    paint_crop(cr, src, 0, 0, w, h, r, flip, 1 << zoom, false);
    cairo_destroy(cr);
    return out;
  }
  cairo_surface_flush(src);
  cairo_surface_flush(out);
  const uint32_t *input = (uint32_t *)cairo_image_surface_get_data(src);
  uint32_t *dest = (uint32_t *)cairo_image_surface_get_data(out);
  int stride = cairo_image_surface_get_stride(src) / 4;
  int pitch = cairo_image_surface_get_stride(out) / 4;
  int first = 0, dx = 1, dy = stride;
  switch (r) {
  case 1:
    first = (b - 1) * stride;
    dx = -stride;
    dy = 1;
    break;
  case 2:
    first = (b - 1) * stride + a - 1;
    dx = -1;
    dy = -stride;
    break;
  case 3:
    first = a - 1;
    dx = stride;
    dy = -1;
    break;
  }
  if (flip) {
    first += (w - 1) * dx;
    dx = -dx;
  }
  for (int j = 0; j < h; j += 16)
    for (int i = 0; i < w; i += 16)
      for (int y = j; y < MIN(j + 16, h); ++y) {
        int offset = first + y * dy + i * dx;
        uint32_t *row = dest + y * pitch;
        for (int x = i; x < MIN(i + 16, w); ++x, offset += dx)
          row[x] = input[offset];
      }
  cairo_surface_mark_dirty(out);
  return out;
}
#include "playback.h"
#include "recorder.h"

#include "lens.h"
static void media_enter(int id) {
  if (id == CAMERA || id == MAGNIFIER) {
    *notice = 0;
    cam.grid = num(pref("camera-grid"), 0);
    cam.mirror = num(pref("camera-mirror"), 0);
    cam.boost = !num(pref("camera-raw-audio"), 0);
    cam.auto_rate = num(pref("camera-auto-rate"), 0);
    cam.fast = !low_power && num(pref("camera-fps"), CLIP_FPS) == CLIP_HIGH_FPS;
    cam.turn = 0;
    cam.video = false;
    cam.lens = 0;
    cam.zoom = id == MAGNIFIER ? 1 : 0;
    camera_begin();
  }
}
static void camera_shutter(void) {
  if (recording_clip()) {
    finish_clip();
    return;
  }
  if (!cam.dev.buf || !cam.dev.frames)
    return;
  if (cam.video) {
    start_clip();
    return;
  }
  if (save_photo(cam.dev.buf)) {
    cam.flash = ms() + 145;
    discard(&cam.last);
    cam.last = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 64, 64);
    cairo_t *cr = cairo_create(cam.last);
    paint_crop(cr, cam.dev.buf, 0, 0, 64, 64, lens_rotation(),
               cam.lens && cam.mirror, 1 << cam.zoom, true);
    cairo_destroy(cr);
    dirty = true;
  }
}
static void camera_pump(int64_t now) {
  if (!sensor_poll(now) || now < cam.at)
    return;
  int result = camera_read(&cam.dev);
  if (result < 0 || now > cam.deadline) {
    camera_end();
    message("Camera stopped. Tap Resume to reconnect.");
    return;
  }
  cam.waiting = !result && cam.dev.streaming;
  cam.at = now + (cam.waiting ? 0 : !result ? 12 : low_power ? 63 : 28);
  if (!result)
    return;
  cam.deadline = now + 4000;
  media_frame = true;
  int stamp = recording_clip()
                  ? g_atomic_int_get(&movie->frames) / movie_rate(movie->fast)
              : movie    ? -2
              : cam.snap ? 1 + (int)MAX(0, (cam.snap - now) / 1000)
                         : -1;
  if (cam.flash && now >= cam.flash) {
    cam.flash = 0;
    dirty = true;
  }
  if (stamp != cam.stamp || cam.dev.frames == 1) {
    if (!recording_clip() || cam.stamp < 0 || cam.dev.frames == 1)
      dirty = true;
    cam.stamp = stamp;
  }
  if (cam.snap && now >= cam.snap) {
    cam.snap = 0;
    camera_shutter();
    dirty = true;
  }
}
struct view_box {
  int x, y, w, h;
};
static struct view_box lens_area(void) {
  return H > W ? (struct view_box){0, 79, W, H - 253}
               : (struct view_box){14, 13, W - 160, H - 26};
}
static void clear_view_box(void) {
  cairo_set_operator(g, CAIRO_OPERATOR_CLEAR);
  cairo_paint(g);
  cairo_set_operator(g, CAIRO_OPERATOR_OVER);
}
static void counter_plate(int cx, int cy) {
  box(cx - 72, cy - 23, 144, 46, 23, 0xff3b30, .96);
  const int bars[] = {3, 7, 10, 5, 3};
  for (int i = 0; i < 5; ++i) {
    int bx = cx - 44 + i * 5;
    line(bx, cy - bars[i], bx, cy + bars[i], 2.75, WHITE, 1);
  }
}
static void camera_counter(int cx, int cy) {
  counter_plate(cx, cy);
  int seconds = g_atomic_int_get(&movie->frames) / movie_rate(movie->fast);
  txt(cx + 16, cy, 19, 660, WHITE, C, 84,
      fmt("%02d:%02d", seconds / 60, seconds % 60));
}
static void camera_view(void) {
  bool prev = fixed_art;
  fixed_art = true;
  bool ready = cam.dev.frames > 0, recording = recording_clip();
  bool tall = H > W;
  struct view_box area = lens_area();
  int x = area.x, y = area.y, w = area.w, h = area.h;
  int cx = tall ? W / 2 : W - 75, cy = tall ? H - 76 : H / 2;
  box(0, 0, W, H, 0, 0x000000, 1);
  box(x, y, w, h, 18, 0x151517, 1);
  cairo_save(g);
  path(x, y, w, h, 18);
  cairo_clip(g);
  if (ready && media_layer)
    clear_view_box();
  else if (ready)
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
    if (cam.video && left >= 240)
      button(VIDEO_RATE, left - 110, t, 100, 45, 0x2c2c2f,
             cam.fast ? 0xffd419 : WHITE, fmt("%d FPS", movie_rate(cam.fast)));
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
  if (recording && !media_layer)
    camera_counter(x + w / 2, y + 39);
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
  if (cam.video) {
    int bw = recording ? 164 : 286;
    box(x + w / 2 - bw / 2, y + h - 37, bw, 30, 15, 0x101014, .7);
    txt(x + w / 2, y + h - 22, 14, 520, WHITE, C, bw - 18,
        movie && !recording ? "Saving video…"
        : mic_disabled      ? "Allow Microphone in Settings"
        : recording         ? "Recording audio"
        : cam.fast          ? "Audio on   ·   30 fps   ·   28 MiB limit"
                            : "Audio on   ·   Up to 60 seconds");
  }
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
  pause_movie();
  media_frame = false;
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
    else if (file->movie) {
      struct avi_reader clip = {.fd = -1};
      if (avi_open(&clip, fd, st.st_size)) {
        s = avi_image(&clip, frame, edge);
        avi_close(&clip);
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
static void album_view(void) {
  if (photos.index >= 0 && photos.index < photos.count) {
    struct media_file *f = photos.files + photos.index;
    box(0, 0, W, H, 0, 0x000000, 1);
    if (photos.image && media_layer) {
      cairo_save(g);
      cairo_rectangle(g, 0, 66, W, H - 159);
      cairo_clip(g);
      clear_view_box();
      cairo_restore(g);
    } else if (photos.image)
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
      if (photos.playing)
        pause_movie();
      else
        start_movie();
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
  if (id == VIDEO_RATE && !recording_clip()) {
    if (low_power) {
      message("Low Power Mode records at 15 fps.");
      return;
    }
    if (store("camera-fps", cam.fast ? "15" : "30"))
      cam.fast = !cam.fast;
    return;
  }
  if (id == CAMERA_PERMISSION) {
    flip_switch("camera-disabled", num(pref("camera-disabled"), 0));
    return;
  }
  if (id == CAMERA_AUTO_RATE || id == CAMERA_BOOST) {
    const char *name =
        id == CAMERA_AUTO_RATE ? "camera-auto-rate" : "camera-raw-audio";
    flip_switch(name, num(pref(name), 0));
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
    else if (cam.timer && !recording_clip())
      cam.snap = ms() + 1000 * cam.timer;
    else
      camera_shutter();
  }
}
