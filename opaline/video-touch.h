// Zoom transforms the resident NV12/YUV texture. It never reopens a stream,
// requests a different quality or allocates another decoded frame.
static struct {
  struct video_point {
    SDL_TouchID screen;
    SDL_FingerID finger;
    bool down;
    double x, y;
  } point[10];
  int count, primary;
  bool pair, drained;
  double x, y, distance, origin_x, origin_y, zoom, pan_x, pan_y;
} glass;
static void reset_glass(void) {
  glass = (typeof(glass)){0};
  ui.down = ui.dragging = ui.scrub = false;
}
static void center_gesture(bool rebase) {
  if (!glass.count || !ui.watch || ui.compact || !ui.frame || !ui.width ||
      !ui.height)
    return;
  double x = 0, y = 0, span = 0;
  int n = 0;
  for (int i = 0; i < COUNT(glass.point); i++) {
    struct video_point p = glass.point[i];
    if (!p.down)
      continue;
    if (n++) {
      span = hypot(p.x - x, p.y - y);
      x = (x + p.x) * .5;
      y = (y + p.y) * .5;
      break;
    }
    x = p.x;
    y = p.y;
  }
  SDL_Rect r = ui.player;
  x -= r.x + r.w * .5;
  y -= r.y + r.h * .5;
  if (rebase) {
    glass.x = x;
    glass.y = y;
    glass.distance = span;
    glass.zoom = MAX(1., ui.zoom);
    glass.pan_x = ui.pan_x;
    glass.pan_y = ui.pan_y;
    return;
  }
  double ratio = span >= 12 && glass.distance >= 12 ? span / glass.distance : 1;
  ui.zoom = CLAMP(glass.zoom * ratio, 1., 4.);
  if (ui.zoom < 1.016)
    ui.zoom = 1;
  ratio = ui.zoom / glass.zoom;
  double scale = ui.zoom * MIN(r.w / (double)ui.width, r.h / (double)ui.height);
  double max_x = MAX(0., (scale * ui.width - r.w) * .5);
  double max_y = MAX(0., (scale * ui.height - r.h) * .5);
  ui.pan_x = CLAMP(x - (glass.x - glass.pan_x) * ratio, -max_x, max_x);
  ui.pan_y = CLAMP(y - (glass.y - glass.pan_y) * ratio, -max_y, max_y);
  ui.present = true;
}
static void video_finger(SDL_TouchFingerEvent e) {
  if (!ui.focus)
    return;
  int slot = -1;
  for (int i = 0; i < COUNT(glass.point); i++) {
    struct video_point p = glass.point[i];
    if (p.down && p.screen == e.touchId && p.finger == e.fingerId) {
      if (e.type == SDL_FINGERDOWN)
        return;
      slot = i;
      break;
    }
    if (!p.down && e.type == SDL_FINGERDOWN && slot < 0)
      slot = i;
  }
  if (slot < 0)
    return;
  double x = e.x * ui.W, y = e.y * ui.H;
  glass.point[slot] = (struct video_point){e.touchId, e.fingerId, true, x, y};
  if (e.type == SDL_FINGERDOWN) {
    if (!glass.count++) {
      glass.primary = slot;
      glass.origin_x = x;
      glass.origin_y = y;
      glass.drained = glass.pair = false;
      pointer_down(x, y);
      return;
    }
    if (!glass.drained && !ui.input && !ui.popup && !ui.pin_mode && ui.watch &&
        !ui.compact && ui.frame &&
        in(ui.player, glass.origin_x, glass.origin_y) && in(ui.player, x, y)) {
      glass.pair = true;
      ui.down = ui.scrub = ui.dragging = false;
      ui.coast = ui.tap_at = 0;
      ui.pressed = NOTHING;
      center_gesture(true);
    } else if (!glass.pair)
      ui.stopping = true;
    return;
  }
  if (e.type == SDL_FINGERMOTION) {
    if (!glass.pair && !glass.drained && slot == glass.primary && ui.zoom > 1 &&
        ui.watch && !ui.compact && !ui.popup && ui.pressed == PLAYER &&
        hypot(x - glass.origin_x, y - glass.origin_y) > 5) {
      glass.pair = true;
      ui.down = ui.dragging = ui.scrub = false;
      glass.point[slot].x = glass.origin_x;
      glass.point[slot].y = glass.origin_y;
      center_gesture(true);
      glass.point[slot].x = x;
      glass.point[slot].y = y;
    }
    if (glass.pair)
      center_gesture(false);
    else if (slot == glass.primary && !glass.drained)
      move_to(x, y);
    return;
  }
  // Certain backends zero x and y on release. Use the last motion, not
  // these coordinates, when anchoring the remaining finger.
  glass.point[slot].down = false;
  glass.count--;
  if (glass.pair)
    center_gesture(true);
  else if (slot == glass.primary && !glass.drained) {
    glass.drained = true;
    pointer_up(x, y);
  }
  if (!glass.count)
    glass.pair = false;
}
