// SPDX-License-Identifier: GPL-2.0-or-later
// Scroll without repainting the entire GTK document. The compositor owns
// at most five immutable, half-height strips for the visible tab. The tab
// itself still owns input, page layout, accessibility and navigation.
#include "vela-viewporter.c"
#include "vela-viewporter.h"
#include <gdk/gdkwayland.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <wayland-client.h>

enum { LITE_STRIPS = 5 };
struct lite_strip {
  struct wl_surface *surface;
  struct wl_subsurface *role;
  struct wp_viewport *view;
  struct wl_buffer *buffer;
  int row;
  bool visible;
};
struct lite_view {
  struct gui_window *gw;
  GtkWidget *widget;
  struct wl_surface *parent;
  int x, y, w, h, stride, content, scroll_x;
  bool active, valid, finishing, stale;
  double offset;
  guint prepare, expiry;
  struct lite_strip strip[LITE_STRIPS], matte;
};
static struct {
  struct wl_display *display;
  struct wl_compositor *compositor;
  struct wl_shm *shm;
  struct wl_subcompositor *sub;
  struct wp_viewporter *viewporter;
  bool timing;
} lite_wl;
static void lite_global(void *unused, struct wl_registry *registry,
                        uint32_t name, const char *interface,
                        uint32_t version) {
  if (!strcmp(interface, "wl_shm") && !lite_wl.shm)
    lite_wl.shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
  if (!strcmp(interface, "wl_subcompositor") && !lite_wl.sub)
    lite_wl.sub =
        wl_registry_bind(registry, name, &wl_subcompositor_interface, 1);
  if (!strcmp(interface, "wp_viewporter") && !lite_wl.viewporter)
    lite_wl.viewporter =
        wl_registry_bind(registry, name, &wp_viewporter_interface, 1);
}
static void lite_removed(void *unused, struct wl_registry *registry,
                         uint32_t name) {}
static void lite_wl_init(void) {
  GdkDisplay *d = gdk_display_get_default();
  if (lite_wl.display || !GDK_IS_WAYLAND_DISPLAY(d) ||
      g_getenv("VELA_LITE_SOFTWARE"))
    return;
  lite_wl.timing = !!g_getenv("VELA_LITE_MEASURE");
  lite_wl.display = gdk_wayland_display_get_wl_display(d);
  lite_wl.compositor = gdk_wayland_display_get_wl_compositor(d);
  static const struct wl_registry_listener cb = {lite_global, lite_removed};
  struct wl_registry *registry = wl_display_get_registry(lite_wl.display);
  wl_registry_add_listener(registry, &cb, NULL);
  wl_display_flush(lite_wl.display);
}
static void lite_clear_strip(struct lite_strip *s) {
  if (s->view)
    wp_viewport_destroy(s->view);
  if (s->role)
    wl_subsurface_destroy(s->role);
  if (s->surface)
    wl_surface_destroy(s->surface);
  if (s->buffer)
    wl_buffer_destroy(s->buffer);
  *s = (struct lite_strip){0};
}
static void lite_drop_view(struct lite_view *v) {
  if (v->prepare)
    g_source_remove(v->prepare);
  if (v->expiry)
    g_source_remove(v->expiry);
  for (int k = 0; k < LITE_STRIPS; k++)
    lite_clear_strip(v->strip + k);
  lite_clear_strip(&v->matte);
  v->valid = v->active = v->finishing = v->stale = false;
  v->prepare = v->expiry = 0;
  v->parent = NULL;
}
static void lite_view_destroy(gpointer data) {
  struct lite_view *v = data;
  lite_drop_view(v);
  g_free(v);
}
static void lite_view_hide(GtkWidget *widget, gpointer data) {
  lite_drop_view(data);
}
static gboolean lite_expire(gpointer data) {
  struct lite_view *v = data;
  v->expiry = 0;
  if (!v->active)
    lite_drop_view(v);
  return G_SOURCE_REMOVE;
}
static bool lite_geometry(struct lite_view *v) {
  GtkWidget *w = v->widget, *top = gtk_widget_get_toplevel(w);
  if (!lite_wl.sub || !lite_wl.shm || !lite_wl.viewporter ||
      !GTK_IS_WINDOW(top) || !gtk_widget_get_mapped(w) ||
      !gtk_window_is_active(GTK_WINDOW(top)) ||
      gtk_widget_get_scale_factor(w) != 1 ||
      !browser_window_has_content(v->gw->bw) ||
      !browser_window_redraw_ready(v->gw->bw))
    return false;
  GdkWindow *window = gtk_widget_get_window(top);
  if (!window || !GDK_IS_WAYLAND_WINDOW(window))
    return false;
  int x = 0, y = 0, width = gtk_widget_get_allocated_width(w),
      height = gtk_widget_get_allocated_height(w);
  if (width < 200 || height < 160 || width > 1080 || height > 1100 ||
      !gtk_widget_translate_coordinates(w, top, 0, 0, &x, &y))
    return false;
  GtkAdjustment *a = nsgtk_layout_get_vadjustment(v->gw->layout);
  GtkAdjustment *b = nsgtk_layout_get_hadjustment(v->gw->layout);
  double extent = gtk_adjustment_get_upper(a);
  if (!isfinite(extent) || extent <= height || extent > 16777216)
    return false;
  struct wl_surface *parent = gdk_wayland_window_get_wl_surface(window);
  if (!parent)
    return false;
  int sx = round(gtk_adjustment_get_value(b));
  if (v->valid &&
      (v->w != width || v->h != height || v->x != x || v->y != y ||
       v->content != (int)extent || v->parent != parent || v->scroll_x != sx))
    lite_drop_view(v);
  v->w = width;
  v->h = height;
  v->x = x;
  v->y = y;
  v->parent = parent;
  v->content = (int)extent;
  v->scroll_x = sx;
  v->stride = (height + 1) / 2;
  if (!v->active)
    v->offset = gtk_adjustment_get_value(a);
  v->valid = true;
  return true;
}
// Each shm buffer is immutable once shared. Close the producer fd and
// mapping immediately. No readback, GPU context or renderer process.
static bool lite_render_row(struct lite_view *v, int row) {
  if (row < 0 || row * v->stride >= v->content)
    return false;
  struct lite_strip *s = v->strip + row % LITE_STRIPS;
  if (s->buffer && s->row == row)
    return true;
  gint64 started = lite_wl.timing ? g_get_monotonic_time() : 0;
  int stride = cairo_format_stride_for_width(CAIRO_FORMAT_RGB24, v->w);
  int bytes = stride * v->stride;
  int fd = (int)syscall(SYS_memfd_create, "vela-reading", 1);
  if (fd < 0)
    return false;
  if (ftruncate(fd, bytes)) {
    close(fd);
    return false;
  }
  void *data = mmap(NULL, bytes, PROT_WRITE | PROT_READ, MAP_SHARED, fd, 0);
  if (data == MAP_FAILED) {
    close(fd);
    return false;
  }
  cairo_surface_t *img = cairo_image_surface_create_for_data(
      data, CAIRO_FORMAT_RGB24, v->w, v->stride, stride);
  cairo_t *cr = cairo_create(img);
  cairo_t *save = current_cr;
  current_cr = cr;
  cairo_set_source_rgb(cr, 1, 1, 1);
  cairo_paint(cr);
  struct rect clip = {0, 0, v->w, v->stride};
  struct redraw_context ctx = {
      .interactive = true, .background_images = true, .plot = &nsgtk_plotters};
  bool ok = browser_window_redraw(v->gw->bw, -v->scroll_x, -row * v->stride,
                                  &clip, &ctx);
  current_cr = save;
  ok = ok && !cairo_status(cr);
  cairo_destroy(cr);
  cairo_surface_flush(img);
  cairo_surface_destroy(img);
  munmap(data, bytes);
  if (!ok) {
    close(fd);
    return false;
  }
  struct wl_shm_pool *pool = wl_shm_create_pool(lite_wl.shm, fd, bytes);
  close(fd);
  if (!pool)
    return false;
  struct wl_buffer *buf = wl_shm_pool_create_buffer(
      pool, 0, v->w, v->stride, stride, WL_SHM_FORMAT_XRGB8888);
  wl_shm_pool_destroy(pool);
  if (!buf)
    return false;
  lite_clear_strip(s);
  s->buffer = buf;
  s->row = row;
  if (started)
    fprintf(stderr, "LITE_STRIP %lld\n",
            (long long)(g_get_monotonic_time() - started));
  return true;
}
static gboolean lite_warm(gpointer data);
static void lite_queue_strip(struct lite_view *v, int delay) {
  if (!v->prepare)
    v->prepare =
        g_timeout_add_full(G_PRIORITY_DEFAULT_IDLE, delay, lite_warm, v, NULL);
}
static gboolean lite_warm(gpointer data) {
  struct lite_view *v = data;
  v->prepare = 0;
  if (!lite_geometry(v))
    return G_SOURCE_REMOVE;
  int row = (int)v->offset / v->stride;
  int n = (v->content + v->stride - 1) / v->stride;
  int base = CLAMP(row - 1, 0, MAX(0, n - LITE_STRIPS));
  for (int i = 0; i < LITE_STRIPS && i < n; i++) {
    int next = base + (row - base + i) % MIN(LITE_STRIPS, n);
    struct lite_strip *s = v->strip + next % LITE_STRIPS;
    if (!s->buffer || s->row != next) {
      if (lite_render_row(v, next))
        lite_queue_strip(v, 24);
      break;
    }
  }
  if (!v->active && !v->expiry)
    v->expiry = g_timeout_add(5200, lite_expire, v);
  return G_SOURCE_REMOVE;
}
static gboolean lite_after_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
  struct lite_view *v = data;
  if (v->finishing) {
    // Return to GTK only when its final pixels are ready. A second swipe
    // can reuse all the same strips, even in the reverse direction.
    for (int i = 0; i < LITE_STRIPS; i++) {
      struct lite_strip *s = v->strip + i;
      if (s->visible) {
        s->visible = false;
        wl_surface_attach(s->surface, NULL, 0, 0);
        wl_surface_commit(s->surface);
      }
    }
    if (v->matte.visible) {
      v->matte.visible = false;
      wl_surface_attach(v->matte.surface, NULL, 0, 0);
      wl_surface_commit(v->matte.surface);
    }
    v->active = v->finishing = false;
    if (v->stale)
      lite_drop_view(v);
    else if (!v->expiry)
      v->expiry = g_timeout_add(5200, lite_expire, v);
  }
  if (!v->active && lite_wl.display && !v->valid)
    lite_queue_strip(v, 185);
  return FALSE;
}
static void lite_invalidated(struct gui_window *g) {
  struct lite_view *v = g_object_get_data(G_OBJECT(g->layout), "vela-strips");
  if (!v)
    return;
  if (v->active)
    v->stale = true;
  else
    lite_drop_view(v);
}
static void lite_size(GtkWidget *widget, GtkAllocation *allocation,
                      gpointer data) {
  struct lite_view *v = data;
  if (v->valid && (v->w != allocation->width || v->h != allocation->height))
    lite_drop_view(v);
}
static bool lite_layer(struct lite_view *v, struct lite_strip *s) {
  if (!s->surface) {
    s->surface = wl_compositor_create_surface(lite_wl.compositor);
    if (!s->surface)
      return false;
    s->role =
        wl_subcompositor_get_subsurface(lite_wl.sub, s->surface, v->parent);
    s->view = wp_viewporter_get_viewport(lite_wl.viewporter, s->surface);
    if (!s->role || !s->view)
      return false;
    struct wl_region *empty = wl_compositor_create_region(lite_wl.compositor);
    wl_surface_set_input_region(s->surface, empty);
    wl_region_destroy(empty);
  }
  return true;
}
// A one-pixel layer behind the reduced page masks the old GTK allocation.
// This costs four bytes of image data, even on a full-screen pinch.
static bool lite_backing(struct lite_view *v, bool show) {
  struct lite_strip *s = &v->matte;
  if (show == s->visible)
    return true;
  if (show) {
    if (!s->buffer) {
      int fd = (int)syscall(SYS_memfd_create, "vela-gutter", 1);
      if (fd < 0)
        return false;
      uint32_t pixel =
          !g_strcmp0(g_getenv("VELA_DARK"), "1") ? 0xff141519 : 0xffe5e7ec;
      if (write(fd, &pixel, 4) != 4) {
        close(fd);
        return false;
      }
      struct wl_shm_pool *pool = wl_shm_create_pool(lite_wl.shm, fd, 4);
      close(fd);
      if (!pool)
        return false;
      s->buffer =
          wl_shm_pool_create_buffer(pool, 0, 1, 1, 4, WL_SHM_FORMAT_XRGB8888);
      wl_shm_pool_destroy(pool);
    }
    if (!s->buffer || !lite_layer(v, s))
      return false;
    wl_subsurface_place_above(s->role, v->parent);
    wl_subsurface_set_position(s->role, v->x, v->y);
    wl_surface_attach(s->surface, s->buffer, 0, 0);
    wp_viewport_set_destination(s->view, v->w, v->h);
    wl_surface_damage(s->surface, 0, 0, v->w, v->h);
  } else
    wl_surface_attach(s->surface, NULL, 0, 0);
  wl_surface_commit(s->surface);
  s->visible = show;
  return true;
}
static bool lite_place(struct lite_view *v, struct lite_strip *s, int top,
                       int bottom, int y, int src_x, int src_w, double scale,
                       int height) {
  if (!lite_layer(v, s))
    return false;
  int sy = round((top - y) * scale), ey = round((bottom - y) * scale);
  int draw_width = MIN(v->w, (int)round(src_w * scale));
  if (scale >= 1)
    draw_width = v->w;
  int dx = (v->w - draw_width) / 2;
  int dy = MAX(0, (v->h - (int)round(scale * height)) / 2);
  if (bottom == y + height && height == (int)round(v->h / scale))
    ey = v->h;
  wl_subsurface_set_position(s->role, v->x + dx, v->y + sy + dy);
  if (!s->visible) {
    wl_surface_attach(s->surface, s->buffer, 0, 0);
    wl_surface_damage(s->surface, 0, 0, v->w, v->stride);
  }
  wp_viewport_set_source(s->view, wl_fixed_from_int(src_x),
                         wl_fixed_from_int(top - s->row * v->stride),
                         wl_fixed_from_int(src_w),
                         wl_fixed_from_int(bottom - top));
  wp_viewport_set_destination(s->view, draw_width, MAX(1, ey - sy));
  wl_surface_commit(s->surface);
  s->visible = true;
  return true;
}
static bool lite_pan(struct lite_view *v, double delta, double scale, double ax,
                     double ay) {
  if (!v || v->finishing || (!v->valid && !lite_geometry(v)))
    return false;
  if (v->expiry) {
    g_source_remove(v->expiry);
    v->expiry = 0;
  }
  v->offset = CLAMP(v->offset + delta, 0., v->content - v->h);
  int width = MIN(v->w, (int)round(v->w / scale));
  int height = MIN(v->content, MIN(4 * v->stride, (int)round(v->h / scale)));
  int x = CLAMP((int)round(ax * (1. - 1. / scale)), 0, v->w - width);
  int y = CLAMP((int)round(v->offset + ay * (1. - 1. / scale)), 0,
                v->content - height);
  int first = y / v->stride, last = (y + height - 1) / v->stride;
  for (int i = first; i <= last; i++)
    if (!lite_render_row(v, i))
      return false;
  if (!lite_backing(v, scale < 1))
    return false;
  for (int j = 0; j < LITE_STRIPS; j++) {
    struct lite_strip *s = v->strip + j;
    if (s->buffer && s->row >= first && s->row <= last) {
      int top = MAX(y, s->row * v->stride),
          bottom = MIN(y + height, (s->row + 1) * v->stride);
      if (!lite_place(v, s, top, bottom, y, x, width, scale, height))
        return false;
    } else if (s->visible) {
      s->visible = false;
      wl_surface_attach(s->surface, NULL, 0, 0);
      wl_surface_commit(s->surface);
    }
  }
  wl_surface_commit(v->parent);
  wl_display_flush(lite_wl.display);
  v->active = true;
  if (scale >= 1)
    lite_queue_strip(v, 7);
  return true;
}
static void lite_end_scroll(struct lite_view *v) {
  if (!v || !v->active || v->finishing)
    return;
  v->finishing = true;
  gtk_adjustment_set_value(nsgtk_layout_get_vadjustment(v->gw->layout),
                           round(v->offset));
  gtk_widget_queue_draw(v->widget);
}
static struct lite_view *lite_attach(struct gui_window *g) {
  lite_wl_init();
  GtkWidget *w = GTK_WIDGET(g->layout);
  struct lite_view *v = g_new0(struct lite_view, 1);
  v->gw = g;
  v->widget = w;
  g_object_set_data_full(G_OBJECT(w), "vela-strips", v, lite_view_destroy);
  g_signal_connect_after(w, "draw", G_CALLBACK(lite_after_draw), v);
  g_signal_connect(w, "unmap", G_CALLBACK(lite_view_hide), v);
  g_signal_connect(w, "size-allocate", G_CALLBACK(lite_size), v);
  return v;
}
