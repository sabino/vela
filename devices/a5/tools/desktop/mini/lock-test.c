#define _GNU_SOURCE
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static int blank_requests;
static int request_blank(const char *command) {
  assert(!strcmp(command, "/usr/local/sbin/cascadia-idle-lock --blank"));
  return ++blank_requests == 1 ? 1 : 0;
}
#define system request_blank
#define main lock_main
#include "../lockscreen-native/lockscreen.c"
#undef main
#undef system
static uint32_t legend_signature(struct screen *s, int64_t t) {
  cairo_surface_t *image =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 244, 50);
  cairo_t *cr = cairo_create(image);
  slider_legend(cr, s, 122, 25, t);
  cairo_destroy(cr);
  cairo_surface_flush(image);
  uint32_t hash = 0;
  unsigned char *data = cairo_image_surface_get_data(image);
  for (int k = 0; k < cairo_image_surface_get_stride(image) * 50; k++)
    hash = hash * 33u + data[k];
  cairo_surface_destroy(image);
  return hash;
}
static void sweep_test(void) {
  struct screen s = {.powered = true, .active_at = 200};
  uint32_t start = legend_signature(&s, 200);
  assert(start && start != legend_signature(&s, 1125));
  assert(start == legend_signature(&s, 2760));
  s.reduce = true;
  assert(legend_signature(&s, 200) == legend_signature(&s, 1125));
  s.reduce = false;
  s.powered = false;
  assert(legend_signature(&s, 200) == legend_signature(&s, 1125));
  s.travel = 155;
  assert(!legend_signature(&s, 1125));
  cairo_surface_destroy(s.letters);
}
static void options_test(void) {
  struct screen s = {0};
  char dir[] = "./options-XXXXXX";
  assert(mkdtemp(dir));
  struct pollfd p = {.fd = watch_options(&s, dir), .events = POLLIN};
  assert(p.fd >= 0 && s.options.watched && s.options.changed);
  int fd = open(dir, O_RDONLY | O_DIRECTORY);
  assert(fd >= 0);
  s.options.changed = false;
  s.next_refresh = 99;
  int temp = openat(fd, ".work", O_CREAT | O_WRONLY, 0600);
  assert(temp >= 0 && close(temp) == 0 && poll(&p, 1, 1000) > 0);
  options_event(&s, &p);
  assert(!s.options.changed && s.next_refresh == 99);
  assert(!renameat(fd, ".work", fd, "lock-design"));
  assert(poll(&p, 1, 1000) > 0);
  options_event(&s, &p);
  assert(s.options.changed && !s.next_refresh);
  assert(!unlinkat(fd, "lock-design", 0) && !close(fd) && !rmdir(dir));
  assert(poll(&p, 1, 1000) > 0);
  options_event(&s, &p);
  assert(!s.options.watched && p.fd < 0);
}
int main(void) {
  inter();
  sweep_test();
  options_test();
  assert(DEFAULT_VISIBLE_MS == 10000);
  for (int portrait = 0; portrait < 2; portrait++) {
    struct screen s = {.preview = true,
                       .live = true,
                       .width = portrait ? 768 : 1024,
                       .height = portrait ? 1024 : 768,
                       .visible_ms = DEFAULT_VISIBLE_MS};
    int x = (s.width - track_width(&s)) / 2 + 35, y = track_top(&s) + 28;
    drag_begin(&s, x, y);
    drag_motion(&s, x + 120, y);
    drag_end(&s, false);
    assert(s.live);
    s.powered = true;
    drag_begin(&s, x, y);
    drag_motion(&s, x + 140, y);
    drag_end(&s, false);
    assert(s.live && s.return_at && s.travel > 0);
    drag_begin(&s, x, y);
    assert(!s.return_at && !s.travel);
    drag_end(&s, true);
    s.reduce = true;
    drag_begin(&s, x, y);
    drag_motion(&s, x + 140, y);
    drag_end(&s, false);
    assert(s.live && !s.return_at && !s.travel);
    s.reduce = false;
    drag_begin(&s, x, y);
    drag_motion(&s, x + 600, y + 90);
    drag_end(&s, false);
    assert(s.live);
    drag_begin(&s, x, y);
    drag_motion(&s, x + 600, y);
    drag_end(&s, true);
    assert(s.live);
    drag_begin(&s, x, y);
    drag_motion(&s, x + 600, y);
    drag_end(&s, false);
    assert(!s.live);
    assert(s.deadline > milliseconds() + 9850);
    s.resident = true;
    s.painted = true;
    s.powered = false;
    s.charging = true;
    s.surface = (void *)&s;
    s.next_refresh = milliseconds() + 3000;
    assert(schedule(&s) == -1);
    s.powered = true;
    s.dirty = false;
    s.next_frame = milliseconds() + 65;
    assert(schedule(&s) <= 65);
    s.reduce = true;
    assert(schedule(&s) > 2000);
    s.reduce = false;
    s.glass = true;
    assert(schedule(&s) > 2000);
    s.glass = false;
    s.charging = false;
    assert(schedule(&s) > 2000);
    s.preview = s.resident = false;
    s.deadline = milliseconds() - 1;
    blank_requests = 0;
    assert(schedule(&s) > 2000);
    assert(!s.reported && s.deadline == s.next_refresh && blank_requests == 1);
    assert(schedule(&s) > 2000 && blank_requests == 1);
    s.deadline = milliseconds() - 1;
    assert(schedule(&s) > 2000 && s.reported && blank_requests == 2);
  }
  puts("PASS lock gesture, cancellation, wake deadline, charging schedule and "
       "screen-off sleep");
}
