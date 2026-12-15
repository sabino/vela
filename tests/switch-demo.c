// Deterministic switcher demo from the real Cairo compositor. No device
// connection, account, personal pictures, hardware or stored preview data.
// Output is raw BGRX at 1024x768 and 60 Hz.
#define main vela_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
static cairo_surface_t *picture, *out;
static void send_frames(int n) {
  draw_start(out);
  cairo_rectangle(g, 0, 0, W, 40);
  cairo_clip(g);
  status_paint(W, 40);
  cairo_reset_clip(g);
  cairo_set_source_surface(g, picture, 0, 40);
  cairo_rectangle(g, 0, 40, W, H);
  cairo_fill(g);
  draw_end();
  cairo_surface_flush(out);
  assert(cairo_image_surface_get_stride(out) == W * 4);
  size_t size = (size_t)W * (H + 40) * 4;
  while (n--)
    assert(fwrite(cairo_image_surface_get_data(out), 1, size, stdout) == size);
}
static void still(int id) {
  go(id);
  draw(picture);
  visible = current_scene();
  last_image = picture;
  entering = false;
}
static void move(enum transition expected) {
  assert(choose_transition(current_scene()) == expected);
  begin_transition(expected);
  assert(animation.kind == expected);
  const int count = (animation.duration * 60 + 500) / 1000;
  for (int k = 1; k <= count; k++) {
    transition_frame(picture, animation.start +
                                  (animation.duration * k + count - 1) / count);
    send_frames(1);
  }
  assert(!animation.kind);
  visible = current_scene();
  last_image = picture;
}
static void overview(void) {
  tap_status(W * .5 - 43);
  assert(top_home.due && page != HOME && page != SWITCHER);
  tap_status(W * .5 - 43);
  assert(page == SWITCHER && !top_home.due);
  move(TO_SWITCHER);
}
static void select_card(int id) {
  int i = 0;
  while (i < tasks.total && tasks.cards[i].id != id)
    i++;
  assert(i < tasks.total);
  switcher_action(SWITCH_OPEN + i);
  assert(page == id);
  move(FROM_SWITCHER);
}
static void glide(int direction) {
  // Drive the same movement and release curve used by the compositor.
  assert(page == SWITCHER && task_pages()==2);
  int64_t start=ms();
  int old=tasks.first;
  press_x = W*(direction>0?.83:.17);
  press_y=H*.5;
  begin_task(press_x,-1,start);
  double x=press_x;
  for(int k=1;k<=23;k++) {
    double u=k/23.;
    x=press_x-direction*W*.65*u*u;
    drag_task(x,press_y,start+16*k);
    draw(picture);
    send_frames(1);
  }
  release_task(x,press_y,-1,false);
  assert(tasks.coast);
  for (int k=1;tasks.coast && k<=32;k++) {
    advance_tasks(tasks.coast+(k*1000+30)/60);
    draw(picture);
    send_frames(1);
  }
  assert(!tasks.coast && old!=tasks.first);
  send_frames(34);
}
int main(void) {
  char scratch[] = "./motion-preview-XXXXXX";
  config = mkdtemp(scratch);
  assert(config && getenv("MINI_ART") && !isatty(STDOUT_FILENO));
  offline = true;
  W = 1024;
  H = 728;
  unsetenv("VELA_DEMO_ROOT");
  inter();
  prefs();
  tm = (struct tm){
      .tm_year = 126, .tm_mon = 11, .tm_mday = 14, .tm_hour = 9, .tm_min = 41};
  mktime(&tm);
  strcpy(when, "09:41");
  strcpy(day, "Monday");
  strcpy(mon, "December");
  pressure = (BarPressure){.ram = 49, .cpu = 12, .disk = 1};
  capacity = 83;
  connected = true;
  wallpaper = 1;
  for (int i = 0; i < 6; i++)
    installed[i] = true;
  strcpy(notes[0],
         "Saturday on the coast\n\n☑  Charge the camera\n☐  Buy train "
         "tickets\n☐  Find a picnic spot\n\nReturn before sunset.");
  strcpy(notes[1], "Reading list\nShort stories and cookbooks");
  picture = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  out = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H + 40);
  still(FREEFORM);
  still(GAMES);
  still(STORE);
  still(TIPS);
  still(TASKS);
  still(REMINDERS);
  still(CLOCK);
  still(CALENDAR);
  still(CALC);
  still(SETTINGS);
  still(NOTES);
  still(SHORTCUTS);
  send_frames(42);
  overview();
  send_frames(38);
  glide(1);
  glide(-1);
  select_card(CALC);
  send_frames(40);
  overview();
  send_frames(50);
  select_card(CALENDAR);
  send_frames(36);
  overview();
  send_frames(50);
  select_card(NOTES);
  send_frames(45);
  overview();
  send_frames(55);
  purge_previews();
  cairo_surface_destroy(picture);
  cairo_surface_destroy(out);
  return 0;
}
