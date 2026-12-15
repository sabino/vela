// One texture for the controls. The sensor, movie, and album share the same
// edge-to-edge stage. Glazing uses two small gradients, never a per-frame blur.
#define OPTIC_GOLD 0xffd60a
static void optic_shade(bool side, bool end, double depth, double opacity) {
  double start = end ? (side ? W : H) : 0,
         finish = start + (end ? -depth : depth);
  cairo_pattern_t *p = side ? cairo_pattern_create_linear(start, 0, finish, 0)
                            : cairo_pattern_create_linear(0, start, 0, finish);
  stop(p, 0, 0x050507, opacity);
  stop(p, .55, 0x050507, opacity * .55);
  stop(p, 1, 0x050507, 0);
  cairo_rectangle(g, side ? MIN(start, finish) : 0,
                  side ? 0 : MIN(start, finish), side ? depth : W,
                  side ? H : depth);
  cairo_set_source(g, p);
  cairo_fill(g);
  cairo_pattern_destroy(p);
}
static void optic_pill(double cx, double cy, double w, double h) {
  double x = cx - w * .5, y = cy - h * .5;
  box(x, y + 1, w, h, h * .5, 0x000000, .20);
  box(x, y, w, h, h * .5, 0x252528, .71);
  path(x + .5, y + .5, w - 1, h - 1, h * .5);
  src(WHITE, .19);
  cairo_set_line_width(g, 1);
  cairo_stroke(g);
}
static void optic_path(Color c, double width) {
  src(c, 1);
  cairo_set_line_width(g, width);
  cairo_stroke(g);
}
static void optic_symbol(int id, double x, double y, Color c, double scale,
                         bool selected) {
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, scale, scale);
  switch (id) {
  case GRID_LINES:
    for (int i = -4; i <= 4; i += 8) {
      line(i, -11, i, 11, 1.8, c, 1);
      line(-11, i, 11, i, 1.8, c, 1);
    }
    break;
  case ROTATE_LENS:
  case PICTURE_ROTATE:
    path(-6, -5, 15, 15, 2.6);
    optic_path(c, 1.85);
    cairo_arc(g, -2, 0, 10, M_PI, M_PI * 1.65);
    optic_path(c, 1.95);
    line(-5, -13, -1, -10, 2, c, 1);
    line(-1, -10, -4, -6, 2, c, 1);
    break;
  case TIMER_MODE:
    ring(0, 1, 9.3, 1.9, 1, c, 1);
    line(0, 1, 4, -4, 2, c, 1);
    dot(0, 1, 1.5, c, 1);
    line(-2, -12, 2, -12, 1.9, c, 1);
    line(0, -12, 0, -9, 1.9, c, 1);
    line(8, -6, 10, -8, 2.3, c, 1);
    break;
  case LENS:
    for (int j = 0; j < 2; j++) {
      cairo_arc(g, 0, 0, 10.5, -2.78, -.28);
      optic_path(c, 2.05);
      line(10, -3, 10, -9, 2, c, 1);
      line(10, -3, 4, -4, 2, c, 1);
      cairo_rotate(g, M_PI);
    }
    break;
  case PICTURE_PLAY:
    if (selected) {
      box(-7, -9, 5, 18, 1.8, c, 1);
      box(2, -9, 5, 18, 1.8, c, 1);
    } else {
      cairo_move_to(g, -5.8, -9);
      cairo_line_to(g, 9, 0);
      cairo_line_to(g, -5.8, 9);
      cairo_close_path(g);
      src(c, 1);
      cairo_fill_preserve(g);
      optic_path(c, 1.65);
    }
    break;
  case CAMERA:
    cairo_move_to(g, -9, -7);
    cairo_line_to(g, -6, -7);
    cairo_line_to(g, -4, -10);
    cairo_line_to(g, 4, -10);
    cairo_line_to(g, 6, -7);
    cairo_line_to(g, 9, -7);
    cairo_arc(g, 9, -4, 3, -M_PI_2, 0);
    cairo_arc(g, 9, 6, 3, 0, M_PI_2);
    cairo_arc(g, -9, 6, 3, M_PI_2, M_PI);
    cairo_arc(g, -9, -4, 3, M_PI, M_PI * 1.5);
    cairo_close_path(g);
    optic_path(c, 1.95);
    ring(0, 1, 4.9, 1.9, 1, c, 1);
    dot(8, -3, 1, c, 1);
    break;
  case LIBRARY_ALL:
  case PICTURE_BACK:
    for (int i = 0; i < 4; i++) {
      path((i % 2) * 12 - 10.5, (i / 2) * 12 - 10.5, 9, 9, 2.1);
      if (selected) {
        src(c, 1);
        cairo_fill(g);
      } else
        optic_path(c, 1.8);
    }
    break;
  case LIBRARY_FAV:
  case PICTURE_FAV:
    cairo_move_to(g, 0, 10);
    cairo_curve_to(g, -4, 7, -12, 1, -11, -5);
    cairo_curve_to(g, -10, -11, -3, -11, 0, -6);
    cairo_curve_to(g, 3, -11, 10, -11, 11, -5);
    cairo_curve_to(g, 12, 1, 4, 7, 0, 10);
    cairo_close_path(g);
    if (selected) {
      src(c, 1);
      cairo_fill(g);
    } else
      optic_path(c, 2);
    break;
  case LIBRARY_TRASH:
  case PICTURE_TRASH:
    line(-10, -7, 10, -7, 1.9, c, 1);
    line(-3, -10, 3, -10, 2, c, 1);
    cairo_move_to(g, -7.8, -7);
    cairo_line_to(g, -6.7, 8);
    cairo_curve_to(g, -6.6, 10, -5.7, 11, -4, 11);
    cairo_line_to(g, 4, 11);
    cairo_curve_to(g, 5.7, 11, 6.6, 10, 6.7, 8);
    cairo_line_to(g, 7.8, -7);
    optic_path(c, 1.85);
    for (int j = -1; j <= 1; j++)
      line(3.5 * j, -3, 3 * j, 7, 1.5, c, 1);
    break;
  case PICTURE_INFO:
    ring(0, 0, 10.5, 1.9, 1, c, 1);
    dot(0, -4.4, 1.4, c, 1);
    line(0, 0, 0, 5, 2.2, c, 1);
    break;
  case PICTURE_RESTORE:
    cairo_arc(g, 0, 1, 9, -M_PI * .92, M_PI * .86);
    optic_path(c, 2.2);
    line(-9, -1, -9, -8, 2, c, 1);
    line(-9, -1, -2, -1, 2, c, 1);
    break;
  case PICTURE_ZOOM:
    ring(-2, -2, 7.8, 2, 1, c, 1);
    line(4, 4, 11, 11, 2.6, c, 1);
    line(-6, -2, 2, -2, 1.8, c, 1);
    if (!selected)
      line(-2, -6, -2, 2, 1.8, c, 1);
    break;
  case PICTURE_PREV:
  case PICTURE_NEXT:
  case CAMERA_RETURN:
    chevron(0, 0, id == PICTURE_NEXT ? 1 : -1, c);
    break;
  case PICTURE_DISMISS:
    line(-6, -6, 6, 6, 2.3, c, 1);
    line(-6, 6, 6, -6, 2.3, c, 1);
    break;
  }
  cairo_restore(g);
}
static void optic_control(int id, double x, double y, Color c, bool selected) {
  optic_symbol(id, x, y, c, 1, selected);
  hit(id, x - 26, y - 26, 52, 52);
}
static void camera_preview_button(int x, int y) {
  if (cam.last) {
    cairo_save(g);
    path(x - 30, y - 30, 60, 60, 14);
    cairo_clip(g);
    paint_crop(g, cam.last, x - 30, y - 30, 60, 60, 0, false, 1, true);
    if (cam.latest_video) {
      dot(x + 14, y + 14, 11, 0, .55);
      optic_symbol(PICTURE_PLAY, x + 14, y + 14, WHITE, .71, false);
    }
    cairo_restore(g);
    path(x - 30, y - 30, 60, 60, 14);
    src(WHITE, .50);
    cairo_set_line_width(g, 1.4);
    cairo_stroke(g);
    if (*cam.latest && find_capture(cam.latest)) {
      dot(x + 27, y - 26, 7, 0x101114, 1);
      dot(x + 27, y - 26, 4.8,
          failed_capture(find_capture(cam.latest)) ? 0xff453a : OPTIC_GOLD, 1);
    }
  } else {
    box(x - 28, y - 28, 56, 56, 13, WHITE, .14);
    optic_symbol(LIBRARY_ALL, x, y, WHITE, 1.1, false);
  }
  hit(VIEW_PHOTOS, x - 36, y - 36, 72, 72);
}
static void zoom_badge(int zx, int zy, bool tall) {
  double value = round(10 * exp2(cam.zoom)) * .1;
  if (page == MAGNIFIER) {
    optic_pill(zx, zy, 60, 54);
    txt(zx, zy, 17, 690, OPTIC_GOLD, C, 55, fmt("%.2g×", value));
    return;
  }
  optic_pill(zx, zy, tall ? 168 : 53, tall ? 53 : 168);
  for (int i = 0; i < 3; i++) {
    int x = zx + (tall ? (i - 1) * 54 : 0), y = zy + (tall ? 0 : (i - 1) * 54);
    bool on = (int)round(log2(value)) == i;
    if (on)
      dot(x, y, 22, WHITE, .19);
    txt(x, y, on && floor(value) == value ? 17 : 15, 650,
        on ? OPTIC_GOLD : WHITE, C, 43,
        on ? fmt("%.2g×", value) : fmt("%d", 1 << i));
  }
}
static void camera_view(void) {
  bool prev = fixed_art;
  fixed_art = true;
  bool ready = cam.dev.frames > 0, recording = recording_clip();
  bool tall = H > W;
  int cx = tall ? W / 2 : W - 78, cy = tall ? H - 84 : H / 2;
  if (ready && media_layer)
    clear_view_box();
  else if (ready)
    paint_crop(g, cam.dev.buf, 0, 0, W, H, lens_rotation(), cam.lens,
               exp2(cam.zoom), true);
  else
    box(0, 0, W, H, 0, 0x08080a, 1);
  if (cam.grid && ready) {
    for (int i = 1; i <= 2; i++) {
      line(W * i / 3., 0, W * i / 3., H, 1, WHITE, .33);
      line(0, H * i / 3., W, H * i / 3., 1, WHITE, .33);
    }
  }
  optic_shade(false, false, 146, .61);
  optic_shade(!tall, true, tall ? 310 : 270, .81);
  if (cam.flash > ms())
    box(0, 0, W, H, 0, WHITE, .64);
  if (!ready) {
    int mx = tall ? W / 2 : W / 2 - 56, my = tall ? H / 2 - 49 : H / 2;
    optic_symbol(CAMERA, mx, my - 65, 0xbcbcc3, 2.1, false);
    txt(mx, my - 9, 23, 610, WHITE, C, W - 210,
        offline      ? "Camera preview"
        : cam.active ? "Starting camera…"
                     : "Camera paused");
    if (!cam.active)
      button(CAM_START, mx - 83, my + 26, 166, 50, 0x303035, WHITE,
             offline ? "Use on iPad" : "Resume");
  }
  if (!recording) {
    int y = 47;
    optic_pill(113, y, 178, 50);
    optic_control(GRID_LINES, 55, y, cam.grid ? OPTIC_GOLD : WHITE, cam.grid);
    optic_control(ROTATE_LENS, 112, y, WHITE, false);
    if (!cam.timer)
      optic_control(TIMER_MODE, 170, y, WHITE, false);
    else {
      txt(170, y, 17, 665, OPTIC_GOLD, C, 51, fmt("%ds", cam.timer));
      hit(TIMER_MODE, 144, y - 26, 52, 52);
    }
    if (cam.video) {
      int x = tall ? W - 91 : W - 210;
      optic_pill(x, y, 136, 48);
      txt(x - 34, y, 15, 680, WHITE, C, 57, "480p");
      line(x - 4, y - 9, x - 4, y + 9, 1, WHITE, .31);
      txt(x + 28, y, 15, 680, cam.fast ? OPTIC_GOLD : WHITE, C, 67,
          fmt("%d fps", movie_rate(cam.fast)));
      hit(VIDEO_RATE, x - 68, y - 26, 136, 52);
    }
  }
  if (cam.snap)
    txt(W / 2, H / 2, 105, 570, WHITE, C, W - 30,
        fmt("%d", (int)MAX(1, (cam.snap - ms() + 999) / 1000)));
  if (recording && !media_layer)
    camera_counter(W / 2, 39);
  int zx = tall ? W / 2 : W - 190, zy = tall ? H - 220 : H / 2;
  if (!media_layer)
    zoom_badge(zx, zy, tall);
  if (page == MAGNIFIER)
    hit(ZOOM, zx - 30, zy - 29, 60, 58);
  else
    for (int i = 0; i < 3; i++) {
      int x = zx + (tall ? (i - 1) * 54 : 0),
          y = zy + (tall ? 0 : (i - 1) * 54);
      hit(ZOOM_1 + i, x - 25, y - 25, 50, 50);
    }
  if (!recording && page == CAMERA) {
    int mx = tall ? cx : cx - 1, my = tall ? H - 161 : cy - 141;
    optic_pill(mx, my, tall ? 200 : 107, tall ? 46 : 93);
    for (int i = 0; i < 2; i++) {
      bool current = cam.video == i;
      int x = mx + (tall ? (2 * i - 1) * 48 : 0),
          y = my + (tall ? 0 : (1 - 2 * i) * 22);
      if (current)
        box(x - 46, y - 19, 92, 38, 19, WHITE, .17);
      txt(x, y, 14, 700, current ? OPTIC_GOLD : WHITE, C, 86,
          i ? "VIDEO" : "PHOTO");
      hit(i ? VIDEO_MODE : PHOTO_MODE, x - 47, y - 22, 94, 44);
    }
  }
  if (mic_disabled && cam.video && !recording) {
    optic_pill(W / 2, 99, 268, 40);
    txt(W / 2, 99, 15, 590, WHITE, C, 258, "Microphone off in Settings");
  }
  if (recording)
    box(cx - 17, cy - 17, 34, 34, 8, 0xff3b30, 1);
  else
    dot(cx, cy, 35, cam.video ? 0xff3b30 : WHITE, ready ? 1 : .35);
  ring(cx, cy, 41, 4, 1, WHITE, .98);
  if (ready)
    hit(SHUTTER, cx - 49, cy - 49, 98, 98);
  if (!recording) {
    int bx = tall ? W - 81 : cx, by = tall ? cy : H - 84;
    optic_pill(bx, by, 62, 62);
    optic_symbol(LENS, bx, by, WHITE, 1.36, false);
    hit(LENS, bx - 35, by - 35, 70, 70);
    camera_preview_button(tall ? 81 : cx, tall ? cy : 85);
  }
  if (cam.active)
    dot(W / 2, 12, 3.7, 0x34e47a, 1);
  box(W / 2 - 72, H - 13, 144, 5, 3, WHITE, .83);
  fixed_art = prev;
}
