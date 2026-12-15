// Optional ES 2.0 backend. Runtime lookup keeps the installer and the CPU
// renderer usable on recovery images and systems without accelerated EGL.
#if __has_include(                                                             \
    <EGL/egl.h>) && __has_include(<GLES2/gl2.h>) && __has_include(<wayland-egl.h>)
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <wayland-egl.h>

#include "gpu-api.h"

struct vertex {
  GLfloat x, y, u, v;
};
struct texture {
  GLuint id;
};
static struct {
  bool disabled, ready;
  EGLDisplay dpy;
  EGLConfig cfg;
  EGLContext ctx;
  EGLSurface win;
  struct wl_egl_window *native;
  GLuint program;
  GLint solid;
  struct texture plate, atlas, widgets, rail, app, previous, video, timer,
      lens_zoom;
  int zoom_stamp;
  bool media;
  struct vertex triangles[768];
  int vertices, day, minute, capacity;
  bool charging;
} gpu;

static void drop_texture(struct texture *t) {
  if (t->id)
    api.glDeleteTextures(1, &t->id);
  *t = (struct texture){0};
}
static void drop_task_grid(void);
static void drop_list_textures(void);
static void drop_text_textures(void);
static void gpu_suspend(void) {
  if (!gpu.win)
    return;
  drop_task_grid();
  drop_list_textures();
  drop_text_textures();
  drop_texture(&gpu.plate);
  drop_texture(&gpu.atlas);
  drop_texture(&gpu.widgets);
  drop_texture(&gpu.rail);
  drop_texture(&gpu.app);
  drop_texture(&gpu.previous);
  drop_texture(&gpu.video);
  drop_texture(&gpu.timer);
  drop_texture(&gpu.lens_zoom);
  gpu.media = false;
  api.eglMakeCurrent(gpu.dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  api.eglDestroySurface(gpu.dpy, gpu.win);
  api.wl_egl_window_destroy(gpu.native);
  gpu.native = NULL;
  gpu.win = EGL_NO_SURFACE;
}
static bool add_shader(GLenum stage, const char *text) {
  GLuint shader = api.glCreateShader(stage);
  api.glShaderSource(shader, 1, &text, NULL);
  api.glCompileShader(shader);
  GLint ok = 0;
  api.glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (ok)
    api.glAttachShader(gpu.program, shader);
  api.glDeleteShader(shader);
  return ok;
}
static bool connect_gpu(void) {
  if (gpu.win)
    return true;
  if (!gpu.ready) {
    if (offline || getenv("VELA_SOFTWARE") ||
        access("/dev/dri/renderD128", R_OK | W_OK) || !load_gpu_api())
      return false;
    gpu.dpy = api.eglGetDisplay((EGLNativeDisplayType)display);
    if (!gpu.dpy || !api.eglInitialize(gpu.dpy, NULL, NULL))
      return false;
    EGLint n = 0;
    const EGLint cfg[] = {EGL_SURFACE_TYPE,
                          EGL_WINDOW_BIT,
                          EGL_RENDERABLE_TYPE,
                          EGL_OPENGL_ES2_BIT,
                          EGL_RED_SIZE,
                          8,
                          EGL_GREEN_SIZE,
                          8,
                          EGL_BLUE_SIZE,
                          8,
                          EGL_ALPHA_SIZE,
                          0,
                          EGL_NONE};
    const EGLint att[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    if (!api.eglChooseConfig(gpu.dpy, cfg, &gpu.cfg, 1, &n) || !n)
      return false;
    gpu.ctx = api.eglCreateContext(gpu.dpy, gpu.cfg, EGL_NO_CONTEXT, att);
    if (!gpu.ctx)
      return false;
  }
  gpu.native = api.wl_egl_window_create(surface, W, H);
  if (!gpu.native)
    return false;
  gpu.win = api.eglCreateWindowSurface(gpu.dpy, gpu.cfg,
                                       (EGLNativeWindowType)gpu.native, NULL);
  if (!gpu.win) {
    api.wl_egl_window_destroy(gpu.native);
    gpu.native = NULL;
    return false;
  }
  if (!api.eglMakeCurrent(gpu.dpy, gpu.win, gpu.win, gpu.ctx) ||
      !api.eglSwapInterval(gpu.dpy, 0))
    return false;
  api.glViewport(0, 0, W, H);
  if (gpu.ready)
    return true;
  const char *renderer = (const char *)api.glGetString(GL_RENDERER);
  if (!renderer || strstr(renderer, "llvmpipe") || strstr(renderer, "softpipe"))
    return false;
  gpu.program = api.glCreateProgram();
  if (!add_shader(GL_VERTEX_SHADER,
                  "attribute vec4 p; varying vec2 uv;"
                  "void main(){gl_Position=vec4(p.xy,0.,1.); uv=p.zw;}") ||
      !add_shader(
          GL_FRAGMENT_SHADER,
          "precision mediump float; varying vec2 uv; uniform sampler2D s; "
          "uniform float opaque;"
          "void main(){vec4 "
          "c=texture2D(s,uv);gl_FragColor=vec4(c.bgr,max(c.a,opaque));}"))
    return false;
  GLint ok = 0;
  api.glBindAttribLocation(gpu.program, 0, "p");
  api.glLinkProgram(gpu.program);
  api.glGetProgramiv(gpu.program, GL_LINK_STATUS, &ok);
  if (!ok)
    return false;
  api.glUseProgram(gpu.program);
  gpu.solid = api.glGetUniformLocation(gpu.program, "opaque");
  api.glEnableVertexAttribArray(0);
  api.glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  if (api.glGetError() != GL_NO_ERROR)
    return false;
  fprintf(stderr, "Vela motion: %s (OpenGL ES 2)\n", renderer);
  g_strlcpy(motion_renderer, renderer, sizeof motion_renderer);
  gpu.ready = true;
  return true;
}
static void upload(struct texture *t, cairo_surface_t *image) {
  cairo_surface_flush(image);
  int w = cairo_image_surface_get_width(image),
      h = cairo_image_surface_get_height(image);
  // These are complete replacements. Avoid partial writes, which make
  // the SGX driver keep a second, padded CPU copy of the whole texture.
  drop_texture(t);
  api.glGenTextures(1, &t->id);
  api.glBindTexture(GL_TEXTURE_2D, t->id);
  api.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  api.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  api.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  api.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  api.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, cairo_image_surface_get_data(image));
}
static void flush_batch(struct texture texture, bool alpha) {
  if (!gpu.vertices)
    return;
  if (alpha)
    api.glEnable(GL_BLEND);
  else
    api.glDisable(GL_BLEND);
  api.glUniform1f(gpu.solid, alpha ? 0 : 1);
  api.glBindTexture(GL_TEXTURE_2D, texture.id);
  api.glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, gpu.triangles);
  api.glDrawArrays(GL_TRIANGLES, 0, gpu.vertices);
  gpu.vertices = 0;
}
static struct vertex vertex(float x, float y, float u, float v) {
  return (struct vertex){x * (2.f / W) - 1, 1 - y * (2.f / H), u, v};
}
static void triangle(struct vertex a, struct vertex b, struct vertex c) {
  if (gpu.vertices + 3 > COUNT(gpu.triangles))
    return;
  gpu.triangles[gpu.vertices++] = a;
  gpu.triangles[gpu.vertices++] = b;
  gpu.triangles[gpu.vertices++] = c;
}
static void quad(float cx, float cy, float w, float h, float angle, float u,
                 float v, float r, float b) {
  float co = cosf(angle) * .5f, si = sinf(angle) * .5f;
  float xx = w * co, xy = w * si, yx = -h * si, yy = h * co;
  struct vertex a = vertex(cx - xx - yx, cy - xy - yy, u, v);
  struct vertex z = vertex(cx + xx - yx, cy + xy - yy, r, v);
  struct vertex d = vertex(cx + xx + yx, cy + xy + yy, r, b);
  struct vertex e = vertex(cx - xx + yx, cy - xy + yy, u, b);
  triangle(a, z, d);
  triangle(a, d, e);
}
static void full(struct texture t) {
  quad(W * .5, H * .5, W, H, 0, 0, 0, 1, 1);
  flush_batch(t, false);
}
// The icon sheet rarely changes. Pack a whole three-page desktop when it
// fits and slide a window over larger catalogs. Widgets and clock faces are
// separate so changing the minute never repaints a single static icon.
enum { ATLAS_W = 1024, BAR = 0, CHROME_Y = 208, FACE = 88, ATLAS_LABEL = 144 };
static int atlas_h, live_h;
struct rect {
  int x, y, w, h, lx, ly;
};
static struct rect cells[MAX_SLOTS + FOLDER_COUNT];
static unsigned atlas_folders;
static int atlas_first, atlas_last, atlas_style, atlas_count, atlas_generation,
    live_generation, atlas_pages, plate_style;
static bool atlas_link;
static unsigned live_dimensions;
static bool dynamic_face(int id) {
  return is_widget(id) || id == CALENDAR || id == CLOCK;
}
static int image_index(int id) {
  if (is_folder(id))
    return MAX_SLOTS + id - FOLDER_BASE;
  if (is_widget(id))
    return COUNT(names) + id - WIDGET;
  if (id >= EXTERNAL)
    return COUNT(names) + WIDGET_COUNT + id - EXTERNAL;
  return id;
}
static bool in_atlas(int i) {
  return i < DOCK ||
         (slots[i].sheet >= atlas_first && slots[i].sheet <= atlas_last) ||
         i == desk.held;
}
static int atlas_page(void) {
  return desk.returning ? CLAMP((int)round(desk.position), 0, page_count - 1)
                        : desk.sheet;
}
static void create_atlas(void) {
  int center_page = atlas_page();
  atlas_first = slot_count <= 78 ? 0 : MAX(0, center_page - 1);
  atlas_last = slot_count <= 78 ? MAX_PAGES : center_page + 1;
  int u = 0, v = CHROME_Y + CHROME_H * 2 + 2;
  memset(cells, 0, sizeof cells);
  for (int i = 0; i < slot_count; i++) {
    struct slot *s = slots + i;
    if (!in_atlas(i) || dynamic_face(s->id))
      continue;
    if (u + FACE + 2 > ATLAS_W) {
      u = 0;
      v += FACE + 2;
    }
    cells[image_index(s->id)] =
        (struct rect){.x = u + 1, .y = v, .w = FACE, .h = FACE};
    u += FACE + 2;
  }
  v += FACE + 2;
  u = 0;
  if (!big_icons)
    for (int i = 0; i < slot_count; i++) {
      struct slot *s = slots + i;
      if (!in_atlas(i) || dynamic_face(s->id))
        continue;
      if (u + ATLAS_LABEL + 2 > ATLAS_W) {
        u = 0;
        v += LABEL_H + 2;
      }
      struct rect *r = &cells[image_index(s->id)];
      r->lx = u + 1;
      r->ly = v;
      u += ATLAS_LABEL + 2;
    }
  atlas_h = v + (big_icons ? 0 : LABEL_H + 1);
  cairo_surface_t *sheet =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ATLAS_W, atlas_h);
  draw_start(sheet);
  for (int i = 0; i < slot_count; i++) {
    struct slot *s = slots + i;
    if (!in_atlas(i) || dynamic_face(s->id))
      continue;
    struct rect r = cells[image_index(s->id)];
    home_icon(s->id, r.x + FACE / 2, r.y + FACE / 2, 80);
    if (!big_icons)
      name_art(i, r.lx + ATLAS_LABEL / 2, r.ly + LABEL_H / 2);
  }
  for (int j = 0; j < 2; j++) {
    cairo_save(g);
    cairo_translate(g, (ATLAS_W - W) * .5,
                    CHROME_Y + CHROME_H * (.5 + j) - (dock_y() - 31));
    page_chrome(true, j, -1);
    cairo_restore(g);
  }
  cairo_save(g);
  cairo_translate(g, (ATLAS_W - W) * .5, 0);
  dock_glass(106);
  cairo_restore(g);
  remove_art(42, 52);
  dot(87, 52, 4.1, WHITE, 1);
  box(143, BAR + 4, 96, 96, 26, 0xf9f9fa, .46);
  box(247, BAR + 4, 96, 96, 26, 0x0c0e31, .34);
  cairo_pattern_t *halo = cairo_pattern_create_radial(440, 52, 0, 440, 52, 48);
  Color feedback = dark ? 0xe3eeff : 0x101c41;
  stop(halo, 0, feedback, .19);
  stop(halo, .68, feedback, .095);
  stop(halo, 1, feedback, 0);
  cairo_set_source(g, halo);
  cairo_rectangle(g, 392, 4, 96, 96);
  cairo_fill(g);
  cairo_pattern_destroy(halo);
  box(498, 4, 96, 96, 12, 0xfdfdfe, .25);
  box(602, 4, 96, 96, 12, 0x0d1830, .145);
  draw_end();
  upload(&gpu.atlas, sheet);
  cairo_surface_destroy(sheet);
  atlas_style = home_style();
  atlas_count = slot_count;
  atlas_pages = page_count;
  atlas_generation = catalog_generation;
  atlas_folders = folder_generation;
}
static void create_live(void) {
  int u = 0, v = 1, rh = 0;
  for (int large = 1; large >= 0; large--) {
    for (int i = 0; i < slot_count; i++) {
      struct slot *s = slots + i;
      if (!dynamic_face(s->id) || wide_slot(s) != large)
        continue;
      int w = MAX(s->w + 12, ATLAS_LABEL), h = s->h + 12;
      if (u + w + 2 > ATLAS_W) {
        u = 0;
        v += rh + 2;
        rh = 0;
      }
      cells[image_index(s->id)] =
          (struct rect){u + 1, v, w, h, u + 1 + (w - ATLAS_LABEL) / 2, v + h};
      rh = MAX(rh, h + (big_icons ? 0 : LABEL_H));
      u += w + 2;
    }
  }
  live_h = v + rh + 1;
  cairo_surface_t *sheet =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ATLAS_W, live_h);
  draw_start(sheet);
  for (int i = 0; i < slot_count; i++) {
    struct slot *s = slots + i;
    if (!dynamic_face(s->id))
      continue;
    struct rect c = cells[image_index(s->id)];
    face_art(i, c.x + c.w * .5, c.y + c.h * .5);
    if (!big_icons)
      name_art(i, c.lx + ATLAS_LABEL / 2, c.ly + LABEL_H / 2);
  }
  draw_end();
  upload(&gpu.widgets, sheet);
  cairo_surface_destroy(sheet);
  live_generation = widget_generation;
  atlas_link = connected;
}
static void prepare_home(void) {
  arrange_apps();
  place_tiles();
  int minute = tm.tm_hour * 60 + tm.tm_min;
  bool changed = atlas_style != home_style();
  int background =
      wallpaper * 8 + dark * 4 + opaque_glass * 2 + (dim || low_power);
  bool repaint = !gpu.plate.id || plate_style != background;
  if (repaint) {
    cairo_surface_t *metrics =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    draw_start(metrics);
    init_home();
    draw_end();
    cairo_surface_destroy(metrics);
    upload(&gpu.plate, cache.plate);
    discard(&cache.plate);
    plate_style = background;
  }
  bool rebuild =
      !gpu.atlas.id || changed || atlas_generation != catalog_generation ||
      atlas_folders != folder_generation || atlas_count != slot_count ||
      atlas_pages != page_count || atlas_first > MAX(0, atlas_page() - 1) ||
      atlas_last < MIN(page_count - 1, atlas_page() + 1);
  if (!rebuild)
    for (int i = 0; i < slot_count; i++)
      if (in_atlas(i) && !cells[image_index(slots[i].id)].w) {
        rebuild = true;
        break;
      }
  if (rebuild)
    create_atlas();
  unsigned dimensions = 0;
  for (int i = 0; i < slot_count; i++)
    if (dynamic_face(slots[i].id)) {
      unsigned key = (unsigned)image_index(slots[i].id);
      dimensions ^=
          (key * 2654435761u) ^ (key * slots[i].w * 1729u + slots[i].h);
    }
  if (rebuild || dimensions != live_dimensions || !gpu.widgets.id ||
      live_generation != widget_generation || gpu.minute != minute ||
      gpu.day != tm.tm_yday || gpu.capacity != capacity ||
      gpu.charging != charging || atlas_link != connected) {
    live_dimensions = dimensions;
    create_live();
    gpu.capacity = capacity;
    gpu.charging = charging;
    gpu.minute = minute;
    gpu.day = tm.tm_yday;
  }
  nh = 0;
  register_slots();
  page_control(false);
  dirty = refreshing = false;
}
static void atlas_quad(double x, double y, double w, double h, double angle,
                       int u, int v, int sw, int sh) {
  quad(x, y, w, h, angle, u / (float)ATLAS_W, v / (float)atlas_h,
       (u + sw) / (float)ATLAS_W, (v + sh) / (float)atlas_h);
}
static bool batching_widgets;
static void switch_sheet(bool widgets) {
  if (widgets != batching_widgets) {
    flush_batch(batching_widgets ? gpu.widgets : gpu.atlas, true);
    batching_widgets = widgets;
  }
}
static void gpu_tile(int i, double x, double y, double angle, double scale,
                     bool held) {
  struct slot s = slots[i];
  struct rect r = cells[image_index(s.id)];
  if (!r.w)
    return;
  bool widget = dynamic_face(s.id);
  if (held || i == desk.target) {
    switch_sheet(false);
    double w = held ? s.w * 1.14 + 4 : s.w + (desk.grouping ? 31 : 14),
           h = held ? s.h * 1.14 + 4 : s.h + (desk.grouping ? 31 : 14);
    atlas_quad(x, y + (held ? 8 : 0), w, h, 0, held ? 247 : 143, 4, 96, 96);
  }
  switch_sheet(widget);
  float th = widget ? live_h : atlas_h;
  if (i >= DOCK && !held && !big_icons) {
    float title = desk.entrance ? CLAMP((scale - .48) * 1.92, 0., 1.) : 1;
    if (title > 0)
      quad(x, y + (s.h / 2 + 16) * scale, ATLAS_LABEL * title, LABEL_H * title,
           0, r.lx / (float)ATLAS_W, r.ly / th,
           (r.lx + ATLAS_LABEL) / (float)ATLAS_W, (r.ly + LABEL_H) / th);
  }
  if (!widget)
    scale *= s.size / 80.;
  quad(x, y, r.w * scale, r.h * scale, angle, r.x / (float)ATLAS_W, r.y / th,
       (r.x + r.w) / (float)ATLAS_W, (r.y + r.h) / th);
  if (is_widget(s.id) && desk.arranging && !held) {
    switch_sheet(false);
    atlas_quad(x - s.w * .5 + 5, y - s.h * .5 + 6, 32, 32, 0, 26, 36, 32, 32);
  }
}
static void highlight_press(void) {
  for (int i = nh - 1; i >= 0; i--) {
    struct Hit h = hits[i];
    if (h.id == pressed && press_x >= h.x && press_x < h.x + h.w &&
        press_y >= h.y && press_y < h.y + h.h) {
      if (pressed >= EDIT && pressed < K_LAST) {
        double pad = W >= 900 ? 6 : 4;
        atlas_quad(h.x + h.w / 2, h.y + h.h / 2, h.w - 2 * pad, h.h - 10, 0,
                   dark_keys() ? 498 : 602, BAR + 4, 96, 96);
      } else {
        double w = MIN(h.w, MAX(86., h.h * 2.25));
        atlas_quad(CLAMP(press_x, h.x + w / 2, h.x + h.w - w / 2),
                   h.y + h.h / 2, w, h.h, 0, 392, BAR + 4, 96, 96);
      }
      break;
    }
  }
}
static void gpu_home(int64_t now) {
  full(gpu.plate);
  int n = MIN(7, page_count), first = CLAMP(desk.sheet - 3, 0, page_count - n);
  double px = desk.arranging || hide_search ? W * .5 : W * .5 - 62;
  double step = MIN(29., (W - 400.) / n);
  double slide = dock_slide(now);
  atlas_quad(W * .5, dock_y() + 50 + slide, 512, 104, 0, 256, 104, 512, 104);
  atlas_quad(W * .5, dock_y() - 31 + slide, ATLAS_W, CHROME_H, 0, 0,
             CHROME_Y + desk.arranging * CHROME_H, ATLAS_W, CHROME_H);
  atlas_quad(px + (desk.position - first - (n - 1) * .5) * step,
             dock_y() - 31 + slide, 14, 14, 0, 80, 45, 14, 14);
  tile_positions(now, gpu_tile);
  switch_sheet(false);
  if (page == HOME && pressed >= 0 && desk.held < 0)
    highlight_press();
  flush_batch(gpu.atlas, true);
}
// A short rounded triangle fan avoids a fragment mask or a full-screen blur.
static void rounded_region(struct texture image, double x, double y, double w,
                           double h, double r, double u, double v, double du,
                           double dv) {
  struct vertex middle = vertex(x + w / 2, y + h / 2, u + du * .5, v + dv * .5),
                first = {0}, last = {0};
  for (int j = 0; j < 4; j++) {
    double cx = j == 0 || j == 3 ? w - r : r, cy = j < 2 ? h - r : r;
    for (int i = 0; i <= 7; i++) {
      double angle = (j + i / 7.) * M_PI_2;
      double dx = cx + r * cos(angle), dy = cy + r * sin(angle);
      struct vertex a =
          vertex(x + dx, y + dy, u + du * dx / w, v + dv * dy / h);
      if (!i && !j)
        first = a;
      else
        triangle(middle, last, a);
      last = a;
    }
  }
  triangle(middle, last, first);
  flush_batch(image, false);
}
static void rounded_texture(struct texture image, double x, double y, double w,
                            double h, double r) {
  rounded_region(image, x, y, w, h, r, 0, 0, 1, 1);
}
static void gpu_card(double extent) {
  rounded_texture(gpu.app, (animation.x - 37) * (1 - extent),
                  (animation.y - 37) * (1 - extent), 74 + (W - 74) * extent,
                  74 + (H - 74) * extent,
                  MIN(18 + extent * 22, (1 - extent) * 180));
}
static void gpu_switch(double t) {
  bool shrink = animation.kind == TO_SWITCHER;
  full(shrink ? gpu.app : gpu.previous);
  struct moving_card box = switch_position(t);
  rounded_texture(shrink ? gpu.previous : gpu.app, box.x, box.y, box.w, box.h,
                  box.radius);
}
static void upload_preview(struct texture *target, cairo_surface_t *source) {
  int w = cairo_image_surface_get_width(source),
      h = cairo_image_surface_get_height(source);
  cairo_surface_t *rgba = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
  cairo_t *cr = cairo_create(rgba);
  cairo_set_source_surface(cr, source, 0, 0);
  cairo_paint(cr);
  cairo_destroy(cr);
  upload(target, rgba);
  cairo_surface_destroy(rgba);
}
static void gpu_panel(double t) {
  int x = animation.left, y = animation.top;
  double k = 1 - ease(t);
  int dx = animation.kind == RISE
               ? 0
               : round((W - x) * k) * (animation.kind == PUSH ? 1 : -1);
  int dy = animation.kind == RISE ? round(H * k) : 0;
  int offset = animation.kind == PUSH  ? x - W
               : animation.kind == POP ? W - x
                                       : 0;
  if (x || y)
    full(gpu.app);
  api.glEnable(GL_SCISSOR_TEST);
  api.glScissor(x, 0, W - x, H - y);
  float cx = (W + x) * .5 + dx, cy = (H + y) * .5 + dy;
  quad(cx + offset, cy - (animation.kind == RISE ? H : 0), W - x, H - y, 0,
       (float)x / W, (float)y / H, 1, 1);
  flush_batch(gpu.previous, false);
  quad(cx, cy, W - x, H - y, 0, (float)x / W, (float)y / H, 1, 1);
  flush_batch(gpu.app, false);
  api.glDisable(GL_SCISSOR_TEST);
}
static int rail_revision;
static void gpu_menu(void) {
  if (!gpu.rail.id || rail_revision != rail.revision) {
    upload(&gpu.rail, rail.image);
    rail_revision = rail.revision;
  }
  int height = H - RAIL_TOP - RAIL_FOOT, base = rail_height();
  int y = RAIL_TOP + selected_position() - settings_offset;
  float h = rail.h, w = rail.w;
  api.glEnable(GL_SCISSOR_TEST);
  api.glScissor(RAIL_LEFT, RAIL_FOOT, rail.w, height);
  int contents = MIN(height, base - settings_offset);
  if (contents > 0)
    quad(RAIL_LEFT + w / 2, RAIL_TOP + contents * .5, w, contents, 0, 0,
         settings_offset / h, 1, (settings_offset + contents) / h);
  if (y + 52 > RAIL_TOP && y < H - RAIL_FOOT)
    quad(RAIL_LEFT + w / 2, y + 26, w, 52, 0, 0, (base + 2) / h, 1,
         (base + 54) / h);
  if (sidebar_bottom())
    quad(RAIL_LEFT + w - 3.5, thumb_top() + rail_thumb() * .5, 3, rail_thumb(),
         0, (w - 5) / w, (base + 58) / h, (w - 2) / w, (base + 178) / h);
  flush_batch(gpu.rail, true);
  api.glDisable(GL_SCISSOR_TEST);
}
// The controls are an ARGB overlay. A live frame replaces only the
// 640x480 texture. Rotation, mirroring, crop and zoom are UV/vertex math.
static bool video_view(void) {
  return !panel && !edit && !clock_app.ringing && H >= 680 &&
         (((page == CAMERA || page == MAGNIFIER) && cam.active &&
           cam.dev.frames) ||
          (page == PHOTOS && photos.image && photos.index >= 0));
}
// One 60 KiB texture, prepared when the user selects Video. Seconds only
// change UV coordinates. No font layout, texture update or driver fence on
// the microphone clock.
static void video_timer(struct view_box area) {
  enum { TW = 192, TH = 80 };
  if (!gpu.timer.id) {
    cairo_surface_t *tile =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, TW, TH);
    if (cairo_surface_status(tile)) {
      cairo_surface_destroy(tile);
      return;
    }
    int n = nh;
    bool fixed = fixed_art;
    fixed_art = true;
    draw_start(tile);
    counter_plate(73, 24);
    for (int i = 0; i < 11; ++i)
      txt(i * 16 + 8, 65, 19, 660, WHITE, C, 16, i == 10 ? ":" : fmt("%d", i));
    draw_end();
    nh = n;
    fixed_art = fixed;
    upload(&gpu.timer, tile);
    cairo_surface_destroy(tile);
  }
  if (!recording_clip())
    return;
  int seconds = g_atomic_int_get(&movie->frames) / movie_rate(movie->fast);
  int digits[] = {0, seconds / 60, 10, seconds % 60 / 10, seconds % 10};
  int offset[] = {-22, -10, 0, 10, 22};
  int cx = area.x + area.w / 2, cy = area.y + 39;
  quad(cx, cy, 144, 46, 0, 1.f / TW, 1.f / TH, 145.f / TW, 47.f / TH);
  for (int i = 0; i < 5; ++i) {
    float left = digits[i] * 16;
    quad(cx + 16 + offset[i], cy, 16, 28, 0, left / TW, 51.f / TH,
         (left + 16) / TW, 79.f / TH);
  }
  flush_batch(gpu.timer, true);
}
// Update only the small lens control during a pinch. Sensor uploads follow
// the frame clock and never wait on font layout for a full camera screen.
static void gpu_zoom_badge(void) {
  bool tall = H > W, mag = page == MAGNIFIER;
  int w = mag ? 64 : tall ? 174 : 58, h = mag ? 60 : tall ? 58 : 174;
  int value = (int)round(10 * exp2(cam.zoom)) + 100 * tall + 200 * mag;
  if (!gpu.lens_zoom.id || gpu.zoom_stamp != value) {
    cairo_surface_t *image =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(image)) {
      cairo_surface_destroy(image);
      return;
    }
    int saved = nh;
    bool prev = fixed_art;
    fixed_art = true;
    draw_start(image);
    zoom_badge(w / 2, h / 2, tall);
    draw_end();
    fixed_art = prev;
    nh = saved;
    upload(&gpu.lens_zoom, image);
    cairo_surface_destroy(image);
    gpu.zoom_stamp = value;
  }
  quad(tall ? W * .5 : W - 190, tall ? H - 220 : H * .5, w, h, 0, 0, 0, 1, 1);
  flush_batch(gpu.lens_zoom, true);
}
static void gpu_video(void) {
  bool lens = page != PHOTOS;
  cairo_surface_t *image = lens ? cam.dev.buf : photos.image;
  struct view_box area = lens_area();
  int r = lens ? lens_rotation() : photos.turn;
  bool flip = lens && cam.lens;
  float sw = cairo_image_surface_get_width(image),
        sh = cairo_image_surface_get_height(image);
  float zoom =
      (lens ? exp2(cam.zoom) : photos.zoom) *
      (lens ? MAX(area.w / (r % 2 ? sh : sw), area.h / (r % 2 ? sw : sh))
            : MIN(area.w / (r % 2 ? sh : sw), area.h / (r % 2 ? sw : sh)));
  if (media_frame || !gpu.video.id)
    upload(&gpu.video, image);
  float u = flip && !(r % 2), v = flip && r % 2;
  quad(area.x + area.w * .5 + (lens ? 0 : photos.pan_x),
       area.y + area.h * .5 + (lens ? 0 : photos.pan_y), sw * zoom, sh * zoom,
       r * M_PI_2, u, v, 1 - u, 1 - v);
  flush_batch(gpu.video, false);
  quad(W * .5, H * .5, W, H, 0, 0, 0, 1, 1);
  flush_batch(gpu.app, true);
  if (lens)
    gpu_zoom_badge();
  if (lens && cam.video)
    video_timer(area);
}
static void upload_view(void) {
  bool layer = video_view() && !animation.kind && !entering;
  if (layer && !gpu.media)
    media_frame = true;
  gpu.media = media_layer = layer;
  cairo_surface_t *view = cairo_image_surface_create(
      media_layer ? CAIRO_FORMAT_ARGB32 : CAIRO_FORMAT_RGB24, W, H);
  selection.split = true;
  draw(view);
  selection.split = false;
  media_layer = false;
  upload(&gpu.app, view);
  cairo_surface_destroy(view);
}
// Keep the app texture between input frames. Pack small, contiguous
// rectangles because ES 2 has no guaranteed unpack-row-length support.
static void gpu_ink(void) {
  enum { CHUNK = 64 };
  uint32_t data[CHUNK * CHUNK];
  cairo_surface_flush(board.sheet);
  int stride = cairo_image_surface_get_stride(board.sheet);
  const uint8_t *pixels = cairo_image_surface_get_data(board.sheet);
  api.glBindTexture(GL_TEXTURE_2D, gpu.app.id);
  // Never upload the blank space between distant fingertips.
  for (int i = 0; i < TOUCH_LIMIT; ++i) {
    struct ink_box p = board.patches[i];
    for (int y = p.top; y < p.bottom; y += CHUNK) {
      int h = MIN(CHUNK, p.bottom - y);
      for (int x = p.left; x < p.right; x += CHUNK) {
        int w = MIN(CHUNK, p.right - x);
        for (int j = 0; j < h; j++)
          memcpy(data + j * w, pixels + (y + j) * stride + 4 * x, w * 4);
        api.glTexSubImage2D(GL_TEXTURE_2D, 0, sheet_left() + x, sheet_top() + y,
                            w, h, GL_RGBA, GL_UNSIGNED_BYTE, data);
      }
    }
  }
}
#include "gpu-switcher.h"
#include "gpu-list.h"
#include "gpu-text.h"
static bool gpu_render(int64_t now) {
  enum transition kind = choose_transition(current_scene());
  bool media_source = gpu.media;
  bool grid = page == SWITCHER && !panel && H >= 680 && !clock_app.ringing &&
              !tasks.confirm && !(*notice && ms() < toast_until);
  bool glide = grid && task_moving() && !kind && !entering && gpu.app.id;
  if (!grid)
    drop_task_grid();
  bool home = page == HOME && H >= 680 && !edit;
  if (board.damage) {
    if (ink_ready() && !animation.kind && !kind && !entering && gpu.app.id)
      gpu_ink();
    else
      dirty = true;
  }
  bool video = video_view();
  if (!video || page == PHOTOS)
    drop_texture(&gpu.lens_zoom);
  if (!video || !cam.video || page != CAMERA)
    drop_texture(&gpu.timer);
  if (!video) {
    if (gpu.media) {
      dirty = true;
      gpu.media = false;
    }
    drop_texture(&gpu.video);
    media_frame = false;
  } else if (!gpu.media && !animation.kind && !kind)
    dirty = true;
  bool menu = page == SETTINGS && !edit && H >= 680 && !clock_app.ringing;
  bool moving_menu =
      menu && !kind && !entering && rail.only && rail.image && gpu.app.id;
  bool scroll = lists.only && collection.offset &&
                lists.focus.offset == collection.offset &&
                (lists.physics.drag || lists.physics.coast) && !kind &&
                !entering && !animation.kind && gpu.app.id &&
                !clock_app.ringing && key_focus < 0 &&
                !(*notice && ms() < toast_until) && gpu_list_ready(true);
  bool decorate = selection.only && !kind && !entering && !animation.kind &&
                  gpu.app.id && !clock_app.ringing && !panel && !home && !video;
  selection.only = false;
  lists.only = false;
  rail.only = false;
  if (!menu)
    drop_texture(&gpu.rail);
  bool overlay = home && (clock_app.ringing || desk.gallery || inside.id ||
                          key_focus >= 0 || (*notice && ms() < toast_until));
  // A tap highlights the cached view. Don't lay out the same app twice
  // before the user releases the button.
  bool press = pressed >= 0 && !menu_choice(pressed) && pressed != VOL_SLIDER &&
               pressed != TOUCH && pressed != STROKE && pressed != BRIGHT &&
               !entering && !home && !kind && !video && gpu.app.id &&
               gpu.atlas.id;
  bool keep_fold = animation.kind == TO_SWITCHER && page == SWITCHER &&
                   !tasks.dragging && !tasks.confirm && kind == STILL;
  if ((dirty && !keep_fold) || entering || kind != STILL) {
    if (animation.kind)
      stop_transition();
    drop_texture(&gpu.previous);
    if (kind != STILL) {
      prepare_transition(kind);
      if (kind == TO_SWITCHER &&
          (flight.external || !gpu.app.id || media_source)) {
        upload_preview(&gpu.previous, flight_image());
      } else if (kind == PUSH || kind == POP || kind == RISE ||
                 kind == TO_SWITCHER || kind == FROM_SWITCHER) {
        gpu.previous = gpu.app;
        gpu.app = (struct texture){0};
      }
    }
    if (home)
      prepare_home();
    if (animation.reveal && reveal_preview()) {
      upload_preview(&gpu.app, reveal_preview());
      flight.reveal = false;
      dirty = false;
    } else if (glide || scroll || decorate) {
      dirty = false;
    } else if (moving_menu) {
      retarget_rail();
      dirty = false;
    } else if (press)
      dirty = false;
    else if (!home || overlay) {
      upload_view();
      gpu_list_ready(false);
    } else
      drop_list_textures();
    now = ms();
    if (kind == TO_SWITCHER)
      flight.fold = false;
    if (entering && !reduce && H >= 680 && kind == STILL) {
      if (home)
        desk.entrance = now;
      else {
        animation.kind = RESUME_VIEW;
        animation.start = now;
        animation.duration = 220;
      }
    }
    entering = false;
    if (kind)
      animation.start = now;
    visible = current_scene();
  }
  home_advance(now);
  double t =
      animation.kind
          ? CLAMP((now - animation.start) / (double)animation.duration, 0., 1.)
          : 1;
  if (animation.kind && t >= 1) {
    finish_transition();
    drop_texture(&gpu.previous);
    if (video && !gpu.media)
      upload_view();
  }
  api.glClear(GL_COLOR_BUFFER_BIT);
  if (animation.kind == TO_SWITCHER || animation.kind == FROM_SWITCHER) {
    gpu_switch(t);
    if (grid && animation.kind == TO_SWITCHER && tasks.total)
      gpu_task_grid(false);
  } else if (animation.kind == OPEN_CARD || animation.kind == CLOSE_CARD) {
    bool open = animation.kind == OPEN_CARD;
    gpu_home(now);
    double u = open ? t : 1 - t;
    gpu_card(1 - pow(1 - u, 2.45));
  } else if (animation.kind == RESUME_VIEW) {
    double scale = 1 + .065 * (1 - ease(t));
    quad(W * .5, H * .5, W * scale, H * scale, 0, 0, 0, 1, 1);
    flush_batch(gpu.app, false);
  } else if (animation.kind)
    gpu_panel(t);
  else if (home && !overlay) {
    gpu_home(now);
    drop_texture(&gpu.app);
    discard(&cache.plate);
    discard_art();
  } else if (glide) {
    gpu_task_grid(true);
  } else if (video && gpu.media) {
    gpu_video();
  } else {
    full(gpu.app);
    if (scroll)
      gpu_list_draw();
    if (!clock_app.ringing)
      gpu_text_draw();
    if (menu && rail.image && key_focus < 0)
      gpu_menu();
    if (press) {
      highlight_press();
      flush_batch(gpu.atlas, true);
    }
  }
  if (!text_current() && ink_text.atlas.id)
    drop_text_textures();
  if (animation.kind && !home && !grid)
    warm_list();
  if (api.glGetError() != GL_NO_ERROR)
    return false;
  bool animated = animation.kind || home_moving() ||
                  selection.view.magnifying || rail.physics.coast ||
                  tasks.coast || tasks.dragging || pm.physics.coast ||
                  pm.physics.drag || lists.physics.coast || lists.physics.drag;
  if ((page == SKETCH && pressed == TOUCH) || board.down || animated ||
      media_transform || rail.physics.drag || desk.swipe ||
      (desk.tracking && desk.moved)) {
    pending_frame = wl_surface_frame(surface);
    wl_callback_add_listener(pending_frame, &on_frame, NULL);
  }
  if (!api.eglSwapBuffers(gpu.dpy, gpu.win))
    return false;
  next_wiggle = desk.arranging && !desk.tracking && !desk.settle && !desk.drop
                    ? now + 32
                    : 0;
  media_frame = media_transform = false;
  board.damage = false;
  preview_commit(animated);
  return true;
}
static bool gpu_paint(int64_t now) {
  if (gpu.disabled)
    return false;
  if (connect_gpu() && gpu_render(now))
    return true;
  fprintf(stderr, "Vela motion: using the shared memory renderer\n");
  motion_renderer[0] = 0;
  gpu.disabled = true;
  reset_motion();
  return false;
}
#else
static bool gpu_paint(int64_t now) { return false; }
static void gpu_suspend(void) {}
#endif
