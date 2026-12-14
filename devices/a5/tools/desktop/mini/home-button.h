#pragma once
#include <stdint.h>
#include <stdbool.h>

// Measure the gap from the first release to the second press. A deliberate
// second press may be held past the deadline without ever showing Home.
enum { HOME_CLICK_GAP = 340 };
struct home_click {
  int64_t due;
  bool second;
};
static inline void home_click_down(struct home_click *c, int64_t now) {
  c->second = c->due && now <= c->due;
  c->due = 0;
}
static inline bool home_click_up(struct home_click *c, int64_t now) {
  bool twice = c->second;
  c->second = false;
  c->due = twice ? 0 : now + HOME_CLICK_GAP;
  return twice;
}
static inline bool home_click_expired(struct home_click *c, int64_t now) {
  if (!c->due || now < c->due)
    return false;
  c->due = 0;
  return true;
}
