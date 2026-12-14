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
  struct texture plate, atlas, app, previous;
  struct vertex triangles[384];
  int vertices, mask, day, minute, capacity;
  bool dim, dark, charging, atlas_dark;
} gpu;

static void drop_texture(struct texture *t) {
  if (t->id)
    api.glDeleteTextures(1, &t->id);
  *t = (struct texture){0};
}
static void gpu_suspend(void) {
  if (!gpu.win)
    return;
  drop_texture(&gpu.plate);
  drop_texture(&gpu.atlas);
  drop_texture(&gpu.app);
  drop_texture(&gpu.previous);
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
// One premultiplied atlas for all icons, labels and chrome. Every tile on
// both pages, including its shadow and text, fits in one draw call.
enum {
  CELL = 144,
  ROW = 128,
  ATLAS_W = 5 * CELL,
  ATLAS_H = 4 * ROW + 104,
  BAR = 4 * ROW
};
static int cells[COUNT(names)];
static void create_atlas(void) {
  cairo_surface_t *sheet =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, ATLAS_W, ATLAS_H);
  draw_start(sheet);
  for (int i = 0; i < slot_count; i++) {
    int id = slots[i].id;
    cells[id] = i;
    int x = i % 5 * CELL + 72, y = i / 5 * ROW;
    icon(id, x, y + 48, 80);
    for (int j = -1; j <= 1; j++)
      txt(x + j, y + 113, 15, 610, 0x151332, C, 138, names[id]);
    txt(x, y + 112, 15, 610, WHITE, C, 138, names[id]);
  }
  int sy = BAR + 26;
  glass(3, sy - 19, 127, 38, 19, .39);
  ring(35, sy - 1, 6, 2, 1, WHITE, 1);
  line(39, sy + 3, 44, sy + 8, 2, WHITE, 1);
  txt(78, sy, 16, 580, WHITE, C, 90, "Search");
  box(3, sy + 32, 127, 40, 20, WHITE, 1);
  txt(66, sy + 52, 16, 620, BLUE, C, 115, "Done");
  box(143, BAR + 4, 96, 96, 26, WHITE, .46);
  box(247, BAR + 4, 96, 96, 26, 0x0c0e31, .34);
  box(352, BAR + 6, 18, 8, 4, WHITE, 1);
  dot(362, BAR + 33, 4, WHITE, .46);
  // Feather the contact around the fingertip. The old stretched tile
  // resembled a second rectangular button on top of each item.
  cairo_pattern_t *halo =
      cairo_pattern_create_radial(440, BAR + 52, 0, 440, BAR + 52, 48);
  Color feedback = dark ? 0xe3eeff : 0x101c41;
  stop(halo, 0, feedback, .19);
  stop(halo, .68, feedback, .095);
  stop(halo, 1, feedback, 0);
  cairo_set_source(g, halo);
  cairo_rectangle(g, 392, BAR + 4, 96, 96);
  cairo_fill(g);
  cairo_pattern_destroy(halo);
  box(498, BAR + 4, 96, 96, 12, 0xfdfdfe, .25);
  box(602, BAR + 4, 96, 96, 12, 0x0d1830, .145);
  draw_end();
  upload(&gpu.atlas, sheet);
  cairo_surface_destroy(sheet);
}
static void prepare_home(void) {
  arrange_apps();
  place_tiles();
  int minute = tm.tm_hour * 60 + tm.tm_min;
  bool clock_change = gpu.minute != minute || gpu.day != tm.tm_yday;
  if (!gpu.plate.id || clock_change || dark != gpu.dark || dim != gpu.dim ||
      capacity != gpu.capacity || charging != gpu.charging) {
    cairo_surface_t *metrics =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
    draw_start(metrics);
    init_home();
    draw_end();
    cairo_surface_destroy(metrics);
    upload(&gpu.plate, cache.plate);
    discard(&cache.plate);
    gpu.dim = dim;
    gpu.dark = dark;
    gpu.capacity = capacity;
    gpu.charging = charging;
  }
  if (!gpu.atlas.id || gpu.atlas_dark != dark || apps_mask != gpu.mask ||
      clock_change) {
    create_atlas();
    gpu.atlas_dark = dark;
    gpu.day = tm.tm_yday;
    gpu.minute = minute;
    gpu.mask = apps_mask;
  }
  memcpy(hits, cache.widgets, sizeof cache.widgets);
  nh = COUNT(cache.widgets);
  int x = W / 2, sy = dock_y() - 49;
  hit(PAGE_ONE, x - 117, sy - 23, 47, 46);
  hit(PAGE_TWO, x - 70, sy - 23, 47, 46);
  hit(desk.arranging ? FINISH_EDIT : SEARCH, x - 10, sy - 24, 127, 48);
  register_slots();
  dirty = refreshing = false;
}
static void atlas_quad(double x, double y, double w, double h, double angle,
                       int u, int v, int sw, int sh) {
  quad(x, y, w, h, angle, u / (float)ATLAS_W, v / (float)ATLAS_H,
       (u + sw) / (float)ATLAS_W, (v + sh) / (float)ATLAS_H);
}
static void gpu_tile(int i, double x, double y, double angle, double scale,
                     bool held) {
  struct slot s = slots[i];
  int cell = cells[s.id], u = cell % 5 * CELL, v = cell / 5 * ROW;
  if (held || i == desk.target) {
    double a = held ? s.size * 1.14 + 4 : s.size + 14;
    atlas_quad(x, y + (held ? 8 : 0), a, a, 0, held ? 247 : 143, BAR + 4, 96,
               96);
  }
  if (i >= DOCK && !held)
    atlas_quad(x, y + s.size / 2 + 19, 144, 32, 0, u, v + 96, 144, 32);
  double a = s.size * 1.2 * scale;
  atlas_quad(x, y, a, a, angle, u + 24, v, 96, 96);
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
  int x = W / 2, sy = dock_y() - 49;
  atlas_quad(x - 91, sy, 14, 14, 0, 355, BAR + 26, 14, 14);
  atlas_quad(x - 49, sy, 14, 14, 0, 355, BAR + 26, 14, 14);
  atlas_quad(x - 91 + 42 * CLAMP(desk.position, 0., 1.), sy, 24, 16, 0, 349,
             BAR + 2, 24, 16);
  atlas_quad(x + 54, sy, 132, 52, 0, 0, BAR + (desk.arranging ? 52 : 0), 132,
             52);
  tile_positions(now, gpu_tile);
  if (page == HOME && pressed >= 0 && desk.held < 0)
    highlight_press();
  flush_batch(gpu.atlas, true);
}
// A short rounded triangle fan avoids a fragment mask or a full-screen blur.
static void gpu_card(double extent) {
  double w = 74 + (W - 74) * extent, h = 74 + (H - 74) * extent;
  double x = (animation.x - 37) * (1 - extent),
         y = (animation.y - 37) * (1 - extent);
  double r = MIN(18 + extent * 22, (1 - extent) * 180);
  struct vertex middle = vertex(x + w / 2, y + h / 2, .5, .5), first = {0},
                last = {0};
  for (int j = 0; j < 4; j++) {
    double cx = j == 0 || j == 3 ? w - r : r, cy = j < 2 ? h - r : r;
    for (int i = 0; i <= 7; i++) {
      double angle = (j + i / 7.) * M_PI_2;
      double dx = cx + r * cos(angle), dy = cy + r * sin(angle);
      struct vertex a = vertex(x + dx, y + dy, dx / w, dy / h);
      if (!i && !j)
        first = a;
      else
        triangle(middle, last, a);
      last = a;
    }
  }
  triangle(middle, last, first);
  flush_batch(gpu.app, false);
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
static void upload_view(void) {
  cairo_surface_t *view = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(view);
  upload(&gpu.app, view);
  cairo_surface_destroy(view);
}
static bool gpu_render(int64_t now) {
  enum transition kind = choose_transition(current_scene());
  bool home = page == HOME && H >= 680 && !edit;
  bool overlay = home && (key_focus >= 0 || (*notice && ms() < toast_until));
  // A tap highlights the cached view. Don't lay out the same app twice
  // before the user releases the button.
  bool press = pressed >= 0 && pressed != TOUCH && pressed != BRIGHT &&
               !entering && !home && !kind && gpu.app.id && gpu.atlas.id;
  if (dirty || entering || kind != STILL) {
    if (animation.kind)
      stop_transition();
    drop_texture(&gpu.previous);
    if (kind != STILL) {
      prepare_transition(kind);
      if (kind == PUSH || kind == POP || kind == RISE) {
        gpu.previous = gpu.app;
        gpu.app = (struct texture){0};
      }
    }
    if (home)
      prepare_home();
    if (press)
      dirty = false;
    else if (!home || overlay)
      upload_view();
    now = ms();
    if (entering && !reduce && H >= 680) {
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
    stop_transition();
    drop_texture(&gpu.previous);
  }
  api.glClear(GL_COLOR_BUFFER_BIT);
  if (animation.kind == OPEN_CARD || animation.kind == CLOSE_CARD) {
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
  } else {
    full(gpu.app);
    if (press) {
      highlight_press();
      flush_batch(gpu.atlas, true);
    }
  }
  if (api.glGetError() != GL_NO_ERROR)
    return false;
  bool animated = animation.kind || home_moving();
  if (animated || desk.swipe || (desk.tracking && desk.moved)) {
    pending_frame = wl_surface_frame(surface);
    wl_callback_add_listener(pending_frame, &on_frame, NULL);
  }
  if (!api.eglSwapBuffers(gpu.dpy, gpu.win))
    return false;
  next_wiggle = desk.arranging && !desk.tracking && !desk.settle && !desk.drop
                    ? now + 32
                    : 0;
  preview_commit(animated);
  return true;
}
static bool gpu_paint(int64_t now) {
  if (gpu.disabled)
    return false;
  if (connect_gpu() && gpu_render(now))
    return true;
  fprintf(stderr, "Vela motion: using the shared memory renderer\n");
  gpu.disabled = true;
  reset_motion();
  return false;
}
#else
static bool gpu_paint(int64_t now) { return false; }
static void gpu_suspend(void) {}
#endif
