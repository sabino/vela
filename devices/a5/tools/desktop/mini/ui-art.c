// Run only on the build host. No user data, device reads or Wayland session.
#define main desktop_main
#include "mini.c"
#undef main
#include "wall-art.h"
static void write_plate(const char *name, int state, int x, int y, int w, int h,
                        void (*paint_ui)(void)) {
  cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  draw_start(img);
  cairo_translate(g, -x, -y);
  paint_ui();
  draw_end();
  char path[512];
  snprintf(path, sizeof path, "%s/ui1-%s-%d.argbz", artdir(), name, state);
  cairo_surface_flush(img);
  gsize n = w * h * 4, read = 0, written = 0;
  GZlibCompressor *z = g_zlib_compressor_new(G_ZLIB_COMPRESSOR_FORMAT_ZLIB, 6);
  char *compressed = g_malloc(n);
  if (G_BYTE_ORDER != G_LITTLE_ENDIAN ||
      g_converter_convert(G_CONVERTER(z), cairo_image_surface_get_data(img), n,
                          compressed, n, G_CONVERTER_INPUT_AT_END, &read,
                          &written, NULL) != G_CONVERTER_FINISHED ||
      read != n || !g_file_set_contents(path, compressed, written, NULL))
    exit(1);
  g_free(compressed);
  g_object_unref(z);
  cairo_surface_destroy(img);
}
static int radio, enabled;
static void paint_radio(void) { radio_card(0, 0, radio, enabled); }
// These are section symbols. Keep them distinct from live Home icons,
// especially Calendar and Clock, which have no live date in this generator.
static void menu_art(void) {
  draw_menu_texture();
  bool prev = fixed_art;
  fixed_art = true;
  for (int i = 0; i < COUNT(topics); i++) {
    int id = topics[i].id;
    int yy = row_pos(i) + 26;
    Color tint;
    switch (id) {
    case HOME_SETTINGS:
      tint = 0x277bee;
      break;
    case ACCESSIBILITY:
      tint = 0x2465d9;
      break;
    case BAR_SETTINGS:
      tint = 0x6c7390;
      break;
    case CONTROL_SETTINGS:
      tint = 0x666875;
      break;
    case SOUNDS:
      tint = 0xf43a56;
      break;
    case SEARCH_SETTINGS:
      tint = 0x343439;
      break;
    case PRIVACY:
      tint = 0x168af2;
      break;
    case KEYBOARD:
      tint = 0x8b8d93;
      break;
    case TIME_DATE:
      tint = 0x25262a;
      break;
    case CALENDAR_SETTINGS:
      tint = 0xe8484a;
      break;
    case DEVELOPER:
      tint = 0x4578da;
      break;
    case STORAGE:
      tint = 0x7e8599;
      break;
    case APPS:
      tint = 0x3789dd;
      break;
    case PADLOCK:
      tint = 0xf05251;
      break;
    case WALLPAPER:
      tint = 0x19a9bd;
      break;
    default:
      continue;
    }
    cairo_save(g);
    cairo_translate(g, 29, yy);
    box(-18, -19, 36, 38, 0, rail_color(), 1);
    grad(-15.5, -15.5, 31, 31, 7.2, mix_color(tint, WHITE, .22), tint);
    if (id == HOME_SETTINGS) {
      for (int j = 0; j < 6; j++)
        box(-9 + (j % 3) * 6.5, -9 + j / 3 * 6.5, 4.8, 4.8, 1.2, WHITE, 1);
      box(-9, 5, 18, 4, 2, WHITE, .72);
    } else if (id == ACCESSIBILITY) {
      dot(0, -6, 2.5, WHITE, 1);
      line(0, -1, 0, 3, 2.6, WHITE, 1);
      line(-7, -2, 0, 0, 2.1, WHITE, 1);
      line(7, -2, 0, 0, 2.1, WHITE, 1);
      for (int k = -1; k <= 1; k += 2)
        line(0, 3, k * 4, 8, 2.2, WHITE, 1);
      ring(0, 0, 11.5, 1.45, 1, WHITE, 1);
    } else if (id == BAR_SETTINGS) {
      path(-10, -8, 20, 16, 3.5);
      src(WHITE, 1);
      cairo_set_line_width(g, 1.65);
      cairo_stroke(g);
      line(-9, -3, 9, -3, 1.4, WHITE, 1);
      dot(5, -5.5, 1, WHITE, 1);
    } else if (id == CONTROL_SETTINGS) {
      for (int k = -1; k <= 1; k += 2) {
        box(-10, 5 * k - 3.5, 20, 7, 3.5, WHITE, .56);
        dot(k * 6, 5 * k, 3, WHITE, 1);
      }
    } else if (id == SOUNDS) {
      cairo_move_to(g, -10, -3);
      cairo_line_to(g, -6, -3);
      cairo_line_to(g, -1, -8);
      cairo_line_to(g, -1, 8);
      cairo_line_to(g, -6, 3);
      cairo_line_to(g, -10, 3);
      cairo_close_path(g);
      src(WHITE, 1);
      cairo_fill(g);
      for (int j = 0; j < 3; j++) {
        cairo_new_sub_path(g);
        cairo_arc(g, -1, 0, 4 + j * 3.3, -.7, .7);
        cairo_set_line_width(g, 1.6);
        cairo_stroke(g);
      }
    } else if (id == SEARCH_SETTINGS) {
      ring(-2, -2, 7, 2.5, 1, WHITE, 1);
      line(4, 4, 10, 10, 2.6, WHITE, 1);
    } else if (id == PRIVACY) {
      cairo_move_to(g, -9, -7);
      cairo_line_to(g, 0, -11);
      cairo_line_to(g, 9, -7);
      cairo_line_to(g, 8, 2);
      cairo_curve_to(g, 7, 7, 2, 10, 0, 11);
      cairo_curve_to(g, -2, 10, -7, 7, -8, 2);
      cairo_close_path(g);
      src(WHITE, 1);
      cairo_fill(g);
      line(-4, 0, -1, 3, 1.9, tint, 1);
      line(-1, 3, 5, -4, 1.9, tint, 1);
    } else if (id == KEYBOARD) {
      path(-11, -7.5, 22, 15, 3);
      src(WHITE, 1);
      cairo_set_line_width(g, 1.6);
      cairo_stroke(g);
      for (int k = 0; k < 10; k++)
        dot(k % 5 * 3.7 - 7.4, k / 5 * 3.8 - 3.5, 1, WHITE, 1);
      line(-5, 4, 5, 4, 1.7, WHITE, 1);
    } else if (id == TIME_DATE) {
      dot(0, 0, 12, WHITE, 1);
      line(0, 0, -5, -4, 2.3, tint, 1);
      line(0, 0, 7, -5, 1.6, tint, 1);
      line(0, -1, 2, 8, .95, 0xfa4b32, 1);
      dot(0, 0, 1.4, tint, 1);
    } else if (id == CALENDAR_SETTINGS) {
      box(-10, -8, 20, 18, 4, WHITE, 1);
      line(-6, -10, -6, -6, 2.4, WHITE, 1);
      line(6, -10, 6, -6, 2.4, WHITE, 1);
      line(-9, -3, 9, -3, 1.3, tint, 1);
      for (int k = 0; k < 6; k++)
        box(-6.6 + k % 3 * 5.1, -1 + k / 3 * 4.5, 3, 3, 1, tint, 1);
    } else if (id == DEVELOPER) {
      chevron(-7, 0, -1, WHITE);
      chevron(7, 0, 1, WHITE);
      line(1.7, -8, -1.7, 8, 1.5, WHITE, 1);
    } else if (id == STORAGE) {
      for (int k = 0; k < 3; k++) {
        box(-10, k * 7 - 10, 20, 5, 2, WHITE, 1);
        dot(6, k * 7 - 7.5, 1, tint, 1);
      }
    } else if (id == APPS) {
      path(-11, -8, 22, 14, 2);
      src(WHITE, 1);
      cairo_set_line_width(g, 1.7);
      cairo_stroke(g);
      line(0, 6, 0, 9, 1.7, WHITE, 1);
      line(-5, 9, 5, 9, 1.7, WHITE, 1);
    } else if (id == PADLOCK) {
      ring(0, -4, 5, 2.2, 1, WHITE, 1);
      box(-8, -3, 16, 13, 3, WHITE, 1);
      dot(0, 2, 1.7, tint, 1);
      line(0, 3, 0, 6, 1.6, tint, 1);
    } else if (id == WALLPAPER) {
      path(-15.5, -15.5, 31, 31, 7.2);
      cairo_clip(g);
      dot(5, -5, 4, 0xffe480, 1);
      for (int j = 0; j < 3; j++)
        dot(j * 13 - 13, 16 + j * 1.6, 15,
            (Color[]){0x69e1c6, 0x26b494, 0x206aab}[j], .95);
    }
    cairo_restore(g);
  }
  fixed_art = prev;
}
int main(void) {
  generating_ui = offline = layer_paint = true;
  inter();
  make_walls();
  for (int theme = 0; theme < 2; theme++) {
    dark = theme;
    key_theme = 0;
    for (radio = 0; radio < 2; radio++)
      for (enabled = 0; enabled < 2; enabled++)
        write_plate("radio", card_state(radio, enabled), 0, 0, 376, 75,
                    paint_radio);
    W = 768;
    H = 1024;
    write_plate("search", theme, (W - search_width()) / 2 - 9, search_y() - 9,
                search_width() + 18, 341, spotlight);
    for (int i = 0; i < 2; i++) {
      rot = i;
      write_plate("center", dark * 2 + rot, control_x() - 9, control_top() - 9,
                  426, 579, control);
    }
    for (int i = 0; i < 2; i++) {
      W = i ? 1024 : 768;
      H = i ? 768 : 1024;
      layer_paint = false;
      write_plate("sidebar", W * 2 + dark, 0, 0, rail_width(),
                  rail_height() + 182, menu_art);
      layer_paint = true;
      for (int j = 0; j < 6; j++) {
        shift = (j & 1) != 0;
        symbol = j == 2 || j == 3;
        portuguese = j >= 4;
        write_plate("keys", key_style(), 0, H - keyboard_height(), W,
                    keyboard_height(), draw_keyboard);
      }
    }
  }
  return 0;
}
