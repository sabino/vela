#include "capture.h"
#include "clips.h"
static struct {
  struct camera dev;
  int lens, turn, timer;
  double zoom; // log2 of the sensor crop, shared with the encoder
  bool grid, mirror, video, active, waiting, boost, auto_rate, fast;
  int stamp;
  int64_t at, deadline, snap, flash;
  cairo_surface_t *last;
  char latest[230];
  time_t latest_at;
  bool latest_video;
} cam = {.dev = {.fd = -1}};
struct media_file {
  char name[230];
  time_t time;
  bool movie, fav;
  int seconds;
  uint64_t bytes;
};
static struct {
  int count, offset, scroll, index, album, turn, frame;
  bool info, playing, immersive, opening, loading, from_camera, open_latest;
  double zoom, pan_x, pan_y; // fit-relative; offsets in display points
  int duration, pixels_w, pixels_h;
  uint64_t size;
  unsigned epoch;
  bool tried[20];
  int64_t next;
  struct media_file *files;
  cairo_surface_t *image, *thumb[20];
  int cache_from;
} photos = {.index = -1, .cache_from = -1, .zoom = 1};
// Panning a resident photo or changing the crop only changes the GPU quad.
static bool media_frame, media_layer, media_transform;
static void clamp_photo(void) {
  if (!photos.image || photos.zoom <= 1) {
    photos.pan_x = photos.pan_y = 0;
    return;
  }
  double w = cairo_image_surface_get_width(photos.image);
  double h = cairo_image_surface_get_height(photos.image);
  if (photos.turn & 1) {
    double tmp = w;
    w = h;
    h = tmp;
  }
  double scale = MIN(W / w, H / h) * photos.zoom;
  double dx = MAX(0., (scale * w - W) / 2), dy = MAX(0., (scale * h - H) / 2);
  photos.pan_x = CLAMP(photos.pan_x, -dx, dx);
  photos.pan_y = CLAMP(photos.pan_y, -dy, dy);
}
static void zoom_photo(double zoom, double px, double py, double x, double y) {
  double next = CLAMP(zoom, 1., 8.);
  double ratio = next / MAX(photos.zoom, 1.);
  photos.pan_x = x - W * .5 - (px - W * .5 - photos.pan_x) * ratio;
  photos.pan_y = y - H * .5 - (py - H * .5 - photos.pan_y) * ratio;
  photos.zoom = next;
  clamp_photo();
  media_transform = true;
}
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
static void paint_crop_at(cairo_t *cr, cairo_surface_t *s, double x, double y,
                          double w, double h, int rotate, bool flip, double mag,
                          bool cover, double pan_x, double pan_y) {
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
  cairo_translate(cr, x + w / 2 + pan_x, y + h / 2 + pan_y);
  cairo_scale(cr, flip ? -zoom : zoom, zoom);
  cairo_rotate(cr, rotate * M_PI_2);
  cairo_set_source_surface(cr, s, -sw * .5, -sh * .5);
  cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
  cairo_paint(cr);
  cairo_restore(cr);
}
static void paint_crop(cairo_t *cr, cairo_surface_t *s, double x, double y,
                       double w, double h, int rotate, bool flip, double mag,
                       bool cover) {
  paint_crop_at(cr, s, x, y, w, h, rotate, flip, mag, cover, 0, 0);
}
static void paint_picture(cairo_t *cr, double w, double h) {
  paint_crop_at(cr, photos.image, 0, 0, w, h, photos.turn, false, photos.zoom,
                false, photos.pan_x * w / W, photos.pan_y * h / H);
}
static int lens_rotation(void) { return (cam.turn + (H > W ? 1 : 0)) % 4; }
// A quarter-turn without zoom is just a permutation of pixels. Work in
// small tiles to keep both the read and the write side in the A5 cache.
// Retain the destination for a recording instead of reallocating per frame.
static cairo_surface_t *camera_pixels(cairo_surface_t *src, int r, bool flip,
                                      double zoom, cairo_surface_t **scratch) {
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
    paint_crop(cr, src, 0, 0, w, h, r, flip, exp2(zoom), false);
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
static int capture_fd(const char *name);
#include "playback.h"
#include "recorder.h"

#include "lens.h"
static void warm_library(void);
static bool camera_returning;
static void media_enter(int id) {
  if (id == CAMERA || id == MAGNIFIER) {
    *notice = 0;
    cam.grid = camera_prefs.grid;
    cam.mirror = camera_prefs.mirror;
    cam.boost = camera_prefs.boost;
    cam.auto_rate = camera_prefs.auto_rate;
    cam.fast = !low_power && camera_prefs.fast;
    if (!camera_returning) {
      cam.turn = 0;
      cam.video = false;
      cam.lens = 0;
      cam.zoom = id == MAGNIFIER ? 1 : 0;
    }
    camera_begin();
    if (id == CAMERA && !offline)
      warm_library();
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
static struct view_box lens_area(void) { return (struct view_box){0, 0, W, H}; }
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
#include "camera-ui.h"
static int by_recent(const void *aa, const void *bb) {
  const struct media_file *a = aa, *b = bb;
  return a->time < b->time   ? 1
         : a->time > b->time ? -1
                             : strcmp(b->name, a->name);
}
static void release_photos(void) {
  if (collection.offset == &photos.scroll)
    forget_collection();
  discard(&photos.image);
  for (int j = 0; j < COUNT(photos.thumb); j++)
    discard(&photos.thumb[j]);
  pause_movie();
  media_frame = false;
  photos.cache_from = -1;
  memset(photos.tried, 0, sizeof photos.tried);
}
static void leave_media(void) {
  camera_end();
  release_photos();
  photos.epoch++;
  photos.index = -1;
  photos.immersive = photos.loading = photos.opening = false;
  g_clear_pointer(&photos.files, g_free);
  photos.count = 0;
}
static char *library_mark(const char *root, const char *name) {
  char *hash = g_compute_checksum_for_string(G_CHECKSUM_SHA256, name, -1);
  char *p = g_strconcat(root, "/.favorite-", hash, NULL);
  g_free(hash);
  return p;
}
static struct media_file *read_library(const char *root, int album,
                                       int *count) {
  *count = 0;
  if (!root)
    return NULL;
  char *dir =
      g_build_filename(root, album == 2 ? ".Recently Deleted" : "", NULL);
  int fd = open(dir, O_RDONLY | O_CLOEXEC | O_DIRECTORY | O_NOFOLLOW);
  g_free(dir);
  if (fd < 0)
    return NULL;
  DIR *d = fdopendir(fd);
  if (!d) {
    close(fd);
    return NULL;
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
    f.bytes = st.st_size;
    g_strlcpy(f.name, s, sizeof f.name);
    char *path = library_mark(root, s);
    f.fav = !access(path, F_OK);
    g_free(path);
    if (album != 1 || f.fav)
      g_array_append_val(a, f);
  }
  closedir(d);
  g_array_sort(a, by_recent);
  *count = a->len;
  return (struct media_file *)g_array_free(a, FALSE);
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
static cairo_surface_t *decode_picture(const char *path,
                                       struct media_file *file, int edge,
                                       int frame, int memory) {
  cairo_surface_t *s = NULL;
  int fd = memory >= 0
               ? memory
               : open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  struct stat st;
  if (fd >= 0 && !fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 32 &&
      st.st_size <= 105 * 1024 * 1024) {
    file->bytes = st.st_size;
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
        file->seconds =
            MAX(1, (int)(((int64_t)clip.frames * clip.us + 500000) / 1000000));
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
  return s;
}
#include "photo-loader.h"
#include "photos-ui.h"
static void media_action(int id) {
  if (id >= PICTURE_ITEM && id < PICTURE_ITEM + 20 && page == PHOTOS) {
    open_picture(photos.offset + id - PICTURE_ITEM);
    return;
  }
  if (id >= LIBRARY_ALL && id <= LIBRARY_TRASH) {
    photos.album = id - LIBRARY_ALL;
    photos.offset = photos.scroll = 0;
    scan_photos();
    return;
  }
  if (id == CAMERA_RETURN && page == PHOTOS && photos.from_camera) {
    camera_returning = true;
    action(CAMERA);
    camera_returning = false;
    return;
  }
  if (id == PICTURE_DISMISS) {
    photos.info = false;
    return;
  }
  if (id == PICTURE_BACK) {
    photos.scroll = -1 - MAX(0, photos.index);
    scan_photos();
    return;
  }
  if (id == PICTURE_NEXT || id == PICTURE_PREV) {
    int step = id == PICTURE_NEXT ? 1 : -1;
    if (photos.index >= 0)
      open_picture(photos.index + step);
    return;
  }
  if (photos.index >= 0 && photos.index < photos.count && page == PHOTOS) {
    struct media_file *f = photos.files + photos.index;
    if (id == PICTURE_FAV)
      photo_change(id, f);
    if (id == PICTURE_RETRY)
      retry_save(find_capture(f->name));
    if (id == PICTURE_FULL)
      photos.immersive = !photos.immersive;
    if (id == PICTURE_INFO)
      photos.info = !photos.info;
    if (id == PICTURE_ROTATE) {
      photos.turn = (photos.turn + 1) % 4;
      double x = photos.pan_x;
      photos.pan_x = -photos.pan_y;
      photos.pan_y = x;
      clamp_photo();
    }
    if (id == PICTURE_ZOOM)
      zoom_photo(photos.zoom > 1 ? 1 : 2, W * .5, H * .5, W * .5, H * .5);
    if (id == PICTURE_PLAY && f->movie && find_capture(f->name) &&
        !g_atomic_int_get(&find_capture(f->name)->ready)) {
      message("Finishing the clip…");
      return;
    }
    if (id == PICTURE_PLAY && f->movie) {
      if (photos.playing)
        pause_movie();
      else
        start_movie();
    }
    if (id == PICTURE_TRASH || id == PICTURE_RESTORE)
      photo_change(id, f);
    return;
  }
  if (id == VIDEO_RATE && !recording_clip()) {
    if (low_power) {
      message("Low Power Mode records at 15 fps.");
      return;
    }
    if (store("camera-fps", cam.fast ? "15" : "30"))
      camera_prefs.fast = cam.fast = !cam.fast;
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
    if (store("camera-grid", camera_prefs.grid ? "0" : "1"))
      cam.grid = camera_prefs.grid = !camera_prefs.grid;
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
    cam.zoom = ((int)floor(cam.zoom) + 1) % (page == MAGNIFIER ? 4 : 3);
  if (id == TIMER_MODE) {
    cam.timer = cam.timer == 0 ? 3 : cam.timer == 3 ? 10 : 0;
    cam.snap = 0;
  }
  if (id == VIDEO_MODE || id == PHOTO_MODE) {
    cam.video = id == VIDEO_MODE;
    cam.snap = 0;
  }
  if (id >= ZOOM_1 && id <= ZOOM_4)
    cam.zoom = id - ZOOM_1;
  if (id == VIEW_PHOTOS) {
    bool from_camera = page == CAMERA;
    action(PHOTOS);
    if (page == PHOTOS) {
      photos.from_camera = from_camera;
      if (photos.count > 0)
        open_picture(0);
      else
        photos.open_latest = photos.loading;
    }
  }
  if (id == SHUTTER) {
    if (cam.snap)
      cam.snap = 0;
    else if (cam.timer && !recording_clip())
      cam.snap = ms() + 1000 * cam.timer;
    else
      camera_shutter();
  }
}
