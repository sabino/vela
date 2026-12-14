// The optional build-time plates contain only fixed artwork. Always calculate
// the hit map here, and render a missing or mismatched plate in native code.
// Zlib over premultiplied pixels avoids PNG unfiltering and alpha conversion.
#include <gio/gio.h>
static bool generating_ui;
static bool draw_plate(const char *name, int state, int x, int y, int w,
                       int h) {
  if (generating_ui ||
      (strcmp(name, "keys") &&
       ((icon_mode && strcmp(name, "sidebar")) || bold_type || large_type ||
        contrast || opaque_glass)) ||
      G_BYTE_ORDER != G_LITTLE_ENDIAN)
    return false;
  char path[512];
  snprintf(path, sizeof path, "%s/ui1-%s-%d.argbz", artdir(), name, state);
  GMappedFile *file = g_mapped_file_new(path, false, NULL);
  if (!file)
    return false;
  gsize n = g_mapped_file_get_length(file), expected = w * h * 4, read = 0,
        written = 0;
  cairo_surface_t *image =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  bool ok = false;
  if (!cairo_surface_status(image) && n > 0 && n < expected) {
    GZlibDecompressor *z =
        g_zlib_decompressor_new(G_ZLIB_COMPRESSOR_FORMAT_ZLIB);
    GConverterResult rc =
        g_converter_convert(G_CONVERTER(z), g_mapped_file_get_contents(file), n,
                            cairo_image_surface_get_data(image), expected,
                            G_CONVERTER_INPUT_AT_END, &read, &written, NULL);
    ok = rc == G_CONVERTER_FINISHED && read == n && written == expected;
    g_object_unref(z);
  }
  if (ok) {
    cairo_surface_mark_dirty(image);
    cairo_save(g);
    cairo_set_source_surface(g, image, x, y);
    cairo_rectangle(g, x, y, w, h);
    cairo_fill(g);
    cairo_restore(g);
  }
  cairo_surface_destroy(image);
  g_mapped_file_unref(file);
  return ok;
}
