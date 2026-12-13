// Exercise actual gesture handlers, renderers and scheduling without a device
// socket, compositor access, a real user's settings, or a running animation
// loop.
#define main mini_main
#include "mini.c"
#undef main
#include <assert.h>
static cairo_surface_t *images[2];
static int seq;
static cairo_surface_t *output(void) { return images[(++seq) & 1]; }
static void frame(void) { present(output(), ms()); }
static void snapshot(const char *what) {
  const char *folder = getenv("MOTION_PREVIEW");
  if (!folder || W != 768)
    return;
  char file[512];
  snprintf(file, sizeof file, "%s/%s.png", folder, what);
  assert(cairo_surface_write_to_png(last_image, file) == CAIRO_STATUS_SUCCESS);
}
static void finish_effect(void) {
  assert(animation.kind);
  present(output(), animation.start + animation.duration);
  assert(!animation.kind && !animation.old && !animation.next);
}
static int64_t us(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}
static int compare_times(const void *a, const void *b) {
  return *(const int *)a - *(const int *)b;
}
static void measure(const char *name) {
  if (!getenv("MOTION_TIMES"))
    return;
  int times[40];
  for (int i = 0; i < COUNT(times); i++) {
    if (desk.swipe)
      desk.position = i % 20 / 20.;
    int64_t start = us();
    if (animation.kind)
      transition_frame(output(),
                       animation.start + (i % 20) * animation.duration / 20);
    else
      frame();
    times[i] = us() - start;
  }
  qsort(times, COUNT(times), sizeof(int), compare_times);
  printf("%dx%d %s median %.2f p95 %.2f ms (40 render samples)\n", W, H, name,
         times[20] / 1000., times[37] / 1000.);
}
static void exercise(int w, int h) {
  char dir[] = "./motion-XXXXXX";
  config = mkdtemp(dir);
  assert(config);
  W = w;
  H = h;
  prefs();
  for (int i = 0; i < 6; i++)
    installed[i] = true;
  apps_mask = -1;
  desk.sheet = 0;
  reset_motion();
  page = HOME;
  for (int i = 0; i < 2; i++)
    images[i] = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  frame();
  assert(home_moving() && desk.entrance);
  present(output(), ms() + 500);
  assert(!home_moving() && motion_timeout(60000, ms()) == 60000);
  snapshot("home-first");
  preview_motion();
  assert(tour.at);
  preview_step(tour.at);
  preview_step(tour.at);
  preview_step(tour.at);
  preview_step(tour.at - 250);
  assert(desk.moved && desk.arranging && desk.held >= 0);
  begin(W / 2, H / 2);
  end(W / 2, H / 2, true);
  assert(!tour.at && !desk.arranging && !desk.tracking);
  action(PAGE_ONE);
  present(output(), ms() + 500);
  assert(access(pref("home-order"), F_OK) != 0);
  int x = slots[DOCK].x, y = slots[DOCK].y;
  assert(at(x, y) == CALENDAR);
  begin(x, y);
  assert(desk.hold && motion_timeout(2000, ms()) <= 430);
  motion(x - 50, y + 5);
  assert(!desk.hold && desk.swipe);
  end(x - 50, y + 5, true);
  assert(page == HOME && !desk.sheet && !desk.tracking);
  begin(W - 100, y);
  motion(W * .39, y);
  assert(desk.swipe && desk.position > 0 && !desk.hold);
  frame();
  snapshot("swipe");
  measure("swipe");
  end(W * .39, y, false);
  present(output(), ms() + 500);
  assert(desk.sheet == 1 && !home_moving());
  snapshot("home-second");
  action(PAGE_ONE);
  present(output(), ms() + 500);
  begin(x, y);
  home_due(desk.hold);
  assert(desk.arranging && home_moving());
  end(x, y, false);
  present(output(), ms() + 500);
  measure("wiggle");
  begin(x, y);
  motion(W - 10, y);
  assert(desk.edge);
  home_due(desk.edge);
  assert(desk.sheet == 1);
  present(output(), ms() + 1000);
  int j = DOCK + FIRST_PAGE;
  int target = slots[j].id;
  motion(slots[j].x, slots[j].y);
  frame();
  snapshot("reorder");
  end(slots[j].x, slots[j].y, false);
  assert(slots[j].id == CALENDAR && slots[DOCK].id == target);
  present(output(), ms() + 500);
  begin(slots[j].x, slots[j].y);
  motion(slots[1].x, slots[1].y);
  end(slots[1].x, slots[1].y, false);
  assert(slots[1].id == CALENDAR && slots[j].id == TERMINAL);
  apps_mask = -1;
  arrange_apps();
  assert(slots[1].id == CALENDAR && slots[j].id == TERMINAL);
  action(FINISH_EDIT);
  frame();
  assert(!desk.arranging && !home_moving());
  begin(slots[1].x, slots[1].y);
  end(slots[1].x, slots[1].y, false);
  frame();
  assert(page == CALENDAR && animation.kind == OPEN_CARD &&
         animation.x == slots[1].x);
  measure("open");
  present(output(), animation.start + 87);
  snapshot("opening");
  finish_effect();
  action(UP);
  frame();
  assert(animation.kind == PUSH);
  measure("panel");
  finish_effect();
  action(HOME);
  frame();
  assert(animation.kind == CLOSE_CARD);
  measure("close");
  finish_effect();
  begin(slots[j].x, slots[j].y);
  home_due(desk.hold);
  assert(desk.arranging);
  lock_changed(true);
  assert(!desk.arranging && !desk.hold && !home_moving() && !cache.plate &&
         !last_image);
  assert(motion_timeout(-1, ms()) == -1);
  lock_changed(false);
  frame();
  assert(desk.entrance);
  action(CALC);
  frame();
  assert(animation.kind);
  lock_changed(true);
  assert(!animation.kind && !animation.old && !animation.next);
  reduce = true;
  lock_changed(false);
  action(HOME);
  action(PAGE_ONE);
  frame();
  assert(!home_moving() && !desk.entrance);
  begin(x, y);
  home_due(desk.hold);
  end(x, y, false);
  assert(desk.arranging && !home_moving());
  action(FINISH_EDIT);
  begin(W - 100, y);
  motion(W * .3, y);
  end(W * .3, y, false);
  assert(desk.sheet == 1 && desk.position == 1 && !home_moving());
  action(CALC);
  frame();
  assert(!animation.kind && page == CALC);
  reset_motion();
  for (int i = 0; i < 2; i++)
    cairo_surface_destroy(images[i]);
  assert(!unlink(pref("home-order")) && !rmdir(dir));
}
int main(void) {
  offline = true;
  inter();
  tick();
  exercise(768, 984);
  exercise(1024, 728);
  puts("PASS paging, hold, two-page and dock swaps, restore, transitions, "
       "lock, idle, reduced motion");
}
