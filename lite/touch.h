// SPDX-License-Identifier: GPL-2.0-or-later
// Included in NetSurf's GTK window.c after the ordinary pointer handlers.
// On this frontend the two scrollbars attach directly to GtkLayout. A
// GtkScrolledWindow gesture recognizer therefore never sees the drag.
#include "vela-viewport.h"
#include <math.h>

struct lite_point {
  GdkEventSequence *sequence;
  double x, y;
};
struct lite_touch {
  struct gui_window *window;
  struct lite_view *view;
  gint64 last_pan;
  unsigned samples[2];
  struct lite_point point[10];
  guint tick, count;
  guint32 last, first;
  gint64 frame;
  double x, y, vx, vy, span, pending_x, pending_y, anchor_y, start_x, start_y;
  double zoom, initial, scroll_ratio, anchor_x;
  bool moved, stop, pinch, settle;
};
static void lite_mode(GtkWidget *widget, const char *mode) {
  GtkWidget *top = gtk_widget_get_toplevel(widget);
  if (GTK_IS_WINDOW(top) &&
      g_strcmp0(gtk_window_get_title(GTK_WINDOW(top)), mode))
    gtk_window_set_title(GTK_WINDOW(top), mode);
}
static void lite_scroll(GtkAdjustment *adj, double delta) {
  if (fabs(delta) >= .01)
    gtk_adjustment_set_value(adj, gtk_adjustment_get_value(adj) + delta);
}
static void lite_mark_frame(struct lite_touch *t) {
  if (lite_wl.timing) {
    gint64 drawn = g_get_monotonic_time();
    if (t->last_pan && drawn - t->last_pan < 250000)
      fprintf(stderr, "LITE_FRAME %d %lld\n", t->count,
              (long long)(drawn - t->last_pan));
    t->last_pan = drawn;
  }
}
static gboolean lite_tick(GtkWidget *w, GdkFrameClock *clock, gpointer data) {
  struct lite_touch *t = data;
  struct gui_window *g = t->window;
  gint64 now = gdk_frame_clock_get_frame_time(clock);
  double dt = t->frame ? CLAMP((now - t->frame) / 1000., 1., 46.) : 16.;
  t->frame = now;
  GtkAdjustment *horizontal = nsgtk_layout_get_hadjustment(g->layout);
  GtkAdjustment *vertical = nsgtk_layout_get_vadjustment(g->layout);
  if (t->settle) {
    double y =
        t->scroll_ratio * gtk_adjustment_get_upper(vertical) - t->anchor_y;
    gtk_adjustment_set_value(vertical, y);
    t->settle = false;
  }
  if (t->zoom > 0) {
    double ratio = t->zoom / browser_window_get_scale(g->bw);
    if (t->count >= 2 &&
        lite_pan(t->view, 0, ratio, t->anchor_x, t->anchor_y)) {
      lite_mark_frame(t);
      t->tick = 0;
      t->frame = 0;
      return G_SOURCE_REMOVE;
    }
    lite_end_scroll(t->view);
    double scale = t->zoom;
    t->zoom = 0;
    if (fabs(browser_window_get_scale(g->bw) - scale) > .015) {
      double upper = MAX(1., gtk_adjustment_get_upper(vertical));
      t->scroll_ratio =
          (gtk_adjustment_get_value(vertical) + t->anchor_y) / upper;
      browser_window_set_scale(g->bw, scale, true);
      t->settle = true;
    }
  }
  if (!t->count && t->moved && !t->pinch) {
    double damping = exp(-dt / 240.);
    t->pending_x += t->vx * 240. * (1 - damping);
    t->pending_y += t->vy * 240. * (1 - damping);
    t->vx *= damping;
    t->vy *= damping;
  }
  double old_x = gtk_adjustment_get_value(horizontal);
  double old_y = gtk_adjustment_get_value(vertical);
  bool sliding = false;
  if (t->moved && !t->pinch && !t->settle &&
      gtk_adjustment_get_upper(horizontal) <=
          gtk_adjustment_get_page_size(horizontal) + .5 &&
      (fabs(t->pending_y) > .001 || t->view->active)) {
    sliding = lite_pan(t->view, t->pending_y, 1., 0., 0.);
    if (sliding)
      lite_mark_frame(t);
  }
  if (!sliding) {
    lite_end_scroll(t->view);
    lite_scroll(horizontal, t->pending_x);
    lite_scroll(vertical, t->pending_y);
  }
  t->pending_x = t->pending_y = 0;
  if (!t->count) {
    if (sliding ? t->view->offset <= 0 ||
                      t->view->offset >= t->view->content - t->view->h
                : old_y == gtk_adjustment_get_value(vertical))
      t->vy = 0;
    if (old_x == gtk_adjustment_get_value(horizontal))
      t->vx = 0;
  }
  if (t->settle || (!t->count && hypot(t->vx, t->vy) > .032))
    return G_SOURCE_CONTINUE;
  if (!t->count)
    lite_end_scroll(t->view);
  t->tick = 0;
  t->frame = 0;
  return G_SOURCE_REMOVE;
}
static void lite_schedule(GtkWidget *w, struct lite_touch *t) {
  if (!t->tick)
    t->tick = gtk_widget_add_tick_callback(w, lite_tick, t, NULL);
}
static void lite_centroid(struct lite_touch *t, double *x, double *y,
                          double *span) {
  int count = 0;
  *x = *y = *span = 0;
  for (size_t i = 0; i < G_N_ELEMENTS(t->point); i++) {
    struct lite_point *a = t->point + i;
    if (!a->sequence)
      continue;
    if (count++) {
      *span = hypot(*x - a->x, *y - a->y);
      *x = (*x + a->x) * .5;
      *y = (*y + a->y) * .5;
      break;
    }
    *x = a->x;
    *y = a->y;
  }
}
static void lite_rebase(struct lite_touch *t, guint32 time) {
  lite_centroid(t, &t->x, &t->y, &t->span);
  t->last = time;
  t->initial = t->zoom > 0 ? t->zoom : browser_window_get_scale(t->window->bw);
  t->vx = t->vy = 0;
}
static gboolean lite_finger(GtkWidget *w, GdkEventTouch *e, gpointer data) {
  struct lite_touch *t = data;
  struct lite_point *p = NULL;
  if (e->type == GDK_TOUCH_CANCEL) {
    struct gui_window *window = t->window;
    if (t->tick)
      gtk_widget_remove_tick_callback(w, t->tick);
    lite_end_scroll(t->view);
    *t = (struct lite_touch){.window = window, .view = t->view};
    return TRUE;
  }
  for (size_t i = 0; i < G_N_ELEMENTS(t->point); i++) {
    if (t->point[i].sequence ==
        (e->type == GDK_TOUCH_BEGIN ? NULL : e->sequence)) {
      p = t->point + i;
      break;
    }
  }
  if (!p || !e->sequence)
    return TRUE;
  p->sequence = e->sequence;
  p->x = e->x_root;
  p->y = e->y_root;
  if (e->type == GDK_TOUCH_BEGIN) {
    if (!t->count++) {
      t->stop = t->view->active || (t->tick && hypot(t->vx, t->vy) > .12);
      t->last_pan = 0;
      t->samples[0] = t->samples[1] = 0;
      t->first = e->time;
      t->start_x = p->x;
      t->start_y = p->y;
      t->moved = t->pinch = false;
    } else {
      t->pinch = t->moved = true;
    }
    lite_rebase(t, e->time);
  } else if (e->type == GDK_TOUCH_UPDATE) {
    double x, y, span;
    if (lite_wl.timing && p - t->point < 2)
      t->samples[p - t->point]++;
    lite_centroid(t, &x, &y, &span);
    if (!t->moved && hypot(x - t->start_x, y - t->start_y) < 7.)
      return TRUE;
    t->moved = true;
    if (t->count >= 2) {
      if (t->span > 15 && span > 15) {
        gint ox = 0, oy = 0;
        gtk_widget_translate_coordinates(w, gtk_widget_get_toplevel(w), 0, 0,
                                         &ox, &oy);
        t->anchor_y = CLAMP(y - oy, 0, gtk_widget_get_allocated_height(w));
        t->anchor_x = CLAMP(x - ox, 0, gtk_widget_get_allocated_width(w));
        t->zoom = CLAMP(t->initial * span / t->span, .65, 3.5);
      }
    } else {
      double dx = t->x - x, dy = t->y - y;
      double dt = CLAMP(e->time - t->last, 4, 100);
      double weight = 1 - exp(-dt / 25.);
      t->vx += (CLAMP(dx / dt, -4., 4.) - t->vx) * weight;
      t->vy += (CLAMP(dy / dt, -4., 4.) - t->vy) * weight;
      t->pending_x += dx;
      t->pending_y += dy;
    }
    t->last = e->time;
    t->x = x;
    t->y = y;
    lite_schedule(w, t);
  } else if (e->type == GDK_TOUCH_END) {
    p->sequence = NULL;
    if (--t->count) {
      if (t->count == 1 && t->zoom > 0) {
        if (lite_wl.timing)
          fprintf(stderr, "LITE_CONTACTS %u %u\n", t->samples[0],
                  t->samples[1]);
        lite_schedule(w, t);
      }
      lite_rebase(t, e->time);
    } else if (t->moved) {
      if (t->pinch || e->time - t->last > 75)
        t->vx = t->vy = 0;
      lite_schedule(w, t);
    } else if (t->stop) {
      lite_end_scroll(t->view);
    } else {
      GdkEventButton click = {0};
      click.type = GDK_BUTTON_PRESS;
      click.button = e->time - t->first >= 550 ? 3 : 1;
      click.x = e->x;
      click.y = e->y;
      click.x_root = e->x_root;
      click.y_root = e->y_root;
      click.window = e->window;
      click.time = e->time;
      click.state = e->state;
      nsgtk_window_button_press_event(w, &click, t->window);
      if (click.button == 1) {
        click.type = GDK_BUTTON_RELEASE;
        nsgtk_window_button_release_event(w, &click, t->window);
      }
    }
  }
  return TRUE;
}
// Optional local frame timings. No URLs, contents, coordinates or key data.
static gboolean lite_measure(GtkWidget *widget, cairo_t *cr, gpointer data) {
  static gint64 last;
  gint64 now = g_get_monotonic_time();
  struct lite_touch *t = data;
  if (t->count || t->tick) {
    if (last && now - last < 250000)
      fprintf(stderr, "LITE_FRAME %d %lld\n", t->count,
              (long long)(now - last));
    last = now;
  } else
    last = 0;
  return FALSE;
}
static void lite_mapped(GtkWidget *widget, gpointer data) {
  GdkWindow *surface = gtk_widget_get_window(widget);
  GdkWindow *inner = gtk_layout_get_bin_window(GTK_LAYOUT(widget));
  if (surface)
    gdk_window_set_event_compression(surface, FALSE);
  if (inner)
    gdk_window_set_event_compression(inner, FALSE);
}
static void lite_install(struct gui_window *g) {
  struct lite_touch *t = g_new0(struct lite_touch, 1);
  GtkWidget *layout = GTK_WIDGET(g->layout);
  t->window = g;
  t->view = lite_attach(g);
  g_signal_connect(layout, "map", G_CALLBACK(lite_mapped), NULL);
  g_object_set_data_full(G_OBJECT(layout), "vela-contacts", t, g_free);
  gtk_widget_add_events(layout, GDK_TOUCH_MASK);
  if (g_getenv("VELA_LITE_MEASURE"))
    g_signal_connect_after(layout, "draw", G_CALLBACK(lite_measure), t);
  g_signal_connect(layout, "touch-event", G_CALLBACK(lite_finger), t);
}
