// Wayland touch ids are opaque and reusable. All positions within a frame
// must be consumed together, especially when a pair changes direction.
struct contact {
  int32_t id;
  bool used, moved;
  double x, y, start_x, start_y;
};
enum touch_mode {
  PRIMARY,
  INK_STREAMS,
  SKETCH_STREAMS,
  MEDIA_PAIR,
  KEY_ROLL,
  HOME_DRAG,
  FOUR_FINGERS,
  DRAIN
};
static struct {
  struct contact point[TOUCH_LIMIT];
  struct wl_surface *owner;
  enum touch_mode mode;
  int count, primary, page, editor, layer;
  unsigned sketch;
  double cx, cy, span;
  bool shifted;
} contacts;
static struct {
  unsigned epoch;
  int64_t time;
  double x, y;
  bool immersive;
} photo_tap;

static int slot_for_touch(int32_t id) {
  for (int i = 0; i < TOUCH_LIMIT; i++)
    if (contacts.point[i].used && contacts.point[i].id == id)
      return i;
  return -1;
}
static void sketch_point(int slot, int phase, double x, double y) {
  if (page != SKETCH || panel || edit)
    return;
  if (phase == TOUCH)
    contacts.sketch |= 1u << slot;
  if (!(contacts.sketch & (1u << slot)))
    return;
  extra(SKETCH - CONVERT, vela_contact_event(slot, phase), x, y);
  if (phase == RELEASE)
    contacts.sketch &= ~(1u << slot);
  dirty = true;
}
static void forget_touches(void) {
  if (contacts.mode == SKETCH_STREAMS && contacts.sketch)
    for (int i = 0; i < TOUCH_LIMIT; i++)
      sketch_point(i, RELEASE, contacts.point[i].x, contacts.point[i].y);
  if (contacts.count) {
    clear_navigation();
    pressed = -1;
    erase_at = 0;
    preview_clear();
  }
  if (contacts.shifted)
    shift = false;
  contacts = (typeof(contacts)){0};
  photo_tap.time = 0;
}
static bool viewing_media(void) {
  return !panel && !edit && !clock_app.ringing && !navigation.edge &&
         ((page == PHOTOS && photos.index >= 0 && photos.image &&
           !photos.info) ||
          ((page == CAMERA || page == MAGNIFIER) && cam.active &&
           cam.dev.frames));
}
// Re-anchor at every change in membership. Adding a third finger or lifting
// the original finger must never jump to another part of the image.
static void media_gesture(bool rebase) {
  if (!viewing_media() || !contacts.count)
    return;
  double cx = 0, cy = 0, span = 0;
  int n = 0;
  for (int i = 0; i < TOUCH_LIMIT; i++) {
    struct contact *p = &contacts.point[i];
    if (!p->used)
      continue;
    if (!n) {
      cx = p->x;
      cy = p->y;
    } else {
      span = hypot(p->x - cx, p->y - cy);
      cx = (p->x + cx) * .5;
      cy = (p->y + cy) * .5;
      break;
    }
    n++;
  }
  if (!rebase) {
    double ratio = contacts.span >= 12 && span >= 12 ? span / contacts.span : 1;
    if (page == PHOTOS)
      zoom_photo(photos.zoom * ratio, contacts.cx, contacts.cy, cx, cy);
    else if (ratio != 1) {
      cam.zoom = CLAMP(cam.zoom + log2(ratio), 0., page == MAGNIFIER ? 3. : 2.);
      media_transform = true;
    }
  }
  contacts.cx = cx;
  contacts.cy = cy;
  contacts.span = span;
}
static bool rolling_key(int id) {
  return (id >= EDIT && id < EDIT + 30) || id == EDIT + 33;
}
static bool continue_keyboard(int slot) {
  struct contact *p = &contacts.point[slot];
  int id = at(p->x, p->y);
  if (!(edit || panel == SYSTEM_KEYS) || !rolling_key(id) ||
      contacts.page != page || contacts.editor != edit ||
      contacts.layer != panel)
    return false;
  if (contacts.primary >= 0) {
    struct contact *old = &contacts.point[contacts.primary];
    if (pressed == EDIT + 30) {
      end(old->x, old->y, true);
      contacts.shifted = true;
    } else if (rolling_key(pressed)) {
      // Commit in down order. The older finger's release is now inert.
      end(old->x, old->y, false);
    } else
      return false;
  }
  if (contacts.shifted)
    shift = true;
  contacts.mode = KEY_ROLL;
  contacts.primary = slot;
  begin(p->x, p->y);
  return true;
}
static void touchframe(void *d, struct wl_touch *t) {
  if (!contacts.count || locked)
    return;
  bool moved = false;
  for (int i = 0; i < TOUCH_LIMIT; i++) {
    struct contact *p = &contacts.point[i];
    if (!p->used || !p->moved)
      continue;
    p->moved = false;
    moved = true;
    if (contacts.mode == INK_STREAMS) {
      if (page == FREEFORM && !panel)
        stroke_point(i, p->x, p->y, false);
      continue;
    }
    if (contacts.mode == SKETCH_STREAMS) {
      sketch_point(i, MOVE, p->x, p->y);
      continue;
    }
    if (contacts.mode == HOME_DRAG && i != contacts.primary) {
      double dx = p->x - p->start_x;
      if (page == HOME && desk.held >= 0 && fabs(dx) > 64 &&
          fabs(dx) > 1.28 * fabs(p->y - p->start_y)) {
        turn_page(desk.sheet + (dx < 0 ? 1 : -1), ms());
        desk.edge = 0;
        desk.target = -1;
        p->start_x = p->x;
        p->start_y = p->y;
        // Keep the original icon attached while the page settles.
        contacts.mode = PRIMARY;
      }
      continue;
    }
    if (contacts.primary != i || contacts.mode == DRAIN ||
        contacts.mode == FOUR_FINGERS || contacts.mode == MEDIA_PAIR)
      continue;
    if (contacts.mode == PRIMARY && page == PHOTOS && pressed == PICTURE_FULL &&
        photos.zoom > 1 && viewing_media() &&
        hypot(p->x - p->start_x, p->y - p->start_y) > 4) {
      end(p->start_x, p->start_y, true);
      contacts.mode = MEDIA_PAIR;
      contacts.cx = p->start_x;
      contacts.cy = p->start_y;
      contacts.span = 0;
      photo_tap.time = 0;
    } else
      motion(p->x, p->y);
  }
  if (moved && contacts.mode == MEDIA_PAIR)
    media_gesture(false);
}
static void down(void *d, struct wl_touch *t, uint32_t s, uint32_t time,
                 struct wl_surface *a, int32_t id, wl_fixed_t x, wl_fixed_t y) {
  if (locked || !accepts_contact(a) || contacts.count >= TOUCH_LIMIT ||
      (contacts.count && contacts.owner != a) || slot_for_touch(id) >= 0)
    return;
  touchframe(d, t);
  int i = 0;
  while (i < TOUCH_LIMIT && contacts.point[i].used)
    ++i;
  if (i == TOUCH_LIMIT)
    return;
  double xx = wl_fixed_to_double(x), yy = wl_fixed_to_double(y);
  if (!contacts.count) {
    contacts = (typeof(contacts)){
        .owner = a, .primary = i, .page = page, .editor = edit, .layer = panel};
  }
  struct contact *p = &contacts.point[i];
  *p = (struct contact){id, true, false, xx, yy, xx, yy};
  contacts.count++;
  if (contacts.count == 1) {
    if (a == side_strip || a == floor_strip)
      start_navigation(a == side_strip ? NAV_LEFT : NAV_BOTTOM, xx, yy, ms());
    else if (a == edge)
      edge_begin(xx, yy);
    else {
      begin(xx, yy);
      if (page == FREEFORM && pressed == STROKE && board.down)
        contacts.mode = INK_STREAMS;
      if (page == SKETCH && pressed == TOUCH) {
        contacts.mode = SKETCH_STREAMS;
        contacts.sketch = 1;
      }
    }
    return;
  }
  if (contacts.mode == SKETCH_STREAMS) {
    if (at(xx, yy) == TOUCH)
      sketch_point(i, TOUCH, xx, yy);
    return;
  }
  if (contacts.mode == INK_STREAMS) {
    board.tail[i] = -1;
    if (page == FREEFORM && !panel && at(xx, yy) == STROKE)
      stroke_point(i, xx, yy, true);
    return;
  }
  if (contacts.mode == DRAIN || contacts.mode == FOUR_FINGERS ||
      contacts.page != page || navigation.edge || a == edge ||
      (panel && a != overlay))
    return;
  if ((contacts.mode == PRIMARY || contacts.mode == KEY_ROLL) &&
      continue_keyboard(i))
    return;
  if (a != surface || panel || edit || clock_app.ringing)
    return;
  if (viewing_media()) {
    if (contacts.mode != MEDIA_PAIR) {
      struct contact *first = &contacts.point[contacts.primary];
      end(first->x, first->y, true);
      photo_tap.time = 0;
      contacts.mode = MEDIA_PAIR;
    }
    media_gesture(true);
    return;
  }
  if (page == HOME && desk.arranging && desk.tracking && desk.held >= 0) {
    contacts.mode = HOME_DRAG;
    return;
  }
  if (contacts.count == 4 && page != SWITCHER && !panel && !edit &&
      !device.key && pressed != BRIGHT && pressed != VOL_SLIDER &&
      pressed != TOUCH) {
    struct contact *first = &contacts.point[contacts.primary];
    end(first->x, first->y, true);
    contacts.mode = FOUR_FINGERS;
  }
}
static void move_touch(void *d, struct wl_touch *t, uint32_t time, int32_t id,
                       wl_fixed_t x, wl_fixed_t y) {
  int i = slot_for_touch(id);
  if (i < 0 || locked)
    return;
  struct contact *p = &contacts.point[i];
  p->x = wl_fixed_to_double(x);
  p->y = wl_fixed_to_double(y);
  p->moved = true;
}
static void up(void *d, struct wl_touch *t, uint32_t s, uint32_t time,
               int32_t id) {
  touchframe(d, t);
  int i = slot_for_touch(id);
  if (i < 0)
    return;
  struct contact p = contacts.point[i];
  contacts.point[i].used = false;
  --contacts.count;
  if (contacts.mode == SKETCH_STREAMS) {
    sketch_point(i, RELEASE, p.x, p.y);
    if (!contacts.count)
      pressed = -1;
  } else if (contacts.mode == INK_STREAMS) {
    if (!contacts.count) {
      pressed = -1;
      finish_stroke(locked);
    }
  } else if (contacts.mode == MEDIA_PAIR) {
    if (contacts.count)
      media_gesture(true);
    else {
      if (page == PHOTOS && photos.zoom < 1.025)
        zoom_photo(1, 0, 0, 0, 0);
      dirty = true;
    }
  } else if (contacts.mode == FOUR_FINGERS) {
    double dx = p.x - p.start_x, dy = p.y - p.start_y;
    int n = 1;
    for (int j = 0; j < TOUCH_LIMIT; j++)
      if (contacts.point[j].used) {
        dx += contacts.point[j].x - contacts.point[j].start_x;
        dy += contacts.point[j].y - contacts.point[j].start_y;
        n++;
      }
    contacts.mode = DRAIN;
    if (!locked && !panel && page == contacts.page) {
      if (-dy > n * 64 && -dy > 1.25 * fabs(dx))
        open_target(SWITCHER);
      else if (fabs(dx) > n * 82 && fabs(dx) > 1.25 * fabs(dy))
        previous_task();
    }
  } else if (contacts.mode == KEY_ROLL && i == 0 && contacts.shifted) {
    // Modifier may lift before the key. Preserve its effect through key-up.
    contacts.shifted = false;
    if (contacts.primary < 0)
      shift = false;
    dirty = true;
  } else if (contacts.mode != DRAIN && contacts.primary == i) {
    contacts.primary = -1;
    if (contacts.count && contacts.mode != KEY_ROLL)
      contacts.mode = DRAIN;
    bool photo = !locked && viewing_media() && page == PHOTOS &&
                 pressed == PICTURE_FULL && at(p.x, p.y) == PICTURE_FULL &&
                 hypot(p.x - p.start_x, p.y - p.start_y) < 18;
    bool twice = photo && photo_tap.time && photo_tap.epoch == photos.epoch &&
                 ms() - photo_tap.time < 310 &&
                 hypot(p.x - photo_tap.x, p.y - photo_tap.y) < 38;
    if (twice) {
      end(p.x, p.y, true);
      photos.immersive = photo_tap.immersive;
      zoom_photo(photos.zoom > 1 ? 1 : 2.5, p.x, p.y, p.x, p.y);
      photo_tap.time = 0;
      dirty = true;
    } else {
      photo_tap = (typeof(photo_tap)){photos.epoch, photo ? ms() : 0, p.x, p.y,
                                      photos.immersive};
      end(p.x, p.y, locked);
    }
  }
  if (!contacts.count && contacts.shifted)
    shift = false;
}
static void cancel_touch(void *d, struct wl_touch *t) {
  if (!contacts.count)
    return;
  int primary = contacts.primary;
  if (contacts.mode == INK_STREAMS) {
    pressed = -1;
    finish_stroke(true);
  } else if (contacts.mode != SKETCH_STREAMS && primary >= 0 &&
             contacts.point[primary].used && contacts.mode != DRAIN &&
             contacts.mode != FOUR_FINGERS && contacts.mode != MEDIA_PAIR) {
    struct contact p = contacts.point[primary];
    end(p.x, p.y, true);
  }
  forget_touches();
  dirty = true;
}
