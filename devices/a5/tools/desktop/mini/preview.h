// A short tour for Settings > Display. The caller owns the screen. No
// simulated input is sent to the seat, and no layout is written by the tour.
static struct {
  int step, frames;
  int64_t at, last, intervals, count, longest;
  int samples[10], elapsed[10], slowest[10];
} tour;
static void stop_tour(void) {
  if (!tour.at)
    return;
  if (getenv("MINI_MOTION_STATS") && tour.count) {
    for (int i = 0; i < COUNT(tour.samples); ++i)
      if (tour.samples[i])
        fprintf(stderr, "Motion step %d: %d samples, %.1f ms mean, %d ms max\n",
                i, tour.samples[i], (double)tour.elapsed[i] / tour.samples[i],
                tour.slowest[i]);
    fprintf(stderr,
            "Motion preview: %d commits, %lld intervals within effects, mean "
            "%.1f ms, max %lld ms\n",
            tour.frames, (long long)tour.count,
            (double)tour.intervals / tour.count, (long long)tour.longest);
  }
  tour.at = 0;
  home_cancel();
  pressed = -1;
  dirty = true;
}
static void preview_motion(void) {
  if (locked || covered || edit || H < 680 || device.key)
    return;
  if (reduce) {
    message("Turn off Reduce motion to preview animations.");
    return;
  }
  stop_tour();
  go(HOME);
  home_cancel();
  desk.position = desk.sheet = 0;
  desk.entrance = ms();
  tour = (typeof(tour)){.at = ms() + 930};
}
static void preview_step(int64_t now) {
  if (!tour.at)
    return;
  if (tour.step == 3 && desk.held >= 0) {
    struct slot origin = slots[desk.held], dest = slots[desk.held + 1];
    double t = CLAMP(1. - (tour.at - now) / 850., 0., 1.);
    double f = .5 - .5 * cos(M_PI * t);
    desk.moved = true;
    desk.x = origin.x + (dest.x - origin.x) * f;
    desk.y = origin.y + (dest.y - origin.y) * f + 36 * sin(t * M_PI);
    desk.target = t > .72 ? desk.held + 1 : -1;
  }
  if (now < tour.at)
    return;
  const int delays[] = {900, 1300, 940, 1000, 1120, 980, 1100, 920, 800};
  if (tour.step >= COUNT(delays)) {
    stop_tour();
    return;
  }
  tour.at = now + delays[tour.step];
  switch (tour.step++) {
  case 0:
    turn_page(1, now);
    break;
  case 1:
    desk.arranging = true;
    break;
  case 2:
    desk.held = -1;
    for (int i = DOCK; i + 1 < slot_count; i++)
      if (slots[i].sheet == desk.sheet && slots[i + 1].sheet == desk.sheet &&
          !is_widget(slots[i].id)) {
        desk.held = i;
        break;
      }
    if (desk.held < 0) {
      stop_tour();
      return;
    }
    desk.tracking = true;
    break;
  case 3:
    desk.tracking = false;
    desk.landing = desk.held;
    desk.start_x = desk.x;
    desk.start_y = desk.y - 18;
    desk.target = -1;
    desk.moved = false;
    desk.held = -1;
    desk.drop = now;
    break;
  case 4:
    home_cancel();
    turn_page(0, now);
    break;
  case 5:
    go(CALENDAR);
    break;
  case 6:
    action(UP);
    break;
  case 7:
    action(DOWN);
    break;
  case 8:
    go(HOME);
    break;
  }
  dirty = true;
}
static void preview_commit(bool more) {
  if (!tour.at)
    return;
  int64_t now = ms();
  if (tour.last) {
    int64_t interval = now - tour.last;
    int i = MIN(tour.step, COUNT(tour.samples) - 1);
    tour.samples[i]++;
    tour.elapsed[i] += interval;
    tour.slowest[i] = MAX(tour.slowest[i], interval);
    tour.intervals += interval;
    tour.longest = MAX(tour.longest, interval);
    tour.count++;
  }
  tour.last = more ? now : 0;
  tour.frames++;
}
