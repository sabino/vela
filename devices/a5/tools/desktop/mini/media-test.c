// Never opens a lens, even when run on the actual tablet.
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
int main(void) {
  offline = true;
  inter();
  tick();
  char prefs_dir[] = "./capture-XXXXXX";
  config = mkdtemp(prefs_dir);
  assert(config);
  setenv("VELA_DEMO_PHOTOS", config, 1);
  prefs();
  assert(photo_codec());
  assert(to_rgb(16, 0, 0, 0) == 0 && to_rgb(235, 0, 0, 0) == 0xffffff);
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
    printf("PASS synthetic photo JPEG %lldms\n", (long long)(ms() - start));
    assert(cam.last);
    action(VIDEO_MODE);
    action(SHUTTER);
    assert(movie.fd >= 0 && movie.count == 1);
    for (int i = 0; i < 9; i++) {
      cairo_surface_t *frame = capture_image();
      assert(clip_frame(frame));
      cairo_surface_destroy(frame);
    }
    sample("video");
    camera_end();
    assert(movie.fd < 0 && !cam.dev.buf);
    go(PHOTOS);
    assert(photos.count == 2 * (k + 1));
    sample("photos");
    for (int i = 0; i < photos.count; i++) {
      open_picture(i);
      if (photos.files[i].movie) {
#ifdef FAST_PHOTOS
        assert(photos.image);
        action(PICTURE_PLAY);
        movie_pump(ms() + 100);
        assert(photos.playing && photos.frame == 1 && photos.image);
#endif
        continue;
      }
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
  puts("PASS synthetic camera, library, JPEG, clip close, favorites, bin and "
       "restore");
  return 0;
}
