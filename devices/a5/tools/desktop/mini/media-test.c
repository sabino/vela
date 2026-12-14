// Never opens a lens, even when run on the actual tablet.
#define VELA_PLAYER "./sample-player"
#define VELA_MIC "./sample-microphone"
#define VELA_TEST_MEDIA
#define main mini_entry
#include "mini.c"
#undef main
#include <assert.h>
static void sample(const char *name) {
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(s);
  for (int i = 0; i < nh; i++) {
    struct Hit a = hits[i];
    assert(a.x >= 0 && a.y >= 0 && a.w > 0 && a.h > 0 && a.x + a.w <= W + .5 &&
           a.y + a.h <= H + .5);
    assert(at(a.x + a.w / 2, a.y + a.h / 2) == a.id);
  }
  if (getenv("MEDIA_PREVIEW")) {
    char file[512];
    snprintf(file, sizeof file, "%s/%s-%d.png", getenv("MEDIA_PREVIEW"), name,
             W);
    assert(!cairo_surface_write_to_png(s, file));
  }
  cairo_surface_destroy(s);
}
static int16_t tone[CLIP_HZ];
static void mock_pcm(void) {
  for (int i = 0; i < CLIP_HZ; i++)
    tone[i] = GINT16_TO_LE((int16_t)(sin(2 * M_PI * 440 * i / CLIP_HZ) * 2048));
  assert(
      g_file_set_contents("tone.pcm", (const char *)tone, sizeof tone, NULL));
  assert(g_file_set_contents(
      VELA_MIC, "#!/bin/sh\ncat tone.pcm\nexec sleep 30\n", -1, NULL));
  assert(g_file_set_contents(VELA_PLAYER, "#!/bin/sh\nexec cat >heard.pcm\n",
                             -1, NULL));
  assert(!chmod(VELA_MIC, 0700) && !chmod(VELA_PLAYER, 0700));
}
static void rotation_test(void) {
  cairo_surface_t *src = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 34, 22);
  uint32_t *data = (uint32_t *)cairo_image_surface_get_data(src);
  for (int i = 0; i < 34 * 22; i++)
    data[i] = i * 971;
  cairo_surface_mark_dirty(src);
  for (int r = 0; r < 4; ++r)
    for (int f = 0; f < 2; ++f) {
      int w = r % 2 ? 22 : 34, h = r % 2 ? 34 : 22;
      cairo_surface_t *want =
          cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
      cairo_t *cr = cairo_create(want);
      paint_crop(cr, src, 0, 0, w, h, r, f, 1, false);
      cairo_destroy(cr);
      cairo_surface_flush(want);
      cairo_surface_t *temp = NULL;
      cairo_surface_t *out = camera_pixels(src, r, f, 0, &temp);
      assert(out && cairo_image_surface_get_width(out) == w &&
             cairo_image_surface_get_height(out) == h);
      const uint32_t *a = (uint32_t *)cairo_image_surface_get_data(want);
      const uint32_t *b = (uint32_t *)cairo_image_surface_get_data(out);
      for (int i = 0; i < w * h; i++)
        assert((a[i] & 0xffffff) == (b[i] & 0xffffff));
      if (temp)
        cairo_surface_destroy(temp);
      cairo_surface_destroy(want);
    }
  cairo_surface_destroy(src);
}
static void colour_test(void) {
  struct camera c = {.fd = -1, .w = 34, .h = 1, .stride = 72};
  c.buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, c.w, c.h);
  uint8_t row[72];
  for (int full = 0; full <= 1; ++full) {
    c.full = full;
    for (int j = 0; j < 128; j++) {
      for (int i = 0; i < c.stride; ++i)
        row[i] = (i * 173 + j * 71) % 256;
      camera_convert(&c, row);
      uint32_t *data = (uint32_t *)cairo_image_surface_get_data(c.buf);
      for (int i = 0; i < c.w; i += 2) {
        int u = row[2 * i + 1] - 128, v = row[2 * i + 3] - 128;
        for (int k = 0; k < 2; k++) {
          int y = (row[2 * (i + k)] - (full ? 0 : 16)) * (full ? 64 : 74);
          assert(data[i + k] ==
                 to_rgb(y, v * (full ? 90 : 102),
                        u * (full ? -22 : -25) + v * (full ? -46 : -52),
                        u * (full ? 113 : 129)));
        }
      }
    }
  }
  camera_close(&c);
}
#ifdef FAST_PHOTOS
// Build the old 224-byte, video-only layout around one real test frame.
static void legacy_video(struct avi_reader *v) {
  uint8_t head[224] = {0}, tail[24] = "idx1";
  assert(pread(v->fd, head, 212, 0) == 212);
  int n = avi_read(v, 0, false, NULL, 4 * 1024 * 1024);
  assert(n > 0);
  int bytes = 8 + n + (n & 1);
  uint8_t *payload = g_malloc0(bytes);
  memcpy(payload, "00dc", 4);
  patch32(payload + 4, n);
  assert(avi_read(v, 0, false, payload + 8, n) == n);
  patch32(head + 4, 224 + bytes + 16);
  patch32(head + 16, 192);
  patch32(head + 44, 16);
  patch32(head + 48, 1);
  patch32(head + 56, 1);
  patch32(head + 128, 66667);
  patch32(head + 132, 1000000);
  patch32(head + 140, 1);
  memcpy(head + 212, "LIST", 4);
  patch32(head + 216, 4 + bytes);
  memcpy(head + 220, "movi", 4);
  patch32(tail + 4, 16);
  memcpy(tail + 8, "00dc", 4);
  patch32(tail + 12, 16);
  patch32(tail + 16, 4);
  patch32(tail + 20, n);
  int old = memfd_create("silent", MFD_CLOEXEC);
  assert(old >= 0 && write(old, head, sizeof head) == sizeof head &&
         write(old, payload, bytes) == bytes &&
         write(old, tail, sizeof tail) == sizeof tail);
  g_free(payload);
  struct avi_reader reader = {.fd = -1};
  assert(avi_open(&reader, old, sizeof head + bytes + sizeof tail));
  assert(reader.frames == 1 && !reader.audio);
  assert(avi_read(&reader, 0, true, NULL, CLIP_PCM) < 0);
  cairo_surface_t *preview = avi_image(&reader, 0, 200);
  assert(preview && !cairo_surface_status(preview));
  cairo_surface_destroy(preview);
  avi_close(&reader);
  close(old);
}
static void check_sound(int i, int fps) {
  char *file = picture_path(photos.files[i].name, false);
  int fd = open(file, O_RDONLY | O_CLOEXEC);
  struct stat st;
  struct avi_reader v = {.fd = -1};
  assert(fd >= 0 && !fstat(fd, &st));
  assert(!avi_open(&v, fd, st.st_size - 1));
  assert(avi_open(&v, fd, st.st_size));
  assert(v.audio && v.frames == fps && v.block == CLIP_HZ * 2 / fps);
  uint8_t data[CLIP_PCM];
  for (int j = 0; j < v.frames; j++) {
    assert(avi_read(&v, j, true, data, sizeof data) == v.block);
    assert(!memcmp(data, (const uint8_t *)tone + j * v.block, v.block));
  }
  legacy_video(&v);
  patch32(v.index + 8, UINT32_MAX);
  assert(!avi_image(&v, 0, 240));
  patch32(v.index + 28, CLIP_PCM + 1);
  assert(avi_read(&v, 0, true, data, CLIP_PCM) < 0);
  avi_close(&v);
  close(fd);
  g_free(file);
  action(PICTURE_PLAY);
  assert(photos.playing);
  int64_t until = ms() + 12000;
  while (player && ms() < until) {
    movie_pump(ms());
    g_usleep(2000);
  }
  assert(!player && !photos.playing && photos.image);
  char *played = NULL;
  gsize n = 0;
  assert(g_file_get_contents("heard.pcm", &played, &n, NULL));
  assert(n == sizeof tone && !memcmp(played, tone, sizeof tone));
  g_free(played);
  action(PICTURE_PLAY);
  action(PICTURE_PLAY);
  assert(!photos.playing);
  if (player)
    free_player();
}
#endif
int main(void) {
  signal(SIGPIPE, SIG_IGN);
  mock_pcm();
  struct avi *a = g_new0(struct avi, 1);
  a->data = g_malloc0(8192);
  assert(avi_pair(a, "abc", 3, (const uint8_t *)tone));
  assert(adjust_movie_gain(a) == 2048);
  assert(adjust_movie_gain(a) == 8192);
  assert(adjust_movie_gain(a) == 29000);
  g_free(a->data);
  g_free(a);
  colour_test();
  rotation_test();
  offline = true;
  inter();
  tick();
  char prefs_dir[] = "./capture-XXXXXX";
  config = mkdtemp(prefs_dir);
  assert(config);
  setenv("VELA_DEMO_PHOTOS", config, 1);
  prefs();
  assert(photo_codec());
  assert(to_rgb(0, 0, 0, 0) == 0 && to_rgb(255 * 64, 0, 0, 0) == 0xffffff);
  for (int k = 0; k < 2; k++) {
    W = k ? 768 : 1024;
    H = k ? 984 : 728;
    go(CAMERA);
    assert(!cam.active && cam.dev.fd < 0);
    cam.dev.w = 640;
    cam.dev.h = 480;
    cam.dev.frames = 1;
    cam.dev.buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 640, 480);
    cairo_t *cr = cairo_create(cam.dev.buf);
    wallpaper_paint(cr, 640, 480, k + 1, k, false);
    cairo_destroy(cr);
    action(GRID_LINES);
    sample("camera");
    action(ZOOM);
    assert(cam.zoom == 1);
    action(ROTATE_LENS);
    int64_t start = ms();
    action(SHUTTER);
    printf("PASS synthetic shutter %lldms\n", (long long)(ms() - start));
    assert(cam.last);
    action(VIDEO_MODE);
    if (k)
      action(VIDEO_RATE);
    assert(cam.fast == (bool)k);
    int fps = movie_rate(cam.fast);
    sample("rate");
    cam.boost = false; // Exact, unmodified PCM round-trip.
    mic_disabled = true;
    action(SHUTTER);
    assert(!movie);
    mic_disabled = false;
    action(SHUTTER);
    assert(recording_clip());
    int64_t deadline = ms() + 10000;
    while (g_atomic_int_get(&movie->frames) < fps && recording_clip() &&
           ms() < deadline) {
      g_usleep(5000);
    }
    assert(g_atomic_int_get(&movie->frames) == fps);
    sample("video");
    camera_end();
    assert(!recording_clip() && !cam.dev.buf);
    assert(!poll_media_saves(true));
    go(PHOTOS);
    assert(photos.count == 2 * (k + 1));
    sample("photos");
    bool played_video = false;
    for (int i = 0; i < photos.count; i++)
      if (photos.files[i].movie) {
        open_picture(i);
#ifdef FAST_PHOTOS
        assert(photos.image);
        check_sound(i, fps);
#endif
        played_video = true;
        break;
      }
    assert(played_video);
    for (int i = 0; i < photos.count; i++) {
      open_picture(i);
      if (photos.files[i].movie)
        continue;
      assert(photos.image);
      action(PICTURE_FAV);
      assert(photos.files[i].fav);
      action(PICTURE_FAV);
      assert(!photos.files[i].fav);
      action(PICTURE_ROTATE);
      action(PICTURE_ZOOM);
      sample("view");
      action(PICTURE_TRASH);
      action(LIBRARY_TRASH);
      assert(photos.count == 1);
      action(PICTURE_ITEM);
      action(PICTURE_RESTORE);
      assert(!photos.count);
      action(LIBRARY_ALL);
      break;
    }
    go(HOME);
    assert(!photos.files && !cam.dev.buf);
  }
  puts("PASS YUYV, JPEG, 15/30 fps AVI, PCM recording and playback, bin and "
       "restore");
  return 0;
}
