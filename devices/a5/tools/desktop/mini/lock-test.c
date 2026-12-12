#define main lock_main
#include "../lockscreen-native/lockscreen.c"
#undef main
#include <assert.h>
int main(void) {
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
  }
  puts("PASS lock gesture, cancellation, wake deadline, charging schedule and "
       "screen-off sleep");
}
