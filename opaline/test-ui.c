// SPDX-License-Identifier: GPL-3.0-only
// Render the actual app at the two work-area sizes. Live public-network
// checks are opt-in. The default test uses synthetic labels and graphics.
#include <SDL.h>
static void capture_frame(SDL_Renderer *renderer);
#define SDL_RenderPresent capture_frame
#define OP_UI_TEST
#include "main.c"
#undef SDL_RenderPresent
#include <assert.h>

static SDL_Surface *display;
static void verify_scaler(void) {
  assert(half_fits(1920, 1080, 768, 984));
  assert(half_fits(1080, 1920, 1024, 728));
  assert(!half_fits(1920, 1080, 1024, 728));
  assert(!half_fits(1280, 720, 768, 984));
  assert(!half_fits(1920, 1078, 640, 360));
  assert(!half_fits(1920, 1080, 0, 0));
  // Exercise both NEON blocks and the odd tail of each chroma row,
  // including a nonpacked source stride.
  uint8_t input[3][56 * 12], scaled[44 * 12 * 3 / 8 + 2];
  OpFrame frame = {.width = 44, .height = 12};
  memset(scaled, 0x97, sizeof scaled);
  for (int i = 0; i < 3; i++) {
    frame.data[i] = input[i];
    frame.linesize[i] = 56;
    for (unsigned j = 0; j < sizeof input[i]; j++)
      input[i][j] = (i * 63 + j * 79) % 256;
  }
  half_picture(&frame, scaled + 1);
  assert(frame.width == 22 && frame.height == 6);
  for (int i = 0; i < 3; i++) {
    int stride = i ? 11 : 22;
    assert(frame.linesize[i] == stride);
    for (int y = 0; y < (i ? 3 : 6); y++)
      for (int x = 0; x < stride; x++) {
        const uint8_t *p = input[i] + 2 * y * 56 + 2 * x;
        assert(frame.data[i][stride * y + x] ==
               (p[0] + p[1] + p[56] + p[57] + 2) / 4);
      }
  }
  assert(scaled[0] == 0x97 && scaled[sizeof scaled - 1] == 0x97);
  uint8_t uv[72 * 6], packed[sizeof scaled];
  memset(uv, 255, sizeof uv);
  for (int y = 0; y < 6; y++)
    for (int x = 0; x < 22; x++)
      for (int plane = 0; plane < 2; plane++)
        uv[y * 72 + x * 2 + plane] = input[1 + plane][y * 56 + x];
  frame = (OpFrame){.nv12 = true,
                    .width = 44,
                    .height = 12,
                    .data = {input[0], uv},
                    .linesize = {56, 72}};
  memset(packed, 0x97, sizeof packed);
  half_picture(&frame, packed + 1);
  assert(!frame.nv12 && frame.width == 22 && frame.height == 6);
  assert(!memcmp(scaled, packed, sizeof packed));
}
static bool accelerated;
static void capture_frame(SDL_Renderer *renderer) {
  if (accelerated)
    assert(!SDL_RenderReadPixels(renderer, NULL, SDL_PIXELFORMAT_ARGB8888,
                                 display->pixels, display->pitch));
  SDL_RenderPresent(renderer);
}
static uint32_t display_pixel(int x, int y) {
  assert(display && x >= 0 && y >= 0 && x < display->w && y < display->h);
  return ((uint32_t *)((uint8_t *)display->pixels + y * display->pitch))[x];
}
static void check_feed_edges(void) {
  SDL_Rect bands[2];
  int end = rows.clip.y + rows.clip.h;
  assert(rows.enabled && overlay_bands(bands) == 2);
  assert(bands[0].h + bands[1].h < ui.H / 2);
  // The left gutter has no content. The transparent fade cannot tint it.
  for (int y = end - 51; y < end; ++y) {
    uint32_t p = display_pixel(6, y);
    for (int shift = 0; shift < 24; shift += 8) {
      int v = (p >> shift) & 255, wanted = (ui.back >> shift) & 255;
      assert(abs(v - wanted) <= 3);
    }
  }
  assert(!row_hit(82, end - 10));
  unsigned painted = rows.paints;
  unsigned frames = rows.frames;
  pointer_down(220, 455);
  move_to(220, 451);
  assert(!ui.dragging && !ui.present && !ui.redraw);
  for (int k = 1; k <= 8; ++k) {
    ui.now += 16;
    move_to(220, 450 - k * 3);
    assert(ui.present && !ui.redraw);
    present();
  }
  assert(rows.paints == painted && rows.frames == frames + 8);
  ui.now += 100;
  pointer_up(220, 426);
  assert(!ui.coast);
  ui.feed.offset = 0;
  present();
}
static void render(const char *name) {
  draw();
  present();
  if (*name && getenv("OP_PREVIEW")) {
    char path[600];
    snprintf(path, sizeof path, "%s/%s-%d-%s.png", getenv("OP_PREVIEW"), name,
             ui.W, ui.night ? "night" : "day");
    assert(display && ui.W == display->w && ui.H == display->h);
    cairo_surface_t *out = cairo_image_surface_create_for_data(
        display->pixels, CAIRO_FORMAT_RGB24, ui.W, ui.H, display->pitch);
    assert(!cairo_surface_write_to_png(out, path));
    cairo_surface_destroy(out);
  }
  for (int i = 0; i < ui.nh; i++) {
    struct touch t = ui.hits[i];
    assert(t.r.w > 0 && t.r.h > 0);
    assert(t.r.y >= 0 && t.r.y + t.r.h <= ui.H);
  }
}
static void simulated_finger(Uint32 type, SDL_FingerID id, double x, double y) {
  SDL_Event e = {.tfinger = {.type = type,
                             .fingerId = id,
                             .touchId = 1,
                             .x = (ui.player.x + ui.player.w * x) / ui.W,
                             .y = (ui.player.y + ui.player.h * y) / ui.H}};
  event(&e);
}
static void check_video_gestures(void) {
  assert(ui.watch && ui.full && !ui.compact && !ui.frame);
  ui.width = 480;
  ui.height = 270;
  ui.frame = SDL_CreateTexture(ui.renderer, SDL_PIXELFORMAT_ARGB8888,
                               SDL_TEXTUREACCESS_STATIC, ui.width, ui.height);
  assert(ui.frame);
  uint32_t *pixels = g_new(uint32_t, ui.width *ui.height);
  for (int j = 0; j < ui.height; j++)
    for (int i = 0; i < ui.width; i++)
      pixels[j * ui.width + i] =
          (i / 64 + j / 64) % 2 ? 0xff29a1e7 : 0xff133c55;
  assert(!SDL_UpdateTexture(ui.frame, NULL, pixels, ui.width * 4));
  g_free(pixels);
  SDL_Texture *frame = ui.frame;
  int64_t pos = ui.position;
  bool paused = ui.paused;
  simulated_finger(SDL_FINGERDOWN, 903, .41, .48);
  simulated_finger(SDL_FINGERDOWN, 7, .59, .48);
  simulated_finger(SDL_FINGERMOTION, 903, .32, .48);
  simulated_finger(SDL_FINGERMOTION, 7, .68, .48);
  assert(fabs(ui.zoom - 2) < .01 && ui.present && !ui.down);
  simulated_finger(SDL_FINGERUP, 903, .32, .48);
  simulated_finger(SDL_FINGERMOTION, 7, .56, .43);
  simulated_finger(SDL_FINGERUP, 7, .56, .43);
  assert(!glass.count && ui.pan_x < 0);
  present();
  assert(!SDL_RenderIsClipEnabled(ui.renderer));
  assert(ui.frame == frame && ui.position == pos && paused == ui.paused &&
         ui.full);
  simulated_finger(SDL_FINGERDOWN, 11, .27, .5);
  simulated_finger(SDL_FINGERDOWN, 10, .73, .5);
  simulated_finger(SDL_FINGERMOTION, 11, .46, .5);
  simulated_finger(SDL_FINGERMOTION, 10, .54, .5);
  assert(ui.zoom == 1 && fabs(ui.pan_x) < .01);
  reset_glass();
  assert(!glass.count && !ui.down && ui.position == pos);
  drop_frame();
}
static void check_floating_video(void) {
  // A real frame must remain above the moving row underneath the mini-player.
  assert(ui.compact && !ui.frame && rows.enabled);
  const uint32_t color = 0xff19c093;
  ui.width = ui.player.w;
  ui.height = ui.player.h;
  ui.frame = SDL_CreateTexture(ui.renderer, SDL_PIXELFORMAT_ARGB8888,
                               SDL_TEXTUREACCESS_STATIC, ui.width, ui.height);
  assert(ui.frame);
  uint32_t *pixels = g_new(uint32_t, ui.width *ui.height);
  for (int i = 0; i < ui.width * ui.height; i++)
    pixels[i] = color;
  assert(!SDL_UpdateTexture(ui.frame, NULL, pixels, ui.width * 4));
  g_free(pixels);
  render("");
  int x = ui.player.x + ui.player.w / 2, top = ui.player.y;
  assert(top + 5 < rows.clip.y + rows.clip.h);
  for (int i = 0; i < 4; i++) {
    ui.feed.offset = i * 80;
    present();
    for (int y = top + 5; y < top + ui.player.h - 5; y += 10)
      assert((display_pixel(x, y) & 0xffffff) == (color & 0xffffff));
  }
  drop_frame();
  ui.feed.offset = 0;
  render("");
}
static void tap(int id) {
  if (rows.enabled &&
      ((id >= VIDEO && id < VIDEO + 96) || (id >= MENU && id < MENU + 96))) {
    int column = (id % 100) % rows.cols;
    int w = (ui.W - 46 - 18 * (rows.cols - 1)) / rows.cols;
    int x = 23 + (w + 18) * column + (id >= MENU ? w - 14 : w / 2);
    int y = rows.clip.y + (id >= MENU ? rows.step - 90 : 41);
    assert(hit_at(x, y) == id);
    pointer_down(x, y);
    ui.now += 70;
    pointer_up(x, y);
    return;
  }
  for (int i = ui.nh - 1; i >= 0; i--) {
    struct touch t = ui.hits[i];
    if (t.id != id)
      continue;
    int x = t.r.x + t.r.w / 2, y = t.r.y + t.r.h / 2;
    if (hit_at(x, y) != id)
      continue;
    pointer_down(x, y);
    ui.now += 70;
    pointer_up(x, y);
    return;
  }
  fprintf(stderr, "Missing tap: %d on view %d, popup %d at %dx%d\n", id, ui.tab,
          ui.popup, ui.W, ui.H);
  abort();
}
static void fixtures(void) {
  static const char *titles[] = {"The morning train through the mountains",
                                 "Coastlines from the air",
                                 "Designing a miniature city by hand",
                                 "The first week of spring",
                                 "Live from the observatory",
                                 "A tour of the canals",
                                 "Sunset at the lake",
                                 "In the studio",
                                 "The world in slow motion"};
  static const char *by[] = {"Field Notes", "Open Studio", "Process",
                             "Outdoors",    "Night Sky",   "The Walk",
                             "Horizon",     "Paper",       "Time"};
  for (int i = 0; i < 24; i++) {
    OpVideo *v = &ui.feed.v[i];
    snprintf(v->id, sizeof v->id, "sample__%03u", (unsigned)i);
    snprintf(v->channel, sizeof v->channel, "UC%022u", (unsigned)i);
    COPY(v->title, titles[i % 9]);
    COPY(v->by, by[i % 9]);
    COPY(v->detail, "42K views  ·  3 days ago");
    COPY(v->duration, "12:32");
    if (i < COUNT(ui.thumbs)) {
      struct tile *t = &ui.thumbs[i];
      COPY(t->id, v->id);
      t->image = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 320, 180);
      ui.c = cairo_create(t->image);
      gradient(0, 0, 320, 180, 0, 0x3684ad + (i % 5) * 0x251433,
               0xe8bb8e - (i % 6) * 0x131206);
      disc(230 - i * 7, 72, 32, 0xffecbd, 1);
      for (int j = 0; j < 4; j++) {
        cairo_move_to(ui.c, 0, 120 + 14 * j);
        cairo_curve_to(ui.c, 140, 87 + j * 6, 114, 61 + j * 33, 320,
                       103 + 21 * j);
        cairo_line_to(ui.c, 320, 180);
        cairo_line_to(ui.c, 0, 180);
        color(0x10263a, .29);
        cairo_fill(ui.c);
      }
      cairo_destroy(ui.c);
    }
  }
  ui.feed.loading = false;
  ui.feed.count = 24;
}
static void verify_library(void) {
  OpLibrary *l = &ui.lib;
  OpVideo *v = &ui.feed.v[0];
  assert(op_valid_id(v->id) && op_valid_channel(v->channel));
  op_toggle_saved(l, v);
  op_toggle_channel(l, v);
  op_remember(l, v, 18220, 200000);
  assert(l->nsaved == 1 && l->nchannels == 1 && l->nwatched == 1);
  l->quality = 1080;
  assert(op_set_pin(l, "813562") && op_store(l));
  *l = (OpLibrary){0};
  assert(op_restore(l) && l->locked && l->quality == 1080);
  assert(op_saved(l, v->id) == 0 && op_followed(l, v->channel) == 0 &&
         op_resume(l, v->id) == 18220);
  for (int i = 0; i < 3; i++)
    assert(!op_check_pin(l, "111222", 10));
  assert(!op_check_pin(l, "813562", 11) && op_check_pin(l, "813562", 75));
  assert(op_set_pin(l, NULL));
  op_forget(l, v->id);
  l->private_mode = true;
  op_remember(l, v, 18111, 200000);
  assert(!l->nwatched);
  *l = (OpLibrary){0};
}
static void view_check(void) {
  ui.now = 2300;
  ui.local_only = ui.checking = ui.focus = ui.running = true;
  ui.lib = (OpLibrary){0};
  ui.tab = HOME;
  ui.feed = (struct feed){0};
  ui.input = false;
  ui.pin_mode = ui.popup = ui.nqueue = ui.topic = 0;
  ui.toast_until = 0;
  ui.watch = ui.hidden = ui.compact = ui.full = ui.ended = false;
  fixtures();
  render("home");
  if (accelerated)
    assert(!ui.straight_alpha);
  check_feed_edges();
  tap(SEARCH_FIELD);
  render("search");
  assert(ui.input);
  SDL_Event type = {.type = SDL_TEXTINPUT};
  strcpy(type.text.text, "café");
  event(&type);
  handle_key(SDLK_BACKSPACE);
  assert(!strcmp(ui.search, "caf"));
  tap(CANCEL);
  render("");
  assert(!ui.input);
  pointer_down(230, 470);
  ui.now += 210;
  move_to(231, 257);
  pointer_up(231, 257);
  assert(ui.feed.offset > 170);
  ui.coast = 0;
  ui.feed.offset = 0;
  render("");
  tap(MENU + 1);
  render("actions");
  tap(SAVE);
  assert(ui.lib.nsaved == 1);
  render("");
  tap(VIDEO);
  assert(ui.watch);
  render("loading");
  ui.waiting = false;
  ui.controls = true;
  ui.status = OP_PAUSED;
  ui.paused = true;
  ui.duration = 740000;
  ui.position = 247000;
  ui.related = ui.feed;
  ui.stream = g_new0(OpStream, 1);
  ui.stream->count = OP_LEVELS;
  const int sizes[OP_LEVELS] = {144, 240, 360, 480, 720, 1080};
  for (int i = 0; i < OP_LEVELS; i++) {
    ui.stream->actual[i] = ui.stream->quality[i] = sizes[i];
    ui.stream->fps[i] = 24;
  }
  assert(stream_choice(ui.stream, 0, 0, 185000) == 4);
  assert(stream_choice(ui.stream, 1080, 0, 185000) == 5);
  assert(stream_choice(ui.stream, 1080, 720, 185000) == 4);
  assert(stream_choice(ui.stream, 1080, 0, 85000) == 3);
  ui.stream->fps[4] = 60;
  assert(stream_choice(ui.stream, 0, 0, 185000) == 3);
  ui.stream->fps[4] = 24;
  ui.stream->fps[5] = 60;
  ui.quality = 4;
  COPY(ui.stream->views, "420K views");
  COPY(ui.stream->description, "A quiet journey through the mountains.");
  render("player");
  tap(FOLLOW);
  assert(ui.lib.nchannels == 1);
  render("");
  tap(QUALITY);
  ui.toast_until = 0;
  ui.frames = 1;
  ui.hardware = ui.night;
  render("quality");
  ui.frames = 0;
  ui.hardware = false;
  int seen = 0;
  for (int i = 0; i < ui.nh; i++) {
    int id = ui.hits[i].id;
    if (id >= CHOOSE_QUALITY && id <= CHOOSE_QUALITY + OP_LEVELS)
      seen |= 1 << (id - CHOOSE_QUALITY);
  }
  assert(seen == (1 << (OP_LEVELS + 1)) - 1);
  tap(CANCEL);
  render("");
  tap(FULL);
  assert(ui.full);
  render("full");
  check_video_gestures();
  tap(FULL);
  render("");
  tap(SMALL);
  assert(ui.compact);
  render("mini");
  check_floating_video();
  tap(EXPAND);
  render("");
  tap(CLOSE);
  assert(!ui.watch);
  render("");
  tap(CHANNELS_TAB);
  render("channels");
  assert(ui.feed.count == 1);
  tap(LIBRARY_TAB);
  render("library");
  assert(ui.feed.count == 1);
  tap(SETTINGS);
  render("settings");
  tap(PREF_LOCK);
  render("pin");
  assert(ui.pin_mode == SET_PIN);
  tap(CANCEL_PIN);
  render("");
  assert(!ui.pin_mode);
  suspend_view();
  assert(!ui.focus && !ui.sheet && !ui.chrome && !ui.frame && !ui.decoder);
  wake_view();
  frame_dirty();
  tick();
  assert(ui.focus);
  clear_thumbs();
  reset_sheet();
}
static void online(void) {
  ui.local_only = false;
  ui.checking = ui.focus = ui.running = true;
  assert(op_jobs_start());
  topic_load(0);
  uint64_t start = SDL_GetTicks64();
  while (SDL_GetTicks64() - start < 27000) {
    tick();
    int count = 0;
    for (int i = 0; i < COUNT(ui.thumbs); i++)
      if (ui.thumbs[i].image)
        count++;
    if (count >= 6)
      break;
    SDL_Delay(30);
  }
  assert(ui.feed.count > 0);
  render("live-home");
  OpVideo v = {0};
  COPY(v.id, "aqz-KE-bpKQ");
  show_watch(v, false);
  start = SDL_GetTicks64();
  bool snap = false;
  while (SDL_GetTicks64() - start < 52000) {
    tick();
    if (ui.frame && !snap && ui.position > 1100) {
      controls_on();
      render("live-watch");
      snap = true;
    }
    if (ui.status == OP_ERROR) {
      fprintf(stderr, "Playback failed %s\n", ui.issue);
      break;
    }
    if (ui.frames > 100 && snap)
      break;
    SDL_Delay(3);
  }
  printf("Online search %d videos, %u frames, %u dropped, %d related\n",
         ui.feed.count, ui.frames, ui.dropped, ui.related.count);
  assert(ui.frame && ui.frames > 15 && snap);
  action(FULL);
  tick();
  render("live-full");
  action(SMALL);
  tick();
  render("live-mini");
  suspend_view();
  assert(!ui.decoder && !ui.stream && !ui.frame);
  op_jobs_stop();
  op_decoder_shutdown();
}
int main(int argc, char **argv) {
  (void)argv;
  verify_scaler();
  (void)wait_for_event;
  (void)enter_seat;
  assert(!curl_global_init(CURL_GLOBAL_DEFAULT));
  assert(!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER));
  accelerated = getenv("OP_TEST_GPU") != NULL;
  ui.window = SDL_CreateWindow("Opaline test", 0, 0, 1024, 728, 0);
  assert(ui.window);
  char path[] = "opaline-test-XXXXXX";
  assert(mkdtemp(path) && !chdir(path));
  fixtures();
  verify_library();
  clear_thumbs();
  for (int i = 0; i < 4; i++) {
    if (ui.renderer)
      SDL_DestroyRenderer(ui.renderer);
    if (display)
      SDL_FreeSurface(display);
    display = SDL_CreateRGBSurfaceWithFormat(
        0, i % 2 ? 768 : 1024, i % 2 ? 984 : 728, 32, SDL_PIXELFORMAT_ARGB8888);
    assert(display);
    if (accelerated) {
      SDL_SetWindowSize(ui.window, display->w, display->h);
      SDL_PumpEvents();
      ui.renderer = SDL_CreateRenderer(ui.window, -1, SDL_RENDERER_ACCELERATED);
    } else {
      ui.renderer = SDL_CreateSoftwareRenderer(display);
    }
    assert(ui.renderer);
    ui.night = i >= 2;
    view_check();
  }
  if (argc > 1)
    online();
  reset_sheet();
  clear_thumbs();
  SDL_DestroyRenderer(ui.renderer);
  SDL_FreeSurface(display);
  SDL_DestroyWindow(ui.window);
  SDL_Quit();
  curl_global_cleanup();
  assert(!unlink("library-v1.json"));
  assert(!chdir(".."));
  assert(!rmdir(path));
  puts("PASS YouTube navigation, scrolling, fade, mini-player, playback, "
       "search input, history, app lock and cleanup");
  return 0;
}
