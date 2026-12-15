// The overlay keeps the underlying app and its scroll/page position intact.
// Only the search field borrows the text editor, and its contents are
// ephemeral.
enum {
  DISMISS = 1650,
  SHOW_KEYS,
  HIDE_KEYS,
  CHANGE_MODE,
  QUERY_CLEAR,
  QUERY_FOCUS,
  MORE_RESULTS,
  LESS_RESULTS,
  EXPAND_WIFI,
  EXPAND_BT,
  EXPAND_BACK,
  EXPAND_RESCAN,
  POWER_WIFI,
  POWER_BT,
  QUICK_PEER = 1670,
  RESULT = 1700
};
static int first_result;
static bool edge_pending, hide_keys;
static void show_panel(int kind, bool drag);
static void close_panel(void);
static void dismiss_panel(void);
static void panel_down(void);
static void panel_move(double x, double y);
static void panel_end(double x, double y, bool cancel);
static void open_target(int id);
static void external_key(int id, bool alternate);
static void voice_keyboard(void) {
  if (panel)
    close_panel();
  if (edit && !commit_edit())
    return;
  open_target(CODEX);
  if (page == CODEX)
    chat_action(RECORD_INFO);
}
static bool flick_key(int id, double x, double y) {
  if (id < EDIT || id >= EDIT + 30 || y - press_y < 16 || y - press_y > 106 ||
      fabs(press_x - x) > 50)
    return false;
  if (panel == SYSTEM_KEYS)
    external_key(id, true);
  else {
    remember_key();
    add(legend(id - EDIT, true));
  }
  dirty = true;
  return true;
}
static void frosted(double x, double y, double w, double h, double radius) {
  if (panel == SEARCH && *input) {
    box(x, y, w, h, radius, dark ? 0x1d2230 : 0xeaf1fc, .985);
    path(x + .5, y + .5, w - 1, h - 1, radius);
    src(WHITE, dark ? .2 : .75);
    cairo_set_line_width(g, 1);
    cairo_stroke(g);
    return;
  }
  for (int j = 3; j > 0; j--)
    box(x - j * 2, y + 3 - j, w + 4 * j, h + 4 * j, radius + 2 * j, 0x07132b,
        .052);
  cairo_pattern_t *p = cairo_pattern_create_linear(x, y, x + w * .5, y + h);
  stop(p, 0, dark ? 0x323846 : 0xf9fbff, .965);
  stop(p, 1, dark ? 0x161a25 : 0xd9e3f4, .955);
  path(x + .5, y + .5, w - 1, h - 1, radius);
  cairo_set_source(g, p);
  cairo_fill_preserve(g);
  cairo_pattern_destroy(p);
  src(WHITE, dark ? .27 : .8);
  cairo_set_line_width(g, 1);
  cairo_stroke(g);
}
static void cross_button(int id, int x, int y) {
  dot(x, y, 16, dark ? 0xe0e9ff : 0x314560, .14);
  for (int i = -1; i <= 1; i += 2)
    line(x - 5, y + i * 5, x + 5, y - i * 5, 2, lettering(INK), .8);
  hit(id, x - 22, y - 22, 44, 44);
}
static int control_x(void) { return W - 436; }
static int control_top(void) { return H > W ? 48 : 26; }
static int control_bottom(void) { return control_top() + 556; }
static void control_power(int bt, int right, int y) {
  bool active = rf_display_on(bt);
  box(right - 54, y - 16, 54, 32, 16,
      active ? BLUE
      : dark ? 0x56565b
             : 0xc5c7cf,
      1);
  int knob = right - (active ? 16 : 38);
  dot(knob, y + 1, 14, 0x111119, .12);
  dot(knob, y, 13.5, WHITE, 1);
  if (rf_wanted[bt] >= 0)
    ring(knob, y, 7, 2.3, .72, active ? BLUE : MUTED, 1);
}
static int card_state(int bt, bool on) { return dark * 4 + bt * 2 + on; }
static void radio_card(int x, int top, int bt, bool on) {
  const int w = 376;
  if (draw_plate("radio", card_state(bt, on), x, top, w, 75))
    return;
  box(x, top, w, 75, 23, on ? (dark ? 0x204e87 : 0xe5f1ff) : WHITE, .89);
  icon(bt ? BT : WIFI, x + 41, top + 37, 46);
  txt(x + 79, top + 24, 18, 670, INK, L, w - 131, bt ? "Bluetooth" : "Wi-Fi");
  chevron(x + w - 24, top + 37, 1, on ? lettering(BLUE) : lettering(MUTED));
}
static void panel_slider(int id, int x, int y, double ratio) {
  bool speaker = id == VOL_SLIDER;
  int w = 82, h = 275;
  double amount = CLAMP(ratio, 0., 1.);
  Color track = dark ? 0x35363d : 0x728298;
  box(x, y, w, h, 41, track, .90);
  cairo_save(g);
  path(x, y, w, h, 41);
  cairo_clip(g);
  box(x, y + h * (1 - amount), w, h * amount, 0, 0xfefeff, 1);
  cairo_restore(g);
  int cx = x + 41, cy = y + h - 43;
  Color ink = amount > .17 ? 0x29292e : 0xfdfdff;
  if (!speaker) {
    dot(cx, cy, 9, ink, .93);
    for (int i = 0; i < 8; i++) {
      double dx = sin(i * M_PI / 4), dy = cos(i * M_PI / 4);
      line(cx + dx * 13, cy + dy * 13, cx + dx * 17, cy + dy * 17, 2.6, ink, 1);
    }
  } else {
    cairo_move_to(g, cx - 16, cy - 6);
    cairo_line_to(g, cx - 10, cy - 6);
    cairo_line_to(g, cx - 2, cy - 13);
    cairo_line_to(g, cx - 2, cy + 13);
    cairo_line_to(g, cx - 10, cy + 6);
    cairo_line_to(g, cx - 16, cy + 6);
    cairo_close_path(g);
    src(ink, 1);
    cairo_fill(g);
    for (int j = 0; j < (ratio > 0 ? 1 + (ratio > .4) + (ratio > .7) : 0);
         j++) {
      cairo_new_sub_path(g);
      cairo_arc(g, cx, cy, 6 + 5 * j, -.72, .72);
      cairo_set_line_width(g, 2.3);
      src(ink, 1);
      cairo_stroke(g);
    }
    if (ratio <= 0) {
      line(cx + 5, cy - 5, cx + 15, cy + 5, 2.1, ink, 1);
      line(cx + 5, cy + 5, cx + 15, cy - 5, 2.1, ink, 1);
    }
  }
  bool fixed = fixed_art;
  fixed_art = true;
  txt(cx, y + 38, 15, 650, amount > .86 ? 0x29292e : 0xfdfdff, C, 70,
      ratio < 0 ? "—" : fmt("%.0f%%", 100 * amount));
  fixed_art = fixed;
  if (ratio >= 0)
    hit(id, x, y, w, h);
}
static void panel_level(int id, double y, bool commit) {
  for (int i = 0; i < nh; i++)
    if (hits[i].id == id) {
      double v = CLAMP(1. - (y - hits[i].y) / hits[i].h, 0., 1.);
      double px = hits[i].x + hits[i].w * v;
      if (id == BRIGHT)
        set_brightness(px);
      else
        volume_at(px, commit);
      dirty = true;
      return;
    }
}
static void control(void) {
  int x = control_x(), y = control_top(), w = 408;
  bool cached =
      !expanded && draw_plate("center", dark * 2 + rot, x - 9, y - 9, 426, 579);
  if (!cached)
    frosted(x, y, w, 556, 37);
  x += 16;
  w -= 32;
  if (!cached)
    txt(x + 11, y + 41, 24, 680, INK, L, w - 154, "Control Center");
  if (!generating_ui)
    txt(x + w - 57, y + 41, 16, 580, MUTED, R, 90, pct());
  if (!cached)
    cross_button(DISMISS, x + w - 19, y + 41);
  else
    hit(DISMISS, x + w - 41, y + 19, 44, 44);
  if (expanded) {
    int bt = expanded == BT;
    struct radios *r = &wireless[bt];
    box(x, y + 79, w, 75, 23, WHITE, .84);
    chevron(x + 24, y + 116, -1, BLUE);
    hit(EXPAND_BACK, x, y + 79, 52, 75);
    icon(expanded, x + 75, y + 116, 42);
    txt(x + 107, y + 104, 17, 640, INK, L, w - 193, names[expanded]);
    txt(x + 107, y + 129, 14, 510, MUTED, L, w - 193, rf_label(bt));
    control_power(bt, x + w - 17, y + 116);
    hit(bt ? POWER_BT : POWER_WIFI, x + w - 88, y + 79, 88, 75);
    bool on = rf_display_on(bt);
    int count = on ? MIN(4, r->count) : 0;
    for (int i = 0; i < count; i++) {
      int t = y + 168 + i * 68;
      struct peer *p = r->list + i;
      box(x, t, w, 62, 18, WHITE, .72);
      dot(x + 22, t + 31, 5,
          p->connected ? GREEN
          : p->known   ? BLUE
                       : 0x9da8c0,
          1);
      txt(x + 42, t + 20, 16, 630, INK, L, w - 73, p->name);
      txt(x + 42, t + 42, 14, 490, MUTED, L, w - 73,
          p->connected ? "Connected"
          : p->known   ? (bt ? "Paired" : "Known network")
          : bt         ? "Nearby"
                       : fmt("%s    %d dBm", p->security, p->signal));
      chevron(x + w - 20, t + 31, 1, MUTED);
      hit(QUICK_PEER + i, x, t, w, 62);
    }
    if (!count)
      txt(x + w / 2, y + 279, 17, 530, MUTED, C, w - 20,
          rf_wanted[bt] >= 0 ? rf_label(bt)
          : !on              ? (bt ? "Bluetooth is off" : "Wi-Fi is off")
          : job              ? "Looking nearby…"
                             : "No connections found");
    if (on)
      button(EXPAND_RESCAN, x, y + 437, w, 43, WHITE, BLUE,
             job ? "Scanning…" : "Refresh");
    button(expanded, x, y + 487, w, 49, BLUE, WHITE,
           bt ? "Bluetooth Settings" : "Wi-Fi Settings");
  } else {
    if (!generating_ui) {
      for (int i = 0; i < 2; i++) {
        int top = y + 79 + 82 * i;
        bool on = rf_display_on(i);
        radio_card(x, top, i, on);
        txt(x + 79, top + 50, 15, 510, on ? BLUE : MUTED, L, w - 211,
            rf_label(i));
        control_power(i, x + w - 69, top + 37);
        line(x + w - 53, top + 17, x + w - 53, top + 58, 1, lettering(MUTED),
             .22);
        hit(i ? POWER_BT : POWER_WIFI, x, top, w - 53, 75);
        hit(i ? EXPAND_BT : EXPAND_WIFI, x + w - 53, top, 53, 75);
      }
      panel_slider(BRIGHT, x, y + 248, bright / (double)MAX(blmax, 1));
      panel_slider(VOL_SLIDER, x + 92, y + 248, volume / 100.);
    }
    const int actions[] = {CHANGE_MODE, ROTATE, KBD, SETTINGS, LOCK_NOW, CODEX};
    const char *titles[] = {dark ? "Dark" : "Light",
                            rot ? "Locked" : "Rotate",
                            "Keyboard",
                            "Settings",
                            "Lock",
                            "Codex"};
    for (int i = 0; i < 6; i++) {
      int u = x + 185 + (i % 2) * 98, vv = y + 248 + (i / 2) * 94;
      if (!cached) {
        box(u, vv, 91, 87, 30, WHITE, .86);
        if (i == 0) {
          dot(u + 45, vv + 32, 16, lettering(INK), 1);
          cairo_arc(g, u + 45, vv + 32, 13, -M_PI_2, M_PI_2);
          src(paper(WHITE), 1);
          cairo_fill(g);
        } else if (i == 1) {
          cairo_arc(g, u + 45, vv + 32, 15, -M_PI_2, M_PI * 1.33);
          src(rot ? 0xf05265 : lettering(BLUE), 1);
          cairo_set_line_width(g, 2.6);
          cairo_stroke(g);
          line(u + 45, vv + 17, u + 51, vv + 13, 2.6,
               rot ? 0xf05265 : lettering(BLUE), 1);
          line(u + 45, vv + 17, u + 50, vv + 22, 2.6,
               rot ? 0xf05265 : lettering(BLUE), 1);
          path(u + 40, vv + 24, 10, 16, 2);
          src(lettering(INK), 1);
          cairo_set_line_width(g, 1.8);
          cairo_stroke(g);
        } else if (i == 2)
          key_art(K_HIDE, u + 45, vv + 32, lettering(INK));
        else
          icon(i == 3   ? SETTINGS
               : i == 4 ? PADLOCK
                        : CODEX,
               u + 45, vv + 32, 36);
        txt(u + 45, vv + 65, 13, 565, INK, C, 86, titles[i]);
      }
      hit(actions[i], u, vv, 91, 87);
    }
  }
  if (!cached)
    box(x + w / 2 - 24, y + 537, 48, 5, 3, lettering(MUTED), .4);
}
#include "spotlight.h"
static bool panel_action(int id) {
  if (id == DISMISS || id == HOME) {
    dismiss_panel();
    return true;
  }
  if (panel == SEARCH) {
    if (id == QUERY_CLEAR) {
      remember_key();
      *input = 0;
      hide_keys = false;
    } else if (id == QUERY_FOCUS)
      hide_keys = false;
    else if (id == K_HIDE)
      hide_keys = true;
    else if (id == MORE_RESULTS || id == LESS_RESULTS)
      first_result = MAX(0, first_result + (id == MORE_RESULTS ? 1 : -1) *
                                               result_rows() * 62);
    else if (id >= RESULT && id < RESULT + shown_results)
      choose_result(id - RESULT);
    else if (id >= EDIT && id < K_LAST)
      edit_key(id - EDIT);
    return true;
  }
  if (panel == SYSTEM_KEYS) {
    if (id == K_HIDE)
      dismiss_panel();
    else if (id == K_VOICE)
      voice_keyboard();
    else if (id == EDIT + 30 || id == K_CAPS || id == EDIT + 32 ||
             id == K_GLOBE)
      edit_key(id - EDIT);
    else if (id >= EDIT && id < K_LAST)
      external_key(id, false);
    return true;
  }
  if (id == POWER_WIFI || id == POWER_BT) {
    rf_toggle(id == POWER_BT);
  } else if (id == EXPAND_WIFI || id == EXPAND_BT || id == EXPAND_RESCAN) {
    if (id != EXPAND_RESCAN)
      expanded = id == EXPAND_BT ? BT : WIFI;
    rf_scan(expanded == BT);
  } else if (id == EXPAND_BACK)
    expanded = 0;
  else if (id == CHANGE_MODE) {
    if (store("appearance", dark ? "0" : "1"))
      prefs();
  } else if (id == ROTATE) {
    launch("rotation-lock", "toggle");
    rot = !rot;
  } else if (id >= QUICK_PEER && id < QUICK_PEER + 4 && expanded &&
             id - QUICK_PEER < wireless[expanded == BT].count) {
    int dest = expanded;
    close_panel();
    open_target(SETTINGS);
    if (page == SETTINGS) {
      section = dest;
      chosen = id - QUICK_PEER;
      radio_offset = confirm_rf = 0;
      saved_only = false;
    }
  } else if (id == WIFI || id == BT || id == SETTINGS || id == CODEX ||
             id == LOCK_NOW || id == KBD) {
    close_panel();
    if (id == KBD)
      show_panel(SYSTEM_KEYS, false);
    else if (id == LOCK_NOW)
      action(id);
    else
      open_target(id);
  }
  return true;
}
