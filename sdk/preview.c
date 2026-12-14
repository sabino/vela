// Local developer preview. Keep unsigned developer code out of the system
// client.
#define main vela_main
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
int main(int argc, char **argv) {
  if (argc < 6 || geteuid() == 0) {
    fprintf(stderr, "Run this developer preview as a normal user.\n");
    return 2;
  }
  offline = true;
  W = atoi(argv[3]);
  H = atoi(argv[4]);
  assert(W >= 768 && H >= 700 && W <= 2048 && H <= 2048);
  inter();
  tick();
  if (getenv("VELA_DARK")) {
    appearance = atoi(getenv("VELA_DARK")) == 1;
    update_colors();
  }
  page = CONVERT;
  installed[0] = true;
  names[CONVERT] = argv[5];
  plugins[0] = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!plugins[0] || !dlsym(plugins[0], "run")) {
    fprintf(stderr, "Missing app entry point.\n");
    return 3;
  }
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  for (int p = 5; p < argc; p++) {
    if (p > 5) {
      int id = atoi(argv[p]), k;
      for (k = 0; k < nh; k++)
        if (hits[k].id == id)
          break;
      if (k == nh) {
        fprintf(stderr, "Inactive control %d\n", id);
        return 4;
      }
      begin(hits[k].x + hits[k].w * .5, hits[k].y + hits[k].h * .5);
      end(press_x, press_y, false);
    }
    draw(s);
    assert(page == CONVERT && nh >= 3);
    for (int k = 0; k < nh; k++) {
      struct Hit h = hits[k];
      assert(h.x >= 0 && h.y >= 0 && h.w > 0 && h.h > 0 &&
             h.x + h.w <= W + .5 && h.y + h.h <= H + .5);
      assert(at(h.x + h.w / 2, h.y + h.h / 2) == h.id);
    }
  }
  printf("%dx%d  %d targets\n", W, H, nh);
  int rc = cairo_surface_write_to_png(s, argv[2]);
  cairo_surface_destroy(s);
  return rc;
}
