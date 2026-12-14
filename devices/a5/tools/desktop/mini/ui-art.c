// Run only on the build host. No user data, device reads or Wayland session.
#define main desktop_main
#include "mini.c"
#undef main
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
int main(void) {
  generating_ui = offline = layer_paint = true;
  inter();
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
