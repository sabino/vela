// Replay touch strokes in the actual shell, including its coordinate transform.
#define main mini_main
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
int main(int argc, char **argv) {
  offline = true;
  config = getenv("MINI_CONFIG");
  assert(config && argc==2);
  W = 1024;
  H = 728;
  inter();
  tick();
  prefs();
  go(SKETCH);
  assert(page == SKETCH);
  cairo_surface_t *canvas =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(canvas);
  for (int c = 0; c < 6; c++) {
    action(920 + c);
    double phase = c * .055;
    for (int i = 0; i <= 420; i++) {
      double t = M_PI * 2 * i / 420;
      double x = 512 + (197 - c * 9) * sin(3 * t + phase);
      double y = 347 + (189 - c * 9) * sin(2 * t);
      if (i == 0)
        begin(x, y);
      else
        motion(x, y);
      if (i == 420)
        end(x, y, false);
    }
  }
  draw(canvas);
  return cairo_surface_write_to_png(canvas, argv[1]);
}
