// SPDX-License-Identifier: GPL-3.0-only
// Opaline for Vela. All views share a single SDL window. Cairo updates the
// interface only on change. The player accepts planar IYUV and NV12.
#include "decoder.h"
#include "jobs.h"
#include "library.h"
#include "preview-scale.h"
#include "seat.h"
#include <SDL.h>
#include <glib.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define COUNT(x) ((int)G_N_ELEMENTS(x))
#define COPY(d, v) g_strlcpy((d), (v), sizeof(d))
#define WHITE 0xffffff
#define RED 0xf32342
typedef unsigned Color;
enum { HOME, FOLLOWING, SAVED, HISTORY, SEARCH, CHANNEL };
enum {
  NOTHING,
  HOME_TAB,
  CHANNELS_TAB,
  LIBRARY_TAB,
  HISTORY_TAB,
  SEARCH_FIELD,
  CANCEL,
  SETTINGS,
  RETURN,
  RELOAD,
  PLAYER,
  PLAY,
  PREV,
  NEXT,
  SMALL,
  EXPAND,
  FULL,
  MUTE,
  SEEK,
  SAVE,
  FOLLOW,
  VISIT,
  QUALITY,
  SHOW_INFO,
  CLOSE,
  STOP,
  RETRY,
  QUEUE_OPEN,
  CLEAR_QUEUE,
  PREF_AUTO,
  PREF_HISTORY,
  PREF_CLEAR,
  PREF_LOCK,
  ERASE_PIN,
  CANCEL_PIN,
  SUBMIT_SEARCH,
  VIDEO = 100,
  RELATED = 200,
  MENU = 300,
  TOPIC = 400,
  CHOOSE_QUALITY = 420,
  KEY = 430,
  REMOVE = 450,
  ADD_TO_QUEUE,
  SHOW_CHANNEL,
  OPEN_MENU,
  UNFOLLOW,
  RESTART
};
enum {
  NO_SHEET,
  OPTIONS,
  DETAILS,
  QUALITY_SHEET,
  PREFERENCES,
  DELETE_HISTORY,
  QUEUE_SHEET
};
enum { NO_PIN, UNLOCK, SET_PIN, CONFIRM_PIN, DISABLE_PIN };
static const struct {
  const char *title, *query;
} topics[] = {{"Films", "Blender Studio open movies"},
              {"Music", "NPR Tiny Desk Concert"},
              {"Travel", "travel film city walks 4k"},
              {"Nature", "nature wildlife documentary"},
              {"Tech", "technology explained"},
              {"Cooking", "home cooking recipes"},
              {"Art", "art studio painting film"}};
struct feed {
  OpVideo v[96];
  int count, request, offset, max;
  char cursor[OP_TOKEN], query[513], title[150], error[140];
  bool loading, more;
};
struct tile {
  char id[12];
  cairo_surface_t *image;
  uint64_t use;
};
struct touch {
  int id;
  SDL_Rect r;
};
struct scroll {
  int *offset, max;
  SDL_Rect area;
};
static struct {
  SDL_Window *window;
  SDL_Renderer *renderer;
  SDL_Texture *chrome, *frame;
  uint8_t *scaled;
  bool straight_alpha, nv12, hardware;
  cairo_surface_t *sheet;
  cairo_t *c;
  PangoLayout *line;
  PangoFontDescription *font;
  Color ink, sub, back, fill, paper, divider, accent;
  int W, H, tab, topic, popup, pin_mode, return_tab, channel_from;
  uint64_t now, hide_at, toast_until, tick, next_frame, last_update,
      fetch_delay, show_until;
  bool night, redraw, present, running, focus, input, was_input, unavailable,
      local_only, checking, queued_save;
  char phrase[300], search[300], message[180], pin[8], first_pin[8];
  OpLibrary lib;
  GThread *writer;
  int written;
  struct feed feed, related;
  int *offset;
  struct touch hits[160];
  int nh;
  struct scroll scrolls[3], scroll;
  int ns, clip_top, clip_bottom;
  bool dragging, down, stopping, scrub;
  double x, y, prev_y, travel, speed, zoom, pan_x, pan_y;
  int origin, pressed, drag_offset;
  uint64_t pressed_at, last_move, coast;
  int64_t scrub_ms;
  struct tile thumbs[15];
  uint64_t use;
  bool asked_image;
  OpVideo now_playing, selected, queue[18], previous[10];
  int nqueue, nprev, selected_from, popup_scroll;
  OpStream *stream;
  OpDecoder *decoder;
  int width, height, quality, adaptive;
  bool watch, compact, full, paused, hidden, controls, waiting, ended, muted,
      resuming;
  int64_t position, duration, resume_at, last_progress;
  OpStatus status;
  unsigned dropped, frames;
  char issue[160];
  SDL_Rect player, slider;
  int tap_side;
  uint64_t tap_at;
} ui;
static void frame_dirty(void) { ui.redraw = true; }
static void toast(const char *s) {
  COPY(ui.message, s);
  ui.toast_until = ui.now + 2350;
  frame_dirty();
}
static void topic_load(int i);
static void action(int id);
static void draw(void);
static void present(void);
static void set_search(bool on);
static void show_watch(OpVideo v, bool previous);
static void open_decoder(void);
static void wake_view(void);
static void refresh_offline(void);
static void push_save(void);
static bool in(SDL_Rect r, int x, int y) {
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}
static void release_rows(void);
static int row_hit(int x, int y);
static int hit_at(int x, int y) {
  for (int i = ui.nh - 1; i >= 0; i--)
    if (in(ui.hits[i].r, x, y))
      return ui.hits[i].id;
  return row_hit(x, y);
}
static void hit(int id, int x, int y, int w, int h) {
  if (!id || ui.nh == COUNT(ui.hits))
    return;
  int bot = MIN(y + h, ui.clip_bottom);
  y = MAX(y, ui.clip_top);
  if (bot - y >= 8 && x + w > 0 && x < ui.W)
    ui.hits[ui.nh++] = (struct touch){id, {x, y, w, bot - y}};
}
static void stop_scroll(void) {
  ui.coast = 0;
  ui.dragging = ui.stopping = false;
  ui.scroll = (struct scroll){0};
}
static void reset_sheet(void) {
  release_rows();
  if (ui.chrome)
    SDL_DestroyTexture(ui.chrome);
  ui.chrome = NULL;
  if (ui.sheet)
    cairo_surface_destroy(ui.sheet);
  ui.sheet = NULL;
}
static void clear_thumbs(void) {
  for (int i = 0; i < COUNT(ui.thumbs); i++) {
    if (ui.thumbs[i].image)
      cairo_surface_destroy(ui.thumbs[i].image);
    ui.thumbs[i] = (struct tile){0};
  }
}
static void drop_frame(void) {
  if (ui.frame)
    SDL_DestroyTexture(ui.frame);
  ui.frame = NULL;
  ui.nv12 = ui.hardware = false;
  g_clear_pointer(&ui.scaled, g_free);
  ui.width = ui.height = 0;
}
static void put_thumbnail(OpResult *r) {
  int target = 0;
  for (int i = 0; i < COUNT(ui.thumbs); i++) {
    if (!strcmp(ui.thumbs[i].id, r->query)) {
      target = i;
      break;
    }
    if (ui.thumbs[i].use < ui.thumbs[target].use)
      target = i;
  }
  struct tile *t = &ui.thumbs[target];
  if (t->image)
    cairo_surface_destroy(t->image);
  COPY(t->id, r->query);
  t->use = ++ui.use;
  t->image = r->thumb;
  r->thumb = NULL;
}
static cairo_surface_t *thumbnail(const char *id) {
  for (int i = 0; i < COUNT(ui.thumbs); i++)
    if (!strcmp(ui.thumbs[i].id, id)) {
      ui.thumbs[i].use = ++ui.use;
      return ui.thumbs[i].image;
    }
  if (!ui.asked_image && ui.focus && !ui.dragging && !ui.coast && !ui.waiting &&
      ui.now >= ui.fetch_delay && !ui.local_only &&
      (!ui.watch || ui.status != OP_BUFFERING))
    ui.asked_image = op_thumbnail(id);
  return NULL;
}
static gpointer store_thread(gpointer arg) {
  OpLibrary *copy = arg;
  bool ok = op_store(copy);
  g_free(copy);
  g_atomic_int_set(&ui.written, ok ? 1 : -1);
  SDL_Event e = {.type = SDL_USEREVENT};
  SDL_PushEvent(&e);
  return NULL;
}
static void reap_writer(bool join) {
  if (!ui.writer || (!join && !g_atomic_int_get(&ui.written)))
    return;
  g_thread_join(ui.writer);
  ui.writer = NULL;
  if (g_atomic_int_get(&ui.written) < 0)
    toast("The library couldn’t be saved.");
  if (ui.queued_save)
    push_save();
}
static void push_save(void) {
  if (ui.checking || ui.unavailable)
    return;
  if (ui.writer) {
    ui.queued_save = true;
    return;
  }
  ui.queued_save = false;
  g_atomic_int_set(&ui.written, 0);
  OpLibrary *copy = g_memdup2(&ui.lib, sizeof ui.lib);
  ui.writer = g_thread_try_new("opaline-save", store_thread, copy, NULL);
  if (!ui.writer) {
    g_free(copy);
    toast("The library couldn’t be saved.");
  }
}
static void cancel_requests(void) {
  if (!ui.local_only)
    op_jobs_cancel();
  ui.feed.loading = ui.related.loading = ui.waiting = false;
}
static void page_load(int tab, int mode, const char *query, const char *title) {
  stop_scroll();
  cancel_requests();
  ui.popup = NO_SHEET;
  ui.tab = tab;
  struct feed f = {.loading = true, .request = mode};
  COPY(f.query, query);
  COPY(f.title, title);
  ui.feed = f;
  if (!ui.local_only)
    op_load(mode, ui.feed.query, NULL);
  frame_dirty();
}
static void topic_load(int i) {
  if (i < 0 || i >= COUNT(topics))
    return;
  ui.topic = i;
  page_load(HOME, OP_SEARCH, topics[i].query, topics[i].title);
}
static void local_tab(int tab) {
  if (tab == HOME) {
    topic_load(ui.topic);
    return;
  }
  cancel_requests();
  stop_scroll();
  ui.tab = tab;
  ui.feed = (struct feed){0};
  refresh_offline();
  frame_dirty();
}
static void refresh_offline(void) {
  struct feed *f = &ui.feed;
  if (ui.tab == SAVED || ui.tab == FOLLOWING) {
    bool sub = ui.tab == FOLLOWING;
    f->count = sub ? ui.lib.nchannels : ui.lib.nsaved;
    memcpy(f->v, sub ? ui.lib.channels : ui.lib.saved,
           f->count * sizeof(OpVideo));
  } else if (ui.tab == HISTORY) {
    f->count = ui.lib.nwatched;
    for (int j = 0; j < f->count; j++)
      f->v[j] = ui.lib.watched[j].video;
  }
}
static void request_more(struct feed *f) {
  if (ui.local_only || f->loading || !*f->cursor || f->count >= COUNT(f->v) ||
      ui.waiting || !ui.focus || ui.input || ui.popup)
    return;
  f->loading = f->more = true;
  op_load(f->request, f->query, f->cursor);
}
static void append_page(struct feed *f, OpPage *page) {
  if (!f->more)
    f->count = 0;
  f->more = f->loading = false;
  int before = f->count;
  for (int i = 0; i < page->count && f->count < COUNT(f->v); i++) {
    OpVideo *v = &page->video[i];
    int j = 0;
    while (j < f->count && strcmp(f->v[j].id, v->id))
      j++;
    if (j == f->count)
      f->v[f->count++] = *v;
  }
  if (f->count > before && strcmp(f->cursor, page->more) &&
      f->count < COUNT(f->v))
    COPY(f->cursor, page->more);
  else
    *f->cursor = 0;
  *f->error = 0;
}
static bool rows_visible(void);
static void result_ready(void) {
  if (ui.local_only)
    return;
  OpResult *r = op_result();
  if (!r)
    return;
  if (r->request == OP_PHOTO)
    put_thumbnail(r);
  else if (r->request == OP_STREAM && ui.watch &&
           !strcmp(r->query, ui.now_playing.id)) {
    ui.waiting = false;
    if (r->page && r->page->count)
      append_page(&ui.related, r->page);
    if (*r->error) {
      COPY(ui.issue, r->error);
      ui.status = OP_ERROR;
      ui.controls = true;
    } else {
      g_free(ui.stream);
      ui.stream = r->stream;
      r->stream = NULL;
      ui.now_playing = ui.stream->video;
      ui.duration = ui.stream->length;
      if (ui.resume_at >= ui.duration - 900)
        ui.resume_at = 0;
      open_decoder();
    }
  } else if (r->request != OP_STREAM) {
    struct feed *f = r->request == OP_RELATED ? &ui.related : &ui.feed;
    f->loading = false;
    if (*r->error) {
      f->more = false;
      if (f->count) {
        *f->cursor = 0;
        toast(r->error);
      } else
        COPY(f->error, r->error);
    } else
      append_page(f, r->page);
  }
  bool picture = r->request == OP_PHOTO;
  op_result_free(r);
  if (picture && rows_visible())
    ui.present = true;
  else
    frame_dirty();
}

static void controls_on(void) {
  ui.controls = true;
  ui.hide_at = ui.now + 3100;
  frame_dirty();
}
static void close_decoder(void) {
  if (ui.decoder)
    op_decoder_close(ui.decoder);
  ui.decoder = NULL;
  drop_frame();
}
static int stream_choice(const OpStream *s, int preferred, int ceiling,
                         long available) {
  int goal = preferred ? preferred : 720;
  if (ceiling)
    goal = MIN(goal, ceiling);
  // Retain space for Vela and for the preceding decoder as it closes.
  if (available > 0 && available < 128 * 1024)
    goal = MIN(goal, 720);
  if (available > 0 && available < 96 * 1024)
    goal = MIN(goal, 480);
  int pick = op_choose(s, goal);
  if (!preferred && pick > 0 && s->actual[pick] > 480 && s->fps[pick] > 30 &&
      !op_decoder_has_device())
    pick = op_choose(s, 480);
  return pick;
}
static long video_memory(void) {
  FILE *f = fopen("/proc/meminfo", "r");
  if (!f)
    return -1;
  char line[96];
  long available = -1;
  while (fgets(line, sizeof line, f))
    if (sscanf(line, "MemAvailable: %ld", &available) == 1)
      break;
  fclose(f);
  return available;
}
static void remember(void) {
  if (!ui.watch || ui.lib.private_mode || ui.position < 1000 || !ui.frames)
    return;
  op_remember(&ui.lib, &ui.now_playing, ui.position, ui.duration);
  push_save();
}
static void leave_video(void) {
  remember();
  cancel_requests();
  close_decoder();
  g_clear_pointer(&ui.stream, g_free);
  ui.watch = ui.compact = ui.full = ui.hidden = ui.waiting = ui.paused =
      ui.ended = false;
  ui.popup = 0;
  ui.related = (struct feed){0};
  ui.position = ui.duration = ui.resume_at = 0;
  ui.nprev = 0;
  refresh_offline();
  if (!ui.feed.count && !*ui.feed.error &&
      (ui.tab == HOME || ui.tab == CHANNEL || ui.tab == SEARCH))
    page_load(ui.tab, ui.feed.request, ui.feed.query, ui.feed.title);
  stop_scroll();
  frame_dirty();
}
static void open_decoder(void) {
  if (!ui.watch || !ui.stream || !ui.focus || ui.pin_mode)
    return;
  const OpStream *s = ui.stream;
  int k = stream_choice(s, ui.lib.quality, ui.adaptive, video_memory());
  bool hold = ui.decoder && ui.paused && !ui.ended;
  bool changed = k >= 0 && !s->muxed[k] && ui.decoder &&
                 op_decoder_quality(ui.decoder, s->picture[k], ui.resume_at);
  if (!changed)
    close_decoder();
  else
    ui.resume_at = 0;
  ui.quality = k;
  if (k >= 0 && !changed)
    ui.decoder = op_decoder_open_agent(
        s->picture[k], s->muxed[k] ? NULL : s->sound, OP_UA_OPALINE);
  ui.status = ui.decoder ? OP_BUFFERING : OP_ERROR;
  *ui.issue = 0;
  ui.paused = hold;
  ui.hidden = ui.ended = false;
  ui.next_frame = 0;
  if (!ui.decoder)
    COPY(ui.issue, "This video couldn’t start. Try again.");
  else {
    op_decoder_mute(ui.decoder, ui.muted);
    if (hold)
      op_decoder_pause(ui.decoder, true);
    if (ui.resume_at > 0) {
      op_decoder_seek(ui.decoder, ui.resume_at);
      ui.resume_at = 0;
    }
    if (ui.lib.quality && !ui.adaptive && k < op_choose(s, ui.lib.quality))
      toast("Using a smaller picture while memory is low");
  }
  ui.frames = ui.dropped = 0;
  ui.last_update = ui.now;
  controls_on();
}
static void resume_stream(void) {
  ui.hidden = false;
  ui.waiting = true;
  ui.status = OP_BUFFERING;
  *ui.issue = 0;
  ui.resume_at = ui.position;
  if (!ui.local_only)
    op_load(OP_STREAM, ui.now_playing.id, NULL);
  controls_on();
}
static void show_watch(OpVideo v, bool previous) {
  if (!op_valid_id(v.id))
    return;
  set_search(false);
  if (ui.watch) {
    if (!previous && strcmp(v.id, ui.now_playing.id)) {
      int n = MIN(ui.nprev, COUNT(ui.previous) - 1);
      memmove(ui.previous + 1, ui.previous, n * sizeof v);
      ui.previous[0] = ui.now_playing;
      ui.nprev = n + 1;
    }
    remember();
    close_decoder();
    g_clear_pointer(&ui.stream, g_free);
  }
  stop_scroll();
  cancel_requests();
  ui.watch = true;
  ui.compact = false;
  ui.toast_until = 0;
  ui.zoom = 1;
  ui.pan_x = ui.pan_y = 0;
  ui.now_playing = v;
  ui.popup = 0;
  ui.duration = 0;
  ui.position = op_resume(&ui.lib, v.id);
  ui.frames = 0;
  ui.paused = ui.ended = false;
  ui.adaptive = 0;
  ui.related = (struct feed){.request = OP_RELATED};
  COPY(ui.related.query, v.id);
  resume_stream();
}
static void toggle_play(void) {
  if (ui.hidden || ui.status == OP_ERROR) {
    close_decoder();
    resume_stream();
    return;
  }
  if (!ui.decoder)
    return;
  if (ui.ended) {
    op_decoder_seek(ui.decoder, 0);
    ui.ended = false;
    ui.paused = false;
    op_decoder_pause(ui.decoder, false);
  } else {
    ui.paused = !ui.paused;
    op_decoder_pause(ui.decoder, ui.paused);
  }
  ui.next_frame = 0;
  controls_on();
}
static void seek_to(int64_t t) {
  if (!ui.decoder || !ui.duration)
    return;
  ui.position = CLAMP(t, 0, MAX(0, ui.duration - 400));
  ui.resume_at = 0;
  op_decoder_seek(ui.decoder, ui.position);
  ui.status = OP_BUFFERING;
  ui.ended = false;
  ui.next_frame = 0;
  controls_on();
}
static void skip(void) {
  OpVideo next = {0};
  if (ui.nqueue) {
    next = ui.queue[0];
    --ui.nqueue;
    memmove(ui.queue, ui.queue + 1, ui.nqueue * sizeof next);
  } else if (ui.related.count)
    next = ui.related.v[0];
  else {
    toast("There’s nothing else in the queue.");
    return;
  }
  show_watch(next, false);
}
static void fail_play(const char *message) {
  close_decoder();
  ui.status = OP_ERROR;
  ui.full = ui.compact = false;
  COPY(ui.issue, message ? message : "Playback stopped. Try again.");
  controls_on();
}
static void video_step(void) {
  if (!ui.decoder || ui.hidden || !ui.focus || ui.pin_mode ||
      ui.now < ui.next_frame)
    return;
  OpFrame f;
  OpStatus state = op_decoder_poll(ui.decoder, &f);
  if (state == OP_ERROR) {
    fail_play(f.error);
    return;
  }
  if (state != ui.status)
    frame_dirty();
  ui.status = state;
  if (f.duration_ms > 0)
    ui.duration = f.duration_ms;
  ui.next_frame = ui.now + CLAMP(f.next_ms, 2, 40);
  if (!ui.resume_at)
    ui.position = f.position_ms;
  if (f.data[0]) {
    if (ui.popup == QUALITY_SHEET && ui.hardware != f.nv12)
      frame_dirty();
    bool half = half_fits(f.width, f.height, ui.player.w, ui.player.h);
    if (!ui.frame || ui.width != f.width || ui.height != f.height ||
        half != (ui.scaled != NULL) || ui.nv12 != (f.nv12 && !half)) {
      drop_frame();
      ui.width = f.width;
      ui.height = f.height;
      if (half)
        ui.scaled = g_try_malloc((size_t)f.width * f.height * 3 / 8);
      int factor = ui.scaled ? 2 : 1;
      ui.nv12 = f.nv12 && !ui.scaled;
      ui.frame = SDL_CreateTexture(
          ui.renderer, ui.nv12 ? SDL_PIXELFORMAT_NV12 : SDL_PIXELFORMAT_IYUV,
          SDL_TEXTUREACCESS_STREAMING, f.width / factor, f.height / factor);
    }
    ui.hardware = f.nv12;
    if (ui.scaled)
      half_picture(&f, ui.scaled);
    if (!ui.frame ||
        (f.nv12 ? SDL_UpdateNVTexture(ui.frame, NULL, f.data[0], f.linesize[0],
                                      f.data[1], f.linesize[1])
                : SDL_UpdateYUVTexture(ui.frame, NULL, f.data[0], f.linesize[0],
                                       f.data[1], f.linesize[1], f.data[2],
                                       f.linesize[2]))) {
      fail_play("The video surface is unavailable.");
      return;
    }
    ui.frames++;
    ui.dropped = f.dropped;
    ui.present = true;
    if (ui.frames == 1)
      frame_dirty();
  }
  // A decoder that is consistently late can drop *all* subsequent frames.
  // Watch its audio lag even when it no longer presents new pictures.
  bool behind = f.has_audio && f.late_ms >= 350 && f.dropped >= 6;
  bool choppy = !ui.lib.quality && ui.frames > 65 && f.dropped * 4 > ui.frames;
  if (state == OP_PLAYING && ui.stream && ui.quality > 0 && !ui.scrub &&
      (behind || choppy)) {
    ui.resume_at = ui.position;
    ui.adaptive = ui.stream->quality[ui.quality - 1];
    open_decoder();
    if (ui.decoder && ui.quality >= 0) {
      char why[96];
      snprintf(why, sizeof why, "Switched to %dp to keep audio in sync",
               ui.stream->actual[ui.quality]);
      toast(why);
    }
    return;
  }
  if (state == OP_ENDED && !ui.ended) {
    ui.ended = true;
    controls_on();
    remember();
    if (ui.nqueue || (ui.lib.autoplay && ui.related.count)) {
      skip();
      return;
    }
  }
  if (ui.paused || ui.ended)
    ui.next_frame = ui.now + 350;
  if (!ui.scrub && (ui.controls || ui.compact) &&
      ui.last_progress != ui.position / 1000) {
    ui.last_progress = ui.position / 1000;
    frame_dirty();
  }
  if (ui.controls && ui.now >= ui.hide_at && ui.status == OP_PLAYING &&
      !ui.down && !ui.popup) {
    ui.controls = false;
    frame_dirty();
  }
}
static void suspend_view(void) {
  if (!ui.focus)
    return;
  ui.focus = false;
  ui.down = false;
  stop_scroll();
  cancel_requests();
  set_search(false);
  if (ui.watch) {
    remember();
    close_decoder();
    g_clear_pointer(&ui.stream, g_free);
    ui.hidden = true;
    ui.paused = true;
    ui.controls = true;
  }
  ui.popup = 0;
  *ui.pin = *ui.first_pin = 0;
  ui.pin_mode = ui.lib.locked ? UNLOCK : NO_PIN;
  if (ui.pin_mode) {
    SDL_SetWindowTitle(ui.window, "YouTube · Locked");
    // The compositor can retain the last submitted buffer during a restore.
    SDL_SetRenderDrawColor(ui.renderer, 18, 18, 21, 255);
    SDL_RenderClear(ui.renderer);
    SDL_RenderPresent(ui.renderer);
    *ui.search = 0;
  }
  clear_thumbs();
  reset_sheet();
  ui.redraw = ui.present = false;
}
static void wake_view(void) {
  ui.focus = true;
  ui.tick = 0;
  if (!ui.pin_mode && !ui.watch && !ui.feed.count && !*ui.feed.error) {
    if (ui.tab == HOME)
      topic_load(ui.topic);
    else if (ui.tab == SEARCH || ui.tab == CHANNEL)
      page_load(ui.tab, ui.feed.request, ui.feed.query, ui.feed.title);
    else
      refresh_offline();
  }
  frame_dirty();
}
static void set_search(bool on) {
  if (on == ui.input)
    return;
  ui.input = on;
  if (on) {
    if (ui.watch) {
      ui.full = false;
      ui.compact = true;
    }
    ui.popup = 0;
    COPY(ui.search, ui.phrase);
    SDL_SetWindowTitle(ui.window, ui.lib.locked ? "YouTube · Protected Search"
                                                : "YouTube · Search");
    SDL_StartTextInput();
  } else {
    SDL_StopTextInput();
    SDL_SetWindowTitle(ui.window,
                       ui.lib.locked ? "YouTube · Protected" : "YouTube");
  }
  frame_dirty();
}
static void submit(void) {
  g_strstrip(ui.search);
  if (!*ui.search)
    return;
  COPY(ui.phrase, ui.search);
  set_search(false);
  char id[12];
  if (op_video_link(ui.phrase, id)) {
    OpVideo video = {0};
    COPY(video.id, id);
    show_watch(video, false);
    return;
  }
  if (ui.watch && ui.waiting)
    leave_video();
  ui.return_tab = ui.tab == FOLLOWING || ui.tab == SAVED || ui.tab == HISTORY
                      ? ui.tab
                      : HOME;
  page_load(SEARCH, OP_SEARCH, ui.phrase, ui.phrase);
}
static void select_channel(OpVideo v) {
  if (!op_valid_channel(v.channel)) {
    toast("Channel unavailable");
    return;
  }
  if (ui.watch) {
    ui.compact = true;
    ui.full = false;
  }
  ui.channel_from = ui.tab == FOLLOWING ? FOLLOWING : HOME;
  page_load(CHANNEL, OP_CHANNEL, v.channel, v.by);
}
static void close_top(void) {
  if (ui.pin_mode) {
    if (ui.pin_mode == UNLOCK) {
      ui.running = false;
      return;
    }
    ui.pin_mode = NO_PIN;
    *ui.pin = *ui.first_pin = 0;
  } else if (ui.popup)
    ui.popup = 0;
  else if (ui.input)
    set_search(false);
  else if (ui.watch && ui.full) {
    ui.full = false;
    controls_on();
  } else if (ui.watch && !ui.compact) {
    ui.compact = true;
    ui.controls = true;
  } else if (ui.tab == CHANNEL)
    local_tab(ui.channel_from);
  else if (ui.tab == SEARCH)
    local_tab(ui.return_tab);
  else if (ui.tab == HISTORY)
    local_tab(SAVED);
  else if (ui.watch)
    leave_video();
  else if (ui.tab != HOME)
    local_tab(HOME);
  else
    ui.running = false;
  stop_scroll();
  frame_dirty();
}
static void pin_digit(int key) {
  if (ui.pin_mode == UNLOCK && ui.lib.next_try > time(NULL))
    return;
  size_t n = strlen(ui.pin);
  if (n >= 6)
    return;
  ui.pin[n] = '0' + key;
  ui.pin[n + 1] = 0;
  frame_dirty();
  if (n < 5)
    return;
  if (ui.pin_mode == SET_PIN) {
    COPY(ui.first_pin, ui.pin);
    ui.pin_mode = CONFIRM_PIN;
  } else if (ui.pin_mode == CONFIRM_PIN) {
    if (strcmp(ui.first_pin, ui.pin)) {
      toast("Codes didn’t match");
      ui.pin_mode = SET_PIN;
    } else if (op_set_pin(&ui.lib, ui.pin)) {
      ui.pin_mode = 0;
      SDL_SetWindowTitle(ui.window, "YouTube · Protected");
      push_save();
      toast("App lock enabled");
    } else {
      toast("Can’t enable app lock.");
      ui.pin_mode = 0;
    }
    memset(ui.first_pin, 0, sizeof ui.first_pin);
  } else if (op_check_pin(&ui.lib, ui.pin, time(NULL))) {
    bool setup = ui.pin_mode == DISABLE_PIN;
    ui.pin_mode = 0;
    if (setup) {
      op_set_pin(&ui.lib, NULL);
      SDL_SetWindowTitle(ui.window, "YouTube");
      toast("App lock off");
    } else {
      SDL_SetWindowTitle(ui.window, "YouTube · Protected");
      wake_view();
    }
    push_save();
  } else {
    push_save();
    toast("Incorrect passcode");
  }
  memset(ui.pin, 0, sizeof ui.pin);
}

static void change_popup(int popup) {
  ui.popup = popup;
  ui.popup_scroll = 0;
  stop_scroll();
  controls_on();
}
static void choose_quality(int n) {
  if (!ui.stream || n < 0 || n > ui.stream->count)
    return;
  ui.lib.quality = n ? ui.stream->quality[n - 1] : 0;
  ui.adaptive = 0;
  if (stream_choice(ui.stream, ui.lib.quality, 0, video_memory()) !=
      ui.quality) {
    ui.resume_at = ui.position;
    open_decoder();
  }
  change_popup(NO_SHEET);
  push_save();
}
static void save_video(OpVideo v) {
  bool saved = op_saved(&ui.lib, v.id) >= 0;
  if (!saved && ui.lib.nsaved == OP_KEEP) {
    toast("Saved is full. Remove a video first.");
    return;
  }
  op_toggle_saved(&ui.lib, &v);
  push_save();
  refresh_offline();
  toast(saved ? "Removed from Saved" : "Saved to Library");
}
static void follow_channel(OpVideo v) {
  if (!op_valid_channel(v.channel)) {
    toast("This channel isn’t available.");
    return;
  }
  bool followed = op_followed(&ui.lib, v.channel) >= 0;
  if (!followed && ui.lib.nchannels == OP_FOLLOW) {
    toast("Remove a channel to follow another.");
    return;
  }
  op_toggle_channel(&ui.lib, &v);
  push_save();
  refresh_offline();
  toast(followed ? "Removed from Following" : "Added to Following");
}
static void show_options(OpVideo v, int source) {
  ui.selected = v;
  ui.selected_from = source;
  change_popup(OPTIONS);
}
static void action(int id) {
  if (ui.unavailable) {
    if (id == CLOSE)
      ui.running = false;
    return;
  }
  if (ui.pin_mode) {
    if (id >= KEY && id < KEY + 10)
      pin_digit(id - KEY);
    else if (id == ERASE_PIN && *ui.pin)
      ui.pin[strlen(ui.pin) - 1] = 0;
    else if (id == CANCEL_PIN)
      close_top();
    frame_dirty();
    return;
  }
  ui.coast = 0;
  frame_dirty();
  if (id >= TOPIC && id < TOPIC + COUNT(topics)) {
    set_search(false);
    topic_load(id - TOPIC);
    return;
  }
  if (id >= CHOOSE_QUALITY && id <= CHOOSE_QUALITY + OP_LEVELS) {
    choose_quality(id - CHOOSE_QUALITY);
    return;
  }
  if (id >= VIDEO && id < VIDEO + ui.feed.count) {
    OpVideo v = ui.feed.v[id - VIDEO];
    if (ui.tab == FOLLOWING)
      select_channel(v);
    else
      show_watch(v, false);
    return;
  }
  if (id >= RELATED && id < RELATED + ui.related.count) {
    show_watch(ui.related.v[id - RELATED], false);
    return;
  }
  if (id >= MENU && id < MENU + ui.feed.count) {
    show_options(ui.feed.v[id - MENU], ui.tab);
    return;
  }
  switch (id) {
  case HOME_TAB:
    local_tab(HOME);
    break;
  case CHANNELS_TAB:
    local_tab(FOLLOWING);
    break;
  case LIBRARY_TAB:
    local_tab(SAVED);
    break;
  case HISTORY_TAB:
    local_tab(HISTORY);
    break;
  case CANCEL:
  case RETURN:
    close_top();
    break;
  case SEARCH_FIELD:
    set_search(true);
    break;
  case SUBMIT_SEARCH:
    submit();
    break;
  case RELOAD:
    if (ui.feed.request == OP_SEARCH || ui.feed.request == OP_CHANNEL)
      page_load(ui.tab, ui.feed.request, ui.feed.query, ui.feed.title);
    break;
  case SETTINGS:
    change_popup(PREFERENCES);
    break;
  case PLAYER:
    if (ui.compact) {
      ui.compact = false;
      controls_on();
    } else if (ui.hidden || ui.ended)
      toggle_play();
    else if (ui.controls)
      ui.controls = false;
    else
      controls_on();
    break;
  case RETRY:
  case PLAY:
    toggle_play();
    break;
  case PREV:
    if (ui.nprev) {
      OpVideo v = ui.previous[0];
      --ui.nprev;
      memmove(ui.previous, ui.previous + 1, ui.nprev * sizeof v);
      show_watch(v, true);
    } else
      seek_to(0);
    break;
  case NEXT:
    skip();
    break;
  case SMALL:
    ui.zoom = 1;
    ui.pan_x = ui.pan_y = 0;
    ui.full = false;
    ui.compact = true;
    ui.controls = true;
    break;
  case EXPAND:
    ui.compact = false;
    controls_on();
    break;
  case CLOSE:
  case STOP:
    leave_video();
    break;
  case FULL:
    ui.zoom = 1;
    ui.pan_x = ui.pan_y = 0;
    ui.full = !ui.full;
    controls_on();
    break;
  case MUTE:
    ui.muted = !ui.muted;
    op_decoder_mute(ui.decoder, ui.muted);
    controls_on();
    break;
  case SAVE:
    save_video(ui.popup == OPTIONS ? ui.selected : ui.now_playing);
    change_popup(NO_SHEET);
    break;
  case VISIT:
    select_channel(ui.now_playing);
    break;
  case FOLLOW:
    follow_channel(ui.now_playing);
    break;
  case SHOW_INFO:
    change_popup(DETAILS);
    break;
  case QUALITY:
    if (ui.stream)
      change_popup(QUALITY_SHEET);
    break;
  case OPEN_MENU:
    show_options(ui.now_playing, -1);
    break;
  case PREF_AUTO:
    ui.lib.autoplay = !ui.lib.autoplay;
    push_save();
    break;
  case PREF_HISTORY:
    ui.lib.private_mode = !ui.lib.private_mode;
    push_save();
    break;
  case PREF_CLEAR:
    change_popup(DELETE_HISTORY);
    break;
  case PREF_LOCK:
    change_popup(NO_SHEET);
    ui.pin_mode = ui.lib.locked ? DISABLE_PIN : SET_PIN;
    *ui.pin = *ui.first_pin = 0;
    break;
  case REMOVE:
    if (ui.popup == DELETE_HISTORY) {
      memset(ui.lib.watched, 0, sizeof ui.lib.watched);
      ui.lib.nwatched = 0;
    } else
      op_forget(&ui.lib, ui.selected.id);
    change_popup(NO_SHEET);
    refresh_offline();
    push_save();
    break;
  case ADD_TO_QUEUE:
    if (ui.nqueue >= COUNT(ui.queue))
      toast("Your queue is full.");
    else {
      bool dup = false;
      for (int i = 0; i < ui.nqueue; i++)
        if (!strcmp(ui.queue[i].id, ui.selected.id))
          dup = true;
      if (!dup)
        ui.queue[ui.nqueue++] = ui.selected;
      toast(dup ? "Already in the queue" : "Added to queue");
    }
    change_popup(NO_SHEET);
    break;
  case QUEUE_OPEN:
    change_popup(QUEUE_SHEET);
    break;
  case CLEAR_QUEUE:
    ui.nqueue = 0;
    change_popup(NO_SHEET);
    break;
  case SHOW_CHANNEL:
    change_popup(NO_SHEET);
    select_channel(ui.selected);
    break;
  case UNFOLLOW:
    follow_channel(ui.selected);
    change_popup(NO_SHEET);
    break;
  case RESTART:
    change_popup(NO_SHEET);
    seek_to(0);
    break;
  default:
    if (id >= 500 && id < 500 + ui.nqueue) {
      int i = id - 500;
      OpVideo v = ui.queue[i];
      ui.nqueue--;
      memmove(ui.queue + i, ui.queue + i + 1, (ui.nqueue - i) * sizeof v);
      show_watch(v, false);
    }
    break;
  }
}
#include "view.h"
static bool rows_visible(void) {
  return rows.enabled && !ui.input && !ui.popup && !ui.pin_mode;
}
static void move_to(double x, double y);
static void pointer_down(double x, double y) {
  if (ui.down || !ui.focus)
    return;
  ui.down = true;
  ui.x = x;
  ui.y = ui.prev_y = y;
  ui.speed = 0;
  ui.travel = 0;
  ui.last_move = ui.pressed_at = ui.now;
  ui.pressed = hit_at(x, y);
  ui.dragging = false;
  ui.stopping = ui.coast != 0;
  ui.coast = 0;
  ui.scroll = (struct scroll){0};
  for (int j = 0; j < ui.ns; j++)
    if (in(ui.scrolls[j].area, x, y))
      ui.scroll = ui.scrolls[j];
  if (ui.scroll.offset)
    ui.origin = *ui.scroll.offset;
  ui.scrub = ui.pressed == SEEK;
  if (ui.scrub)
    move_to(x, y);
}
static void move_to(double x, double y) {
  if (!ui.down)
    return;
  double dy = ui.y - y;
  ui.travel = MAX(ui.travel, hypot(ui.x - x, dy));
  if (ui.scrub) {
    ui.scrub_ms =
        (int64_t)(CLAMP((x - ui.slider.x) / MAX(1., ui.slider.w), 0., 1.) *
                  ui.duration);
    controls_on();
    return;
  }
  if (!ui.scroll.offset ||
      (!ui.dragging && (fabs(dy) < 8 || fabs(dy) < fabs(x - ui.x))))
    return;
  ui.dragging = true;
  if (y != ui.prev_y) {
    double dt = CLAMP((double)(ui.now - ui.last_move), 6., 110.);
    ui.speed = ui.speed * .3 + CLAMP((ui.prev_y - y) / dt, -4., 4.) * .7;
    ui.prev_y = y;
    ui.last_move = ui.now;
  }
  *ui.scroll.offset = CLAMP(ui.origin + (int)round(dy), 0, ui.scroll.max);
  if (!scroll_rows())
    frame_dirty();
}
static void pointer_up(double x, double y) {
  if (!ui.down)
    return;
  move_to(x, y);
  ui.down = false;
  int id = ui.pressed;
  ui.pressed = NOTHING;
  if (ui.scrub) {
    ui.scrub = false;
    seek_to(ui.scrub_ms);
    return;
  }
  if (ui.dragging) {
    ui.dragging = false;
    if (ui.now - ui.last_move < 88 && fabs(ui.speed) > .13) {
      ui.coast = ui.now;
      ui.drag_offset = *ui.scroll.offset;
    }
    if (!scroll_rows())
      frame_dirty();
    return;
  }
  if (ui.stopping)
    return;
  if (!ui.popup && !ui.input && !ui.pin_mode && ui.watch && !ui.compact &&
      id == PLAYER && y - ui.y > 75 && y - ui.y > fabs(x - ui.x)) {
    close_top();
    return;
  }
  if (ui.travel > 28 || id != hit_at(x, y))
    return;
  if (ui.now - ui.pressed_at > 500) {
    if (id >= VIDEO && id < VIDEO + ui.feed.count) {
      show_options(ui.feed.v[id - VIDEO], ui.tab);
      return;
    }
    if (id >= RELATED && id < RELATED + ui.related.count) {
      show_options(ui.related.v[id - RELATED], -1);
      return;
    }
  }
  if (id == PLAYER && !ui.compact && ui.decoder) {
    int side = x < ui.player.x + ui.player.w * .36   ? -1
               : x > ui.player.x + ui.player.w * .64 ? 1
                                                     : 0;
    if (side && ui.tap_side == side && ui.now - ui.tap_at < 325) {
      seek_to(ui.position + side * 10000);
      ui.tap_at = 0;
      toast(side < 0 ? "Back 10 seconds" : "Forward 10 seconds");
      return;
    }
    ui.tap_side = side;
    ui.tap_at = ui.now;
  }
  action(id);
}
static void advance_list(void) {
  if (!ui.coast || !ui.scroll.offset)
    return;
  double k = exp(-(double)(ui.now - ui.coast) / 218.);
  int value = round(ui.drag_offset + ui.speed * 218. * (1. - k));
  *ui.scroll.offset = CLAMP(value, 0, ui.scroll.max);
  if (value < 0 || value >= ui.scroll.max || fabs(ui.speed) * k < .035)
    ui.coast = 0;
  if (!scroll_rows())
    frame_dirty();
}
static void handle_key(SDL_Keycode k) {
  if (k == SDLK_ESCAPE || k == SDLK_AC_BACK) {
    close_top();
    return;
  }
  if (ui.pin_mode) {
    if (k >= SDLK_0 && k <= SDLK_9)
      action(KEY + k - SDLK_0);
    else if (k == SDLK_BACKSPACE)
      action(ERASE_PIN);
    return;
  }
  if (ui.input) {
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER)
      submit();
    else if (k == SDLK_BACKSPACE && *ui.search)
      *g_utf8_prev_char(ui.search + strlen(ui.search)) = 0;
    else if ((k == SDLK_u || k == SDLK_a) && (SDL_GetModState() & KMOD_CTRL))
      *ui.search = 0;
    frame_dirty();
    return;
  }
  if (k == SDLK_SLASH && !ui.popup)
    action(SEARCH_FIELD);
  else if (ui.watch && !ui.popup) {
    if (k == SDLK_SPACE || k == SDLK_k)
      action(PLAY);
    if (k == SDLK_f)
      action(FULL);
    if (k == SDLK_m)
      action(MUTE);
    if (k == SDLK_LEFT || k == SDLK_j)
      seek_to(ui.position - 10000);
    if (k == SDLK_RIGHT || k == SDLK_l)
      seek_to(ui.position + 10000);
    if (k >= SDLK_0 && k <= SDLK_9)
      seek_to((k - SDLK_0) * ui.duration / 10);
  }
}
#include "video-touch.h"
static void event(SDL_Event *e) {
  switch (e->type) {
  case SDL_QUIT:
    ui.running = false;
    break;
  case SDL_WINDOWEVENT:
    switch (e->window.event) {
    case SDL_WINDOWEVENT_RESIZED:
    case SDL_WINDOWEVENT_SIZE_CHANGED:
      reset_glass();
      ui.zoom = 1;
      ui.pan_x = ui.pan_y = 0;
      stop_scroll();
      frame_dirty();
      break;
    case SDL_WINDOWEVENT_EXPOSED:
      stop_scroll();
      ui.down = false;
      frame_dirty();
      break;
    case SDL_WINDOWEVENT_CLOSE:
      ui.running = false;
      break;
    case SDL_WINDOWEVENT_MINIMIZED:
    case SDL_WINDOWEVENT_HIDDEN:
    case SDL_WINDOWEVENT_FOCUS_LOST:
      reset_glass();
      suspend_view();
      break;
    case SDL_WINDOWEVENT_RESTORED:
    case SDL_WINDOWEVENT_FOCUS_GAINED:
      wake_view();
      break;
    }
    break;
  case SDL_MOUSEBUTTONDOWN:
    if (e->button.which != SDL_TOUCH_MOUSEID && e->button.button == 1)
      pointer_down(e->button.x, e->button.y);
    break;
  case SDL_MOUSEBUTTONUP:
    if (e->button.which != SDL_TOUCH_MOUSEID && e->button.button == 1)
      pointer_up(e->button.x, e->button.y);
    break;
  case SDL_MOUSEMOTION:
    if (e->motion.which != SDL_TOUCH_MOUSEID)
      move_to(e->motion.x, e->motion.y);
    break;
  case SDL_FINGERDOWN:
  case SDL_FINGERMOTION:
  case SDL_FINGERUP:
    video_finger(e->tfinger);
    break;
  case SDL_MOUSEWHEEL:
    if (ui.ns > 0) {
      struct scroll r = ui.scrolls[ui.ns - 1];
      *r.offset = CLAMP(*r.offset - e->wheel.y * 64, 0, r.max);
      ui.coast = 0;
      frame_dirty();
    }
    break;
  case SDL_KEYDOWN:
    handle_key(e->key.keysym.sym);
    break;
  case SDL_TEXTINPUT:
    if (ui.input && g_utf8_validate(e->text.text, -1, NULL) &&
        strlen(ui.search) + strlen(e->text.text) < sizeof ui.search) {
      g_strlcat(ui.search, e->text.text, sizeof ui.search);
      frame_dirty();
    }
    break;
  }
}
static void tick(void) {
  ui.now = SDL_GetTicks64();
  reap_writer(false);
  result_ready();
  if (!ui.focus)
    return;
  if (ui.toast_until && ui.now >= ui.toast_until) {
    ui.toast_until = 0;
    frame_dirty();
  }
  if (ui.now >= ui.tick) {
    ui.tick = ui.now + 165;
    if (ui.feed.loading || ui.waiting || ui.related.loading ||
        (ui.status == OP_BUFFERING && ui.watch && !ui.hidden) ||
        (ui.pin_mode && ui.lib.next_try > 0))
      frame_dirty();
  }
  advance_list();
  video_step();
  if (ui.redraw)
    draw();
  if (ui.present)
    present();
  else if (rows.idle)
    prepare_margin();
}
static int wait_for_event(void) {
  if (!ui.focus)
    return -1;
  if (ui.coast || ui.redraw || ui.present) {
    int dt = (int)(SDL_GetTicks64() - ui.now);
    return CLAMP(16 - dt, 1, 16);
  }
  if (rows.idle && !ui.down && !ui.popup && !ui.watch)
    return 16;
  int wait = ui.feed.loading || ui.waiting || ui.related.loading || ui.pin_mode
                 ? 160
             : ui.toast_until ? 220
                              : 3000;
  if (ui.decoder && !ui.hidden) {
    int next = ui.next_frame > ui.now ? (int)(ui.next_frame - ui.now) : 2;
    wait = MIN(wait, MAX(2, next));
  }
  return wait;
}
#ifndef OP_UI_TEST
int main(void) {
  if (!enter_seat())
    return 2;
  op_decoder_configure_device();
  ui.night = g_strcmp0(getenv("VELA_DARK"), "1") == 0;
  ui.unavailable = !op_restore(&ui.lib);
  ui.pin_mode = ui.lib.locked ? UNLOCK : 0;
  if (curl_global_init(CURL_GLOBAL_DEFAULT))
    return 3;
  SDL_SetHint(SDL_HINT_VIDEO_WAYLAND_ALLOW_LIBDECOR, "0");
  SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
  SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");
  SDL_setenv("SGX_LINEAR_TEX", "1", 1);
  SDL_SetHint(SDL_HINT_APP_NAME, "YouTube");
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  SDL_setenv("SDL_VIDEO_WAYLAND_WMCLASS", "vela-opaline", 1);
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_TIMER))
    return 4;
  ui.window =
      SDL_CreateWindow(ui.pin_mode ? "YouTube · Locked" : "YouTube",
                       SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 900, 680,
                       SDL_WINDOW_MAXIMIZED | SDL_WINDOW_RESIZABLE |
                           SDL_WINDOW_BORDERLESS | SDL_WINDOW_SHOWN);
  if (!ui.window)
    return 5;
  SDL_StopTextInput();
  ui.renderer = SDL_CreateRenderer(
      ui.window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!ui.renderer)
    ui.renderer = SDL_CreateRenderer(ui.window, -1, SDL_RENDERER_SOFTWARE);
  if (!ui.renderer || !op_jobs_start())
    return 6;
  ui.focus = ui.running = true;
  ui.redraw = true;
  if (!ui.pin_mode && !ui.unavailable)
    topic_load(0);
  SDL_Event e;
  while (ui.running) {
    tick();
    if (SDL_WaitEventTimeout(&e, wait_for_event())) {
      ui.now = SDL_GetTicks64();
      do {
        event(&e);
      } while (ui.running && SDL_PollEvent(&e));
    }
  }
  if (ui.focus && !ui.hidden)
    remember();
  close_decoder();
  reset_sheet();
  clear_thumbs();
  // A slow history commit must not hold a Wayland window or GPU buffers.
  SDL_DestroyRenderer(ui.renderer);
  ui.renderer = NULL;
  SDL_DestroyWindow(ui.window);
  ui.window = NULL;
  op_jobs_stop();
  while (ui.writer)
    reap_writer(true);
  g_free(ui.stream);
  op_decoder_shutdown();
  SDL_Quit();
  curl_global_cleanup();
  return 0;
}
#endif
