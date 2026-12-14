// The same stable identities feed App Store, Home, the switcher and Search.
// Only pinned add-ons own a private executable. System programs and built-ins
// are unregistered here without deleting documents or changing the base OS.
enum {
  GET_APP = 16000,
  DROP_APP = 20000,
  STORE_SEARCH = 24000,
  STORE_UP,
  STORE_DOWN,
  STORE_CANCEL,
  INSTALL_WOLF,
  STORE_FOCUS = 25000
};
static struct {
  int items[MAX_EXTERNAL + 64], n, offset, limit, rows, step, start, origin;
  int focus, featured;
  bool drag, confirm_browser;
  char removal[192];
  pid_t browser_job;
  int64_t poll_at;
  char progress[84];
} shop;
static void show_panel(int kind, bool drag);
static void build_index(void);
static bool shop_game(int id) {
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count)
    return catalog[id - EXTERNAL].game;
  return id >= PAIRS && id <= TRIO;
}
static bool listed(int id) {
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count)
    return !catalog[id - EXTERNAL].alternate;
  return id > HOME && id < COUNT(ids) && !core_component(id);
}
static bool shop_open(int id) {
  return available(id) && (id != WEB || wolf_installed);
}
static const char *shop_caption(int id) {
  if (id >= CONVERT && id <= TRIO)
    return desc[id - CONVERT];
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count) {
    struct entry *e = catalog + id - EXTERNAL;
    if (!strcmp(e->key, "desktop/screenpad-editor.desktop"))
      return "Touch controls for games";
    if (!strcmp(e->key, "desktop/supertux-screenpad.desktop"))
      return "Platform game with touch controls";
    if (!strcmp(e->key, "desktop/neverball.desktop"))
      return "Tilt and roll through obstacle courses";
    return e->project ? "Made on this iPad"
           : e->game  ? "Game on this iPad"
                      : "Linux app";
  }
  switch (id) {
  case TASKS:
    return "Processes, memory and performance";
  case CODEX:
    return "Chat, voice and projects";
  case WEB:
    return "LibreWolf · Firefox engine";
  case CAMERA:
    return "Photos and video with sound";
  case PHOTOS:
    return "Library, favorites and video playback";
  case CALENDAR:
    return "Events and dates";
  case CLOCK:
    return "World clock, stopwatch and timers";
  case NOTES:
    return "Notes and checklists";
  case MUSIC:
    return "Music on this iPad";
  case BOOKS:
    return "Read your library offline";
  case FREEFORM:
    return "Draw and organize ideas";
  case MEMOS:
    return "Record and play audio";
  case TERMINAL:
    return "Command line";
  case MAPS:
    return "Explore OpenStreetMap";
  default:
    return "Built into Vela";
  }
}
static int shop_primary(int id) {
  return id >= CONVERT && id <= TRIO ? PRICE + id - CONVERT : GET_APP + id;
}
static int shop_minus(int id) {
  return id >= CONVERT && id <= TRIO ? REMOVE + id - CONVERT : DROP_APP + id;
}
static void shop_clear(void) {
  *shop.removal = 0;
  shop.confirm_browser = false;
  pending_remove = -1;
}
static void shop_jump(int id) {
  shop_clear();
  game_tab = shop_game(id);
  shop.focus = id;
  shop.offset = 0;
  dirty = true;
}
static void shop_collect(void) {
  refresh_catalog();
  shop.n = 0;
  shop.featured = game_tab ? GAMES : WEB;
  for (int j = 0; j < catalog_count; j++) {
    const char *s = catalog[j].key;
    if (game_tab && !strcmp(s, "desktop/supertux-screenpad.desktop"))
      shop.featured = EXTERNAL + j;
  }
  for (int id = game_tab ? PAIRS : CONVERT; id <= (game_tab ? TRIO : FOCUS);
       id++)
    shop.items[shop.n++] = id;
  for (int j = 0; j < catalog_count; j++) {
    int id = EXTERNAL + j;
    if (listed(id) && shop_game(id) == game_tab && id != shop.featured)
      shop.items[shop.n++] = id;
  }
  if (!game_tab) {
    for (int i = 0; i < COUNT(defaults); i++) {
      int id = defaults[i];
      if (listed(id) && id != WEB && (id < CONVERT || id > TRIO))
        shop.items[shop.n++] = id;
    }
  }
  shop.start = 246;
  int area = H - shop.start - 92;
  shop.rows = MAX(3, area / 78);
  shop.step = area / shop.rows;
  shop.limit = MAX(0, (shop.n - shop.rows) * shop.step);
  if (shop.focus > HOME) {
    for (int i = 0; i < shop.n; i++)
      if (shop.items[i] == shop.focus)
        shop.offset = i * shop.step;
    shop.focus = 0;
  }
  shop.offset = CLAMP(shop.offset, 0, shop.limit);
}
static void store_item_buttons(int id, int right, int cy, bool feature) {
  bool enabled = shop_open(id);
  bool pending = (id == WEB && shop.browser_job) ||
                 (id >= CONVERT && id <= TRIO && transfer == id - CONVERT);
  bool confirm =
      (id >= CONVERT && id <= TRIO)
          ? pending_remove == id - CONVERT
          : (*shop.removal && !g_strcmp0(shop.removal, registration_key(id)));
  bool old = fixed_art;
  fixed_art = true;
  if (enabled && listed(id)) {
    if (confirm)
      button(shop_minus(id), right - 205, cy - 22, 99, 44, 0xe8373f, WHITE,
             "Confirm");
    else {
      int mx = right - 131;
      dot(mx, cy, 15,
          feature ? 0xffffff
          : dark  ? 0x3a3032
                  : 0xffe9eb,
          feature ? .19 : 1);
      line(mx - 6, cy, mx + 6, cy, 2.6, feature ? WHITE : 0xf34249, 1);
      hit(shop_minus(id), mx - 23, cy - 23, 46, 46);
    }
  }
  Color bg = feature ? WHITE : dark ? 0x263749 : 0xeaf3ff;
  button(shop_primary(id), right - 94, cy - 22, 94, 44, bg,
         feature ? 0x0950bf
         : dark  ? 0x62acff
                 : 0x0064df,
         pending   ? "Getting…"
         : enabled ? "Open"
                   : "Get");
  fixed_art = old;
}
static void appstore(void) {
  header("", WHITE, INK);
  shop_collect();
  int w = MIN(888, W - 60), x = (W - w) / 2, mid = W / 2;
  txt(x, 48, 34, 730, INK, L, w - 401, "App Store");
  segment(APPTAB, mid - 102, 26, 109, "Apps", !game_tab);
  segment(GAMETAB, mid + 7, 26, 109, "Games", game_tab);
  box(x + w - 54, 22, 54, 52, 26, BG, 1);
  ring(x + w - 29, 46, 9, 2.35, 1, lettering(INK), 1);
  line(x + w - 22, 53, x + w - 16, 59, 2.6, lettering(INK), 1);
  hit(STORE_SEARCH, x + w - 54, 22, 54, 52);
  int selected = shop.featured;
  bool prev = fixed_art;
  fixed_art = true;
  grad(x, 94, w, 136, 28, game_tab ? 0x213971 : 0x173769,
       game_tab ? 0x08786a : 0x136fe2);
  cairo_save(g);
  path(x, 94, w, 136, 28);
  cairo_clip(g);
  for (int i = 0; i < 7; i++)
    ring(x + w * .72, 243, 54 + i * 29, 1.6, 1, 0xc2edff, .13);
  cairo_restore(g);
  icon(selected, x + 68, 162, 86);
  txt(x + 133, 140, 26, 700, WHITE, L, w - 355, app_title(selected));
  txt(x + 134, 178, 16, 565, 0xe5f3ff, L, w - 370, shop_caption(selected));
  if (selected == WEB)
    txt(x + 134, 205, 13, 530, 0xcae1ff, L, w - 365,
        shop.browser_job ? shop.progress
        : wolf_installed ? "Tabs, bookmarks and private browsing"
                         : "Optional download  ·  About 140 MB");
  store_item_buttons(selected, x + w - 24, 163, true);
  fixed_art = prev;
  cairo_save(g);
  int clip = shop.rows * shop.step;
  cairo_rectangle(g, x, shop.start, w, clip);
  cairo_clip(g);
  for (int i = shop.offset / shop.step;
       i < shop.n && i <= shop.offset / shop.step + shop.rows; i++) {
    int id = shop.items[i],
        cy = shop.start + i * shop.step - shop.offset + shop.step / 2;
    if (i)
      line(x + 85, cy - shop.step / 2, x + w, cy - shop.step / 2, 1,
           lettering(INK), .11);
    icon(id, x + 36, cy, 59);
    txt(x + 86, cy - 12, 19, 635, INK, L, w - 315, app_title(id));
    txt(x + 86, cy + 14, 15, 490, MUTED, L, w - 314, shop_caption(id));
    int first = nh;
    store_item_buttons(id, x + w - 4, cy, false);
    for (int k = first; k < nh; k++) {
      double y = MAX(shop.start, hits[k].y),
             bottom = MIN(shop.start + clip, hits[k].y + hits[k].h);
      hits[k].y = y;
      hits[k].h = MAX(0., bottom - y);
    }
    for (int k = nh - 1; k >= first; k--)
      if (hits[k].h < 10) {
        memmove(hits + k, hits + k + 1, (nh - k - 1) * sizeof(*hits));
        --nh;
      }
  }
  cairo_restore(g);
  if (shop.limit) {
    int ht = MAX(30, clip * shop.rows / shop.n);
    int top = shop.start + (clip - ht) * shop.offset / shop.limit;
    box(x + w + 12, top, 3, ht, 1.5, MUTED, shop.drag ? .7 : .3);
  }
  if (shop.offset)
    button(STORE_UP, x, H - 82, 68, 46, BG, BLUE, "‹");
  if (shop.offset < shop.limit)
    button(STORE_DOWN, x + w - 68, H - 82, 68, 46, BG, BLUE, "›");
  const char *footer =
      pending_remove >= 0 ? "Tap Confirm to remove the package."
      : *shop.removal ? "Remove from Vela? Shared files and personal data stay "
                        "on this iPad."
                      : fmt("%d %s", shop.n + 1,
                            game_tab ? "games and collections" : "apps");
  txt(mid, H - 58, 14.5, 510, MUTED, C, w - 158, footer);
  if (shop.confirm_browser) {
    nh = 0;
    box(0, 0, W, H, 0, 0x030611, .48);
    int y = H / 2 - 157;
    box(mid - 238, y, 476, 314, 32, WHITE, 1);
    icon(WEB, mid, y + 54, 69);
    txt(mid, y + 121, 24, 700, INK, C, 424, "Install LibreWolf?");
    txt(mid, y + 164, 16, 520, MUTED, C, 438,
        "Downloads verified Alpine packages over Wi-Fi.");
    txt(mid, y + 190, 16, 520, MUTED, C, 440,
        "Keep the iPad powered. Saving can take an hour");
    txt(mid, y + 214, 16, 520, MUTED, C, 440, "and other apps may slow down.");
    button(STORE_CANCEL, mid - 213, y + 243, 206, 49, BG, BLUE, "Cancel");
    button(INSTALL_WOLF, mid + 7, y + 243, 206, 49, BLUE, WHITE, "Install");
  }
}
static bool store_drag(double y) {
  if (shop.confirm_browser || !shop.limit || press_y < shop.start ||
      press_y > H - 88)
    return false;
  if (!shop.drag && fabs(press_y - y) < 9)
    return false;
  shop.drag = true;
  pressed = -1;
  shop.offset = CLAMP(shop.origin + (int)(press_y - y), 0, shop.limit);
  dirty = true;
  return true;
}
static void store_poll(int64_t now) {
  if (!shop.browser_job || now < shop.poll_at)
    return;
  shop.poll_at = now + 1100;
  int status = 0;
  pid_t r = waitpid(shop.browser_job, &status, WNOHANG);
  if (!r) {
    if (page == STORE && !locked && !covered) {
      char s[84];
      load("/run/vela-browser-status", s, sizeof s, "Preparing…");
      if (strcmp(s, shop.progress)) {
        g_strlcpy(shop.progress, s, sizeof shop.progress);
        dirty = true;
      }
    }
    return;
  }
  if (r < 0 && errno == EINTR)
    return;
  shop.browser_job = 0;
  if (r > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0) {
    wolf_installed = true;
    if (!registered(WEB))
      register_app(WEB, true);
    message("LibreWolf is ready in Browser.");
  } else
    message("Install failed. Check Wi-Fi and free space.");
}
static bool store_action(int id) {
  if (page != STORE || panel || edit)
    return false;
  if (id == STORE_CANCEL) {
    shop_clear();
    return true;
  }
  if (id == STORE_SEARCH) {
    shop_clear();
    show_panel(SEARCH, false);
    store_search = panel == SEARCH;
    if (store_search)
      build_index();
    return true;
  }
  if (id == INSTALL_WOLF && shop.confirm_browser) {
    shop_clear();
    if (offline || wolf_installed || shop.browser_job)
      return true;
    long k = available_memory_kib();
    if (k >= 0 && k < 225 * 1024L) {
      message("Close other apps to install LibreWolf.");
      return true;
    }
    char *args[] = {"/usr/local/libexec/vela-install-gecko", NULL};
    if (!launch_helper(args, NULL, NULL, &shop.browser_job, false, false))
      message("Couldn’t start installation.");
    else
      strcpy(shop.progress, "Preparing…");
    return true;
  }
  if (id == APPTAB || id == GAMETAB) {
    shop_clear();
    shop.offset = 0;
    game_tab = id == GAMETAB;
    return true;
  }
  if (id == STORE_UP || id == STORE_DOWN) {
    shop_clear();
    shop.offset =
        CLAMP(shop.offset + (id == STORE_UP ? -1 : 1) * shop.step * shop.rows,
              0, shop.limit);
    return true;
  }
  if (id < GET_APP || id >= DROP_APP + EXTERNAL + MAX_EXTERNAL) {
    *shop.removal = 0;
    return false;
  }
  bool minus = id >= DROP_APP;
  int app = id - (minus ? DROP_APP : GET_APP);
  if (!listed(app))
    return true;
  const char *key = registration_key(app);
  if (!key)
    return true;
  pending_remove = -1;
  if (minus && strcmp(shop.removal, key)) {
    g_strlcpy(shop.removal, key, sizeof shop.removal);
    return true;
  }
  shop_clear();
  if (!minus && app == WEB && !wolf_installed) {
    if (!shop.browser_job)
      shop.confirm_browser = true;
    return true;
  }
  if (!minus && shop_open(app)) {
    action(app);
    return true;
  }
  if (register_app(app, !minus)) {
    message(minus ? "App removed from Vela." : "Added to Home.");
  } else
    message("Couldn’t update this app.");
  return true;
}
