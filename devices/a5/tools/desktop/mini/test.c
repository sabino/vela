// Run the production action handlers in a disposable profile.
#define main mini_main
#include "mini.c"
#undef main
#include <assert.h>
static void render(void) {
  cairo_surface_t *frame = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(frame);
  assert(cairo_surface_status(frame) == CAIRO_STATUS_SUCCESS);
  assert(nh);
  for (int i = 0; i < nh; i++) {
    struct Hit a = hits[i];
    if (a.x < 0 || a.y < 0 || a.x + a.w > W + .5 || a.y + a.h > H + .5) {
      fprintf(stderr, "page %d section %d target %d out of bounds at %dx%d\n",
              page, section, a.id, W, H);
      abort();
    }
    if (at(a.x + a.w / 2, a.y + a.h / 2) != a.id) {
      fprintf(stderr, "page %d section %d target %d actually maps to %d\n",
              page, section, a.id, at(a.x + a.w / 2, a.y + a.h / 2));
      exit(2);
    }
  }
  cairo_surface_destroy(frame);
}
static void press(int id) {
  render();
  int i = 0;
  while (i < nh && hits[i].id != id)
    i++;
  assert(i < nh);
  double x = hits[i].x + hits[i].w / 2, y = hits[i].y + hits[i].h / 2;
  begin(x, y);
  end(x, y, false);
}
int main(void) {
  char dir[] = "./mini-tests-XXXXXX";
  config = mkdtemp(dir);
  assert(config);
  offline = true;
  W = 1024;
  H = 728;
  inter();
  prefs();
  tick();
  assert(auto_sec == 30 && sleep_sec == 10 && dtw);
  press(SETTINGS);
  press(OPTION + PADLOCK);
  press(AUTO + 2);
  press(SLEEP + 4);
  press(DOUBLETAP);
  prefs();
  assert(auto_sec == 60 && sleep_sec == 30 && !dtw);
  press(CUSTOM_AUTO);
  add("45");
  press(SAVE);
  press(CUSTOM_SLEEP);
  add("8");
  press(SAVE);
  prefs();
  assert(auto_sec == 45 && sleep_sec == 8);
  press(CUSTOM_SLEEP);
  add("1");
  press(SAVE);
  assert(edit == CUSTOM_SLEEP);
  press(CANCEL);
  assert(sleep_sec == 8);
  press(NAME);
  strcpy(input, "Ana Júlia");
  press(SAVE);
  assert(!strcmp(owner, "Ana Júlia"));
  press(STYLE + 2);
  assert(mode == 2);
  press(OPTION + DISPLAY);
  press(DARK);
  press(REDUCED);
  assert(reduce && dim);
  press(HOME);
  press(NOTES);
  press(NAME);
  add("One\nTwo");
  press(SAVE);
  assert(!strcmp(notes[0], "One\nTwo"));
  press(BROWSE + 1);
  press(NAME);
  add("Café");
  edit_key(31);
  assert(!strcmp(input, "Caf"));
  press(CANCEL);
  assert(!*notes[1]);
  press(HOME);
  press(CALC);
  int numbers[] = {5, 8, 7, 12, 13, 18};
  for (int i = 0; i < COUNT(numbers); i++)
    press(KEY + numbers[i]);
  assert(!strcmp(calc.entry, "1008"));
  digit(3);
  digit(16);
  digit(18);
  assert(calc.err);
  digit(13);
  assert(!strcmp(calc.entry, "2"));
  digit(16);
  digit(16);
  digit(15);
  digit(12);
  digit(16);
  digit(2);
  digit(18);
  assert(!strcmp(calc.entry, "220"));
  press(HOME);
  press(STORE);
  for (int i = 0; i < 6; i++) {
    if (i == 3)
      press(GAMETAB);
    press(PRICE + i);
    assert(installed[i]);
    press(PRICE + i);
    assert(page == CONVERT + i);
    press(HOME);
    press(STORE);
  }
  puts("PASS controls, timers, UTF-8 edits, notes, arithmetic, six installs "
       "and launches");
  for (int k = 0; k < 2; k++) {
    W = k ? 768 : 1024;
    H = k ? 984 : 728;
    int pages[] = {HOME,    SETTINGS, CALENDAR, CLOCK, NOTES,  CONTROL,
                   LIBRARY, STORE,    CODEX,    CALC,  SKETCH, FOCUS,
                   CONVERT, PAIRS,    GLOW,     TRIO};
    for (int j = 0; j < COUNT(pages); j++) {
      go(pages[j]);
      render();
    }
    go(CODEX);
    press(SHOW_ACCOUNT);
    press(SHOW_SETUP);
    assert(chat.view == SHOW_SETUP);
    for (shell_check = -1; shell_check <= 1; shell_check++)
      render();
    shell_check = 0;
    press(SHOW_ACCOUNT);
    press(SHOW_CHAT);
    assert(!chat.view);
    int panels[] = {PADLOCK, DISPLAY, BATTERY, WIFI, BT, CODEX, APPS, INFO};
    go(SETTINGS);
    for (int j = 0; j < COUNT(panels); j++) {
      section = panels[j];
      render();
    }
    section = PADLOCK;
    press(NAME);
    render();
    press(CANCEL);
    go(NOTES);
    press(NAME);
    render();
    press(CANCEL);
  }
  go(STORE);
  game_tab = false;
  for (int i = 0; i < 6; i++) {
    if (i == 3)
      press(GAMETAB);
    press(REMOVE + i);
    assert(installed[i]);
    press(REMOVE + i);
    assert(!installed[i]);
  }
  printf("PASS both orientations, all page and editor hit targets, six "
         "confirmed removals\n");
  return 0;
}
