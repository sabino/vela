// One asynchronous Wayland copy on the way out of a Linux window. No
// screenshot program, file, persistent full-size buffer or sampling loop.
// The protocol has one output on P105. Skip ambiguous multi-display setups.
static struct wl_output *preview_output;
static uint32_t preview_output_id, preview_manager_id;
static int preview_transform, display_count;
static struct wl_proxy *copy_manager;
static const struct wl_interface *copy_buffer_types[] = {&wl_buffer_interface};
static const struct wl_message copy_requests[] = {
    {"copy", "o", copy_buffer_types}, {"destroy", "", NULL}};
static const struct wl_message copy_events[] = {{"buffer", "uuuu", NULL},
                                                {"flags", "u", NULL},
                                                {"ready", "uuu", NULL},
                                                {"failed", "", NULL}};
static const struct wl_interface copy_frame_iface = {
    "zwlr_screencopy_frame_v1", 1, 2, copy_requests, 4, copy_events};
static const struct wl_interface *copy_region_types[] = {
    &copy_frame_iface, NULL, &wl_output_interface, NULL, NULL, NULL, NULL};
static const struct wl_message copy_methods[] = {
    {"capture_output", "nio", copy_region_types},
    {"capture_output_region", "nioiiii", copy_region_types},
    {"destroy", "", NULL}};
static const struct wl_interface copy_manager_iface = {
    "zwlr_screencopy_manager_v1", 1, 3, copy_methods, 0, NULL};
static void copy_orientation(void *data, struct wl_output *out, int32_t x,
                             int32_t y, int32_t w, int32_t h, int32_t sub,
                             const char *make, const char *model,
                             int32_t transform) {
  if (out == preview_output)
    preview_transform = transform;
}
static void copy_mode(void *data, struct wl_output *o, uint32_t f, int32_t w,
                      int32_t h, int32_t r) {}
static const struct wl_output_listener output_orientation = {
    .geometry = copy_orientation, .mode = copy_mode};
static struct {
  struct wl_proxy *frame;
  struct wl_buffer *buffer;
  uint8_t *pixels;
  size_t length;
  uint32_t format, width, height, stride, flags;
  int serial, to, w, h, rotation;
  int64_t expires;
} grab;
static bool delivering_preview;
static void end_preview(bool ready, bool deliver) {
  int to = grab.to;
  struct win *w = window_for_serial(grab.serial);
  bool same = !locked && !session_lock() && !private_web_entry && w &&
              (strcmp(w->key, "opaline") || !strcmp(w->title, "YouTube")) &&
              !w->minimized && w->serial == foreground_serial();
  if (same && ready && grab.pixels && grab.buffer && !panel && grab.w == W &&
      grab.h == H && grab.rotation == preview_transform) {
    cairo_surface_t *tile = preview_buffer(&w->preview, grab.w, grab.h);
    if (tile) {
      cairo_surface_flush(tile);
      uint8_t *out = cairo_image_surface_get_data(tile);
      int pitch = cairo_image_surface_get_stride(tile);
      int width = cairo_image_surface_get_width(tile),
          height = cairo_image_surface_get_height(tile);
      bool blue = grab.format == WL_SHM_FORMAT_XBGR8888 ||
                  grab.format == WL_SHM_FORMAT_ABGR8888;
      bool swap = (grab.width > grab.height) != (grab.w > grab.h);
      int turn = swap ? (grab.rotation == WL_OUTPUT_TRANSFORM_270 ? 3 : 1)
                      : (grab.rotation == WL_OUTPUT_TRANSFORM_180 ? 2 : 0);
      for (int y = 0; y < height; y++) {
        uint16_t *line = (uint16_t *)(out + y * pitch);
        for (int x = 0; x < width; x++) {
          int i = swap ? y : x, j = swap ? x : y;
          int xx = (2 * i + 1) * grab.width / (2 * (swap ? height : width));
          int yy = (2 * j + 1) * grab.height / (2 * (swap ? width : height));
          if (turn == 2 || turn == 3)
            xx = grab.width - 1 - xx;
          if (turn == 1 || turn == 2)
            yy = grab.height - 1 - yy;
          if (grab.flags & 1)
            yy = grab.height - 1 - yy;
          const uint8_t *v = grab.pixels + yy * grab.stride + xx * 4;
          line[x] = (uint16_t)(((v[blue ? 0 : 2] & 248) << 8) |
                               ((v[1] & 252) << 3) | (v[blue ? 2 : 0] >> 3));
        }
      }
      cairo_surface_mark_dirty(tile);
    }
    // Commit the same compositor buffer under the outgoing window before
    // minimizing it. There is no intervening Home frame during EGL setup.
    if ((to == SWITCH_REQUEST || to == SWITCHER) && surface && !reduce &&
        !grab.flags && !grab.rotation && grab.width == (uint32_t)W &&
        grab.height == (uint32_t)H) {
      wl_surface_attach(surface, grab.buffer, 0, 0);
      wl_surface_damage(surface, 0, 0, W, H);
      wl_surface_commit(surface);
    }
  }
  if (grab.frame)
    wl_proxy_marshal_flags(grab.frame, 1, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
  if (grab.buffer)
    wl_buffer_destroy(grab.buffer);
  if (grab.pixels)
    munmap(grab.pixels, grab.length);
  grab = (typeof(grab)){0};
  if (!deliver || locked || session_lock())
    return;
  delivering_preview = true;
  if (to == RETURN_PREVIOUS)
    previous_task();
  else
    handle_request(to);
  delivering_preview = false;
}
static void screen_format(void *data, struct wl_proxy *frame, uint32_t format,
                          uint32_t width, uint32_t height, uint32_t stride) {
  if (frame != grab.frame)
    return;
  if (grab.buffer || width < 1 || height < 1 || width > 2048 || height > 2048 ||
      stride < 4 * width || stride > 8192 ||
      height * stride > 4 * 1024 * 1024 ||
      (format != WL_SHM_FORMAT_ARGB8888 && format != WL_SHM_FORMAT_XRGB8888 &&
       format != WL_SHM_FORMAT_ABGR8888 && format != WL_SHM_FORMAT_XBGR8888)) {
    end_preview(false, true);
    return;
  }
  grab.length = stride * height;
  int fd = memfd_create("vela-card", MFD_CLOEXEC);
  if (fd < 0 || ftruncate(fd, grab.length)) {
    if (fd >= 0)
      close(fd);
    end_preview(false, true);
    return;
  }
  void *p = mmap(NULL, grab.length, PROT_READ, MAP_SHARED, fd, 0);
  struct wl_shm_pool *pool =
      p != MAP_FAILED ? wl_shm_create_pool(shm, fd, grab.length) : NULL;
  close(fd);
  if (p != MAP_FAILED)
    grab.pixels = p;
  if (!pool) {
    end_preview(false, true);
    return;
  }
  grab.width = width;
  grab.height = height;
  grab.stride = stride;
  grab.format = format;
  grab.buffer =
      wl_shm_pool_create_buffer(pool, 0, width, height, stride, format);
  wl_shm_pool_destroy(pool);
  if (!grab.buffer) {
    end_preview(false, true);
    return;
  }
  wl_proxy_marshal_flags(frame, 0, NULL, 1, 0, grab.buffer);
}
static void screen_flags(void *data, struct wl_proxy *frame, uint32_t flags) {
  if (frame == grab.frame)
    grab.flags = flags;
}
static void screen_ready(void *data, struct wl_proxy *frame, uint32_t hi,
                         uint32_t lo, uint32_t ns) {
  if (frame == grab.frame)
    end_preview(true, true);
}
static void screen_failed(void *data, struct wl_proxy *frame) {
  if (frame == grab.frame)
    end_preview(false, true);
}
static void (*copy_listener[])(void) = {
    (void (*)(void))screen_format, (void (*)(void))screen_flags,
    (void (*)(void))screen_ready, (void (*)(void))screen_failed};
static bool defer_external(int to) {
  if (delivering_preview || !covered || locked || offline || !copy_manager ||
      !preview_output || display_count != 1 || !shm || W <= 0 || H < 300 ||
      session_lock() || private_web_entry || (panel && panel != SYSTEM_KEYS))
    return false;
  if (grab.frame) {
    grab.to = to;
    return true;
  }
  int active = foreground_serial();
  if (!active || available_memory_kib() < 48 * 1024)
    return false;
  if (panel == SYSTEM_KEYS)
    close_panel();
  grab.serial = active;
  grab.to = to;
  grab.expires = ms() + 145;
  grab.w = W;
  grab.h = H;
  grab.rotation = preview_transform;
  grab.frame = wl_proxy_marshal_flags(copy_manager, 1, &copy_frame_iface, 1, 0,
                                      NULL, 0, preview_output, 0, 40, W, H);
  if (!grab.frame) {
    grab = (typeof(grab)){0};
    return false;
  }
  if (wl_proxy_add_listener(grab.frame, copy_listener, NULL) < 0) {
    end_preview(false, false);
    return false;
  }
  return true;
}
