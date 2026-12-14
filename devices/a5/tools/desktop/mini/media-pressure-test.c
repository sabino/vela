// Use only an isolated fixture. No live camera, microphone or user photo.
#define _GNU_SOURCE
#include <errno.h>
#include <glib.h>
#include <unistd.h>
static gint syncing, hold_sync, simulate_io_error;
static int pressure_sync(int fd) {
  g_atomic_int_set(&syncing, 1);
  while (g_atomic_int_get(&hold_sync))
    g_usleep(3000);
  if (g_atomic_int_get(&simulate_io_error)) {
    errno = EIO;
    return -1;
  }
  return fdatasync(fd);
}
#define fdatasync pressure_sync
#define VELA_TEST_MEDIA
#define VELA_ASYNC_LIBRARY_TEST
#define VELA_PLAYER "./play"
#define VELA_MIC "./record"
#define main desktop_entry
#include "mini.c"
#undef main
#include <assert.h>
static void pump(void) {
  assert(!locked && !covered);
  poll_media_saves(false);
  library_tick();
  movie_pump(ms());
  g_usleep(3000);
}
static void wait_for_sync(void) {
  int64_t until = ms() + 11000;
  while (!g_atomic_int_get(&syncing) && ms() < until)
    pump();
  assert(g_atomic_int_get(&syncing));
  pump();
}
static void view_latest(bool video) {
  int64_t t = ms();
  action(VIEW_PHOTOS);
  assert(photos.from_camera && photos.index == 0 && photos.count > 0 &&
         photos.image);
  assert(!strcmp(photos.files[0].name, cam.latest));
  while (photos.opening && ms() - t < 8000)
    pump();
  assert(!photos.opening && photos.image && photos.files[0].movie == video);
  assert(cairo_image_surface_get_width(photos.image) >= 480);
  assert(g_atomic_int_get(&hold_sync));
  printf("PASS full %s while storage blocked %lldms\n",
         video ? "clip" : "photo", (long long)(ms() - t));
  cairo_surface_t *frame = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(frame);
  assert(at(60, 49) == CAMERA_RETURN);
  action(PICTURE_FULL);
  draw(frame);
  assert(photos.immersive && nh == 1 && at(60, 49) == PICTURE_FULL);
  action(PICTURE_FULL);
  cairo_surface_destroy(frame);
}
static void seed_camera(void) {
  assert(page == CAMERA && offline && !cam.active);
  cam.dev.w = 640;
  cam.dev.h = 480;
  cam.dev.frames = 1;
  cam.dev.buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 640, 480);
  cairo_t *cr = cairo_create(cam.dev.buf);
  cairo_set_source_rgb(cr, .2, .5, .8);
  cairo_paint(cr);
  cairo_destroy(cr);
}
int main(void) {
  alarm(80);
  signal(SIGPIPE, SIG_IGN);
  offline = true;
  inter();
  char root[] = "./pressure-XXXXXX";
  config = mkdtemp(root);
  assert(config);
  assert(setenv("VELA_DEMO_PHOTOS", config, 1) == 0);
  W = 768;
  H = 1024;
  prefs();
  tick();
  assert(photo_codec());
  assert(g_file_set_contents(
             "./record", "#!/bin/sh\ncat sample\nexec sleep 30\n", -1, NULL) &&
         !chmod("./record", 0700));
  assert(
      g_file_set_contents("./play", "#!/bin/sh\nexec cat >pcm\n", -1, NULL) &&
      !chmod("./play", 0700));
  unsigned char stream[48000];
  for (int i = 0; i < 48000; i++)
    stream[i] = i % 83;
  assert(g_file_set_contents("sample", (char *)stream, sizeof stream, NULL));
  go(CAMERA);
  seed_camera();
  cam.video = true;
  cam.lens = 1;
  cam.zoom = 1;
  cam.boost = false;
  g_atomic_int_set(&hold_sync, 1);
  action(SHUTTER);
  assert(movie);
  int64_t until = ms() + 12000;
  while (g_atomic_int_get(&movie->frames) < movie_rate(cam.fast) &&
         ms() < until)
    g_usleep(3000);
  assert(g_atomic_int_get(&movie->frames) == movie_rate(cam.fast));
  action(SHUTTER);
  wait_for_sync();
  assert(finishing && !movie && cam.latest_video);
  char *path = picture_path(cam.latest, false);
  assert(access(path, F_OK) < 0);
  view_latest(true);
  action(PICTURE_PLAY);
  assert(player && photos.playing);
  until = ms() + 11000;
  while (player && ms() < until)
    pump();
  assert(!player);
  gchar *heard = NULL;
  gsize length = 0;
  assert(g_file_get_contents("pcm", &heard, &length, NULL) &&
         length == sizeof stream && !memcmp(heard, stream, length));
  g_free(heard);
  action(CAMERA_RETURN);
  assert(page == CAMERA && cam.video && cam.lens == 1 && cam.zoom == 1);
  action(HOME);
  assert(page == HOME && finishing);
  g_atomic_int_set(&hold_sync, 0);
  poll_media_saves(true);
  assert(access(path, F_OK) == 0);
  g_free(path);
  go(CAMERA);
  seed_camera();
  g_atomic_int_set(&syncing, 0);
  g_atomic_int_set(&hold_sync, 1);
  g_atomic_int_set(&simulate_io_error, 1);
  action(SHUTTER);
  assert(cam.last && !cam.latest_video);
  wait_for_sync();
  path = picture_path(cam.latest, false);
  view_latest(false);
  g_atomic_int_set(&hold_sync, 0);
  until = ms() + 6000;
  while (!failed_capture(find_capture(cam.latest)) && ms() < until)
    pump();
  assert(failed_capture(find_capture(cam.latest)) && access(path, F_OK) < 0);
  g_atomic_int_set(&simulate_io_error, 0);
  action(PICTURE_RETRY);
  poll_media_saves(true);
  assert(!find_capture(cam.latest) && access(path, F_OK) == 0);
  g_free(path);
  go(HOME);
  library_shutdown();
  sensor_shutdown();
  assert(!photo_reader && !photo_writer && !photo_fast && !player && !movie &&
         !finishing);
  puts("PASS blocked storage, Camera return, full-screen, matching PCM, retry "
       "and Home");
  return 0;
}
