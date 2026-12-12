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
