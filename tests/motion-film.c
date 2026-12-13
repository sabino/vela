// Render the Settings tour deterministically with the software backend.
// stdout is a raw 768x984 bgr0 stream at 50 frames per second.
#define _GNU_SOURCE
#include <stdint.h>
#include <time.h>
static int64_t stamp;
static int film_time(clockid_t clock, struct timespec *value) {
  value->tv_sec = stamp / 1000;
  value->tv_nsec = stamp % 1000 * 1000000;
  return 0;
}
#define clock_gettime film_time
#define main mini_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#undef clock_gettime
#include <assert.h>

int main(void) {
  stamp = 10000;
  offline = true;
  W = 768;
  H = 984;
  config = "./sample-profile";
  inter();
  prefs();
  tm = (struct tm){
      .tm_year = 126, .tm_mon = 11, .tm_mday = 13, .tm_hour = 9, .tm_min = 41};
  mktime(&tm);
  strcpy(when, "09:41");
  strcpy(day, "Sunday");
  strcpy(mon, "December");
  capacity = 82;
  for (int i = 0; i < 6; i++)
    installed[i] = true;
  cairo_surface_t *frameset[2];
  for (int i = 0; i < 2; i++)
    frameset[i] = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  preview_motion();
  for (int i = 0; i < 530; i++, stamp += 20) {
    preview_step(stamp);
    if (dirty || home_moving() || animation.kind)
      present(frameset[i & 1], stamp);
    assert(last_image);
    if (fwrite(cairo_image_surface_get_data(last_image), 4, W * H, stdout) !=
        (size_t)W * H)
      return 1;
  }
  assert(!tour.at && !home_moving() && !animation.kind && page == HOME);
  for (int i = 0; i < 2; i++)
    cairo_surface_destroy(frameset[i]);
  forget_home();
  return fflush(stdout) != 0;
}
