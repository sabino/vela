// The guide uses an empty scratch profile. All artwork and UI are rendered
// by the tablet code. No real account, photographs or connection data.
#define main desktop_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
static void save(const char *name) {
  char *file = g_strdup_printf("%s/%s.png", getenv("GUIDE_OUT"), name);
  bool overlay = panel != 0 || fullscreen_media();
  int old_height = H;
  if (overlay)
    H += 40;
  toast_until = 0;
  bool bar = !overlay;
  cairo_surface_t *screen =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  cairo_surface_t *dest =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H + 40 * bar);
  draw(screen);
  draw_start(dest);
  if (bar)
    status_paint(W, 40);
  cairo_set_source_surface(g, screen, 0, 40 * bar);
  cairo_rectangle(g, 0, 40 * bar, W, H);
  cairo_fill(g);
  draw_end();
  assert(!cairo_surface_write_to_png(dest, file));
  cairo_surface_destroy(dest);
  cairo_surface_destroy(screen);
  g_free(file);
  H = old_height;
}
static void shot(int id, const char *file) {
  go(id);
  save(file);
}
static void capture_text_controls(void) {
  action(NAME);
  assert(edit == NOTES);
  g_strlcpy(input,
    "Sunday plans\n\n"
    "Meet at the station at eight, then walk to the café by the harbour.\n"
    "Pack a picnic and bring the blue notebook.\n"
    "Take the coastal path back through the pines.",sizeof input);
  note.cursor=0;
  cairo_surface_t *view=cairo_image_surface_create(CAIRO_FORMAT_RGB24,W,H);
  draw(view);
  cairo_surface_destroy(view);
  VelaTextPosition p=vela_text_position(&text_current()->l,
                          (int)(strstr(input,"café")-input)+2,false);
  double x=p.x,y=p.y+p.height*.5;
  begin(x,y);
  text_tick(selection.view.due);
  assert(selection.view.magnifying);
  save("text-loupe");
  end(x,y,false);
  for(int i=0;i<2;i++){begin(x,y);end(x,y,false);}
  assert(selection.view.menu && selection.view.anchor!=selection.view.caret);
  dark=true;
  save("text-word");
  dark=false;
  cancel_edit();
}
static void sample_time(void) {
  tm = (struct tm){
      .tm_year = 126, .tm_mon = 11, .tm_mday = 14, .tm_hour = 9, .tm_min = 41};
  mktime(&tm);
  strcpy(when, "09:41");
  strcpy(day, "Monday");
  strcpy(mon, "December");
  capacity = 83;
  pressure.ram = 54;
  pressure.cpu = 8;
  pressure.disk = 2;
  charging = false;
  strcpy(status, "Discharging");
  bright = 1350;
  blmax = 2047;
  codex_ok = true;
  connected = true;
  logged_in = false;
  g_strlcpy(owner, "Alex", sizeof owner);
}
static void radios(void) {
  struct radios *r = wireless;
  r->online = r->automatic = true;
  strcpy(r->ip, "192.0.2.8");
  char link[] = "Connected to 02:00:00:00:00:10 (on wlan0)\n SSID: Atelier\n "
                "freq: 2412\n signal: -43 dBm";
  wifi_link(r, link);
  char scan[] = " -43 dBm 2412 MHz WPA2 Atelier\n -65 dBm 5180 MHz WPA2 Guest "
                "Wi-Fi\n -71 dBm 2462 MHz open Library\n";
  wifi_list(r, scan);
  r->list[0].known = true;
  peer_entry(r, "Studio", NULL)->known = true;
  r = wireless + 1;
  r->online = true;
  strcpy(r->linked, "Studio headphones");
  strcpy(r->adapter, "iPad mini");
  struct peer *p = peer_entry(r, r->linked, "02:00:00:00:00:13");
  p->connected = p->known = true;
  p->signal = -42;
  peer_entry(r, "Keyboard", "02:00:00:00:00:14")->known = true;
  peer_entry(r, "Living room", "02:00:00:00:00:15");
  volume = 54;
}
int main(void) {
  char scratch[] = "./guide-XXXXXX";
  config = mkdtemp(scratch);
  assert(config && getenv("GUIDE_OUT") && getenv("MINI_ART"));
  offline = true;
  unsetenv("VELA_DEMO_ROOT");
  W = 1024;
  H = 728;
  inter();
  prefs();
  sample_time();
  for (int i = 0; i < 6; i++)
    installed[i] = true;
  radios();
  strcpy(notes[0],
         "Ideas for a long weekend\n\n☐ Visit the botanical garden\n☑ Book the "
         "train\n☐ Pack a picnic\n\nReturn on Sunday afternoon.");
  strcpy(notes[1], "Reading list\nField guides, essays and cookbooks");
  strcpy(notes[2], "A new app\nTry a travel planner in Codex.");
  save("home");
  W = 768;
  H = 984;
  forget_home();
  save("portrait");
  dark = true;
  forget_home();
  save("dark-home");
  dark = false;
  W = 1024;
  H = 728;
  forget_home();
  save("home");
  desk.arranging = true;
  save("rearrange");
  action(ADD_WIDGET);
  save("widgets");
  action(CUSTOMIZE_HOME);
  save("customize");
  action(FINISH_EDIT);
  shot(LIBRARY, "library");
  shot(NOTES, "notes");
  capture_text_controls();
  shot(CALENDAR, "calendar");
  shot(CLOCK, "clock");
  action(COUNTDOWN_TAB);
  save("timers");
  shot(CALC, "calculator");
  shot(GAMES, "collection");
  shot(SHORTCUTS, "shortcuts");
  struct win browser = {.minimized = true, .browser = true, .serial = 31, .used = ++tasks.order};
  strcpy(browser.key, "browser");
  const char *browser_sample = getenv("BROWSER_SAMPLE");
  if (browser_sample) {
    cairo_surface_t *img = cairo_image_surface_create_from_png(browser_sample);
    assert(!cairo_surface_status(img));
    cairo_surface_t *tile = preview_buffer(&browser.preview,W,H);
    cairo_t *sample = cairo_create(tile);
    cairo_scale(sample, cairo_image_surface_get_width(tile)/(double)W,
                cairo_image_surface_get_height(tile)/(double)H);
    cairo_set_source_surface(sample,img,0,-40);
    cairo_pattern_set_filter(cairo_get_source(sample),CAIRO_FILTER_GOOD);
    cairo_paint(sample);
    cairo_destroy(sample);
    cairo_surface_destroy(img);
  }
  wins = &browser;
  shot(SWITCHER, "switcher");
  wins = NULL;
  discard(&browser.preview);
  go(REMINDERS);
  records.which = 0;
  strcpy(records.text[0], "Pack a picnic\nFor the train");
  strcpy(records.text[1], "Charge the iPad");
  records.done[1] = true;
  strcpy(records.text[2], "Download a map");
  save("reminders");
  shot(SETTINGS, "general");
  settings_section(CODEX);
  save("settings-codex");
  confirm_direct = true;
  save("direct");
  confirm_direct = false;
  settings_section(KEYBOARD);
  save("settings-keys");
  settings_section(BAR_SETTINGS);
  save("settings-status");
  settings_section(CAMERA_SETTINGS);
  save("settings-camera");
  settings_section(PADLOCK);
  save("settings");
  settings_section(HOME_SETTINGS);
  save("home-options");
  settings_section(ACCESSIBILITY);
  save("accessibility");
  settings_section(WIFI);
  save("settings-wifi");
  chosen = 0;
  save("wifi-details");
  chosen = -1;
  settings_section(BT);
  save("settings-bluetooth");
  dark = true;
  appearance = 1;
  settings_section(DISPLAY);
  save("appearance");
  settings_section(GENERAL);
  save("settings-dark");
  settings_section(INFO);
  g_strlcpy(motion_renderer, "PowerVR SGX543MP2", sizeof motion_renderer);
  strcpy(about.kernel, "6.12.0-vela-p105");
  strcpy(about.swap, "LZ4 · 256 MiB limit");
  strcpy(about.free, "5.18 GiB");
  about.vxd = true;
  save("about");
  dark = false;
  appearance = 0;
  key_theme = 2;
  go(HOME);
  action(SEARCH);
  save("search-home");
  add("keyboard");
  save("search-results");
  close_panel();
  key_theme = 1;
  action(SEARCH);
  save("keyboard-light");
  H += 40;
  cairo_surface_t *board_image =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(board_image);
  cairo_surface_destroy(board_image);
  for (int i = 0; i < nh; i++) {
    if (hits[i].id == EDIT + 4) {
      begin(hits[i].x + hits[i].w / 2, hits[i].y + hits[i].h / 2);
      break;
    }
  }
  H -= 40;
  assert(preview_visible());
  save("key-popout");
  end(press_x, press_y, true);
  close_panel();
  action(CONTROL);
  save("control-overlay");
  action(EXPAND_WIFI);
  save("control-wifi");
  close_panel();
  shot(STORE, "store");
  action(GAMETAB);
  save("games");
  shot(CODEX, "codex");
  chat_action(SHOW_ACCOUNT);
  save("account");
  chat_action(SHOW_CHAT);
  chat_action(START_BUILD);
  save("composer");
  action(SAVE);
  chat_action(NEW_CHAT);
  chat_action(RECORD_INFO);
  save("voice");
  chat_action(SHOW_CHAT);
  W = 768;
  H = 984;
  save("portrait-codex");
  W = 1024;
  H = 728;
  J *data = json_tokener_parse(
      "{\"data\":[{\"model\":\"fast\",\"displayName\":\"Sample "
      "Fast\",\"supportedReasoningEfforts\":[{\"reasoningEffort\":\"low\"},{"
      "\"reasoningEffort\":\"medium\"}]},{\"model\":\"standard\","
      "\"displayName\":\"Sample "
      "Standard\",\"isDefault\":true,\"defaultReasoningEffort\":\"medium\","
      "\"supportedReasoningEfforts\":[{\"reasoningEffort\":\"low\"},{"
      "\"reasoningEffort\":\"medium\",\"description\":\"Balance reasoning time "
      "and "
      "speed.\"},{\"reasoningEffort\":\"high\"},{\"reasoningEffort\":\"xhigh\"}"
      "]}]}");
  assert(parse_models(data));
  json_object_put(data);
  chat_action(MODEL_MENU);
  save("model-picker");
  chat_action(SHOW_CHAT);
  strcpy(chat.question, "Which apps can I open from Home?");
  strcpy(chat.reply, "Open **Camera**, **Photos**, **Notes** and your "
                     "installed games directly from Home.");
  archive_exchange();
  strcpy(chat.question, "How do I add a widget?");
  strcpy(chat.reply, "Hold an empty spot on Home and tap **Add Widget**. "
                     "Choose a widget, drag it into place, then tap **Done**.");
  save("conversation");
  chat_action(NEW_CHAT);
  go(CAMERA);
  cam.dev.w = 640;
  cam.dev.h = 480;
  cam.dev.frames = 1;
  cam.dev.buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 640, 480);
  cairo_t *cr = cairo_create(cam.dev.buf);
  wallpaper_paint(cr, 640, 480, 2, 0, 0);
  cairo_destroy(cr);
  cam.grid = true;
  cam.last = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 128, 96);
  cr = cairo_create(cam.last);
  wallpaper_paint(cr, 128, 96, 1, 0, 0);
  cairo_destroy(cr);
  save("camera");
  cam.active = cam.video = cam.fast = true;
  save("video-rate");
  struct recording example = {.frames = 9 * CLIP_HIGH_FPS, .fast = true};
  movie = &example;
  save("recording");
  movie = NULL;
  cam.active = false;
  go(PHOTOS);
  photos.count = 6;
  photos.loading = false;
  photos.files = g_new0(struct media_file, photos.count);
  photos.cache_from = 0;
  for (int i = 0; i < photos.count; ++i) {
    struct media_file *f = photos.files + i;
    snprintf(f->name, sizeof f->name, "View-%d.jpg", i + 1);
    f->time = mktime(&tm) - i * 86400;
    f->fav = i == 1 || i == 4;
    f->bytes = 228000;
    f->movie = i == 2;
    f->seconds = f->movie ? 9 : 0;
    photos.thumb[i] = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 300, 240);
    cr = cairo_create(photos.thumb[i]);
    wallpaper_paint(cr, 300, 240, i % 3 + 1, i > 2, 0);
    cairo_destroy(cr);
  }
  save("photos");
  photos.from_camera = true;
  photos.index = 0;
  photos.image = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 640, 480);
  cr = cairo_create(photos.image);
  wallpaper_paint(cr, 640, 480, 1, 0, 0);
  cairo_destroy(cr);
  save("camera-roll");
  go(HOME);
  save("before-folders");
  int folder=group_slots(find_slot(CALENDAR),find_slot(NOTES));
  assert(is_folder(folder));
  int members[]={CLOCK,REMINDERS,JOURNAL,CONTACTS};
  for (int i=0;i<COUNT(members);++i)
    assert(group_slots(find_slot(members[i]),find_slot(folder))==folder);
  close_folder();
  desk.sheet=desk.position=0;
  save("home-folders");
  open_folder(folder);
  save("folder");
  close_folder();
  go(FREEFORM);
  save("board-tools");
  board.weight=1;
  for(int k=0;k<7;k++) {
    board.color=k<2 ? 1:k<5?5:2;
    for (int j=0;j<=160;j++) {
      double t=j/160.;
      double y=360 + 29*k+sin(t*8+.17*k)*54 - sin(t*4-.15*k)*38;
      board_point(130+765*t,y,!j);
    }
    finish_stroke(false);
  }
  board.color=3;
  board.weight=2;
  for(int j=0;j<=120;j++) {
    double a=2*M_PI*j/120.;
    board_point(628+56*cos(a),227+56*sin(a),!j);
  }
  finish_stroke(false);
  save("board-art");
  action(PEN_EXPAND);
  save("board-wide");
  go(HOME);
  discard(&cam.last);
  puts("PASS guide captures with sample data");
  return 0;
}
