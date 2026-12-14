// Optional workstation window. The tablet runtime has no SDL dependency.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define SDL_MAIN_HANDLED
#include <SDL.h>
#undef _GNU_SOURCE
#define main vela_main
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
static void check(bool ok) {
  if (!ok) {
    fprintf(stderr, "Preview failed. %s\n", SDL_GetError());
    exit(1);
  }
}
int main(int argc, char **argv) {
  if (argc < 4 || geteuid() == 0)
    return 2;
  offline = true;
  inter();
  tick();
  names[SKETCH] = argv[3];
  plugins[SKETCH - CONVERT] = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!plugins[SKETCH - CONVERT] || !dlsym(plugins[SKETCH - CONVERT], "run")) {
    fprintf(stderr, "Could not load app. %s\n", dlerror());
    return 2;
  }
  page = SKETCH;
  installed[SKETCH - CONVERT] = true;
  SDL_SetMainReady();
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
  check(SDL_Init(SDL_INIT_VIDEO) == 0);
  SDL_Window *window = SDL_CreateWindow(
      "Vela SDK   •   R  Rotate     D  Theme     S  Save     Esc  Exit",
      SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 896, 637,
      SDL_WINDOW_RESIZABLE);
  check(window != NULL);
  SDL_Renderer *renderer =
      SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
  check(renderer != NULL);
  bool portrait = false, repaint = true, active = true;
  int64_t due = 0;
  SDL_Texture *texture = NULL;
  cairo_surface_t *canvas = NULL;
  while (active && page == SKETCH) {
    int w = portrait ? 768 : 1024, h = portrait ? 984 : 728;
    if (!canvas || W != w) {
      if (canvas) {
        cairo_surface_destroy(canvas);
        SDL_DestroyTexture(texture);
      }
      W = w;
      H = h;
      SDL_SetWindowSize(window, portrait ? 528 : 896, portrait ? 676 : 637);
      check(SDL_RenderSetLogicalSize(renderer, W, H) == 0);
      canvas = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
      texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB888,
                                  SDL_TEXTUREACCESS_STREAMING, W, H);
      check(texture && cairo_surface_status(canvas) == CAIRO_STATUS_SUCCESS);
      pressed = -1;
      repaint = true;
    }
    if (repaint || dirty || (refreshing && ms() >= due)) {
      if (ms() >= toast_until)
        *notice = 0;
      draw(canvas);
      cairo_surface_flush(canvas);
      check(SDL_UpdateTexture(texture, NULL,
                              cairo_image_surface_get_data(canvas),
                              cairo_image_surface_get_stride(canvas)) == 0);
      SDL_RenderClear(renderer);
      SDL_RenderCopy(renderer, texture, NULL, NULL);
      SDL_RenderPresent(renderer);
      due = ms() + 1000;
      repaint = false;
    }
    int timeout = refreshing ? (int)MAX(1, due - ms()) : -1;
    if (*notice)
      timeout = timeout < 0 ? MAX(1, toast_until - ms())
                            : MIN(timeout, MAX(1, toast_until - ms()));
    SDL_Event e;
    if (!SDL_WaitEventTimeout(&e, timeout)) {
      repaint = true;
      continue;
    }
    do {
      switch (e.type) {
      case SDL_QUIT:
        active = false;
        break;
      case SDL_WINDOWEVENT:
        repaint = true;
        break;
      case SDL_KEYDOWN:
        if (e.key.keysym.sym == SDLK_ESCAPE)
          active = false;
        if (e.key.keysym.sym == SDLK_r)
          portrait = !portrait;
        if (e.key.keysym.sym == SDLK_d) {
          appearance = !dark;
          update_colors();
          repaint = true;
        }
        if (e.key.keysym.sym == SDLK_s) {
          char *path = g_build_filename(
              argv[2], portrait ? "portrait.png" : "preview.png", NULL);
          if (cairo_surface_write_to_png(canvas, path) == CAIRO_STATUS_SUCCESS)
            printf("Saved %s\n", path);
          else
            fprintf(stderr, "Could not save preview.\n");
          g_free(path);
        }
        break;
      case SDL_MOUSEBUTTONDOWN:
        if (e.button.button == SDL_BUTTON_LEFT)
          begin(e.button.x, e.button.y);
        break;
      case SDL_MOUSEMOTION:
        if (pressed >= 0)
          motion(e.motion.x, e.motion.y);
        break;
      case SDL_MOUSEBUTTONUP:
        if (e.button.button == SDL_BUTTON_LEFT)
          end(e.button.x, e.button.y, false);
        break;
      }
    } while (active && page == SKETCH && SDL_PollEvent(&e));
  }
  cairo_surface_destroy(canvas);
  SDL_DestroyTexture(texture);
  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return 0;
}
