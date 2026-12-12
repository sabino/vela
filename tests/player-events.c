// Deliver scripted inputs from a second thread to an isolated SDL test window.
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include <assert.h>
static Uint32 drive(Uint32 interval, void *unused) {
  static int i;
  SDL_Keycode keys[] = {SDLK_s, SDLK_r, SDLK_s, SDLK_ESCAPE};
  SDL_Event ev = {.type = SDL_KEYDOWN};
  ev.key.keysym.sym = keys[i++];
  SDL_PushEvent(&ev);
  return i == 4 ? 0 : interval;
}
static int play_init(Uint32 flags) {
  int result = SDL_Init(flags | SDL_INIT_TIMER);
  if (!result)
    assert(SDL_AddTimer(550, drive, NULL));
  return result;
}
#define SDL_Init play_init
#include "../sdk/player.c"
