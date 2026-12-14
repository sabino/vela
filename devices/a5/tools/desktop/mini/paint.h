// Private font registration keeps the rest of the session untouched.
#include <cairo.h>
#include <fcntl.h>
#include <fontconfig/fontconfig.h>
#include <pango/pangocairo.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "photographic.h"
#define BASE "/usr/local/share/cascadia-mini"
static const char *artdir(void) {
  const char *d = getenv("MINI_ART");
  return d && *d ? d : BASE;
}
static void inter(void) {
  char f[512];
  snprintf(f, sizeof f, "%s/Inter.ttf", artdir());
  FcConfigAppFontAddFile(FcConfigGetCurrent(), (const FcChar8 *)f);
}
static void silk(cairo_t *cr, int w, int h, double dim) {
  char path[512];
  snprintf(path, sizeof path, "%s/silk.rgb", artdir());
  size_t len = 1024 * 1024 * 4;
  struct stat st;
  int fd = open(path, O_RDONLY | O_CLOEXEC);
  void *p = MAP_FAILED;
  if (fd >= 0) {
    if (!fstat(fd, &st) && st.st_size == (off_t)len)
      p = mmap(NULL, len, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
  }
  cairo_save(cr);
  if (p != MAP_FAILED) {
    cairo_surface_t *s = cairo_image_surface_create_for_data(
        p, CAIRO_FORMAT_RGB24, 1024, 1024, 4096);
    double zoom = fmax(w, h) / 1024.;
    cairo_translate(cr, w * .5, h * .5);
    cairo_scale(cr, zoom, zoom);
    cairo_set_source_surface(cr, s, -512, -512);
    cairo_paint(cr);
    cairo_set_source_rgb(cr, 0, 0, 0);
    cairo_surface_destroy(s);
    munmap(p, len);
  } else {
    cairo_set_source_rgb(cr, .1, .16, .36);
    cairo_paint(cr);
  }
  if (dim > 0) {
    cairo_set_source_rgba(cr, .015, .036, .12, dim);
    cairo_paint(cr);
  }
  cairo_restore(cr);
}

// Resolution-independent wallpaper. The status strip, lock and thumbnails
// render the same curves without keeping multiple full-size images resident.
static void tint_stop(cairo_pattern_t *p, double t, unsigned c, double a) {
  cairo_pattern_add_color_stop_rgba(p, t, ((c >> 16) & 255) / 255.,
                                    ((c >> 8) & 255) / 255., (c & 255) / 255.,
                                    a);
}
static void wallpaper_paint(cairo_t *c, int w, int h, int design, int night,
                            int subdued) {
  if (design < 1 || design > 3) {
    silk(c, w, h, night ? .42 : subdued ? .32 : .08);
    return;
  }
#ifdef FAST_PHOTOS
  char name[520];
  snprintf(name, sizeof name, "%s/wall-%d.jpg", artdir(),
           design - 1 + 3 * !!night);
  GMappedFile *file = g_mapped_file_new(name, FALSE, NULL);
  if (file) {
    int edge = MAX(w, h);
    cairo_surface_t *img = load_jpeg(g_mapped_file_get_contents(file),
                                     g_mapped_file_get_length(file), edge);
    g_mapped_file_unref(file);
    if (img) {
      cairo_save(c);
      double ratio = (double)edge / cairo_image_surface_get_width(img);
      cairo_translate(c, (w - edge) * .5, (h - edge) * .5);
      cairo_scale(c, ratio, ratio);
      cairo_set_source_surface(c, img, 0, 0);
      cairo_pattern_set_extend(cairo_get_source(c), CAIRO_EXTEND_PAD);
      cairo_paint(c);
      if (subdued) {
        cairo_set_source_rgba(c, .014, .018, .05, .34);
        cairo_paint(c);
      }
      cairo_restore(c);
      cairo_surface_destroy(img);
      return;
    }
  }
#endif
  static const unsigned colors[][7] = {
      {0x073088, 0x1977ee, 0x74e9ff, 0x0742e0, 0x552abb, 0xc1a1ff, 0x00308b},
      {0x352568, 0xce4366, 0xffc485, 0xf95144, 0x8c1c55, 0xff86ae, 0x3d1856},
      {0x074455, 0x068a88, 0x88ffe2, 0x00688b, 0x25338f, 0x72cfff, 0x091d52},
      {0x030620, 0x09247c, 0x2794ff, 0x052477, 0x291168, 0x815afb, 0x030a23},
      {0x110823, 0x6c1b4e, 0xff8b50, 0x9e253e, 0x43134a, 0xb64692, 0x130625},
      {0x011c2d, 0x064953, 0x0ecd9f, 0x054172, 0x131b5e, 0x137bb6, 0x060c25}};
  const unsigned *p = colors[design - 1 + 3 * !!night];
  cairo_save(c);
  cairo_scale(c, w / 1000., h / 1000.);
  cairo_pattern_t *fill = cairo_pattern_create_linear(0, 0, 450, 1050);
  tint_stop(fill, 0, p[0], 1);
  tint_stop(fill, .53, p[1], 1);
  tint_stop(fill, 1, p[4], 1);
  cairo_set_source(c, fill);
  cairo_paint(c);
  cairo_pattern_destroy(fill);
  for (int i = 0; i < 4; i++) {
    cairo_save(c);
    cairo_translate(c, 140 * i - 238, 35 + i * 176);
    cairo_rotate(c, -.47 + i * .045);
    cairo_move_to(c, -610, 495);
    cairo_curve_to(c, 95, 1420, 790, 114, 1480, 654);
    cairo_curve_to(c, 1750, 1030, 1940, 1987, 1670, 2420);
    cairo_line_to(c, -1100, 2523);
    cairo_close_path(c);
    fill = cairo_pattern_create_linear(125, 582, 270, 1025);
    tint_stop(fill, 0, p[i % 2 ? 5 : 2], 1);
    tint_stop(fill, .25, p[i % 2 ? 4 : 3], 1);
    tint_stop(fill, .65, p[(i == 2) ? 1 : 6], .98);
    tint_stop(fill, 1, p[i % 2 ? 4 : 3], .84);
    cairo_set_source(c, fill);
    cairo_fill_preserve(c);
    cairo_pattern_destroy(fill);
    fill = cairo_pattern_create_linear(210, 725, 1154, 838);
    tint_stop(fill, 0, p[2], .12);
    tint_stop(fill, .27, p[5], .49);
    tint_stop(fill, .7, p[0], .07);
    tint_stop(fill, 1, p[2], .53);
    cairo_set_source(c, fill);
    cairo_fill_preserve(c);
    cairo_pattern_destroy(fill);
    cairo_set_source_rgba(c, 1, 1, 1, night ? .22 : .43);
    cairo_set_line_width(c, 1.5);
    cairo_stroke(c);
    cairo_restore(c);
  }
  fill = cairo_pattern_create_linear(0, 0, 0, 1000);
  tint_stop(fill, 0, 0x080929, .21);
  tint_stop(fill, .14, 0x031b41, 0);
  tint_stop(fill, .68, 0x090429, .07);
  tint_stop(fill, 1, 0x080925, .34);
  cairo_set_source(c, fill);
  cairo_paint(c);
  cairo_pattern_destroy(fill);
  if (subdued) {
    cairo_set_source_rgba(c, .014, .018, .05, .34);
    cairo_paint(c);
  }
  cairo_restore(c);
}
