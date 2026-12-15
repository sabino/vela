// Labwc supplies window composition and the Wayland seat. Vela owns the
// status area, wallpaper, system gestures and native application stack.
#include <sys/socket.h>
#include <sys/un.h>
struct frame {
  struct wl_buffer *wl;
  void *p;
  size_t len;
  cairo_surface_t *image;
  bool busy;
};
static struct frame frames[2];
static struct wl_display *display;
static struct wl_compositor *compositor;
static struct wl_surface *surface;
static struct wl_shm *shm;
static struct wl_touch *touch;
static struct wl_pointer *pointer;
static struct wl_keyboard *keyboard;
static struct zwlr_layer_shell_v1 *shell;
static struct zwlr_layer_surface_v1 *layer;
static struct xkb_context *xc;
static struct xkb_state *xs;
static int sock = -1;
static bool session_lock(void) { return !access(LOCK, F_OK); }
static struct wl_subcompositor *sub;
static struct wl_surface *edge, *overlay, *pointed;
static struct wl_surface *side_strip, *floor_strip;
static void paint_status(bool force);
static int bar_metrics_timeout(int timeout, int64_t now);
static struct home_click top_home;
static bool fullscreen_media(void) {
  return !covered && (page == CAMERA || page == MAGNIFIER ||
                      (page == PHOTOS && photos.index >= 0));
}
static struct {
  bool brightness;
  int percent;
  int64_t until;
} meter;
static bool show_meter(int id) {
  if (!((id <= -14100 && id >= -14200) || (id <= -14300 && id >= -14400) ||
        id == -14500 || id == -14501))
    return false;
  meter.brightness = id == -14501 || (id <= -14300 && id >= -14400);
  meter.percent = id <= -14500 ? -1 : (meter.brightness ? -14300 : -14100) - id;
  meter.until = ms() + 1500;
  if (meter.percent >= 0) {
    if (meter.brightness)
      bright = (blmax * meter.percent + 50) / 100;
    else
      volume = meter.percent;
  }
  if (panel == CONTROL ||
      (page == SETTINGS && (section == SOUNDS || section == DISPLAY)))
    dirty = true;
  paint_status(true);
  return true;
}
static void manage_edge(bool on);
static void park_status(void);
static void paint_panel(int64_t now);
static void edge_begin(double x, double y);
#include "virtual-keys.h"
static int endpoint(struct sockaddr_un *u) {
  const char *dir = getenv("XDG_RUNTIME_DIR") ?: "/tmp/xdg-0";
  *u = (struct sockaddr_un){.sun_family = AF_UNIX};
  if (snprintf(u->sun_path, sizeof u->sun_path, "%s/cascadia-mini.sock", dir) >=
      (int)sizeof u->sun_path)
    return -1;
  return socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
}
static int send_request(int i) {
  if ((i < 0 || i >= COUNT(ids)) && i != PREVIEW_MOTION && i != SYSTEM_KEYS &&
      i != SHOW_KEYS && i != HIDE_KEYS && i != SWITCH_REQUEST)
    return 2;
  struct sockaddr_un u;
  int fd = endpoint(&u);
  if (fd < 0)
    return 1;
  ssize_t n = sendto(fd, &i, sizeof i, 0, (void *)&u, sizeof u);
  close(fd);
  return n == (ssize_t)sizeof i ? 0 : 1;
}
typedef struct zwlr_foreign_toplevel_handle_v1 Top;
typedef struct zwlr_foreign_toplevel_manager_v1 Manager;
static void sync_bubble(bool clear);
static void reset_motion(void);
static void visibility(void) {
  bool v = false;
  for (struct win *p = wins; p; p = p->next)
    if (!p->minimized)
      v = true;
  if (!v && covered) {
    if (panel == SYSTEM_KEYS)
      close_panel();
    tick_time();
    if (catalog_watch < 0)
      catalog_stale = true;
    dirty = true;
  }
  if (v && !covered) {
    if (page == SWITCHER) {
      // Another window took focus. Release the parked native view exactly
      // as we would if the user selected another native app.
      go(HOME);
      flight = (typeof(flight)){0};
    }
    if (audio.recording)
      sound_stop();
    camera_end();
    pause_movie();
    interrupt_audio();
  }
  if (v != covered)
    reset_motion();
  covered = v;
}
static void wtitle(void *d, Top *t, const char *s) {
  struct win *w = d;
  safe_text(w->title, sizeof w->title, s ?: "");
  if (!strcmp(w->title, "Vela Web"))
    w->browser = true;
}
static void wstr(void *d, Top *t, const char *s) {
  struct win *w = d;
  safe_text(w->app_id, sizeof w->app_id, s ?: "");
}
static bool show_browser(void) {
  if (!seat)
    return false;
  for (struct win *p = wins; p; p = p->next) {
    if (p->browser) {
      zwlr_foreign_toplevel_handle_v1_unset_minimized(p->top);
      zwlr_foreign_toplevel_handle_v1_activate(p->top, seat);
      return true;
    }
  }
  return false;
}
static void wout(void *d, Top *t, struct wl_output *o) {}
static void wstate(void *d, Top *t, struct wl_array *st) {
  struct win *w = d;
  bool was_active = w->active;
  w->active = w->minimized = false;
  uint32_t *i;
  wl_array_for_each(i, st) {
    if (*i == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_MINIMIZED)
      w->minimized = true;
    if (*i == ZWLR_FOREIGN_TOPLEVEL_HANDLE_V1_STATE_ACTIVATED)
      w->active = true;
  }
  if (w->active && !was_active) {
    w->used = ++tasks.order;
    w->closing = false;
  }
}
static void wdone(void *d, Top *t) {
  struct win *w = d;
  identify_window(w);
  if (w->browser) {
    struct app_job *a = client_for("browser");
    if (a)
      a->has_window = true;
    if (!strcmp(notice, "Opening Browser…"))
      *notice = 0;
  }
  bool opaline = !strcmp(w->key, "opaline");
  if (opaline) {
    struct app_job *a = client_for("opaline");
    if (a)
      a->has_window = true;
  }
  bool lite = !g_ascii_strcasecmp(w->app_id, "vela-lite");
  if (lite) {
    struct app_job *a = client_for("desktop/vela-lite.desktop");
    if (a)
      a->has_window = true;
  }
  if ((w->browser || lite || opaline) && !w->sized && !locked) {
    w->sized = true;
    zwlr_foreign_toplevel_handle_v1_set_maximized(w->top);
  }
  if (locked && !w->minimized)
    zwlr_foreign_toplevel_handle_v1_set_minimized(w->top);
  if (page == SWITCHER)
    dirty = true;
  visibility();
  // Only static field modes cross this interface. Neither video searches nor
  // the local passcode can appear in the title or a protected preview.
  if (opaline) {
    bool typing = w->active && !locked && !w->minimized &&
                  (!strcmp(w->title, "YouTube · Search") ||
                   !strcmp(w->title, "YouTube · Protected Search"));
    if (strcmp(w->title, "YouTube"))
      discard(&w->preview);
    if (typing != w->wants_keys) {
      w->wants_keys = typing;
      if (typing && covered && !panel)
        show_panel(SYSTEM_KEYS, false);
      else if (!typing && panel == SYSTEM_KEYS)
        close_panel();
    }
  }
  if (!g_ascii_strcasecmp(w->app_id, "vela-app")) {
    // No field value is placed in a title. A new focus request can reopen
    // the keyboard after it was dismissed without deactivating the app.
    int mode = w->active && !w->minimized && !locked
                   ? (g_str_has_suffix(w->title, " · Editing")  ? 1
                      : g_str_has_suffix(w->title, " · Typing") ? 2
                                                                : 0)
                   : 0;
    if (mode != w->input_mode) {
      w->input_mode = mode;
      w->wants_keys = !!mode;
      if (mode && covered && !panel)
        show_panel(SYSTEM_KEYS, false);
      else if (!mode && panel == SYSTEM_KEYS)
        close_panel();
    }
  }
  if (lite || !g_ascii_strcasecmp(w->app_id, "vela-browser")) {
    bool focused = w->active && !locked && !w->minimized;
    private_web_entry =
        focused && !strcmp(w->title, lite ? "Web Lite · Private"
                                          : "Vela Browser · Private");
    if (private_web_entry)
      discard(&w->preview);
    bool typing =
        private_web_entry ||
        (focused && (!strcmp(w->title, lite ? "Web Lite · Address"
                                            : "Vela Browser · Address") ||
                     !strcmp(w->title, "Vela Browser · Typing")));
    if (private_web_entry && panel == SYSTEM_KEYS)
      sync_bubble(true);
    if (typing != w->wants_keys) {
      w->wants_keys = typing;
      if (typing && covered && !panel)
        show_panel(SYSTEM_KEYS, false);
      else if (!typing && panel == SYSTEM_KEYS)
        close_panel();
    }
  }
}
static void wclose(void *d, Top *t) {
  struct win **p = &wins;
  while (*p && *p != d)
    p = &(*p)->next;
  if (*p) {
    struct win *w = d;
    if (w->wants_keys && panel == SYSTEM_KEYS)
      close_panel();
    if (!g_ascii_strcasecmp(w->app_id, "vela-browser") ||
        !g_ascii_strcasecmp(w->app_id, "vela-lite"))
      private_web_entry = false;
    if (*w->key && !w->closing) {
      const char *name = running_title(w->key);
      if (name) {
        struct recent_view *r = recent_for(task_id(w->key), w->key, true);
        r->used = w->used;
        if (w->preview) {
          discard(&r->preview);
          r->preview = w->preview;
          w->preview = NULL;
        }
        g_strlcpy(r->title, name, sizeof r->title);
      }
    }
    if (page == SWITCHER)
      dirty = true;
    *p = (*p)->next;
    discard(&w->preview);
    free(d);
  }
  zwlr_foreign_toplevel_handle_v1_destroy(t);
  visibility();
}
static void wparent(void *d, Top *t, Top *parent) {}
static const struct zwlr_foreign_toplevel_handle_v1_listener wl_win = {
    wtitle, wstr, wout, wout, wstate, wdone, wclose, wparent};
static void newwin(void *d, Manager *m, Top *t) {
  struct win *p = g_new0(struct win, 1);
  p->top = t;
  p->serial = ++tasks.sequence;
  p->used = ++tasks.order;
  p->next = wins;
  wins = p;
  zwlr_foreign_toplevel_handle_v1_add_listener(t, &wl_win, p);
}
static void finish(void *d, Manager *m) {}
static const struct zwlr_foreign_toplevel_manager_v1_listener wl_mgr = {newwin,
                                                                        finish};
#include "window-preview.h"
static void handle_request(int id) {
  if (session_lock())
    return;
  if (show_meter(id))
    return;
  top_home = (struct home_click){0};
  if (id == HIDE_KEYS) {
    if (panel == SYSTEM_KEYS)
      close_panel();
    return;
  }
  if (id == SHOW_KEYS && panel == SYSTEM_KEYS)
    return;
  if (id == SHOW_KEYS)
    id = SYSTEM_KEYS;
  if (id == SYSTEM_KEYS || id == CONTROL || id == SEARCH) {
    stop_tour();
    if (panel == id)
      dismiss_panel();
    else
      show_panel(id, false);
    return;
  }
  if (id == HOME && (panel == SEARCH || panel == CONTROL)) {
    dismiss_panel();
    return;
  }
  if (covered &&
      (id == SWITCH_REQUEST || id == SWITCHER ||
       (id >= HOME && id < COUNT(ids))) &&
      defer_external(id))
    return;
  if (panel)
    close_panel();
  if (id == PREVIEW_MOTION) {
    preview_motion();
    return;
  }
  if (id == SWITCH_REQUEST)
    id = SWITCHER;
  if ((id < 0 || id >= COUNT(ids)) && id != SWITCHER)
    return;
  stop_tour();
  for (struct win *p = wins; p; p = p->next)
    if (!p->minimized)
      zwlr_foreign_toplevel_handle_v1_set_minimized(p->top);
  if (id == HOME || id == SWITCHER)
    park_editor();
  if (edit && !commit_edit()) {
    dirty = true;
    return;
  }
  if (covered || H < 680)
    launch("mini-hide-keyboard", NULL);
  // A separate Wayland client often covers a HOME canvas. Its first Home
  // press is still a return, even if the client closed during the preview.
  if (id == HOME && (covered || delivering_preview))
    go(HOME);
  else
    action(id);
}
static void open_target(int id) {
  if (offline) {
    if (panel == SYSTEM_KEYS)
      close_panel();
    action(id);
  } else
    handle_request(id);
}
static void release(void *d, struct wl_buffer *b) {
  ((struct frame *)d)->busy = false;
}
static const struct wl_buffer_listener blist = {.release = release};
static void recycle(struct frame *f) {
  if (f->wl)
    wl_buffer_destroy(f->wl);
  if (f->image)
    cairo_surface_destroy(f->image);
  if (f->p && f->p != MAP_FAILED)
    munmap(f->p, f->len);
  *f = (struct frame){0};
}
static bool buffer_create(struct frame *f, int width, int height, bool alpha) {
  int fd = memfd_create("mini", MFD_CLOEXEC);
  if (fd < 0)
    return false;
  f->len = width * height * 4;
  if (ftruncate(fd, f->len)) {
    close(fd);
    return false;
  }
  f->p = mmap(NULL, f->len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (f->p == MAP_FAILED) {
    close(fd);
    return false;
  }
  struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, f->len);
  close(fd);
  f->wl = wl_shm_pool_create_buffer(pool, 0, width, height, width * 4,
                                    alpha ? WL_SHM_FORMAT_ARGB8888
                                          : WL_SHM_FORMAT_XRGB8888);
  wl_shm_pool_destroy(pool);
  wl_buffer_add_listener(f->wl, &blist, f);
  f->image = cairo_image_surface_create_for_data(
      f->p, alpha ? CAIRO_FORMAT_ARGB32 : CAIRO_FORMAT_RGB24, width, height,
      width * 4);
  return true;
}
static bool gpu_paint(int64_t now);
static void gpu_suspend(void);
#include "frame-times.h"
static struct wl_callback *pending_frame;
static int64_t next_wiggle;
static void frame_ready(void *data, struct wl_callback *cb, uint32_t time) {
  note_frame();
  wl_callback_destroy(cb);
  pending_frame = NULL;
}
static const struct wl_callback_listener on_frame = {.done = frame_ready};
static void reset_motion(void) {
  clear_navigation();
  monitor_cancel();
  list_reset();
  text_forget();
  sync_bubble(true);
  stop_tour();
  finish_stroke(false);
  drop_rail();
  clear_metrics();
  if (pending_frame)
    wl_callback_destroy(pending_frame);
  pending_frame = NULL;
  stop_transition();
  erase_at = 0;
  erased = false;
  clear_keyboard();
  gpu_suspend();
  home_cancel();
  forget_home();
  forget_touches();
  pressed = -1;
  last_image = NULL;
  visible.page = -1;
  entering = true;
  next_wiggle = 0;
  dirty = true;
}
// Replace the underlying Wayland buffer while the opaque lock is up.
// Dropping an EGL window alone leaves its previous committed pixels visible.
static bool lock_wall_ready;
static void prime_wall(void) {
  if (!locked || lock_wall_ready || offline || !surface || !W || !H || covered)
    return;
  for (int i = 0; i < 2; i++) {
    struct frame *f = frames + i;
    if (f->busy)
      continue;
    if (!f->wl && !buffer_create(f, W, H, false))
      return;
    cairo_t *saved = g;
    g = cairo_create(f->image);
    paint_home_wall();
    cairo_destroy(g);
    g = saved;
    cairo_surface_flush(f->image);
    wl_surface_attach(surface, f->wl, 0, 0);
    wl_surface_damage(surface, 0, 0, W, H);
    wl_surface_commit(surface);
    f->busy = true;
    lock_wall_ready = true;
    return;
  }
}
static void lock_changed(bool state) {
  top_home = (struct home_click){0};
  locked = state;
  lock_wall_ready = false;
  if (locked) {
    rf_wanted[0] = rf_wanted[1] = -1;
    requested_scan = -1;
    quick_pending = 0;
    if (grab.frame)
      end_preview(false, false);
    purge_previews();
    flight = (typeof(flight)){0};
    if (audio.recording)
      sound_stop();
    camera_end();
    pause_movie();
    interrupt_audio();
    close_panel();
    stop_sample();
    park_status();
    park_editor();
    for (struct win *w = wins; w; w = w->next)
      if (!w->minimized)
        zwlr_foreign_toplevel_handle_v1_set_minimized(w->top);
    if (page != HOME)
      go(HOME);
    *notice = 0;
    edge_pending = false;
  }
  reset_motion();
  if (locked)
    prime_wall();
}
static void paint(void) {
  if (locked) {
    prime_wall();
    return;
  }
  if (!W || !H || locked)
    return;
  manage_edge(true);
  paint_status(false);
  sync_bubble(false);
  int64_t now = ms();
  if (!pending_frame || panel)
    text_tick(now);
  if (panel) {
    paint_panel(now);
    if (panel)
      return;
  }
  if (covered)
    return;
  home_due(now);
  folder_due(now);
  if (pending_frame)
    return;
  advance_rail(now);
  advance_tasks(now);
  list_advance(now);
  preview_step(now);
  if (!dirty && !media_frame && !media_transform && !board.damage &&
      !animation.kind && (!home_moving() || now < next_wiggle))
    return;
  if (gpu_paint(now))
    return;
  bool scaling = media_transform;
  if (media_frame || media_transform) {
    dirty = true;
    media_frame = media_transform = false;
  }
  for (int i = 0; i < 2; i++) {
    struct frame *f = &frames[i];
    if (f->busy)
      continue;
    if (!f->wl && !buffer_create(f, W, H, false)) {
      live = false;
      return;
    }
    bool ink = ink_ready() && !animation.kind && !entering && last_image;
    bool partial = false;
    if (ink) {
      cairo_surface_flush(last_image);
      cairo_surface_flush(f->image);
      cairo_surface_flush(board.sheet);
      unsigned char *dest = cairo_image_surface_get_data(f->image);
      int pitch = cairo_image_surface_get_stride(f->image);
      if (f->image != last_image)
        memcpy(dest, cairo_image_surface_get_data(last_image),
               (size_t)pitch * H);
      const unsigned char *source = cairo_image_surface_get_data(board.sheet);
      int stride = cairo_image_surface_get_stride(board.sheet);
      for (int y = board.y0; y < board.y1; y++)
        memcpy(dest + (sheet_top() + y) * pitch + 4 * (board.x0 + sheet_left()),
               source + y * stride + 4 * board.x0, (board.x1 - board.x0) * 4);
      cairo_surface_mark_dirty(f->image);
      last_image = f->image;
      board.damage = false;
    } else {
      if (board.damage)
        dirty = true;
      partial = present(f->image, now);
    }
    next_wiggle = 0;
    wl_surface_attach(surface, f->wl, 0, 0);
    if (ink)
      wl_surface_damage(surface, sheet_left() + board.x0,
                        sheet_top() + board.y0, board.x1 - board.x0,
                        board.y1 - board.y0);
    else if (partial) {
      for (int j = 0; j < slot_count; j++) {
        struct slot s = slots[j];
        if (s.sheet >= 0 && s.sheet != desk.sheet)
          continue;
        int r = s.size / 2 + 6;
        wl_surface_damage(surface, s.x - r, s.y - r, 2 * r, 2 * r);
      }
    } else
      wl_surface_damage(surface, 0, 0, W, H);
    if ((page == SKETCH && pressed == TOUCH) || scaling || board.down ||
        selection.view.magnifying || tasks.coast || tasks.dragging ||
        rail.physics.coast || lists.physics.coast || lists.physics.drag ||
        rail.physics.drag || animation.kind || home_moving() || desk.swipe ||
        (desk.tracking && desk.moved)) {
      pending_frame = wl_surface_frame(surface);
      wl_callback_add_listener(pending_frame, &on_frame, NULL);
      if (desk.arranging && !desk.tracking && !desk.settle && !desk.drop)
        next_wiggle = now + 33;
    }
    wl_surface_commit(surface);
    preview_commit(animation.kind || home_moving());
    f->busy = true;
    return;
  }
}
static int motion_timeout(int timeout, int64_t now) {
  if (erase_at && !locked)
    timeout = MIN(timeout, MAX(1, erase_at - now));
  if (!locked && (!covered || panel)) {
    int64_t text_due[] = {selection.view.due, selection.open_at,
                          pending_frame ? 0 : selection.scroll_at};
    for (int i = 0; i < COUNT(text_due); i++)
      if (text_due[i])
        timeout = MIN(timeout, MAX(1, text_due[i] - now));
  }
  if (locked || covered || panel)
    return timeout;
  int64_t due[] = {pending_frame ? 0 : tour.at,
                   desk.hold,
                   desk.edge,
                   desk.group_due,
                   inside.hold,
                   inside.edge,
                   !pending_frame && home_moving() ? next_wiggle : 0};
  for (int i = 0; i < COUNT(due); i++)
    if (due[i] > 0)
      timeout = MIN(timeout, MAX(1, due[i] - now));
  return timeout;
}
static void resize(void *d, struct zwlr_layer_surface_v1 *l, uint32_t serial,
                   uint32_t width, uint32_t height) {
  zwlr_layer_surface_v1_ack_configure(l, serial);
  if (!width || !height || width > 4096 || height > 4096)
    return;
  if (W != (int)width || H != (int)height) {
    if (panel && W != (int)width)
      close_panel();
    if (W != (int)width && recording_clip())
      finish_clip();
    reset_motion();
    W = width;
    H = height;
    clamp_photo();
    lock_wall_ready = false;
    for (int i = 0; i < 2; i++)
      recycle(&frames[i]);
    struct wl_region *r = wl_compositor_create_region(compositor);
    wl_region_add(r, 0, 0, W, H);
    wl_surface_set_opaque_region(surface, r);
    wl_region_destroy(r);
  }
}
static void closed(void *d, struct zwlr_layer_surface_v1 *l) { live = false; }
static const struct zwlr_layer_surface_v1_listener layer_listener = {resize,
                                                                     closed};
static double px, py;
static bool accepts_contact(struct wl_surface *a) {
  if (!a)
    return false;
  if (panel && a == overlay)
    return true;
  if (panel && panel != SYSTEM_KEYS)
    return false;
  return a == edge || a == side_strip || a == floor_strip ||
         (!panel && a == surface);
}
#include "contacts.h"
static const struct wl_touch_listener touch_list = {.down = down,
                                                    .up = up,
                                                    .motion = move_touch,
                                                    .frame = touchframe,
                                                    .cancel = cancel_touch};
static void enter(void *d, struct wl_pointer *p, uint32_t s,
                  struct wl_surface *a, wl_fixed_t x, wl_fixed_t y) {
  pointed = a;
  px = wl_fixed_to_double(x);
  py = wl_fixed_to_double(y);
}
static void leave(void *d, struct wl_pointer *p, uint32_t s,
                  struct wl_surface *a) {
  if (!contacts.count && pointed == a &&
      (pressed >= 0 || edge_pending || desk.tracking || navigation.edge ||
       lists.physics.tracking || selection.touching))
    end(px, py, true);
  pointed = NULL;
}
static void move_pointer(void *d, struct wl_pointer *p, uint32_t tm,
                         wl_fixed_t x, wl_fixed_t y) {
  px = wl_fixed_to_double(x);
  py = wl_fixed_to_double(y);
  if (!contacts.count &&
      (pressed >= 0 || desk.tracking || inside.down || edge_pending ||
       navigation.edge || rail.physics.tracking || lists.physics.tracking ||
       selection.touching || (page == SWITCHER && tasks.tracking)))
    motion(px, py);
}
static void click(void *d, struct wl_pointer *p, uint32_t s, uint32_t time,
                  uint32_t btn, uint32_t state) {
  if (contacts.count || locked || btn != 272)
    return;
  if (state) {
    if (!accepts_contact(pointed))
      return;
    if (pointed == side_strip || pointed == floor_strip) {
      start_navigation(pointed == side_strip ? NAV_LEFT : NAV_BOTTOM, px, py,
                       ms());
      return;
    }
    if (pointed == edge)
      edge_begin(px, py);
    else
      begin(px, py);
  } else
    end(px, py, false);
}
static void axis(void *d, struct wl_pointer *p, uint32_t time, uint32_t ax,
                 wl_fixed_t v) {
  if (locked || panel || pointed != surface || ax || !v)
    return;
  if (list_wheel(px, py, wl_fixed_to_double(v) * 4))
    return;
  if (page == SETTINGS && !edit && px < side_width()) {
    vela_scroll_stop(&rail.physics);
    scroll_settings(settings_offset + wl_fixed_to_double(v) * 4);
    rail.only = true;
  }
}
static const struct wl_pointer_listener plist = {.enter = enter,
                                                 .leave = leave,
                                                 .motion = move_pointer,
                                                 .button = click,
                                                 .axis = axis};
static void keymap(void *d, struct wl_keyboard *k, uint32_t format, int fd,
                   uint32_t size) {
  char *map = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (map == MAP_FAILED)
    return;
  if (!xc)
    xc = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  struct xkb_keymap *keys = xkb_keymap_new_from_string(
      xc, map, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
  munmap(map, size);
  if (keys) {
    if (xs)
      xkb_state_unref(xs);
    xs = xkb_state_new(keys);
    xkb_keymap_unref(keys);
  }
}
static void kin(void *d, struct wl_keyboard *k, uint32_t s,
                struct wl_surface *w, struct wl_array *a) {}
static void kout(void *d, struct wl_keyboard *k, uint32_t s,
                 struct wl_surface *w) {}
static bool text_shortcut(xkb_keysym_t key, bool command, bool extend) {
  struct text_target *target = text_current();
  if (!target || edit == PASSWORD || locked || (covered && !panel))
    return false;
  if (command) {
    switch (xkb_keysym_to_lower(key)) {
    case XKB_KEY_a:
      return perform_text_action(VELA_TEXT_SELECT_ALL);
    case XKB_KEY_c:
      return perform_text_action(VELA_TEXT_COPY);
    case XKB_KEY_v:
      return target->l.editable && perform_text_action(VELA_TEXT_PASTE);
    case XKB_KEY_x:
      return target->l.editable && perform_text_action(VELA_TEXT_CUT);
    case XKB_KEY_z:
      if (!target->l.editable)
        return false;
      edit_key((extend ? K_REDO : K_UNDO) - EDIT);
      return true;
    default:
      return false;
    }
  }
  if (!target->l.editable)
    return false;
  if (extend && (key == XKB_KEY_Left || key == XKB_KEY_Right)) {
    editor_move(key == XKB_KEY_Left ? -1 : 1, true);
    return true;
  }
  if (key == XKB_KEY_Delete) {
    int lo = 0, hi = 0;
    if (!text_range(&lo, &hi)) {
      lo = note.cursor;
      hi = editor_step(lo, 1);
    }
    if (hi > lo) {
      remember_key();
      text_remove(lo, hi);
    }
    return true;
  }
  return false;
}
static void kpress(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t,
                   uint32_t key, uint32_t state) {
  if (!xs || !state || locked)
    return;
  char chars[32];
  xkb_state_key_get_utf8(xs, key + 8, chars, sizeof chars);
  xkb_keysym_t sym = xkb_state_key_get_one_sym(xs, key + 8);
  bool command = xkb_state_mod_name_is_active(xs, XKB_MOD_NAME_CTRL,
                                              XKB_STATE_MODS_EFFECTIVE) > 0 ||
                 xkb_state_mod_name_is_active(xs, XKB_MOD_NAME_LOGO,
                                              XKB_STATE_MODS_EFFECTIVE) > 0;
  bool extend = xkb_state_mod_name_is_active(xs, XKB_MOD_NAME_SHIFT,
                                             XKB_STATE_MODS_EFFECTIVE) > 0;
  if (!text_shortcut(sym, command, extend))
    keypress(sym, chars);
}
static void mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t dep,
                 uint32_t lat, uint32_t lock, uint32_t group) {
  if (xs)
    xkb_state_update_mask(xs, dep, lat, lock, 0, 0, group);
}
static const struct wl_keyboard_listener klist = {.keymap = keymap,
                                                  .enter = kin,
                                                  .leave = kout,
                                                  .key = kpress,
                                                  .modifiers = mods};
static void caps(void *d, struct wl_seat *s, uint32_t flags) {
  if ((flags & WL_SEAT_CAPABILITY_TOUCH) && !touch) {
    touch = wl_seat_get_touch(s);
    wl_touch_add_listener(touch, &touch_list, NULL);
  }
  if (!(flags & WL_SEAT_CAPABILITY_TOUCH) && touch) {
    wl_touch_destroy(touch);
    touch = NULL;
    cancel_touch(NULL, NULL);
  }
  if ((flags & WL_SEAT_CAPABILITY_POINTER) && !pointer) {
    pointer = wl_seat_get_pointer(s);
    wl_pointer_add_listener(pointer, &plist, NULL);
  }
  if (!(flags & WL_SEAT_CAPABILITY_POINTER) && pointer) {
    wl_pointer_destroy(pointer);
    pointer = NULL;
  }
  if ((flags & WL_SEAT_CAPABILITY_KEYBOARD) && !keyboard) {
    keyboard = wl_seat_get_keyboard(s);
    wl_keyboard_add_listener(keyboard, &klist, NULL);
  }
  if (!(flags & WL_SEAT_CAPABILITY_KEYBOARD) && keyboard) {
    wl_keyboard_destroy(keyboard);
    keyboard = NULL;
  }
}
static void seat_name(void *d, struct wl_seat *s, const char *str) {}
static const struct wl_seat_listener slist = {caps, seat_name};
static void global(void *d, struct wl_registry *r, uint32_t n,
                   const char *iface, uint32_t version) {
  if (!strcmp(iface, copy_manager_iface.name) && !copy_manager) {
    copy_manager = wl_registry_bind(r, n, &copy_manager_iface, 1);
    preview_manager_id = n;
  }
  if (!strcmp(iface, "wl_output")) {
    display_count++;
    if (!preview_output) {
      preview_output = wl_registry_bind(r, n, &wl_output_interface, 1);
      preview_output_id = n;
      wl_output_add_listener(preview_output, &output_orientation, NULL);
    }
  }
  if (!strcmp(iface, viewporter_interface.name))
    viewporter = wl_registry_bind(r, n, &viewporter_interface, 1);
  if (!strcmp(iface, manager_iface.name))
    vk_manager = wl_registry_bind(r, n, &manager_iface, 1);
  if (!strcmp(iface, "wl_subcompositor"))
    sub = wl_registry_bind(r, n, &wl_subcompositor_interface, 1);
  if (!strcmp(iface, "wl_compositor"))
    compositor = wl_registry_bind(r, n, &wl_compositor_interface, 1);
  if (!strcmp(iface, "wl_shm"))
    shm = wl_registry_bind(r, n, &wl_shm_interface, 1);
  if (!strcmp(iface, "zwlr_layer_shell_v1") && version >= 4)
    shell = wl_registry_bind(r, n, &zwlr_layer_shell_v1_interface, 4);
  if (!strcmp(iface, "wl_seat") && !seat) {
    seat = wl_registry_bind(r, n, &wl_seat_interface, MIN(3u, version));
    wl_seat_add_listener(seat, &slist, NULL);
  }
  if (!strcmp(iface, "zwlr_foreign_toplevel_manager_v1")) {
    Manager *m = wl_registry_bind(
        r, n, &zwlr_foreign_toplevel_manager_v1_interface, MIN(3u, version));
    zwlr_foreign_toplevel_manager_v1_add_listener(m, &wl_mgr, NULL);
  }
}
static void removed(void *d, struct wl_registry *r, uint32_t n) {
  if (n == preview_manager_id && copy_manager) {
    wl_proxy_marshal_flags(copy_manager, 2, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
    copy_manager = NULL;
  }
  if (n == preview_output_id && preview_output) {
    if (grab.frame)
      end_preview(false, false);
    wl_output_destroy(preview_output);
    preview_output = NULL;
    display_count = MAX(display_count - 1, 0);
  }
}
static const struct wl_registry_listener reg = {global, removed};
static int session(void) {
  struct sockaddr_un u;
  sock = endpoint(&u);
  if (sock < 0)
    return 1;
  char *filename = g_strconcat(u.sun_path, ".lock", NULL);
  int single = open(filename, O_CREAT | O_CLOEXEC | O_RDONLY, 0600);
  g_free(filename);
  if (single < 0 || flock(single, LOCK_EX | LOCK_NB))
    return 1;
  unlink(u.sun_path);
  if (bind(sock, (void *)&u, sizeof u))
    return 1;
  if (chmod(u.sun_path, 0600))
    return 1;
  display = wl_display_connect(NULL);
  if (!display)
    return 1;
  struct wl_registry *r = wl_display_get_registry(display);
  wl_registry_add_listener(r, &reg, NULL);
  if (wl_display_roundtrip(display) < 0 || !shm || !compositor || !shell)
    return 1;
  surface = wl_compositor_create_surface(compositor);
  layer = zwlr_layer_shell_v1_get_layer_surface(
      shell, surface, NULL, ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM, "cascadia-mini");
  zwlr_layer_surface_v1_add_listener(layer, &layer_listener, NULL);
  zwlr_layer_surface_v1_set_anchor(layer, 15);
  zwlr_layer_surface_v1_set_keyboard_interactivity(
      layer, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND);
  wl_surface_commit(surface);
  int infd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
  if (infd >= 0 && inotify_add_watch(infd, "/run",
                                     IN_CREATE | IN_DELETE | IN_MOVED_TO |
                                         IN_MOVED_FROM) < 0) {
    close(infd);
    infd = -1;
  }
  int account_watch = infd >= 0
                          ? inotify_add_watch(infd, "/home/mini/.codex",
                                              IN_CREATE | IN_MOVED_TO |
                                                  IN_DELETE | IN_MOVED_FROM)
                          : -1;
  catalog_watch = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
  watch_apps();
  locked = session_lock();
  (void)photo_codec();
  int64_t next = 0;
  struct pollfd f[13 + COUNT(clients)] = {
      {wl_display_get_fd(display), POLLIN, 0},
      {sock, POLLIN, 0},
      {infd, POLLIN, 0},
      {-1, POLLIN, 0},
      {-1, POLLOUT, 0},
      {-1, POLLIN, 0},
      {-1, POLLOUT, 0},
      {-1, POLLIN, 0},
      {catalog_watch, POLLIN, 0},
      {-1, POLLIN, 0},
      {-1, POLLIN, 0},
      {-1, POLLIN, 0},
      {-1, POLLOUT, 0}};
  while (live) {
    if (wl_display_dispatch_pending(display) < 0)
      break;
    int64_t now = ms();
    poll_layout_write();
    drawing_poll(now);
    poll_preferences(now, false);
    finish_weather();
    if (transfer >= 0 && g_atomic_int_get(&download_ready))
      finish_get();
    if (infd < 0 && session_lock() != locked) {
      lock_changed(!locked);
      next = 0;
    }
    if (*notice && now >= toast_until) {
      *notice = 0;
      dirty = true;
    }
    if (!locked && now >= next) {
      bool before = dark;
      tick();
      if (before != dark && (!covered || panel)) {
        dirty = true;
        rail.only = false;
        clear_keyboard();
      }
      next = now + 1000 * (60 - tm.tm_sec);
      if (!covered && page == CLOCK && (watch_at || clock_app.deadline))
        next = now + 1000;
      if (!covered && (refreshing || (page == SETTINGS && section == BATTERY) ||
                       page == CONTROL))
        next = now + (refreshing ? 1000 : 10000);
      if (!covered && (page == CLOCK || page == HOME || page == SETTINGS ||
                       page == CONTROL || refreshing))
        dirty = true;
    }
    if (chat.redraw && now >= chat.redraw) {
      chat.redraw = 0;
      stream_paint(true);
    }
    if (meter.until && now >= meter.until)
      meter.until = 0;
    if (home_click_expired(&top_home, now))
      handle_request(HOME);
    if (grab.frame && now >= grab.expires)
      end_preview(false, true);
    navigation_step(now);
    background_step(now);
    store_poll(now);
    monitor_tick(now);
    codex_maintenance(now);
    if (chat.task && now >= chat.deadline)
      disconnect_chat("Request timed out. Open History to check.");
    device_poll();
    if (!animation.kind || panel || covered || locked)
      rf_poll();
    clock_update(now);
    sound_tick(now);
    camera_pump(now);
    movie_pump(now);
    bool saving_media = poll_media_saves(false);
    int photo_wait = library_tick();
    if (bubble.until && now >= bubble.until)
      sync_bubble(true);
    repeat_erase(now);
    paint();
    if (!covered &&
        (((watch_at || clock_app.deadline) && page == CLOCK) || refreshing))
      next = MIN(next, now + 1000);
    int timeout = locked ? -1 : MAX(1, next - now);
    if (!locked && *notice)
      timeout = MIN(timeout, MAX(1, toast_until - now));
    if (infd < 0 && (timeout < 0 || timeout > 2000))
      timeout = 2000;
    if ((transfer >= 0 || weather_job) && !locked)
      timeout = MIN(timeout, 150);
    if (job && !locked)
      timeout = MIN(timeout, 110);
    f[0].events = POLLIN;
    if (wl_display_flush(display) < 0) {
      if (errno != EAGAIN)
        break;
      f[0].events |= POLLOUT;
    }
    if (current_prefs.count || queued_prefs.count)
      timeout = timeout < 0 ? 200 : MIN(timeout, 200);
    if (home_write.data)
      timeout = timeout < 0 ? 100 : MIN(timeout, 100);
    if (audio.pid)
      timeout = timeout < 0 ? 950 : MIN(timeout, 500);
    f[9].fd = cam.active && cam.waiting && !locked ? cam.dev.fd : -1;
    if (sensor.thread)
      timeout = timeout < 0 ? 40 : MIN(timeout, cam.active ? 12 : 40);
    else if (cam.active && !locked)
      timeout =
          MIN(timeout, MAX(1, (cam.waiting ? cam.deadline : cam.at) - ms()));
    if (photo_wait)
      timeout = timeout < 0 ? photo_wait : MIN(timeout, photo_wait);
    if (saving_media || (player && !photos.playing))
      timeout = timeout < 0 ? 200 : MIN(timeout, 120);
    f[10].fd = player ? player->wake_fd : -1;
    if (photos.playing && f[10].fd < 0 && !locked)
      timeout = MIN(timeout, MAX(1, photos.next - ms()));
    if (chat.redraw)
      timeout = timeout < 0 ? 75 : MIN(timeout, MAX(1, chat.redraw - ms()));
    if (chat.task)
      timeout = timeout < 0 ? 1000 : MIN(1000, timeout);
    f[3].fd = chat.out;
    f[4].fd = chat.tx && chat.tx->len ? chat.in : -1;
    f[5].fd = voice_bridge ? -1 : voice.mic;
    f[6].fd = voice_bridge ? -1 : voice.speaker;
    f[6].events = voice.sound && voice.sound->len ? POLLOUT : 0;
    f[7].fd = device.fd;
    if (bubble.until && !locked)
      timeout = MIN(timeout, MAX(1, bubble.until - ms()));
    timeout = drawing_timeout(
        clock_timeout(motion_timeout(timeout, ms()), ms()), ms());
    if (meter.until && !locked)
      timeout = MIN(timeout, MAX(1, meter.until - ms()));
    if (shop.browser_job)
      timeout = timeout < 0 ? 1150 : MIN(1150, timeout);
    if (navigation.due)
      timeout = MIN(timeout, MAX(1, navigation.due - ms()));
    timeout = monitor_timeout(timeout, ms());
    timeout = bar_metrics_timeout(timeout, ms());
    if (grab.frame) {
      int wait = (int)CLAMP(grab.expires - ms(), 0, 145);
      timeout = timeout < 0 ? wait : MIN(timeout, wait);
    }
    if (top_home.due) {
      int wait = (int)CLAMP(top_home.due - ms(), 0, HOME_CLICK_GAP);
      timeout = timeout < 0 ? wait : MIN(timeout, wait);
    }
    timeout = codex_poll_timeout(timeout, ms());
    f[11].fd = peer_voice.ready ? -1 : peer_voice.out;
    f[12].fd = peer_voice.tx && peer_voice.tx->len ? peer_voice.in : -1;
    timeout = client_poll(f + 13, timeout, ms());
    if (poll(f, COUNT(f), timeout) < 0) {
      if (errno == EINTR)
        continue;
      break;
    }
    if (f[8].revents & POLLIN)
      catalog_changed();
    if (f[2].revents & POLLIN) {
      char e[4096] __attribute__((aligned(__alignof__(struct inotify_event))));
      ssize_t bytes;
      while ((bytes = read(infd, e, sizeof e)) > 0) {
        for (char *it = e; it < e + bytes;) {
          struct inotify_event *ev = (struct inotify_event *)it;
          if (ev->wd == account_watch && ev->len &&
              !strcmp(ev->name, "auth.json")) {
            logged_in = !!(ev->mask & (IN_CREATE | IN_MOVED_TO));
            if (chat.task == MODEL_CATALOG ||
                (!logged_in && chat.task == MODEL_LIST))
              stop_turn();
            if (!logged_in || models.saved_catalog)
              reset_models();
            if (page == CODEX || page == SETTINGS)
              dirty = true;
          }
          it += sizeof(*ev) + ev->len;
        }
      }
      bool new_rotation = !access("/run/rotation-lock", F_OK);
      if (rot != new_rotation) {
        rot = new_rotation;
        paint_status(true);
        if (page == CONTROL || page == SETTINGS)
          dirty = true;
      }
      bool l = session_lock();
      if (locked != l) {
        lock_changed(l);
        next = 0;
      }
    }
    if (peer_enabled() && f[11].fd == peer_voice.out)
      peer_io(f[11].revents, f[12].revents);
    if (voice.active && f[5].fd == voice.mic && f[6].fd == voice.speaker)
      live_io(f[5].revents, f[6].revents);
    if (chat.out >= 0 && f[3].fd == chat.out)
      chat_io(f[3].revents, f[4].revents);
    if (f[0].revents & (POLLHUP | POLLERR))
      break;
    if ((f[0].revents & POLLIN) && wl_display_dispatch(display) < 0)
      break;
    if (f[1].revents & POLLIN)
      control_requests();
  }
  stop_sample();
  clear_app_art();
  if (grab.frame)
    end_preview(false, false);
  purge_previews();
  close_clients();
  monitor_shutdown();
  codex_shutdown();
  finish_stroke(false);
  finish_drawing_writes();
  poll_preferences(ms(), true);
  while (home_write.data) {
    poll_layout_write();
    g_usleep(2000);
  }
  if (catalog_watch >= 0)
    close(catalog_watch);
  sound_stop();
  release_tracks();
  leave_media();
  sensor_shutdown();
  poll_media_saves(true);
  library_shutdown();
  if (player)
    free_player();
  unlink(u.sun_path);
  return 0;
}
