// The library and Camera share one route. Only a trip via the camera roll
// carries a return destination. The ordinary viewer has a Library control.
static void camera_link(int x, int y, bool glass) {
  bool prev = fixed_art;
  fixed_art = true;
  Color c = glass ? WHITE : dark ? 0x70afff : 0x0066e7;
  if (glass)
    optic_pill(x + 63, y, 126, 48);
  optic_symbol(CAMERA_RETURN, x + 21, y, c, 1.12, false);
  txt(x + 73, y, 17, 600, c, C, 90, "Camera");
  hit(CAMERA_RETURN, x, y - 26, 126, 52);
  fixed_art = prev;
}
static void photo_controls(struct media_file *f) {
  const int cx = W / 2;
  int base = H - 62;
  bool from = photos.from_camera;
  if (from)
    camera_link(22, 49, true);
  int x = from ? 185 : 50;
  optic_pill(x, 49, 50, 50);
  optic_control(PICTURE_BACK, x, 49, WHITE, false);
  struct tm t;
  char date[80], time[24];
  localtime_r(&f->time, &t);
  strftime(date, sizeof date, "%B %e, %Y", &t);
  strftime(time, sizeof time, twelve_hour ? "%I:%M %p" : "%H:%M", &t);
  optic_pill(cx, 49, 224, 62);
  txt(cx, 38, 17, 660, WHITE, C, 212, date);
  txt(cx, 60, 14, 570, 0xededf0, C, 200, time);
  optic_pill(W - 50, 49, 50, 50);
  optic_control(PICTURE_INFO, W - 50, 49, photos.info ? 0x92beff : WHITE,
                photos.info);
  int actions[5], n = 0;
  if (photos.album != 2)
    actions[n++] = PICTURE_FAV;
  actions[n++] = PICTURE_ROTATE;
  if (f->movie)
    actions[n++] = PICTURE_PLAY;
  actions[n++] = PICTURE_ZOOM;
  actions[n++] = photos.album == 2 ? PICTURE_RESTORE : PICTURE_TRASH;
  int space = 72;
  optic_pill(cx, base, n * space, 60);
  for (int i = 0; i < n; i++) {
    int id = actions[i], ax = cx + (2 * i - n + 1) * space / 2;
    bool on = (id == PICTURE_FAV && f->fav) ||
              (id == PICTURE_PLAY && photos.playing) ||
              (id == PICTURE_ZOOM && photos.zoom > 1);
    Color c = id == PICTURE_FAV && on ? 0xff4766
              : id == PICTURE_TRASH   ? 0xff817c
                                      : WHITE;
    optic_control(id, ax, base, c, on);
  }
  box(cx - 72, H - 13, 144, 5, 3, WHITE, .83);
}
static void photo_stage(void) {
  bool previous = fixed_art;
  fixed_art = true;
  struct media_file *f = &photos.files[photos.index];
  struct media_save *pending = find_capture(f->name);
  int cx = W / 2, cy = H / 2;
  if (photos.image && media_layer)
    clear_view_box();
  else {
    box(0, 0, W, H, 0, 0, 1);
    if (photos.image)
      paint_picture(g, W, H);
    else
      txt(cx, cy, 20, 550, WHITE, C, W - 90,
          photos.opening ? "Opening…" : "Couldn’t open this item");
  }
  if (photos.immersive) {
    hit(PICTURE_FULL, 0, 0, W, H);
    fixed_art = previous;
    return;
  }
  bool play = f->movie && !photos.playing && !photos.info && photos.image;
  int top = 95, bottom = H - 135;
  if (play) {
    hit(PICTURE_FULL, 0, top, cx - 42, bottom - top);
    hit(PICTURE_FULL, cx + 42, top, cx - 42, bottom - top);
    hit(PICTURE_FULL, cx - 42, top, 84, cy - top - 42);
    hit(PICTURE_FULL, cx - 42, cy + 42, 84, bottom - cy - 42);
    optic_pill(cx, cy, 78, 78);
    optic_symbol(PICTURE_PLAY, cx + 1, cy, WHITE, 1.52, false);
    hit(PICTURE_PLAY, cx - 42, cy - 42, 84, 84);
  } else
    hit(PICTURE_FULL, 0, top, W, bottom - top);
  optic_shade(false, false, 142, .47);
  optic_shade(false, true, 157, .60);
  photo_controls(f);
  if (pending) {
    bool failed = failed_capture(pending);
    int y = H - 127;
    optic_pill(cx, y, failed ? 245 : 175, 39);
    if (failed) {
      txt(cx, y, 15, 640, 0xff9a91, C, 226, "Couldn’t save  ·  Retry");
      hit(PICTURE_RETRY, cx - 124, y - 22, 248, 44);
    } else {
      dot(cx - 58, y, 3.4, OPTIC_GOLD, 1);
      txt(cx + 8, y, 14, 600, WHITE, C, 144,
          g_atomic_int_get(&pending->ready) ? "Saving to iPad" : "Preparing…");
    }
  }
  if (photos.info) {
    int y = H - 311, w = MIN(468, W - 90), x = (W - w) / 2;
    box(x, y, w, 150, 29, 0x202023, .95);
    path(x + .5, y + .5, w - 1, 149, 29);
    src(WHITE, .12);
    cairo_set_line_width(g, 1);
    cairo_stroke(g);
    txt(x + 25, y + 33, 21, 680, WHITE, L, w - 98,
        f->movie ? "Video" : "Photo");
    optic_control(PICTURE_DISMISS, x + w - 32, y + 32, WHITE, false);
    txt(x + 25, y + 76, 16, 540, 0xe2e2e8, L, w - 54, f->name);
    const char *size = f->bytes ? fmt("%.2f MB", f->bytes / 1000000.) : "";
    txt(x + 25, y + 112, 16, 510, 0xb8b8bd, L, w - 54,
        f->movie
            ? fmt("%d:%02d   ·   %s", f->seconds / 60, f->seconds % 60, size)
            : size);
  }
  fixed_art = previous;
}
static void photo_cell(const VelaCell *cell) {
  int index = cell->index, i = index - photos.offset;
  if (index < 0 || index >= photos.count || !photos.files)
    return;
  int x = cell->bounds.x + 2, y = cell->bounds.y, w = cell->bounds.width - 4,
      h = cell->bounds.height - 3;
  bool visible = i >= 0 && i < COUNT(photos.thumb);
  struct media_file *f = photos.files + index;
  if (visible && !photos.thumb[i])
    photos.thumb[i] = cached_thumbnail(index);
  // Offscreen rows only consult the bounded in-memory thumbnail store.
  // The asynchronous reader is the only path to flash during normal use.
  cairo_surface_t *image = visible ? photos.thumb[i] : thumbnail_for(f);
  bool old = fixed_art;
  fixed_art = true;
  cairo_save(g);
  path(x, y, w, h, 4);
  cairo_clip(g);
  if (image) {
    paint_crop(g, image, x, y, w, h, 0, false, 1, true);
    if (f->movie || f->fav) {
      cairo_pattern_t *p = cairo_pattern_create_linear(0, y + h - 42, 0, y + h);
      stop(p, 0, 0, 0);
      stop(p, 1, 0, .49);
      cairo_set_source(g, p);
      cairo_paint(g);
      cairo_pattern_destroy(p);
    }
  } else {
    box(x, y, w, h, 0, dark ? 0x29292c : 0xececf0, 1);
    if (visible && photos.tried[i] && !photo_reader)
      optic_symbol(f->movie ? PICTURE_PLAY : CAMERA, x + w / 2, y + h / 2,
                   0x878790, .94, false);
  }
  if (f->fav)
    optic_symbol(PICTURE_FAV, x + 19, y + h - 19, WHITE, .79, true);
  if (f->movie) {
    if (f->seconds)
      txt(x + w - 11, y + h - 19, 14, 630, WHITE, R, w - 49,
          fmt("%d:%02d", f->seconds / 60, f->seconds % 60));
    else
      optic_symbol(PICTURE_PLAY, x + w - 19, y + h - 19, WHITE, .73, false);
  }
  struct media_save *s = find_capture(f->name);
  if (s) {
    dot(x + w - 19, y + 19, 11, 0, .55);
    if (failed_capture(s))
      txt(x + w - 19, y + 19, 15, 730, 0xff8b82, C, 20, "!");
    else
      ring(x + w - 19, y + 19, 5.7, 2, .81, WHITE, .92);
  }
  cairo_restore(g);
  fixed_art = old;
  if (!visible && image)
    cairo_surface_destroy(image);
  relative_item_hit(PICTURE_ITEM, index, photos.offset, x, y, w, h);
}
static void photo_tabs(void) {
  const char *const tabs[] = {"Library", "Favorites", "Deleted"};
  int y = H - 64, step = 112, mid = W / 2;
  bool prev = fixed_art;
  fixed_art = true;
  Color active = dark ? 0x60a9ff : 0x006ae6;
  box(mid - 177, y - 34, 354, 71, 35, 0, dark ? .19 : .035);
  box(mid - 177, y - 36, 354, 70, 35, dark ? 0x242426 : 0xf5f5f7, 1);
  path(mid - 176.5, y - 35.5, 353, 69, 34);
  src(dark ? WHITE : 0x343445, .09);
  cairo_set_line_width(g, 1);
  cairo_stroke(g);
  for (int i = 0; i < 3; i++) {
    int x = mid + step * (i - 1);
    bool on = i == photos.album;
    Color color = on ? active : dark ? 0xe5e5eb : 0x27272b;
    if (on)
      box(x - 56, y - 30, 112, 58, 29, dark ? 0x454547 : 0xe2e4e8, 1);
    optic_symbol(LIBRARY_ALL + i, x, y - 10, color, .92, on);
    txt(x, y + 14, 13, on ? 660 : 550, color, C, 106, tabs[i]);
    hit(LIBRARY_ALL + i, x - 56, y - 31, 112, 62);
  }
  fixed_art = prev;
}
static void album_view(void) {
  if (photos.index >= 0 && photos.index < photos.count) {
    photo_stage();
    return;
  }
  header("", WHITE, INK);
  const char *const names[] = {"Photos", "Favorites", "Recently Deleted"};
  int title_y = photos.from_camera ? 93 : 50;
  int start = title_y + 38;
  if (photos.from_camera)
    camera_link(12, 31, false);
  txt(29, title_y, 34, 735, INK, L, W - 353, names[photos.album]);
  txt(W - 110, title_y + 3, 16, 520, MUTED, R, 177,
      photos.loading && !photos.count
          ? ""
          : fmt("%d %s", photos.count, photos.count == 1 ? "item" : "items"));
  if (!photos.from_camera) {
    box(W - 85, title_y - 25, 55, 50, 25, chat_fill(), 1);
    optic_control(CAMERA, W - 58, title_y, dark ? 0x65adff : 0x0068ec, false);
  }
  if (!photos.count) {
    icon(PHOTOS, W * .5, H * .43, 82);
    txt(W * .5, H * .43 + 83, 25, 680, INK, C, W - 58,
        photos.loading      ? "Opening Library…"
        : !photos.album     ? "No photos or videos"
        : photos.album == 1 ? "No favorites yet"
                            : "No recently deleted items");
    if (!photos.loading && !photos.album)
      button(photos.from_camera ? CAMERA_RETURN : CAMERA, W * .5 - 100,
             H * .43 + 125, 200, 54, BLUE, WHITE, "Open Camera");
    else if (!photos.loading)
      txt(W * .5, H * .43 + 126, 17, 480, MUTED, C, W - 70,
          photos.album == 1
              ? "Tap the heart on a photo or video to add it here."
              : "Items you remove can be restored here.");
  } else {
    // Preserve the overlapping rows as they move. The same twenty slots
    // cover the visible area plus one partially exposed row on either axis.
    int cols = photos.count < 5 ? (W > H ? 3 : 2) : (W > H ? 5 : 4);
    int rows = (photos.count + cols - 1) / cols;
    int height = H - start - 113;
    int side = (W - 20) / cols;
    int step = MAX((height + (20 / cols) - 2) / (20 / cols - 1),
                   MIN(side, height / MIN(4, rows)));
    if (photos.scroll < 0) {
      int keep = -photos.scroll - 1;
      photos.scroll = MAX(0, (keep / cols) * step - (height - step) / 2);
    }
    photos.scroll = CLAMP(photos.scroll, 0, MAX(0, rows * step - height));
    int first = photos.scroll / step * cols;
    if (photos.cache_from != first) {
      int shift = first - photos.cache_from;
      if (photos.cache_from < 0 || abs(shift) >= 20) {
        for (int i = 0; i < 20; i++)
          discard(&photos.thumb[i]);
        memset(photos.tried, 0, sizeof photos.tried);
      } else {
        for (int j = 0; j < 20; j++) {
          int i = shift < 0 ? 19 - j : j, prev = i + shift;
          discard(&photos.thumb[i]);
          bool keep = prev >= 0 && prev < 20;
          photos.tried[i] = keep && photos.tried[prev];
          if (keep)
            photos.thumb[i] = g_steal_pointer(&photos.thumb[prev]);
        }
      }
      photos.cache_from = photos.offset = first;
    }
    app_list(&photos.scroll, (VelaRect){7, start, W - 13, height}, photos.count,
             cols, step, photos.epoch, photo_cell, false);
  }
  photo_tabs();
}
