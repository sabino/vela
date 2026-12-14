// Native views share a single address space. Record their last usable
// presentation, not a new process or screenshot service for each view.
enum {
  SWITCH_REQUEST = -14001,
  SWITCHER = 11000,
  SWITCH_CLEAR,
  SWITCH_CONFIRM,
  SWITCH_CANCEL,
  SWITCH_EARLIER,
  SWITCH_LATER,
  SWITCH_OPEN = 11100,
  SWITCH_CLOSE = 12000
};
struct win {
  struct zwlr_foreign_toplevel_handle_v1 *top;
  struct win *next;
  cairo_surface_t *preview;
  bool minimized, browser, active, closing, sized, wants_keys;
  int serial;
  int64_t used;
  char app_id[156], title[128], key[196];
};
static struct win *wins;
static struct wl_seat *seat;
struct recent_view {
  int id;
  char key[196], title[96];
  int64_t used, touched;
  cairo_surface_t *preview;
};
static struct {
  struct recent_view native[36];
  struct {
    char key[196];
    int64_t until;
  } pending[6];
  int64_t order, down;
  int sequence, first, total;
  // Window serials survive reordering. Never guess the origin from card 0.
  int origin, origin_serial;
  bool parked, origin_closed;
  int held, shift;
  double dy;
  bool confirm, dragging;
  cairo_surface_t *background;
  struct card {
    int serial, id;
    int64_t used;
    char key[196], title[96];
  } cards[MAX_EXTERNAL + 40];
} tasks;
static struct win *window_for_serial(int serial) {
  for (struct win *w = wins; w; w = w->next)
    if (w->serial == serial)
      return w;
  return NULL;
}
static bool native_task(int id) {
  return id > HOME && id < COUNT(ids) && id != CONTROL && id != SEARCH &&
         id != WIFI && id != BT && id != LIBRARY;
}
static struct recent_view *recent_for(int id, const char *key, bool create) {
  struct recent_view *oldest = tasks.native;
  for (int i = 0; i < COUNT(tasks.native); i++) {
    struct recent_view *r = tasks.native + i;
    if (r->used && (key ? !strcmp(key, r->key) : (!*r->key && id == r->id)))
      return r;
    if (r->used < oldest->used)
      oldest = r;
  }
  if (!create)
    return NULL;
  discard(&oldest->preview);
  *oldest = (struct recent_view){.id = id};
  if (key)
    g_strlcpy(oldest->key, key, sizeof oldest->key);
  return oldest;
}
static void recent_visit(int id) {
  if (!native_task(id))
    return;
  struct recent_view *r = recent_for(id, NULL, true);
  r->used = ++tasks.order;
  g_strlcpy(r->title, names[id], sizeof r->title);
}
// The switcher keeps only a small RGB565 image per app, on the device.
// Keep visible cards sharp, then reduce older images to stay within ~2 MiB.
enum { PREVIEW_EDGE = 320, PREVIEW_SMALL = 144, PREVIEW_LIMIT = 32 };
static void shrink_preview(cairo_surface_t **slot) {
  int w = cairo_image_surface_get_width(*slot),
      h = cairo_image_surface_get_height(*slot);
  int dw = MAX(1, w * PREVIEW_SMALL / MAX(w, h)),
      dh = MAX(1, h * PREVIEW_SMALL / MAX(w, h));
  cairo_surface_t *small =
      cairo_image_surface_create(CAIRO_FORMAT_RGB16_565, dw, dh);
  if (!cairo_surface_status(small)) {
    cairo_t *cr = cairo_create(small);
    paint_crop(cr, *slot, 0, 0, dw, dh, 0, false, 1, true);
    cairo_destroy(cr);
  } else
    discard(&small);
  discard(slot);
  *slot = small;
}
struct preview_budget {
  int count, large;
  int64_t oldest, last_big;
  cairo_surface_t **drop, **shrink;
};
static void count_preview(struct preview_budget *b, cairo_surface_t **slot,
                          int64_t used) {
  if (!*slot)
    return;
  b->count++;
  if (used < b->oldest) {
    b->oldest = used;
    b->drop = slot;
  }
  if (MAX(cairo_image_surface_get_width(*slot),
          cairo_image_surface_get_height(*slot)) > PREVIEW_SMALL) {
    b->large++;
    if (used < b->last_big) {
      b->last_big = used;
      b->shrink = slot;
    }
  }
}
static void trim_previews(void) {
  struct preview_budget budget = {.oldest = INT64_MAX, .last_big = INT64_MAX};
  for (int i = 0; i < COUNT(tasks.native); i++) {
    struct recent_view *r = tasks.native + i;
    count_preview(&budget, &r->preview, r->used);
  }
  for (struct win *w = wins; w; w = w->next)
    count_preview(&budget, &w->preview, w->used);
  if (budget.count >= PREVIEW_LIMIT && budget.drop)
    discard(budget.drop);
  if (budget.large >= 6 && budget.shrink && *budget.shrink)
    shrink_preview(budget.shrink);
}
static cairo_surface_t *preview_buffer(cairo_surface_t **slot, int w, int h) {
  if (w < 1 || h < 1)
    return NULL;
  int edge = MAX(w, h);
  int pw = MAX(1, (w * PREVIEW_EDGE + edge / 2) / edge);
  int ph = MAX(1, (h * PREVIEW_EDGE + edge / 2) / edge);
  if (*slot && (pw != cairo_image_surface_get_width(*slot) ||
                ph != cairo_image_surface_get_height(*slot)))
    discard(slot);
  if (!*slot) {
    trim_previews();
    *slot = cairo_image_surface_create(CAIRO_FORMAT_RGB16_565, pw, ph);
    if (cairo_surface_status(*slot)) {
      discard(slot);
      return NULL;
    }
  }
  return *slot;
}
static bool preview_allowed(void) {
  return !locked && edit != PASSWORD && edit != QUERY && !device.key &&
         !(page == CODEX &&
           (chat.view == SHOW_ACCOUNT || chat.view == RECORD_INFO));
}
static void recent_snapshot(cairo_surface_t *src) {
  if (panel || covered || !native_task(page) || H < 680 || clock_app.ringing)
    return;
  struct recent_view *r = recent_for(page, NULL, false);
  if (!r)
    return;
  if (!preview_allowed()) {
    discard(&r->preview);
    return;
  }
  // Live media and ink have separate textures. Capture their final frame
  // once on departure rather than reading the GPU back every frame.
  bool live_tick =
      (page == CLOCK && watch_at) || (page == CODEX && chat.task == ASK);
  if (media_layer || (live_tick && r->preview && ms() - r->touched < 180))
    return;
  cairo_surface_t *dest = preview_buffer(&r->preview, W, H);
  if (!dest)
    return;
  cairo_t *cr = cairo_create(dest);
  cairo_scale(cr, cairo_image_surface_get_width(dest) / (double)W,
              cairo_image_surface_get_height(dest) / (double)H);
  cairo_set_source_surface(cr, src, 0, 0);
  cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
  cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
  cairo_paint(cr);
  cairo_destroy(cr);
  r->touched = ms();
}
static void finish_recent(void) {
  if (!native_task(page) || covered || locked || panel || !preview_allowed())
    return;
  struct recent_view *r = recent_for(page, NULL, false);
  if (!r)
    return;
  bool ink = page == FREEFORM && board.sheet && r->preview;
  bool lens =
      (page == CAMERA || page == MAGNIFIER) && cam.active && cam.dev.frames;
  bool clip = page == PHOTOS && photos.image && photos.playing;
  if (!ink && !lens && !clip)
    return;
  cairo_surface_t *dest = preview_buffer(&r->preview, W, H);
  if (!dest)
    return;
  int w = cairo_image_surface_get_width(dest),
      h = cairo_image_surface_get_height(dest);
  cairo_t *cr = cairo_create(dest);
  if (ink) {
    cairo_scale(cr, w / (double)W, h / (double)H);
    cairo_rectangle(cr, 25, 92, board.width, board.height);
    cairo_clip(cr);
    cairo_set_source_surface(cr, board.sheet, 25, 92);
    cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
  } else {
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_paint(cr);
    paint_crop(cr, lens ? cam.dev.buf : photos.image, 0, 0, w, h,
               lens ? lens_rotation() : photos.turn, lens && cam.lens,
               lens          ? 1 << cam.zoom
               : photos.zoom ? 2
                             : 1,
               lens || photos.zoom);
  }
  cairo_destroy(cr);
  r->touched = ms();
}
static void purge_previews(void) {
  for (int i = 0; i < COUNT(tasks.native); i++)
    discard(&tasks.native[i].preview);
  for (struct win *w = wins; w; w = w->next)
    discard(&w->preview);
}
static void activate_window(struct win *w) {
  if (!w || !seat)
    return;
  resume_game(w->key);
  w->closing = false;
  w->used = ++tasks.order;
  zwlr_foreign_toplevel_handle_v1_unset_minimized(w->top);
  zwlr_foreign_toplevel_handle_v1_activate(w->top, seat);
}
static const char *running_title(const char *key) {
  if (!strcmp(key, "opaline"))
    return "YouTube";
  if (!strcmp(key, "browser"))
    return "Browser";
  if (!strcmp(key, "terminal"))
    return "Terminal";
  if (!strcmp(key, "maps"))
    return "Maps";
  int id = catalog_id(key);
  return id < 0 ? NULL : app_title(id);
}
static int task_id(const char *key) {
  if (!strcmp(key, "opaline"))
    return OPALINE;
  if (!strcmp(key, "browser"))
    return WEB;
  if (!strcmp(key, "terminal"))
    return TERMINAL;
  if (!strcmp(key, "maps"))
    return MAPS;
  return catalog_id(key);
}
static bool reuse_window(const char *key) {
  if (!key || !*key)
    return false;
  for (struct win *w = wins; w; w = w->next)
    if (!strcmp(w->key, key)) {
      activate_window(w);
      return true;
    }
  return false;
}
static void clear_launch(const char *key) {
  for (int j = 0; j < COUNT(tasks.pending); j++)
    if (!strcmp(tasks.pending[j].key, key))
      tasks.pending[j].until = 0;
}
static bool begin_external(const char *key) {
  if (offline)
    return true;
  if (reuse_window(key))
    return false;
  const char *other = other_tux_entry(key);
  if (other && reuse_window(other))
    return false;
  int i = 0;
  int64_t now = ms();
  for (int j = 0; j < COUNT(tasks.pending); ++j) {
    if (tasks.pending[j].until > now && !strcmp(tasks.pending[j].key, key)) {
      message("Opening…");
      return false;
    }
    if (tasks.pending[j].until < tasks.pending[i].until)
      i = j;
  }
  tasks.pending[i].until = now + (!strcmp(key, "browser") ? 90000 : 15000);
  g_strlcpy(tasks.pending[i].key, key, sizeof tasks.pending[i].key);
  return true;
}
static void identify_window(struct win *w) {
  if (!*w->app_id)
    return;
  const char *id = w->app_id;
  w->browser = !g_ascii_strcasecmp(id, "vela-browser") ||
               !g_ascii_strcasecmp(id, "firefox") ||
               !g_ascii_strcasecmp(id, "firefox-esr") ||
               !g_ascii_strcasecmp(id, "librewolf") ||
               !g_ascii_strcasecmp(id, "vela-firefox");
  if (w->browser)
    g_strlcpy(w->key, "browser", sizeof w->key);
  else if (!g_ascii_strcasecmp(id, "vela-opaline") ||
           !g_ascii_strcasecmp(id, "opaline"))
    g_strlcpy(w->key, "opaline", sizeof w->key);
  else if (!g_ascii_strcasecmp(id, "foot"))
    g_strlcpy(w->key, "terminal", sizeof w->key);
  if (!*w->key &&
      (!g_ascii_strcasecmp(id, "supertux2") ||
       !g_ascii_strcasecmp(id, "supertux") ||
       !g_ascii_strcasecmp(id, "org.supertuxproject.SuperTux")) &&
      client_for("desktop/supertux-screenpad.desktop"))
    strcpy(w->key, "desktop/supertux-screenpad.desktop");
  if (!*w->key)
    for (int i = 0; i < catalog_count; i++) {
      struct entry *e = catalog + i;
      if (e->project)
        continue;
      const char *k = e->key + 8;
      int n = strlen(k) - 8;
      if (n > 0 && (int)strlen(id) == n && !g_ascii_strncasecmp(id, k, n)) {
        g_strlcpy(w->key, e->key, sizeof w->key);
        break;
      }
    }
  int newest = -1;
  for (int j = 0; j < COUNT(tasks.pending); ++j) {
    if (tasks.pending[j].until <= ms())
      continue;
    const char *key = tasks.pending[j].key;
    if (!strcmp(w->key, key)) {
      newest = j;
      break;
    }
    if (!*w->key &&
        (newest < 0 || tasks.pending[j].until > tasks.pending[newest].until))
      newest = j;
  }
  if (newest >= 0) {
    g_strlcpy(w->key, tasks.pending[newest].key, sizeof w->key);
    tasks.pending[newest].until = 0;
  }
  if (!*w->key && !g_ascii_strcasecmp(id, "vela-app"))
    for (int i = 0; i < catalog_count; i++)
      if (catalog[i].project && !strcmp(catalog[i].title, w->title)) {
        g_strlcpy(w->key, catalog[i].key, sizeof w->key);
        break;
      }
}
static int compare_recent(const void *a, const void *b) {
  int64_t x = ((const struct card *)a)->used,
          y = ((const struct card *)b)->used;
  return x > y ? -1 : x < y;
}
static int switch_columns(void) { return W >= 910 ? 3 : 2; }
static int switch_count(void) {
  int cols = switch_columns();
  return tasks.total > cols ? cols * 2 : cols;
}
static void rebuild_tasks(void) {
  tasks.total = 0;
  for (struct win *w = wins; w && tasks.total < COUNT(tasks.cards);
       w = w->next) {
    if (w->closing)
      continue;
    struct card *c = tasks.cards + tasks.total++;
    *c = (struct card){
        .serial = w->serial, .used = w->used, .id = task_id(w->key)};
    const char *name = running_title(w->key);
    g_strlcpy(c->key, w->key, sizeof c->key);
    g_strlcpy(c->title, name ?: (*w->app_id ? w->app_id : "Window"),
              sizeof c->title);
  }
  for (int i = 0; i < COUNT(tasks.native) && tasks.total < COUNT(tasks.cards);
       ++i) {
    struct recent_view *r = tasks.native + i;
    if (!r->used)
      continue;
    if (*r->key) {
      int j = 0;
      while (j < tasks.total && strcmp(tasks.cards[j].key, r->key))
        j++;
      if (j < tasks.total)
        continue;
      r->id = task_id(r->key);
      if (r->id < 0 || !available(r->id))
        continue;
    } else if (!available(r->id))
      continue;
    struct card *c = tasks.cards + tasks.total++;
    *c = (struct card){.id = r->id, .used = r->used};
    g_strlcpy(c->key, r->key, sizeof c->key);
    g_strlcpy(c->title, r->title, sizeof c->title);
  }
  qsort(tasks.cards, tasks.total, sizeof(struct card), compare_recent);
  tasks.first = CLAMP(tasks.first, 0, MAX(0, tasks.total - switch_count()));
}
// All three paths (hit testing, rendering and animation) use the same
// rectangle so the source window comes to rest precisely on the card.
struct task_rect {
  int x, y, w, h;
};
static struct task_rect task_rect_at(int index) {
  int cols = switch_columns(), visible = MIN(tasks.total, switch_count());
  int j = index - tasks.first, rows = visible > cols ? 2 : 1;
  if (j < 0 || j >= visible)
    return (struct task_rect){0};
  int gap = 26, vertical = 86;
  cols = MIN(cols, visible);
  double ratio = H / (double)W;
  int maxh = (H - 258 - (rows - 1) * vertical) / rows;
  int w = MIN((W - 80 - gap * (cols - 1)) / cols, (int)(maxh / ratio));
  int h = (int)round(w * ratio), line_count = MIN(visible, cols);
  int y = (H - rows * h - (rows - 1) * vertical) / 2 + 24;
  return (struct task_rect){(W - line_count * w - (line_count - 1) * gap) / 2 +
                                (j % cols) * (w + gap),
                            y + (j / cols) * (h + vertical), w, h};
}
static cairo_surface_t *task_preview(const struct card *c) {
  if (c->serial) {
    struct win *win = window_for_serial(c->serial);
    return win ? win->preview : NULL;
  }
  struct recent_view *r = recent_for(c->id, *c->key ? c->key : NULL, false);
  return r ? r->preview : NULL;
}
static struct {
  struct task_rect box;
  int from_serial, open_id, focus;
  bool fold, external, reveal;
} flight;
static cairo_surface_t *reveal_preview(void) {
  struct win *w = flight.reveal ? window_for_serial(flight.from_serial) : NULL;
  return w && !w->closing ? w->preview : NULL;
}
static int foreground_serial(void) {
  struct win *current = NULL;
  for (struct win *w = wins; w; w = w->next)
    if (!w->minimized && (!current || w->active ||
                          (!current->active && w->used > current->used)))
      current = w;
  return current ? current->serial : 0;
}
static void target_card(int source, int serial) {
  flight = (typeof(flight)){.focus = -1};
  for (int i = 0; i < tasks.total; i++) {
    struct card *c = tasks.cards + i;
    if (serial ? c->serial != serial
               : c->serial || c->id != source || !native_task(source))
      continue;
    if (i >= switch_count())
      tasks.first = i;
    flight.box = task_rect_at(i);
    flight.focus = i;
    flight.external = !!serial;
    flight.from_serial = serial;
    flight.fold = flight.box.w > 0 && task_preview(c) && !reduce;
    return;
  }
}
static cairo_surface_t *flight_image(void) {
  if (!flight.fold || flight.focus < 0 || flight.focus >= tasks.total)
    return NULL;
  return task_preview(&tasks.cards[flight.focus]);
}
static void leave_tasks(void) {
  discard(&tasks.background);
  tasks.dragging = tasks.confirm = false;
  tasks.held = -1;
  tasks.dy = tasks.shift = 0;
}
static void switcher_background(void) {
  if (!tasks.background ||
      cairo_image_surface_get_width(tasks.background) != W ||
      cairo_image_surface_get_height(tasks.background) != H) {
    discard(&tasks.background);
    tasks.background = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    cairo_t *cr = cairo_create(tasks.background);
    wallpaper_paint(cr, W, H, wallpaper, dark, true);
    cairo_set_source_rgba(cr, .015, .018, .07, .5);
    cairo_paint(cr);
    cairo_destroy(cr);
  }
  cairo_set_source_surface(g, tasks.background, 0, 0);
  cairo_paint(g);
}
static void switcher_view(void) {
  bool prev = fixed_art;
  fixed_art = true;
  switcher_background();
  rebuild_tasks();
  int visible = MIN(tasks.total, switch_count());
  txt(38, 61, 33, 720, WHITE, L, W - 255, "App Switcher");
  if (!tasks.total) {
    txt(W * .5, H * .5 - 10, 24, 610, WHITE, C, W - 72, "No recent apps");
    button(HOME, W * .5 - 78, H * .5 + 45, 156, 48, WHITE, 0x0a63da, "Home");
  } else {
    button(SWITCH_CLEAR, W - 170, 38, 136, 47, 0x343745, WHITE, "Close All");
    for (int j = 0; j < visible; j++) {
      int i = tasks.first + j;
      struct card c = tasks.cards[i];
      struct task_rect cell = task_rect_at(i);
      int x = cell.x + tasks.shift, w = cell.w, h = cell.h;
      int top = cell.y + (tasks.held == i ? (int)tasks.dy : 0);
      int id = c.id > 0 ? c.id : LIBRARY;
      bool paused = c.serial && game_paused(c.key);
      bool running =
          c.serial || (id == CODEX && (chat.task || voice_installer)) ||
          (id == CLOCK && (watch_at || clock_app.deadline)) ||
          (id == WEATHER && weather_job) || (id == STORE && transfer >= 0) ||
          ((id == CAMERA || id == PHOTOS) && codex_media_busy()) ||
          ((id == MEMOS || id == MUSIC) && audio.recording);
      if (running) {
        dot(x + 21, top - 37, 30, 0x34dba0, .12);
        dot(x + 21, top - 37, 26, 0x34dba0, .14);
      }
      icon(id, x + 21, top - 37, 39);
      if (running) {
        dot(x + 38, top - 21, 8.5, 0x101323, 1);
        dot(x + 38, top - 21, 5.7, paused ? 0xffbd52 : 0x40e18d, 1);
      }
      txt(x + 55, top - 46, 17, 660, WHITE, L, w - 104, c.title);
      txt(x + 55, top - 25, 13.5, 560,
          paused    ? 0xffd78b
          : running ? 0x86f4b4
                    : 0xd2d3dd,
          L, w - 104,
          paused    ? "Paused"
          : running ? "Running"
                    : "Recent");
      dot(x + w - 21, top - 37, 16, 0x171a24, .73);
      line(x + w - 26, top - 42, x + w - 16, top - 32, 2, WHITE, 1);
      line(x + w - 26, top - 32, x + w - 16, top - 42, 2, WHITE, 1);
      box(x, top + 8, w, h, 26, 0x030716, .25);
      box(x, top, w, h, 26, dark ? 0x1e1f24 : 0xf4f4f9, 1);
      cairo_surface_t *preview = task_preview(&c);
      if (preview) {
        cairo_save(g);
        path(x, top, w, h, 26);
        cairo_clip(g);
        double ratio_src = (double)cairo_image_surface_get_width(preview) /
                           cairo_image_surface_get_height(preview);
        bool rotated = (ratio_src > 1) != (w > h);
        if (rotated)
          box(x, top, w, h, 0, 0x191a20, 1);
        paint_crop(g, preview, x, top, w, h, 0, false, 1, !rotated);
        cairo_restore(g);
      } else {
        Color hue = id >= EXTERNAL ? 0x587f96 : colors[id];
        Color light = dark ? mix_color(0x24252b, hue, .18)
                           : mix_color(0xf8f9ff, hue, .11);
        Color shade = dark ? 0x18181c : 0xf4f5f9;
        grad(x, top, w, h, 26, light, shade);
        int face = MIN(86, h / 3);
        icon(id, x + w * .5, top + h * .5 - 16, face);
        txt(x + w * .5, top + h * .5 + face / 2 + 11, 17, 650,
            dark ? WHITE : INK, C, w - 28, c.title);
      }
      path(x + .65, top + .65, w - 1.3, h - 1.3, 26);
      src(WHITE, .19);
      cairo_set_line_width(g, 1.3);
      cairo_stroke(g);
      if (!tasks.confirm && !tasks.dragging) {
        hit(SWITCH_OPEN + i, x, top, w, h);
        hit(SWITCH_CLOSE + i, x + w - 43, top - 59, 44, 44);
      }
    }
    if (tasks.total > visible) {
      double track = MIN(184., W * .28);
      double start = (W - track) / 2;
      box(start, H - 64, track, 4, 2, WHITE, .2);
      box(start + track * tasks.first / tasks.total, H - 64,
          track * visible / tasks.total, 4, 2, WHITE, .86);
    }
    if (tasks.confirm) {
      nh = 0;
      box(0, 0, W, H, 0, 0x03050f, .5);
      int ox = W / 2 - 216, oy = H / 2 - 106;
      box(ox, oy, 432, 212, 29, dark ? 0x212126 : WHITE, 1);
      Color fg = dark ? WHITE : INK;
      txt(W / 2., oy + 45, 23, 690, fg, C, 389, "Close all apps?");
      txt(W / 2., oy + 84, 16, 470, fg, C, 391,
          "Active Codex work will stop. Windows may");
      txt(W / 2., oy + 108, 16, 470, fg, C, 391, "ask you to save changes.");
      button(SWITCH_CANCEL, ox + 20, oy + 144, 190, 48, dark ? 0x39393e : BG,
             0x0b84ff, "Cancel");
      button(SWITCH_CONFIRM, ox + 222, oy + 144, 190, 48, 0xff3b30, WHITE,
             "Close All");
    }
  }
  box(W * .5 - 70, H - 14, 140, 5, 3, WHITE, .88);
  hit(HOME, W * .5 - 120, H - 33, 240, 33);
  fixed_art = prev;
}
static void close_task(struct card c) {
  if (c.serial ? tasks.origin_serial == c.serial
               : !tasks.origin_serial && !*c.key && tasks.origin == c.id)
    tasks.origin_closed = true;
  if (c.serial) {
    struct win *w = window_for_serial(c.serial);
    if (w && !w->closing) {
      resume_game(w->key);
      w->closing = true;
      zwlr_foreign_toplevel_handle_v1_close(w->top);
    }
  } else if (c.id == CODEX && chat.task)
    stop_turn();
  struct recent_view *r = recent_for(c.id, *c.key ? c.key : NULL, false);
  if (r) {
    discard(&r->preview);
    memset(r, 0, sizeof *r);
  }
}
static void switcher_action(int id) {
  if (id == SWITCH_CLEAR) {
    tasks.confirm = true;
    return;
  }
  if (id == SWITCH_CANCEL) {
    tasks.confirm = false;
    return;
  }
  if (id == SWITCH_CONFIRM && tasks.confirm) {
    tasks.confirm = false;
    for (int i = 0; i < tasks.total; i++)
      close_task(tasks.cards[i]);
    go(HOME);
    return;
  }
  int i = id >= SWITCH_CLOSE ? id - SWITCH_CLOSE : id - SWITCH_OPEN;
  if (i < 0 || i >= tasks.total)
    return;
  struct card c = tasks.cards[i];
  if (id >= SWITCH_CLOSE) {
    close_task(c);
    return;
  }
  flight = (typeof(flight)){.box = task_rect_at(i),
                            .open_id = c.id,
                            .focus = i,
                            .from_serial = c.serial};
  if (c.serial) {
    struct win *w = window_for_serial(c.serial);
    if (w) {
      if (!reduce && !offline && w->preview && !w->closing &&
          flight.box.w > 0) {
        flight.reveal = true;
        dirty = true;
      } else
        activate_window(w);
    }
    return;
  }
  if (*c.key)
    c.id = task_id(c.key);
  if (tasks.parked && c.id == tasks.origin && !*c.key)
    go(c.id);
  else if (c.id > 0)
    action(c.id);
}
static void dismiss_switcher(void) {
  tasks.confirm = false;
  if (!tasks.origin_closed) {
    rebuild_tasks();
    for (int i = 0; i < tasks.total; i++) {
      struct card *c = tasks.cards + i;
      if (tasks.origin_serial ? c->serial != tasks.origin_serial
                              : c->serial || *c->key || c->id != tasks.origin)
        continue;
      // Only expand a card that's actually on screen. If it scrolled off
      // screen return directly, without jumping to another grid first.
      switcher_action(SWITCH_OPEN + i);
      return;
    }
    if (tasks.parked && (tasks.origin == LIBRARY || tasks.origin == MY_APPS)) {
      go(tasks.origin);
      return;
    }
  }
  go(HOME);
}
static void move_task(double x, double y) {
  if (tasks.confirm || !tasks.total)
    return;
  if (!tasks.dragging && hypot(x - press_x, y - press_y) < 10)
    return;
  tasks.dragging = true;
  if (fabs(x - press_x) > fabs(y - press_y)) {
    tasks.dy = 0;
    tasks.shift = CLAMP(x - press_x, -W / 2, W / 2);
  } else if (tasks.held >= 0) {
    tasks.shift = 0;
    tasks.dy = CLAMP(y - press_y, -H * .72, 15);
  }
  dirty = true;
}
static void release_task(double x, double y, int id, bool cancel) {
  if (!cancel && tasks.dragging) {
    if (tasks.held >= 0 && tasks.dy < -(ms() - tasks.down < 260 ? 39 : 76) &&
        fabs(y - press_y) > fabs(x - press_x) * 1.15)
      switcher_action(SWITCH_CLOSE + tasks.held);
    else if (fabs(x - press_x) > 50)
      tasks.first += x < press_x ? 1 : -1;
  } else if (!cancel && id == at(x, y) && id >= 0)
    action(id);
  tasks.held = -1;
  tasks.shift = tasks.dy = 0;
  tasks.dragging = false;
  dirty = true;
}
