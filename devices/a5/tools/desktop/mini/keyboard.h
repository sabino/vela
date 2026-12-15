// One key geometry for editors, search, passwords and ordinary Wayland apps.
// Symbols are a second legend, reachable by flicking down on the same key.
static bool shift, symbol, caps_lock;
static int64_t last_shift;
static char undo_text[sizeof input], redo_text[sizeof input];
static bool can_undo, can_redo;
static int keyboard_height(void) { return W >= 900 ? 364 : 300; }
static void reset_keys(void) {
  text_forget();
  caps_lock = shift = symbol = can_undo = can_redo = false;
  last_shift = 0;
  memset(undo_text, 0, sizeof undo_text);
  memset(redo_text, 0, sizeof redo_text);
}
static const char *legend(int code, bool alternate) {
  static const char *letters[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm,."};
  static const char *numbers[] = {"1234567890", "@#€&*()'\"", "%-+=/;:!?"};
  static const char *more[] = {"~`|{}[]<>_", "^\\$£¥•§°…", "¿¡«»÷×=:+"};
  static const char *pt[] = {"ãéêíóúâõáç", "àÁÉÍÓÚÃÕÇ", "%–+=/;:!?"};
  static char value[8];
  int row = code / 10, col = code % 10;
  if (row < 0 || row > 2 || col < 0 || col >= (row ? 9 : 10))
    return "";
  const char *s = symbol      ? (shift != alternate ? more[row] : numbers[row])
                  : alternate ? (portuguese ? pt[row] : numbers[row])
                              : letters[row];
  gunichar ch = g_utf8_get_char(g_utf8_offset_to_pointer(s, col));
  if (!alternate && !symbol && (shift || caps_lock)) {
    if (code == 27)
      ch = '!';
    else if (code == 28)
      ch = '?';
    else
      ch = g_unichar_toupper(ch);
  }
  value[g_unichar_to_utf8(ch, value)] = 0;
  return value;
}
#include "key-preview.h"
static void key_art(int id, double x, double y, Color c) {
  double a = id == K_UNDO ? 1 : -1;
  switch (id) {
  case K_UNDO:
  case K_REDO:
    cairo_move_to(g, x - a * 8, y - 4);
    cairo_curve_to(g, x + a * 13, y - 10, x + a * 14, y + 10, x - a * 3, y + 7);
    src(c, 1);
    cairo_set_line_width(g, 1.7);
    cairo_stroke(g);
    line(x - a * 8, y - 4, x - a * 3, y - 10, 1.7, c, 1);
    line(x - a * 8, y - 4, x - a * 2, y + 1, 1.7, c, 1);
    break;
  case K_PASTE:
    path(x - 7, y - 8, 14, 18, 2);
    src(c, 1);
    cairo_set_line_width(g, 1.5);
    cairo_stroke(g);
    box(x - 4, y - 10, 8, 4, 1, c, 1);
    for (int j = -1; j <= 1; j++)
      line(x - 4, y + 1 + 4 * j, x + 4, y + 1 + 4 * j, 1.2, c, 1);
    break;
  case K_TAB:
    line(x + 9, y - 9, x + 9, y + 9, 1.6, c, 1);
    line(x - 10, y, x + 8, y, 1.6, c, 1);
    line(x + 1, y - 6, x + 8, y, 1.6, c, 1);
    line(x + 1, y + 6, x + 8, y, 1.6, c, 1);
    break;
  case K_CAPS:
  case EDIT + 30: {
    double xx[] = {-11, 0, 11, 6, 6, -6, -6, -11},
           yy[] = {1, -10, 1, 1, 9, 9, 1, 1};
    for (int i = 1; i < 8; i++)
      line(x + xx[i - 1], y + yy[i - 1], x + xx[i], y + yy[i], 1.65, c, 1);
    if (id == K_CAPS || caps_lock)
      line(x - 6, y + 12, x + 6, y + 12, 2, c, 1);
  } break;
  case EDIT + 31:
    cairo_move_to(g, x - 13, y);
    cairo_line_to(g, x - 5, y - 8);
    cairo_line_to(g, x + 11, y - 8);
    cairo_line_to(g, x + 11, y + 8);
    cairo_line_to(g, x - 5, y + 8);
    cairo_close_path(g);
    src(c, 1);
    cairo_set_line_width(g, 1.5);
    cairo_stroke(g);
    line(x - 1, y - 4, x + 7, y + 4, 1.5, c, 1);
    line(x + 7, y - 4, x - 1, y + 4, 1.5, c, 1);
    break;
  case EDIT + 34:
    line(x + 10, y - 7, x + 10, y + 3, 1.8, c, 1);
    line(x + 10, y + 3, x - 10, y + 3, 1.8, c, 1);
    line(x - 4, y - 3, x - 10, y + 3, 1.8, c, 1);
    line(x - 4, y + 9, x - 10, y + 3, 1.8, c, 1);
    break;
  case K_GLOBE:
    ring(x, y, 10, 1.5, 1, c, 1);
    cairo_save(g);
    cairo_translate(g, x, y);
    cairo_scale(g, .48, 1);
    ring(0, 0, 10, 2, 1, c, 1);
    cairo_restore(g);
    for (int i = -1; i <= 1; i++)
      line(x - 9, y + i * 5, x + 9, y + i * 5, 1.2, c, 1);
    if (portuguese)
      txt(x + 16, y + 9, 9, 700, c, L, 20, "PT");
    break;
  case K_VOICE:
    path(x - 4, y - 11, 8, 14, 4);
    src(c, 1);
    cairo_set_line_width(g, 1.5);
    cairo_stroke(g);
    cairo_arc(g, x, y - 1, 8, 0, M_PI);
    cairo_stroke(g);
    line(x, y + 7, x, y + 11, 1.5, c, 1);
    break;
  case K_HIDE:
    path(x - 12, y - 9, 24, 15, 3);
    src(c, 1);
    cairo_set_line_width(g, 1.4);
    cairo_stroke(g);
    for (int i = 0; i < 2; i++)
      for (int j = -2; j <= 2; j++)
        dot(x + 4 * j, y - 5 + i * 4, 1, c, 1);
    line(x - 5, y + 3, x + 5, y + 3, 1.3, c, 1);
    line(x - 3, y + 10, x, y + 12, 1.4, c, 1);
    line(x + 3, y + 10, x, y + 12, 1.4, c, 1);
    break;
  }
}
#include "ui-art.h"
static bool have_keys;
static int key_style(void) {
  return 100 * W + 10 * dark_keys() +
         (symbol       ? 2
          : portuguese ? 4
                       : 0) +
         (shift || caps_lock);
}
static void keycap(int id, double x, double y, double w, double h) {
  hit(id, x, y, w, h);
  bool dynamic = id == EDIT + 34 || id == K_VOICE;
  if (have_keys && !dynamic)
    return;
  bool dk = dark_keys(),
       active = pressed == id && press_x >= x && press_x < x + w;
  int code = id - EDIT;
  bool alpha = code >= 0 && code < 30;
  bool light = (id == EDIT + 30 || id == K_CAPS) && (shift || caps_lock);
  Color fg = light && dk ? INK : dk ? 0xf8f9fc : 0x202330;
  Color bg = light   ? WHITE
             : dk    ? (alpha ? 0xc4c7d0 : 0x8d909b)
             : alpha ? WHITE
                     : 0xbcc1cb;
  double pad = W >= 920 ? 6 : 4;
  double top = y + 5 + (active ? 1 : 0);
  if (!have_keys) {
    box(x + pad, top + 1.5, w - 2 * pad, h - 10, 7, 0, dk ? .45 : .22);
    box(x + pad, top, w - 2 * pad, h - 10, 7, bg,
        active         ? .81
        : dk && !light ? (alpha ? .52 : .45)
                       : .96);
    if (dk)
      line(x + pad + 7, top + .7, x + w - pad - 7, top + .7, .8, WHITE, .14);
  }
  if (generating_ui && dynamic)
    return;
  double cy = top + (h - 10) / 2, cx = x + w / 2;
  if (alpha) {
    if (!no_hints)
      txt(cx, top + (h - 10) * .235, W >= 900 ? 14 : 12, 480,
          dk ? 0xc4c5ca : 0x757a85, C, w - 8, legend(code, true));
    txt(cx, top + (h - 10) * (no_hints ? .50 : .638), W > 900 ? 26 : 23, 410,
        fg, C, w - 7, legend(code, false));
  } else if (id == EDIT + 32)
    txt(cx, cy, 18, 520, fg, C, w - 6, symbol ? "ABC" : ".?123");
  else if (id == EDIT + 34 && (edit == PASSWORD || edit == QUERY))
    txt(cx, cy, 16, 620, fg, C, w - 7, edit == PASSWORD ? "Join" : "Search");
  else if (id != EDIT + 33) {
    bool left = id == K_CAPS || id == K_TAB || (id == EDIT + 30 && x < W / 2) ||
                id == K_GLOBE;
    bool right = id == EDIT + 31 || id == K_HIDE || id == EDIT + 34 ||
                 (id == EDIT + 30 && x > W / 2);
    double inset = W >= 900 ? 27 : 22;
    key_art(id,
            left    ? x + inset
            : right ? x + w - inset
                    : cx,
            cy + (W >= 900 ? 10 : 6),
            id == K_VOICE && edit == PASSWORD ? 0x858996 : fg);
  }
}
static void draw_keyboard(void) {
  int height = keyboard_height(), y = H - height;
  bool dk = dark_keys();
  key_paint = true;
  have_keys = !no_hints && draw_plate("keys", key_style(), 0, y, W, height);
  if (!have_keys) {
    grad(0, y, W, height, 0, dk ? 0x242527 : 0xdce0e9,
         dk ? 0x3c3d41 : 0xb8c0cd);
    cairo_save(g);
    cairo_rectangle(g, 0, y, W, height);
    cairo_clip(g);
    for (int i = 0; i < 3; i++) {
      cairo_pattern_t *glow = cairo_pattern_create_radial(
          W * (.21 + i * .31), H, 1, W * (.21 + i * .31), H, W * .39);
      Color color = (Color[]){0x7bbcf1, 0x9ae3e2, 0xffba83}[i];
      stop(glow, 0, color, dk ? .22 : .28);
      stop(glow, 1, color, 0);
      cairo_set_source(g, glow);
      cairo_paint(g);
      cairo_pattern_destroy(glow);
    }
    cairo_restore(g);
  }
  if (!generating_ui)
    for (int i = 0; i < 3; i++) {
      int id = K_UNDO + i;
      bool enabled = (edit != PASSWORD && (id == K_UNDO   ? can_undo
                                           : id == K_REDO ? can_redo
                                                          : true)) ||
                     !edit || id == K_PASTE;
      key_art(id, 30 + 46 * i, y + 23,
              enabled ? (dk ? 0xf8f8fa : 0x303445)
                      : (dk ? 0x85878b : 0x858995));
      hit(id, 7 + 46 * i, y, 46, 42);
    }
  double row = (height - 62) / 4., x = 7, w = W - 14;
  for (int i = 0; i < 4; i++) {
    double top = y + 51 + i * row;
    if (i == 3) {
      int codes[] = {K_GLOBE, EDIT + 32, K_VOICE, EDIT + 33, EDIT + 32, K_HIDE};
      double weights[] = {.082, .089, .079, .524, .118, .108};
      double u = x;
      for (int j = 0; j < 6; j++) {
        keycap(codes[j], u, top, w * weights[j], row);
        u += w * weights[j];
      }
      continue;
    }
    double left = w * (i == 0 ? .099 : i == 1 ? .128 : .164);
    double right = w * (i == 0 ? .099 : i == 1 ? .15 : .116);
    int n = i ? 9 : 10;
    double gap = (w - left - right) / n;
    keycap(i == 0 ? K_TAB : i == 1 ? K_CAPS : EDIT + 30, x, top, left, row);
    for (int j = 0; j < n; j++)
      keycap(EDIT + 10 * i + j, x + left + j * gap, top, gap, row);
    keycap(i == 0   ? EDIT + 31
           : i == 1 ? EDIT + 34
                    : EDIT + 30,
           x + w - right, top, right, row);
  }
  key_paint = false;
}

// Editors keep one opaque keyboard for as long as its legends are unchanged.
// The layer-shell keyboard uses its own retained surface and skips this cache.
static struct {
  int w, h, mask, n;
  struct Hit keys[48];
  cairo_surface_t *surface;
} key_cache;
static void clear_keyboard(void) {
  if (key_cache.surface)
    cairo_surface_destroy(key_cache.surface);
  key_cache.surface = NULL;
}
static void keypad(void) {
  if (layer_paint) {
    draw_keyboard();
    return;
  }
  int state = edit * 256 + shift + 2 * symbol + 4 * caps_lock + 8 * portuguese +
              16 * dark_keys() + 32 * can_undo + 64 * can_redo;
  int height = keyboard_height();
  if (!key_cache.surface || key_cache.w != W || key_cache.h != H ||
      key_cache.mask != state) {
    clear_keyboard();
    key_cache.w = W;
    key_cache.h = H;
    key_cache.mask = state;
    key_cache.surface =
        cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, height);
    cairo_t *parent = g;
    g = cairo_create(key_cache.surface);
    cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
    cairo_translate(g, 0, height - H);
    int n = nh, active = pressed;
    pressed = -1;
    draw_keyboard();
    pressed = active;
    key_cache.n = nh - n;
    memcpy(key_cache.keys, hits + n, key_cache.n * sizeof *hits);
    cairo_destroy(g);
    g = parent;
  } else {
    memcpy(hits + nh, key_cache.keys, key_cache.n * sizeof *hits);
    nh += key_cache.n;
  }
  cairo_set_source_surface(g, key_cache.surface, 0, H - height);
  cairo_rectangle(g, 0, H - height, W, height);
  cairo_fill(g);
  if (pressed >= EDIT && pressed < K_LAST) {
    for (int i = 0; i < key_cache.n; i++) {
      struct Hit a = key_cache.keys[i];
      if (a.id != pressed || press_x < a.x || press_x >= a.x + a.w ||
          press_y < a.y || press_y >= a.y + a.h)
        continue;
      int pad = W >= 900 ? 6 : 4;
      box(a.x + pad, a.y + 5, a.w - 2 * pad, a.h - 10, 7,
          dark_keys() ? 0xfdfdff : 0x253247, .21);
    }
  }
}
