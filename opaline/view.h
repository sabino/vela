// SPDX-License-Identifier: GPL-3.0-only
// All layout works in points relative to the current Vela work area.
static void color(Color c, double a) {
  cairo_set_source_rgba(ui.c, (c >> 16 & 255) / 255., (c >> 8 & 255) / 255.,
                        (c & 255) / 255., a);
}
static void path(double x, double y, double w, double h, double r) {
  cairo_t *g = ui.c;
  r = CLAMP(r, 0., MIN(w, h) * .5);
  cairo_new_sub_path(g);
  cairo_arc(g, x + w - r, y + r, r, -M_PI_2, 0);
  cairo_arc(g, x + w - r, y + h - r, r, 0, M_PI_2);
  cairo_arc(g, x + r, y + h - r, r, M_PI_2, M_PI);
  cairo_arc(g, x + r, y + r, r, M_PI, M_PI * 1.5);
  cairo_close_path(g);
}
static void box(double x, double y, double w, double h, double r, Color c,
                double alpha) {
  if (w <= 0 || h <= 0)
    return;
  path(x, y, w, h, r);
  color(c, alpha);
  cairo_fill(ui.c);
}
static void disc(double x, double y, double r, Color c, double a) {
  cairo_arc(ui.c, x, y, r, 0, 2 * M_PI);
  color(c, a);
  cairo_fill(ui.c);
}
static void stroke(Color c, double width) {
  color(c, 1);
  cairo_set_line_width(ui.c, width);
  cairo_stroke(ui.c);
}
static void segment(double x, double y, double xx, double yy, double w,
                    Color c) {
  cairo_move_to(ui.c, x, y);
  cairo_line_to(ui.c, xx, yy);
  stroke(c, w);
}
static void ring(double x, double y, double r, double w, Color c) {
  cairo_arc(ui.c, x, y, r, 0, 2 * M_PI);
  stroke(c, w);
}
static void gradient(int x, int y, int w, int h, int r, Color start,
                     Color end) {
  cairo_pattern_t *p = cairo_pattern_create_linear(x, y, x + w * .35, y + h);
  cairo_pattern_add_color_stop_rgb(p, 0, (start >> 16 & 255) / 255.,
                                   (start >> 8 & 255) / 255.,
                                   (start & 255) / 255.);
  cairo_pattern_add_color_stop_rgb(p, 1, (end >> 16 & 255) / 255.,
                                   (end >> 8 & 255) / 255., (end & 255) / 255.);
  path(x, y, w, h, r);
  cairo_set_source(ui.c, p);
  cairo_fill(ui.c);
  cairo_pattern_destroy(p);
}
static void text_box(int x, int y, int w, int h, int size, int weight, Color c,
                     int align, int lines, const char *s) {
  if (w <= 0 || h <= 0 || !s || !*s)
    return;
  pango_font_description_set_weight(ui.font, weight);
  pango_font_description_set_absolute_size(ui.font, size * PANGO_SCALE);
  pango_layout_set_font_description(ui.line, ui.font);
  pango_layout_set_width(ui.line, w * PANGO_SCALE);
  pango_layout_set_height(ui.line, -lines);
  pango_layout_set_single_paragraph_mode(ui.line, lines == 1);
  pango_layout_set_wrap(ui.line, PANGO_WRAP_WORD_CHAR);
  pango_layout_set_ellipsize(ui.line, PANGO_ELLIPSIZE_END);
  pango_layout_set_alignment(ui.line, align < 0 ? PANGO_ALIGN_RIGHT
                                      : align   ? PANGO_ALIGN_CENTER
                                                : PANGO_ALIGN_LEFT);
  pango_layout_set_text(ui.line, s, -1);
  int height;
  pango_layout_get_pixel_size(ui.line, NULL, &height);
  cairo_save(ui.c);
  cairo_rectangle(ui.c, x, y, w, h);
  cairo_clip(ui.c);
  cairo_move_to(ui.c, x, y + (lines > 1 ? 0 : MAX(0, (h - height) / 2)));
  color(c, 1);
  pango_cairo_show_layout(ui.c, ui.line);
  cairo_restore(ui.c);
}
static void label(int x, int y, int w, int size, int weight, Color c,
                  const char *s) {
  text_box(x, y - size, w, size * 2, size, weight, c, 0, 1, s);
}
static void center(int x, int y, int w, int size, int weight, Color c,
                   const char *s) {
  text_box(x - w / 2, y - size, w, size * 2, size, weight, c, 1, 1, s);
}
static void right_text(int x, int y, int w, int size, int weight, Color c,
                       const char *s) {
  text_box(x - w, y - size, w, size * 2, size, weight, c, -1, 1, s);
}
static void triangle(int x, int y, int r, Color c) {
  cairo_move_to(ui.c, x - r * .56, y - r * .8);
  cairo_line_to(ui.c, x + r * .7, y);
  cairo_line_to(ui.c, x - r * .56, y + r * .8);
  cairo_close_path(ui.c);
  color(c, 1);
  cairo_fill_preserve(ui.c);
  cairo_set_line_join(ui.c, CAIRO_LINE_JOIN_ROUND);
  stroke(c, r * .21);
}
static void outline(int x, int y, int w, int h, int r, Color c, double lw) {
  path(x, y, w, h, r);
  stroke(c, lw);
}
static void glyph(int kind, int x, int y, Color c, int size) {
  cairo_t *g = ui.c;
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, size / 26., size / 26.);
  switch (kind) {
  case HOME_TAB:
    cairo_move_to(g, -11, -1);
    cairo_line_to(g, 0, -11);
    cairo_line_to(g, 11, -1);
    cairo_move_to(g, -8, -3);
    cairo_line_to(g, -8, 10);
    cairo_line_to(g, -3, 10);
    cairo_line_to(g, -3, 3);
    cairo_line_to(g, 3, 3);
    cairo_line_to(g, 3, 10);
    cairo_line_to(g, 8, 10);
    cairo_line_to(g, 8, -3);
    stroke(c, 2.2);
    break;
  case CHANNELS_TAB:
    outline(-11, -5, 22, 16, 4, c, 2);
    segment(-8, -8, 8, -8, 1.8, c);
    segment(-5, -11, 5, -11, 1.8, c);
    triangle(1, 3, 4, c);
    break;
  case LIBRARY_TAB:
  case SAVE:
    cairo_move_to(g, -8, -9);
    cairo_arc(g, -6, -9, 2, M_PI, M_PI * 1.5);
    cairo_arc(g, 6, -9, 2, -M_PI_2, 0);
    cairo_line_to(g, 8, 11);
    cairo_line_to(g, 0, 5);
    cairo_line_to(g, -8, 11);
    cairo_close_path(g);
    if (kind == SAVE) {
      color(c, 1);
      cairo_fill_preserve(g);
    }
    stroke(c, 2);
    break;
  case HISTORY_TAB:
    cairo_arc(g, 0, 0, 10, -2.75, 3.08);
    stroke(c, 2.1);
    segment(-11, -10, -11, -3, 2, c);
    segment(-11, -3, -5, -3, 2, c);
    segment(0, -5, 0, 0, 2, c);
    segment(0, 0, 5, 3, 2, c);
    break;
  case SEARCH_FIELD:
    ring(-2, -2, 8.2, 2.3, c);
    segment(4, 4, 11, 11, 2.5, c);
    break;
  case SETTINGS:
    ring(0, 0, 8.5, 2, c);
    ring(0, 0, 3, 2, c);
    for (int i = 0; i < 8; i++) {
      segment(0, -11, 0, -9, 3, c);
      cairo_rotate(g, M_PI / 4);
    }
    break;
  case CLOSE:
  case CANCEL:
  case STOP:
    segment(-7, -7, 7, 7, 2.3, c);
    segment(-7, 7, 7, -7, 2.3, c);
    break;
  case SMALL:
    segment(-10, -4, 0, 5, 2.5, c);
    segment(0, 5, 10, -4, 2.5, c);
    break;
  case RETURN:
    segment(4, -10, -6, 0, 2.6, c);
    segment(-6, 0, 4, 10, 2.6, c);
    break;
  case PLAY:
    if (ui.ended) {
      cairo_arc(g, 0, 0, 10, -2.5, M_PI);
      stroke(c, 2.3);
      segment(-8, -11, -8, -5, 2.3, c);
      segment(-8, -5, -2, -5, 2.3, c);
    } else if (ui.paused || ui.hidden || ui.status != OP_PLAYING)
      triangle(1, 0, 12, c);
    else {
      box(-8, -10, 6, 20, 2, c, 1);
      box(2, -10, 6, 20, 2, c, 1);
    }
    break;
  case NEXT:
  case PREV:
    if (kind == PREV)
      cairo_scale(g, -1, 1);
    triangle(-2, 0, 10, c);
    segment(8, -8, 8, 8, 3, c);
    break;
  case FULL:
    for (int i = 0; i < 4; i++) {
      int d = ui.full ? 5 : 10, dd = ui.full ? 11 : 4;
      segment(-d, -d, -d, -dd, 2.45, c);
      segment(-d, -d, -dd, -d, 2.45, c);
      cairo_rotate(g, M_PI_2);
    }
    break;
  case MUTE:
    cairo_move_to(g, -11, -4);
    cairo_line_to(g, -7, -4);
    cairo_line_to(g, -1, -10);
    cairo_line_to(g, -1, 10);
    cairo_line_to(g, -7, 4);
    cairo_line_to(g, -11, 4);
    cairo_close_path(g);
    color(c, 1);
    cairo_fill(g);
    if (ui.muted) {
      segment(4, -4, 11, 4, 2, c);
      segment(4, 4, 11, -4, 2, c);
    } else {
      cairo_arc(g, 0, 0, 6, -.72, .72);
      stroke(c, 2);
      cairo_arc(g, 0, 0, 11, -.77, .77);
      stroke(c, 2);
    }
    break;
  case QUEUE_OPEN:
    for (int i = 0; i < 3; i++)
      segment(-11, -8 + i * 7, i == 2 ? -2 : 9, -8 + i * 7, 2.25, c);
    triangle(7, 6, 5, c);
    break;
  case ERASE_PIN:
    cairo_move_to(g, -13, 0);
    cairo_line_to(g, -6, -9);
    cairo_line_to(g, 12, -9);
    cairo_line_to(g, 12, 9);
    cairo_line_to(g, -6, 9);
    cairo_close_path(g);
    stroke(c, 2);
    segment(0, -4, 8, 4, 2, c);
    segment(0, 4, 8, -4, 2, c);
    break;
  case PREF_LOCK:
    cairo_arc(g, 0, -3, 6, M_PI, 2 * M_PI);
    stroke(c, 2.3);
    box(-9, -3, 18, 14, 4, c, 1);
    disc(0, 3, 1.6, ui.paper, 1);
    break;
  case SUBMIT_SEARCH:
    segment(-9, 0, 10, 0, 2.4, c);
    segment(2, -8, 10, 0, 2.4, c);
    segment(2, 8, 10, 0, 2.4, c);
    break;
  default:
    for (int i = -1; i <= 1; i++)
      disc(i * 7., 0, 1.85, c, 1);
  }
  cairo_restore(g);
}
static void button(int id, int x, int y, int w, int h, Color bg, Color fg,
                   const char *title) {
  box(x, y, w, h, h / 2, bg, 1);
  center(x + w / 2, y + h / 2, w - 16, 15, 635, fg, title);
  hit(id, x, y, w, h);
}
static void circle(int id, int x, int y, int size, Color bg, Color fg) {
  disc(x, y, 22, bg, 1);
  glyph(id, x, y, fg, size);
  hit(id, x - 24, y - 24, 48, 48);
}
static void mono(int x, int y, int radius, const char *name) {
  Color palette[] = {0xcf4266, 0x457dcb, 0x508170,
                     0xe9762e, 0x7460cb, 0x487274};
  Color c = palette[g_str_hash(name) % G_N_ELEMENTS(palette)];
  disc(x, y, radius, c, 1);
  char *initial = *name ? g_utf8_substring(name, 0, 1) : g_strdup("O");
  char *first = g_utf8_strup(initial, -1);
  g_free(initial);
  center(x, y, radius * 2 - 2, radius, 650, WHITE, first);
  g_free(first);
}
static void logo(int x, int y, int size) {
  gradient(x - size / 2, y - size / 2, size, size, round(size * .30), 0xff5860,
           0xe30933);
  ring(x, y, size * .325, size * .046, WHITE);
  triangle(x + 1, y, size * .218, WHITE);
}
static void spinner(int x, int y, int r, Color c) {
  cairo_save(ui.c);
  cairo_translate(ui.c, x, y);
  cairo_rotate(ui.c, ui.now / 143.);
  for (int i = 0; i < 9; i++) {
    cairo_move_to(ui.c, r * .57, 0);
    cairo_line_to(ui.c, r, 0);
    color(c, .12 + .10 * i);
    cairo_set_line_width(ui.c, MAX(2., r * .19));
    cairo_stroke(ui.c);
    cairo_rotate(ui.c, 2 * M_PI / 9);
  }
  cairo_restore(ui.c);
}
static void clip_list(int x, int y, int w, int h, int *value, int extent) {
  if (h < 1)
    h = 1;
  int max = MAX(0, extent - h);
  *value = CLAMP(*value, 0, max);
  ui.clip_top = y;
  ui.clip_bottom = y + h;
  if (ui.ns < COUNT(ui.scrolls))
    ui.scrolls[ui.ns++] = (struct scroll){value, max, {x, y, w, h}};
  cairo_save(ui.c);
  cairo_rectangle(ui.c, x, y, w, h);
  cairo_clip(ui.c);
}
static void end_list(void) {
  cairo_restore(ui.c);
  ui.clip_top = 0;
  ui.clip_bottom = ui.H;
  if (ui.ns && (ui.dragging || ui.coast)) {
    struct scroll s = ui.scrolls[ui.ns - 1];
    int h = s.area.h;
    if (s.max) {
      double ht = MAX(20., (double)h * h / (s.max + h));
      box(s.area.x + s.area.w - 5, s.area.y + (h - ht) * (*s.offset) / s.max, 3,
          ht, 1.5, ui.sub, .64);
    }
  }
}
static void clock_label(char *s, size_t n, int64_t ms) {
  int t = (int)CLAMP(ms / 1000, 0, 86400);
  if (t >= 3600)
    snprintf(s, n, "%d:%02d:%02d", t / 3600, t / 60 % 60, t % 60);
  else
    snprintf(s, n, "%d:%02d", t / 60, t % 60);
}
static void image(OpVideo *v, int x, int y, int w, int h, int r) {
  cairo_surface_t *img = thumbnail(v->id);
  cairo_t *g = ui.c;
  if (!img) {
    box(x, y, w, h, r, ui.fill, 1);
    triangle(x + w / 2, y + h / 2, MIN(14, h / 6), ui.divider);
  } else {
    int sw = cairo_image_surface_get_width(img),
        sh = cairo_image_surface_get_height(img);
    double scale = MAX(w / (double)sw, h / (double)sh);
    cairo_save(g);
    path(x, y, w, h, r);
    cairo_clip(g);
    cairo_translate(g, x + (w - sw * scale) / 2, y + (h - sh * scale) / 2);
    cairo_scale(g, scale, scale);
    cairo_set_source_surface(g, img, 0, 0);
    cairo_pattern_set_filter(cairo_get_source(g), CAIRO_FILTER_BILINEAR);
    cairo_paint(g);
    cairo_restore(g);
  }
  if (*v->duration && w >= 100) {
    int tw = MIN(w - 9, MAX(44, 14 + (int)strlen(v->duration) * 8));
    box(x + w - tw - 7, y + h - 30, tw, 22, 6, 0x0a0b12, .81);
    center(x + w - tw / 2 - 7, y + h - 19, tw - 4, 12, 660, WHITE, v->duration);
  }
  int64_t resume = op_resume(&ui.lib, v->id);
  if (resume > 0 && w > 130) {
    char s[24];
    clock_label(s, sizeof s, resume);
    box(x + 8, y + 8, 73, 23, 8, 0x100f12, .80);
    triangle(x + 21, y + 19, 6, WHITE);
    center(x + 51, y + 19, 47, 12, 640, WHITE, s);
  }
}
#include "rows.h"
static void nav(void) {
  int w = MIN(ui.W - 40, 500), x = (ui.W - w) / 2, y = ui.H - 81;
  box(x - 4, y + 4, w + 8, 70, 35, 0, .045);
  box(x - 1, y - 1, w + 2, 68, 34, ui.divider, .58);
  box(x, y, w, 66, 33, ui.paper, .989);
  const char *names[] = {"Home", "Following", "Library"};
  for (int i = 0; i < 3; i++) {
    int step = (w - 12) / 3, xx = x + 6 + i * step, cx = xx + step / 2;
    bool on = i == 0   ? (ui.tab == HOME || ui.tab == SEARCH)
              : i == 1 ? (ui.tab == FOLLOWING || ui.tab == CHANNEL)
                       : (ui.tab == SAVED || ui.tab == HISTORY);
    if (on)
      box(xx, y + 5, step, 56, 28, ui.accent, .104);
    Color c = on ? ui.accent : ui.sub;
    glyph(HOME_TAB + i, cx, y + 23, c, 24);
    center(cx, y + 46, step, 12, 640, c, names[i]);
    hit(HOME_TAB + i, xx, y + 4, step, 58);
  }
}
static void hero(void) {
  int w = ui.W;
  if (ui.tab == HOME) {
    logo(46, 43, 40);
    label(76, 43, 186, 28, 760, ui.ink, "YouTube");
  } else if (ui.tab == CHANNEL || ui.tab == SEARCH) {
    circle(RETURN, 45, 43, 22, ui.fill, ui.ink);
    label(82, 43, w - 350, 25, 710, ui.ink, ui.feed.title);
  } else
    label(25, 43, w - 312, 31, 735, ui.ink,
          ui.tab == FOLLOWING ? "Following" : "Library");
  if (ui.nqueue) {
    int cx = w - 280;
    circle(QUEUE_OPEN, cx, 43, 21, ui.fill, ui.ink);
    disc(cx + 15, 27, 10, ui.accent, 1);
    char count[12];
    snprintf(count, sizeof count, "%d", ui.nqueue);
    center(cx + 15, 27, 20, 11, 700, WHITE, count);
  }
  box(w - 243, 20, 157, 46, 23, ui.fill, 1);
  glyph(SEARCH_FIELD, w - 217, 43, ui.sub, 20);
  label(w - 197, 43, 106, 16, 530, ui.sub, "Search");
  hit(SEARCH_FIELD, w - 243, 20, 157, 46);
  circle(SETTINGS, w - 47, 43, 23, ui.fill, ui.ink);
  if (ui.tab == HOME) {
    int gap = 9, xx = 24, step = (w - 48 - 6 * gap) / 7;
    for (int i = 0; i < COUNT(topics); i++) {
      bool active = i == ui.topic;
      button(TOPIC + i, xx, 84, step, 41, active ? ui.accent : ui.fill,
             active ? WHITE : ui.ink, topics[i].title);
      xx += step + gap;
    }
  } else if (ui.tab == SAVED || ui.tab == HISTORY) {
    box(25, 85, 274, 45, 22, ui.fill, 1);
    for (int i = 0; i < 2; i++) {
      bool yes = i ? ui.tab == HISTORY : ui.tab == SAVED;
      int x = 28 + 134 * i;
      if (yes)
        box(x, 88, 134, 39, 19, ui.paper, 1);
      center(x + 67, 107, 126, 16, 600, yes ? ui.ink : ui.sub,
             i ? "History" : "Saved");
      hit(LIBRARY_TAB + i, x, 85, 134, 45);
    }
    if (ui.tab == HISTORY && ui.lib.nwatched)
      button(PREF_CLEAR, w - 129, 86, 102, 42, ui.fill, ui.accent, "Clear");
  } else if (ui.tab == FOLLOWING)
    label(26, 100, w - 60, 16, 490, ui.sub, "Channels you follow on this iPad");
}

static void feed_empty(int y, int h) {
  struct feed *f = &ui.feed;
  int mid = ui.W / 2, cy = y + h / 2 - 13;
  if (f->loading) {
    int cols = ui.W >= 935 ? 3 : 2, step = (ui.W - 32) / cols;
    for (int i = 0; i < cols * 2; i++) {
      int w = step - 18, xx = 25 + step * (i % cols),
          yy = y + (w * 9 / 16 + 108) * (i / cols) + 6;
      if (yy >= y + h)
        break;
      box(xx, yy, w, w * 9 / 16, 16, ui.fill, 1);
      disc(xx + 18, yy + w * 9 / 16 + 32, 18, ui.fill, 1);
      box(xx + 48, yy + w * 9 / 16 + 18, w - 75, 13, 6, ui.fill, 1);
      box(xx + 48, yy + w * 9 / 16 + 44, w * .48, 11, 5, ui.fill, 1);
    }
    spinner(mid, cy, 17, ui.accent);
    return;
  }
  int symbol = *f->error             ? SEARCH_FIELD
               : ui.tab == FOLLOWING ? CHANNELS_TAB
               : ui.tab == HISTORY   ? HISTORY_TAB
                                     : LIBRARY_TAB;
  disc(mid, cy - 78, 42, ui.accent, .10);
  glyph(symbol, mid, cy - 78, ui.accent, 39);
  center(mid, cy, ui.W - 96, 24, 710, ui.ink,
         *f->error             ? "Couldn’t load videos"
         : ui.tab == FOLLOWING ? "Follow a channel"
         : ui.tab == HISTORY   ? "No watch history"
                               : "Save a video for later");
  center(mid, cy + 39, ui.W - 54, 16, 490, ui.sub,
         *f->error ? f->error
         : ui.tab == FOLLOWING
             ? "Choose Follow below a video to find the channel here."
         : ui.tab == HISTORY
             ? ui.lib.private_mode ? "History is paused in Settings."
                                   : "Videos you watch will appear here."
             : "Tap Save below a video to add it to your Library.");
  button(*f->error ? RELOAD : SEARCH_FIELD, mid - 92, cy + 79, 184, 48,
         ui.accent, WHITE, *f->error ? "Try again" : "Find videos");
}
static void feed_view(void) {
  int W = ui.W, H = ui.H;
  hero();
  int top = ui.tab == HOME || ui.tab == SAVED || ui.tab == HISTORY ? 144
            : ui.tab == FOLLOWING                                  ? 132
                                                                   : 89;
  int footer = ui.compact ? 176 : 99, h = H - top - footer;
  struct feed *f = &ui.feed;
  if (!f->count) {
    cairo_save(ui.c);
    cairo_rectangle(ui.c, 0, top, W, MAX(0, h));
    cairo_clip(ui.c);
    feed_empty(top, h);
    cairo_restore(ui.c);
  } else {
    int cols = W >= 935 ? 3 : 2, gap = 18, x0 = 23,
        w = (W - 2 * x0 - gap * (cols - 1)) / cols;
    int picture = w * 9 / 16, step = ui.tab == FOLLOWING ? 115 : picture + 112,
        rows = (f->count + cols - 1) / cols;
    int height = rows * step + (*f->cursor ? 41 : 0);
    f->max = MAX(0, height - h);
    // Allow the next row to recede behind the floating toolbar.
    int fade = 36;
    clip_list(0, top, W, h + fade, &f->offset, height + fade);
    ui.clip_bottom = top + h;
    bind_rows(f, 0, top, W, h + fade, step, cols, false);
    if (*f->cursor) {
      if (f->offset + 2 * h > rows * step && !ui.waiting)
        request_more(f);
      if (f->loading)
        spinner(W / 2, top + rows * step - f->offset + 15, 13, ui.sub);
    }
    end_list();
    cairo_pattern_t *veil =
        cairo_pattern_create_linear(0, top + h - 16, 0, top + h + fade);
    for (int i = 0; i < 2; i++)
      cairo_pattern_add_color_stop_rgba(veil, i, (ui.back >> 16 & 255) / 255.,
                                        (ui.back >> 8 & 255) / 255.,
                                        (ui.back & 255) / 255., i);
    cairo_rectangle(ui.c, 0, top + h - 16, W, fade + 17);
    cairo_set_source(ui.c, veil);
    cairo_fill(ui.c);
    cairo_pattern_destroy(veil);
  }
  nav();
}
static void search_overlay(void) {
  int W = ui.W;
  box(0, 0, W, ui.H, 0, ui.back, .982);
  ui.nh = ui.ns = 0;
  box(24, 21, W - 147, 53, 27, ui.fill, 1);
  glyph(SEARCH_FIELD, 52, 48, ui.sub, 23);
  if (!*ui.search)
    label(76, 48, W - 252, 18, 460, ui.sub,
          "Search YouTube or paste a video link");
  else {
    char *str = ui.search;
    while (g_utf8_strlen(str, -1) > MAX(15, (W - 244) / 11))
      str = g_utf8_next_char(str);
    label(79, 48, W - 264, 18, 525, ui.ink, str);
  }
  hit(SEARCH_FIELD, 24, 20, W - 210, 55);
  circle(SUBMIT_SEARCH, W - 151, 47, 20, ui.accent, WHITE);
  center(W - 64, 47, 102, 17, 595, ui.accent, "Cancel");
  hit(CANCEL, W - 119, 15, 110, 67);
  label(32, 124, W - 90, 22, 705, ui.ink, "Explore");
  for (int i = 0; i < COUNT(topics); i++) {
    int w = (W - 88) / 3, xx = 30 + i % 3 * (w + 14), yy = 151 + (i / 3) * 62;
    if (yy + 53 > ui.H)
      break;
    button(TOPIC + i, xx, yy, w, 50, ui.fill, ui.ink, topics[i].title);
  }
}
static void picture_slot(int x, int y, int w, int h, int radius) {
  ui.player = (SDL_Rect){x, y, w, h};
  if (ui.frame) {
    cairo_save(ui.c);
    cairo_set_operator(ui.c, CAIRO_OPERATOR_CLEAR);
    path(x, y, w, h, radius);
    cairo_fill(ui.c);
    cairo_restore(ui.c);
  } else {
    box(x, y, w, h, radius, 0x101116, 1);
    if (*ui.now_playing.id) {
      cairo_surface_t *t = thumbnail(ui.now_playing.id);
      if (t) {
        OpVideo still = ui.now_playing;
        *still.duration = 0;
        image(&still, x, y, w, h, radius);
        box(x, y, w, h, radius, 0x000000, .56);
      }
    }
  }
}
static void mini_player(void) {
  int w = MIN(ui.W - 40, 600), x = (ui.W - w) / 2, y = ui.H - 172;
  box(x - 2, y + 2, w + 4, 86, 26, 0, .08);
  box(x, y, w, 84, 24, ui.paper, 1);
  picture_slot(x + 9, y + 9, 117, 66, 15);
  label(x + 142, y + 29, w - 269, 16, 660, ui.ink, ui.now_playing.title);
  label(x + 142, y + 55, w - 265, 14, 485, ui.sub,
        ui.status == OP_ERROR ? "Tap to retry" : ui.now_playing.by);
  if (ui.duration)
    box(x + 145, y + 73, (w - 275) * ui.position / (double)ui.duration, 3, 1.5,
        ui.accent, .92);
  hit(EXPAND, x, y, w, 84);
  if (ui.waiting || (!ui.hidden && ui.status == OP_BUFFERING))
    spinner(x + w - 87, y + 42, 12, ui.sub);
  else
    circle(PLAY, x + w - 87, y + 42, 22, ui.fill, ui.ink);
  circle(STOP, x + w - 34, y + 42, 20, ui.fill, ui.ink);
}
static void choose_row(int id, int x, int y, int w, const char *name,
                       bool chosen) {
  if (chosen)
    box(x + 6, y + 2, w - 12, 49, 15, ui.accent, ui.night ? .15 : .075);
  label(x + 21, y + 26, w - 76, 17, chosen ? 640 : 490, ui.ink, name);
  if (chosen) {
    segment(x + w - 38, y + 27, x + w - 33, y + 32, 2.6, ui.accent);
    segment(x + w - 33, y + 32, x + w - 21, y + 19, 2.6, ui.accent);
  }
  hit(id, x, y, w, 53);
}
static void player_button(int id, int x, int y, int size) {
  disc(x, y, 21, 0, .46);
  glyph(id, x, y, WHITE, size);
  hit(id, x - 24, y - 23, 48, 46);
}
static void playback_panel(void) {
  SDL_Rect p = ui.player;
  int x = p.x, w = p.w, top = p.y, bot = top + p.h, mid = x + w / 2,
      cy = top + p.h / 2;
  hit(PLAYER, x, top, w, p.h);
  bool failed = ui.status == OP_ERROR;
  bool waiting =
      ui.waiting || (!ui.hidden && !ui.paused && ui.status == OP_BUFFERING);
  if (!ui.controls && !failed && !waiting && !ui.hidden)
    return;
  box(x, top, w, p.h, 0, 0, failed ? .69 : waiting ? .32 : .22);
  if (failed) {
    text_box(x + 25, cy - 45, w - 50, 65, 17, 580, WHITE, 1, 2,
             *ui.issue ? ui.issue : "Video unavailable");
    button(RETRY, mid - 74, cy + 18, 148, 44, WHITE, 0x111116, "Try again");
  } else if (waiting)
    spinner(mid, cy, 19, WHITE);
  else {
    disc(mid, cy, 35, 0, .55);
    glyph(PLAY, mid, cy, WHITE, 31);
    hit(PLAY, mid - 37, cy - 37, 74, 74);
    player_button(PREV, mid - 103, cy, 23);
    player_button(NEXT, mid + 103, cy, 23);
  }
  player_button(ui.full ? FULL : SMALL, x + 35, top + 36, 22);
  if (ui.full)
    label(x + 72, top + 35, w - 302, 18, 620, WHITE, ui.now_playing.title);
  if (ui.stream && !failed) {
    char quality[24];
    int k = CLAMP(ui.quality, 0, OP_LEVELS - 1);
    snprintf(quality, sizeof quality, "%dp", ui.stream->actual[k]);
    box(x + w - 182, top + 14, 72, 43, 22, 0, .52);
    center(x + w - 146, top + 36, 70, 15, 640, WHITE, quality);
    hit(QUALITY, x + w - 182, top + 14, 72, 44);
  }
  player_button(MUTE, x + w - 83, top + 36, 22);
  player_button(CLOSE, x + w - 31, top + 36, 18);
  if (failed)
    return;
  int64_t position = ui.scrub ? ui.scrub_ms : ui.position;
  char t[28], end[28], s[64];
  clock_label(t, sizeof t, position);
  clock_label(end, sizeof end, ui.duration);
  snprintf(s, sizeof s, "%s  /  %s", t, end);
  box(x + 15, bot - 57, 172, 39, 18, 0, .48);
  center(x + 101, bot - 38, 165, 14, 590, WHITE, s);
  if (!ui.full)
    player_button(FULL, x + w - 33, bot - 38, 23);
  int start = x + 21, length = w - 42, y = bot - 11;
  ui.slider = (SDL_Rect){start, y - 14, length, 29};
  double amount =
      ui.duration > 0 ? CLAMP((double)position / ui.duration, 0, 1) : 0;
  box(start, y - 2, length, 4, 2, WHITE, .38);
  box(start, y - 2, length * amount, 4, 2, RED, 1);
  disc(start + length * amount, y, ui.scrub ? 8 : 5.5, RED, 1);
  if (ui.decoder && ui.duration)
    hit(SEEK, x + 5, y - 14, w - 10, 25);
}
static void relative_list(int x, int y, int w, int h, bool wide) {
  if (h < 44)
    return;
  label(x + 4, y + 20, w - 102, 20, 705, ui.ink, "Up next");
  if (ui.nqueue)
    button(QUEUE_OPEN, x + w - 105, y, 104, 41, ui.fill, ui.ink, "Queue");
  struct feed *f = &ui.related;
  if (!f->count) {
    if (!ui.waiting)
      label(x + 4, y + 74, w - 6, 15, 480, ui.sub, "No related videos.");
    return;
  }
  y += 49;
  h -= 49;
  if (h < 1)
    return;
  bool deck = wide && w >= 310;
  int tw = deck ? w : MIN(181, (w - 90) * .41), th = tw * 9 / 16;
  int step = deck ? th + 91 : MAX(86, th + 15);
  f->max = MAX(0, f->count * step - h);
  clip_list(x, y, w, h, &f->offset, f->count * step);
  bind_rows(f, x, y, w, h, step, 1, deck);
  if (f->offset + 2 * h >= f->count * step && *f->cursor)
    request_more(f);
  end_list();
}
static void watch_view(void) {
  int W = ui.W, H = ui.H;
  if (ui.full) {
    picture_slot(0, 0, W, H, 0);
    playback_panel();
    return;
  }
  bool wide = W >= 900 && W > H;
  int w = wide ? W * 64 / 100 : W;
  int ph = MIN(w * 9 / 16, H - (wide ? 223 : 391));
  ph = MAX(196, ph);
  picture_slot(0, 0, w, ph, 0);
  playback_panel();
  OpVideo *v = &ui.now_playing;
  text_box(22, ph + 18, w - 68, 54, 21, 710, ui.ink, 0, 2,
           *v->title ? v->title : "Opening video…");
  glyph(MENU, w - 28, ph + 34, ui.sub, 24);
  hit(OPEN_MENU, w - 57, ph + 4, 57, 57);
  label(22, ph + 88, w - 128, 15, 480, ui.sub,
        ui.stream ? ui.stream->views : v->detail);
  if (ui.stream && *ui.stream->description) {
    right_text(w - 22, ph + 88, 116, 15, 630, ui.ink, "Description");
    hit(SHOW_INFO, w - 146, ph + 65, 136, 44);
  }
  int cy = ph + 139;
  mono(44, cy, 22, v->by);
  label(79, cy, w - 244, 17, 665, ui.ink, *v->by ? v->by : "YouTube");
  if (op_valid_channel(v->channel)) {
    bool subscribed = op_followed(&ui.lib, v->channel) >= 0;
    hit(VISIT, 15, cy - 28, w - 174, 56);
    button(FOLLOW, w - 145, cy - 21, 123, 44, subscribed ? ui.fill : ui.accent,
           subscribed ? ui.ink : WHITE, subscribed ? "Following" : "Follow");
  }
  bool saved = op_saved(&ui.lib, v->id) >= 0;
  int y = ph + 179;
  box(20, y, 128, 45, 22, saved ? ui.accent : ui.fill, saved ? .115 : 1);
  glyph(saved ? SAVE : LIBRARY_TAB, 45, y + 23, saved ? ui.accent : ui.ink, 20);
  center(96, y + 22, 75, 15, 610, saved ? ui.accent : ui.ink,
         saved ? "Saved" : "Save");
  hit(SAVE, 20, y, 128, 45);
  if (ui.stream)
    button(QUALITY, 157, y, 115, 45, ui.fill, ui.ink, "Quality");
  button(QUEUE_OPEN, 282, y, 116, 45, ui.fill, ui.ink, "Queue");
  button(SMALL, w - 158, y, 138, 45, ui.fill, ui.ink, "Minimize");
  if (wide) {
    box(w, 0, 1, H, 0, ui.divider, 1);
    relative_list(w + 18, 16, W - w - 36, H - 43, true);
    if (ui.stream && H > ph + 316)
      text_box(23, ph + 249, w - 50, H - ph - 268, 16, 480, ui.sub, 0,
               MIN(4, (H - ph - 252) / 20), ui.stream->description);
  } else {
    box(22, ph + 248, w - 44, 1, 0, ui.divider, 1);
    relative_list(22, ph + 259, w - 44, H - ph - 286, false);
  }
}

static void switch_row(int id, int x, int y, int w, const char *name, bool on) {
  label(x + 18, y + 32, w - 105, 17, 550, ui.ink, name);
  box(x + w - 74, y + 16, 54, 32, 16, on ? 0x34c759 : ui.divider, 1);
  disc(x + w - (on ? 36 : 58), y + 32, 14, WHITE, 1);
  hit(id, x, y, w, 63);
}
static void sheet_row(int id, int x, int y, int w, const char *name, Color c) {
  box(x + 16, y, w - 32, 1, 0, ui.divider, .66);
  label(x + 19, y + 29, w - 39, 17, 565, c, name);
  hit(id, x, y, w, 57);
}
static void sheet(int kind) {
  ui.ns = ui.nh = 0;
  int W = ui.W, H = ui.H, w = MIN(W - 58, 516), height = 396;
  const char *title = "Options";
  if (kind == QUALITY_SHEET) {
    height = 197 + 53 * (ui.stream ? ui.stream->count : 0);
    title = "Video quality";
  } else if (kind == DETAILS) {
    height = MIN(606, H - 78);
    title = "Description";
  } else if (kind == PREFERENCES) {
    height = 461;
    title = "Settings";
  } else if (kind == DELETE_HISTORY) {
    height = 220;
    title = "Clear watch history?";
  } else if (kind == QUEUE_SHEET) {
    height = MIN(563, MAX(258, 137 + ui.nqueue * 67));
    title = "Queue";
  } else if (kind == OPTIONS) {
    height = 320;
    title = "Video";
  }
  height = MIN(height, H - 42);
  int x = (W - w) / 2, y = (H - height) / 2;
  box(0, 0, W, H, 0, 0, .45);
  hit(CANCEL, 0, 0, W, H);
  box(x, y, w, height, 30, ui.paper, 1);
  hit(NOTHING + 900, x, y, w, height);
  int top = y + 84;
  if (kind == OPTIONS)
    title = ui.selected.title;
  label(x + 25, y + 42, w - 103, kind == OPTIONS ? 18 : 23, 710, ui.ink, title);
  circle(CANCEL, x + w - 41, y + 41, 18, ui.fill, ui.sub);
  if (kind == QUALITY_SHEET && ui.stream) {
    if (ui.frames && w >= 410)
      center(x + w - 154, y + 42, 171, 14, 510, ui.sub,
             ui.hardware ? "Hardware decoding" : "Software decoding");
    choose_row(CHOOSE_QUALITY, x + 6, top, w - 12, "Auto", !ui.lib.quality);
    if (!ui.lib.quality && ui.quality >= 0 && ui.quality < ui.stream->count) {
      char active[42];
      snprintf(active, sizeof active, "Playing at %dp",
               ui.stream->actual[ui.quality]);
      label(x + 106, top + 26, w - 176, 15, 470, ui.sub, active);
    }
    for (int i = ui.stream->count - 1; i >= 0; i--) {
      char label[58];
      int px = ui.stream->actual[i];
      snprintf(label, sizeof label, "%dp", px);
      int cy = top + (ui.stream->count - i) * 53 + 26;
      choose_row(CHOOSE_QUALITY + i + 1, x + 6,
                 top + (ui.stream->count - i) * 53, w - 12, label,
                 ui.lib.quality && ui.quality == i);
      if (px >= 720) {
        int badge = px == 1080 ? 68 : 36;
        box(x + 105, cy - 11, badge, 22, 7, ui.accent, ui.night ? .17 : .08);
        center(x + 105 + badge / 2, cy, badge - 2, 12, 670, ui.accent,
               px == 1080 ? "Full HD" : "HD");
      }
      if (ui.stream->fps[i] > 30 && w > 365) {
        char fps[40];
        if (ui.hardware && ui.quality == i && ui.frames &&
            ui.stream->fps[i] >= 48)
          snprintf(fps, sizeof fps, "%d fps · plays at %d", ui.stream->fps[i],
                   ui.stream->fps[i] / 2);
        else
          snprintf(fps, sizeof fps, "%d fps source", ui.stream->fps[i]);
        text_box(x + 188, cy - 10, w - 251, 20, 14, 465, ui.sub, 0, 1, fps);
      }
      if (px <= 144)
        text_box(x + 106, cy - 10, w - 173, 20, 15, 465, ui.sub, 0, 1,
                 "Data saver");
    }
    center(W / 2, y + height - 29, w - 36, 14, 475, ui.sub,
           "Playback may step down to keep audio in sync.");
  } else if (kind == PREFERENCES) {
    switch_row(PREF_AUTO, x + 6, top, w - 12, "Autoplay up next",
               ui.lib.autoplay);
    switch_row(PREF_HISTORY, x + 6, top + 64, w - 12, "Pause watch history",
               ui.lib.private_mode);
    switch_row(PREF_LOCK, x + 6, top + 128, w - 12, "App lock", ui.lib.locked);
    sheet_row(PREF_CLEAR, x + 6, top + 200, w - 12, "Clear watch history",
              ui.accent);
    text_box(x + 25, y + height - 95, w - 51, 81, 15, 455, ui.sub, 0, 4,
             "Independent player for public YouTube videos. Saved links, "
             "channels and "
             "history stay on this iPad. App lock protects the screen. It does "
             "not encrypt files.");
  } else if (kind == DELETE_HISTORY) {
    label(x + 22, top + 9, w - 44, 16, 480, ui.sub,
          "Saved videos and followed channels will stay.");
    button(CANCEL, x + 20, y + height - 75, (w - 49) / 2, 51, ui.fill, ui.ink,
           "Cancel");
    button(REMOVE, x + w / 2 + 5, y + height - 75, (w - 49) / 2, 51, RED, WHITE,
           "Clear");
  } else if (kind == OPTIONS) {
    OpVideo *v = &ui.selected;
    sheet_row(SAVE, x + 4, top, w - 8,
              op_saved(&ui.lib, v->id) >= 0 ? "Remove from Saved"
                                            : "Save to Library",
              ui.ink);
    sheet_row(ADD_TO_QUEUE, x + 4, top + 57, w - 8, "Add to queue", ui.ink);
    if (*v->channel)
      sheet_row(SHOW_CHANNEL, x + 4, top + 114, w - 8, "View channel", ui.ink);
    if (ui.selected_from == HISTORY)
      sheet_row(REMOVE, x + 4, top + 171, w - 8, "Remove from history",
                ui.accent);
    else if (op_followed(&ui.lib, v->channel) >= 0)
      sheet_row(UNFOLLOW, x + 4, top + 171, w - 8, "Unfollow", ui.accent);
    else if (ui.selected_from < 0 && ui.decoder)
      sheet_row(RESTART, x + 4, top + 171, w - 8, "Play from beginning",
                ui.ink);
  } else if (kind == DETAILS && ui.stream) {
    const char *s = ui.stream->description;
    pango_font_description_set_absolute_size(ui.font, 17 * PANGO_SCALE);
    pango_font_description_set_weight(ui.font, 475);
    pango_layout_set_font_description(ui.line, ui.font);
    pango_layout_set_width(ui.line, (w - 52) * PANGO_SCALE);
    pango_layout_set_height(ui.line, -1);
    pango_layout_set_ellipsize(ui.line, PANGO_ELLIPSIZE_NONE);
    pango_layout_set_single_paragraph_mode(ui.line, FALSE);
    pango_layout_set_alignment(ui.line, PANGO_ALIGN_LEFT);
    pango_layout_set_text(ui.line, s, -1);
    int extent;
    pango_layout_get_pixel_size(ui.line, NULL, &extent);
    clip_list(x + 14, top, w - 28, height - 113, &ui.popup_scroll, extent + 4);
    cairo_move_to(ui.c, x + 25, top - ui.popup_scroll);
    color(ui.ink, 1);
    pango_cairo_show_layout(ui.c, ui.line);
    end_list();
  } else if (kind == QUEUE_SHEET) {
    if (!ui.nqueue) {
      center(W / 2, y + 129, w - 42, 19, 645, ui.ink, "Your queue is empty");
      center(W / 2, y + 169, w - 39, 15, 485, ui.sub,
             "Touch and hold a video to add it here.");
    } else {
      clip_list(x + 13, top, w - 26, height - 151, &ui.popup_scroll,
                ui.nqueue * 67);
      for (int i = 0; i < ui.nqueue; i++) {
        int yy = top + i * 67 - ui.popup_scroll;
        if (yy + 67 <= top || yy >= y + height - 67)
          continue;
        image(&ui.queue[i], x + 23, yy, 102, 57, 9);
        label(x + 142, yy + 17, w - 167, 16, 620, ui.ink, ui.queue[i].title);
        label(x + 142, yy + 41, w - 166, 14, 475, ui.sub, ui.queue[i].by);
        hit(500 + i, x + 15, yy, w - 30, 62);
      }
      end_list();
      button(CLEAR_QUEUE, W / 2 - 84, y + height - 59, 168, 44, ui.fill,
             ui.accent, "Clear queue");
    }
  }
}
static void lock_view(void) {
  int W = ui.W, H = ui.H, x = W / 2, y = MAX(73, (H - 553) / 2);
  logo(x, y + 16, 60);
  const char *title = ui.pin_mode == UNLOCK        ? "Unlock YouTube"
                      : ui.pin_mode == SET_PIN     ? "Create a passcode"
                      : ui.pin_mode == CONFIRM_PIN ? "Confirm passcode"
                                                   : "Turn off app lock";
  center(x, y + 91, 425, 26, 710, ui.ink, title);
  int delay = MAX(0, ui.lib.next_try - time(NULL));
  if (delay) {
    char msg[86];
    snprintf(msg, sizeof msg, "Try again in %d seconds", delay);
    center(x, y + 143, 416, 18, 550, ui.sub, msg);
  } else
    for (int i = 0; i < 6; i++) {
      int xx = x - 80 + i * 32;
      ring(xx, y + 142, 7, 1.65, ui.accent);
      if (i < (int)strlen(ui.pin))
        disc(xx, y + 142, 7, ui.accent, 1);
    }
  for (int i = 0; i < 12; i++) {
    int xx = x + (i % 3 - 1) * 109, yy = y + 218 + (i / 3) * 92;
    if (i == 9) {
      center(xx, yy, 93, 15, 530, ui.accent,
             ui.pin_mode == UNLOCK ? "Close" : "Cancel");
      hit(CANCEL_PIN, xx - 44, yy - 34, 88, 68);
    } else if (i == 11) {
      glyph(ERASE_PIN, xx, yy, ui.ink, 25);
      hit(ERASE_PIN, xx - 44, yy - 34, 88, 68);
    } else {
      char n[2] = {(char)('0' + (i + 1) % 11), 0};
      disc(xx, yy, 39, ui.fill, 1);
      center(xx, yy, 70, 28, 540, ui.ink, n);
      hit(KEY + n[0] - '0', xx - 39, yy - 39, 78, 78);
    }
  }
}
// The cached rows are already opaque. Keep the center of the overlay off
// the bus except when a dialog, toast or player needs the whole texture.
static int overlay_bands(SDL_Rect out[2]) {
  if (rows.enabled && !rows.related && !ui.popup && !ui.toast_until &&
      rows.clip.h > 52) {
    const int y = rows.clip.y + rows.clip.h - 52;
    out[0] = (SDL_Rect){0, 0, ui.W, rows.clip.y};
    out[1] = (SDL_Rect){0, y, ui.W, ui.H - y};
    return 2;
  }
  out[0] = (SDL_Rect){0, 0, ui.W, ui.H};
  return 1;
}
static int upload_band(SDL_Rect area) {
  int stride = cairo_image_surface_get_stride(ui.sheet);
  unsigned char *src = cairo_image_surface_get_data(ui.sheet) + area.y * stride;
  if (!ui.straight_alpha)
    return SDL_UpdateTexture(ui.chrome, &area, src, stride);

  // SDL's software renderer accepts only straight alpha. Convert on upload,
  // without another full-size surface or any work on cached scroll frames.
  void *pixels = NULL;
  int pitch = 0;
  if (SDL_LockTexture(ui.chrome, &area, &pixels, &pitch))
    return -1;
  for (int y = 0; y < area.h; ++y) {
    const uint32_t *s = (const uint32_t *)(src + y * stride);
    uint32_t *d = (uint32_t *)((unsigned char *)pixels + y * pitch);
    for (int x = 0; x < area.w; ++x) {
      uint32_t p = s[x], a = p >> 24;
      if (!a || a == 255) {
        d[x] = p;
        continue;
      }
      uint32_t r = (((p >> 16) & 255) * 255 + a / 2) / a;
      uint32_t g = (((p >> 8) & 255) * 255 + a / 2) / a;
      uint32_t b = ((p & 255) * 255 + a / 2) / a;
      d[x] = (a << 24) | (r << 16) | (g << 8) | b;
    }
  }
  SDL_UnlockTexture(ui.chrome);
  return 0;
}
static void draw(void) {
  rows.enabled = false;
  rows.idle = false;
  int w = 0, h = 0;
  if (SDL_GetRendererOutputSize(ui.renderer, &w, &h) || w < 360 || h < 250 ||
      w > 2304 || h > 2304) {
    ui.redraw = false;
    return;
  }
  if (w != ui.W || h != ui.H) {
    reset_sheet();
    ui.W = w;
    ui.H = h;
    stop_scroll();
  }
  if (!ui.sheet)
    ui.sheet = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
  if (!ui.chrome) {
    ui.chrome = SDL_CreateTexture(ui.renderer, SDL_PIXELFORMAT_ARGB8888,
                                  SDL_TEXTUREACCESS_STREAMING, w, h);
    if (!ui.chrome || cairo_surface_status(ui.sheet)) {
      ui.running = false;
      return;
    }
    // Cairo stores RGB times alpha. Multiplying by alpha a second time
    // creates a gray stripe at the otherwise white edge of the feed.
    SDL_BlendMode over = SDL_ComposeCustomBlendMode(
        SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
        SDL_BLENDOPERATION_ADD, SDL_BLENDFACTOR_ONE,
        SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
    ui.straight_alpha = SDL_SetTextureBlendMode(ui.chrome, over) != 0;
    if (ui.straight_alpha &&
        SDL_SetTextureBlendMode(ui.chrome, SDL_BLENDMODE_BLEND)) {
      ui.running = false;
      return;
    }
  }
  ui.ink = ui.night ? 0xf8f8fa : 0x141417;
  ui.sub = ui.night ? 0xb0b0b9 : 0x66676f;
  ui.back = ui.night ? 0x0b0b0e : WHITE;
  ui.fill = ui.night ? 0x242428 : 0xf2f2f6;
  ui.divider = ui.night ? 0x38383f : 0xdedee6;
  ui.paper = ui.night ? 0x1c1c20 : 0xffffff;
  ui.accent = ui.night ? 0xff5265 : 0xe21835;
  ui.c = cairo_create(ui.sheet);
  cairo_set_line_cap(ui.c, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(ui.c, CAIRO_LINE_JOIN_ROUND);
  ui.line = pango_cairo_create_layout(ui.c);
  ui.font = pango_font_description_from_string("Inter, Sans");
  color(ui.back, 1);
  cairo_paint(ui.c);
  ui.nh = ui.ns = ui.clip_top = 0;
  ui.clip_bottom = h;
  ui.asked_image = false;
  ui.redraw = false;
  if (ui.unavailable) {
    center(w / 2, h / 2 - 20, w - 68, 19, 620, ui.ink,
           "Library unavailable. The saved file was left intact.");
    button(CLOSE, w / 2 - 68, h / 2 + 35, 136, 47, ui.fill, ui.accent, "Close");
  } else if (ui.pin_mode)
    lock_view();
  else {
    if (ui.input)
      search_overlay();
    else if (ui.watch && !ui.compact)
      watch_view();
    else {
      feed_view();
      if (ui.watch && ui.compact)
        mini_player();
    }
    if (ui.popup)
      sheet(ui.popup);
  }
  if (!ui.full && !ui.input)
    box(w / 2. - 68, h - 10, 136, 5, 2.5, ui.ink, .68);
  if (ui.toast_until) {
    int width = MIN(w - 50, 428);
    int top = ui.watch && !ui.compact ? h - 97 : h - 162;
    box((w - width) / 2, top, width, 52, 26, ui.ink, .95);
    center(w / 2, top + 26, width - 28, 15, 575, ui.back, ui.message);
  }
  g_object_unref(ui.line);
  pango_font_description_free(ui.font);
  cairo_destroy(ui.c);
  cairo_surface_flush(ui.sheet);
  SDL_Rect bands[2];
  int count = overlay_bands(bands);
  for (int i = 0; i < count; ++i) {
    if (upload_band(bands[i])) {
      ui.running = false;
      return;
    }
  }
  ui.present = true;
}
static void present(void) {
  ui.present = false;
  Color clear = rows.enabled ? ui.back : 0;
  SDL_SetRenderDrawColor(ui.renderer, clear >> 16, (clear >> 8) & 255,
                         clear & 255, 255);
  SDL_RenderClear(ui.renderer);
  if (rows.enabled)
    show_rows();
  if (ui.watch && ui.frame && ui.width && ui.height && !ui.input &&
      !ui.pin_mode) {
    SDL_Rect r = ui.player;
    if (r.w > 0 && r.h > 0) {
      if (rows.enabled) {
        SDL_SetRenderDrawColor(ui.renderer, 0, 0, 0, 255);
        SDL_RenderFillRect(ui.renderer, &r);
      }
      double scale = (ui.compact ? 1. : MAX(ui.zoom, 1.)) *
                     MIN(r.w / (double)ui.width, r.h / (double)ui.height);
      int width = (int)round(ui.width * scale),
          height = (int)round(ui.height * scale);
      SDL_Rect dst = {r.x + (r.w - width) / 2, r.y + (r.h - height) / 2, width,
                      height};
      if (!ui.compact && ui.zoom > 1) {
        dst.x += round(ui.pan_x);
        dst.y += round(ui.pan_y);
        SDL_RenderSetClipRect(ui.renderer, &r);
      }
      SDL_RenderCopy(ui.renderer, ui.frame, NULL, &dst);
      if (!ui.compact && ui.zoom > 1)
        SDL_RenderSetClipRect(ui.renderer, NULL);
    }
  }
  if (ui.chrome && (!ui.full || ui.controls || ui.popup || ui.toast_until ||
                    ui.pin_mode || ui.input || ui.status != OP_PLAYING)) {
    SDL_Rect bands[2];
    int count = overlay_bands(bands);
    for (int i = 0; i < count; ++i)
      SDL_RenderCopy(ui.renderer, ui.chrome, &bands[i], &bands[i]);
  }
  SDL_RenderPresent(ui.renderer);
}
