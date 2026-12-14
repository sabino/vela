// SPDX-License-Identifier: GPL-3.0-only
// A short ring of rendered rows for the scrolling surface. Keep the title,
// transport and bottom toolbar in their own texture. A position change just
// chooses source rectangles. Typographic layout happens on a cache miss.
enum { ROW_SLOTS = 10 };
struct RowTile {
  SDL_Texture *texture;
  int row;
  uint32_t content;
  uint64_t age;
};
static struct {
  struct feed *feed;
  SDL_Rect clip;
  int step, cols, width, rows, style, count;
  bool enabled, related, deck, idle;
  struct RowTile items[ROW_SLOTS];
  uint64_t age;
  unsigned paints, frames;
} rows;
static void release_rows(void) {
  for (int i = 0; i < ROW_SLOTS; i++)
    if (rows.items[i].texture)
      SDL_DestroyTexture(rows.items[i].texture);
  rows = (typeof(rows)){0};
}
static void bind_rows(struct feed *f, int x, int y, int width, int height,
                      int step, int cols, bool deck) {
  int style =
      (f == &ui.related ? 40 : ui.tab) + ui.night * 100 + (deck ? 10 : 0);
  if (rows.feed != f || rows.step != step || rows.width != width ||
      rows.cols != cols || rows.style != style)
    release_rows();
  rows.feed = f;
  rows.step = step;
  rows.width = width;
  rows.cols = cols;
  rows.style = style;
  rows.related = f == &ui.related;
  rows.deck = deck;
  rows.rows = (f->count + cols - 1) / cols;
  rows.clip = (SDL_Rect){x, y, width, height};
  rows.count = MIN(ROW_SLOTS, (height + step - 1) / step + 3);
  rows.enabled = true;
  // The rest of the frame can still contain controls, toast and dim sheets.
  cairo_save(ui.c);
  cairo_set_operator(ui.c, CAIRO_OPERATOR_CLEAR);
  cairo_rectangle(ui.c, x, y, width, height);
  cairo_fill(ui.c);
  cairo_restore(ui.c);
}
static int row_hit(int x, int y) {
  if (!rows.enabled || !in(rows.clip, x, y) || ui.popup || ui.input ||
      ui.pin_mode || ui.unavailable)
    return 0;
  int local = y - rows.clip.y + rows.feed->offset;
  int row = local / rows.step, top = local % rows.step;
  if (rows.related)
    return row < rows.feed->count && top < rows.step - 6 ? RELATED + row : 0;
  int width = (rows.width - 46 - 18 * (rows.cols - 1)) / rows.cols;
  x -= 23;
  if (x < 0)
    return 0;
  int col = x / (width + 18), offset = x % (width + 18),
      index = row * rows.cols + col;
  if (col >= rows.cols || offset >= width || index >= rows.feed->count)
    return 0;
  if (ui.tab == FOLLOWING) {
    if (top >= 102)
      return 0;
    return offset >= width - 48 ? MENU + index : VIDEO + index;
  }
  if (top >= rows.step - 8)
    return 0;
  if (offset >= width - 43 && top >= rows.step - 110 && top < rows.step - 57)
    return MENU + index;
  return VIDEO + index;
}
static void card_view(OpVideo *v, int x, int w) {
  if (ui.tab == FOLLOWING) {
    box(x, 0, w, 102, 20, ui.fill, 1);
    mono(x + 40, 51, 24, v->by);
    label(x + 82, 38, w - 128, 17, 680, ui.ink, v->by);
    label(x + 82, 65, w - 135, 14, 520, ui.sub, "View channel");
    glyph(MENU, x + w - 24, 48, ui.sub, 20);
    return;
  }
  int h = rows.step - 112;
  image(v, x, 0, w, h, 16);
  if (op_saved(&ui.lib, v->id) >= 0) {
    disc(x + w - 23, 23, 15, 0x09090b, .67);
    glyph(SAVE, x + w - 23, 23, WHITE, 16);
  }
  mono(x + 19, h + 32, 18, v->by);
  text_box(x + 48, h + 11, w - 78, 42, 16, 655, ui.ink, 0, 2, v->title);
  label(x + 48, h + 65, w - 61, 14, 525, ui.sub, v->by);
  label(x + 48, h + 85, w - 55, 13, 465, ui.sub, v->detail);
  glyph(MENU, x + w - 13, h + 26, ui.sub, 19);
}
static void related_view(OpVideo *v) {
  int w = rows.width, tw = rows.deck ? w : MIN(181, (w - 90) * .41),
      th = tw * 9 / 16;
  image(v, 0, 0, tw, th, 13);
  int xx = rows.deck ? 0 : tw + 15, top = rows.deck ? th + 9 : 4,
      ww = rows.deck ? w : w - tw - 22;
  text_box(xx, top, ww, 43, 16, 645, ui.ink, 0, 2, v->title);
  label(xx, top + 56, ww, 14, 500, ui.sub, v->by);
  if (!rows.deck && rows.step > 96)
    label(xx, top + 79, ww, 13, 465, ui.sub, v->detail);
}
static struct RowTile *find_row(int index) {
  for (int i = 0; i < rows.count; i++) {
    struct RowTile *r = &rows.items[i];
    if (r->texture && r->row == index)
      return r;
  }
  return NULL;
}
static uint32_t row_hash(int index, bool ask) {
  uint32_t h = 2166136261u;
  for (int j = 0; j < rows.cols; j++) {
    int i = index * rows.cols + j;
    if (i >= rows.feed->count)
      break;
    OpVideo *v = &rows.feed->v[i];
    h = (h ^ g_str_hash(v->id)) * 16777619U;
    h = (h ^ g_str_hash(v->title)) * 16777619U;
    h = (h ^ (uint32_t)(op_saved(&ui.lib, v->id) + 1)) * 16777619U;
    h = (h ^ (uint32_t)op_resume(&ui.lib, v->id)) * 16777619U;
    h = (h ^ g_str_hash(v->detail) ^ g_str_hash(v->by)) * 16777619U;
    if (rows.related || ui.tab != FOLLOWING) {
      cairo_surface_t *pic = ask ? thumbnail(v->id) : NULL;
      h = (h ^ (pic != NULL)) * 16777619U;
    }
  }
  return h;
}
static SDL_Texture *row_art(int index) {
  struct RowTile *tile = find_row(index);
  if (tile && (ui.dragging || ui.coast)) {
    tile->age = ++rows.age;
    return tile->texture;
  }
  uint32_t id = row_hash(index, true);
  if (tile && tile->content == id) {
    tile->age = ++rows.age;
    return tile->texture;
  }
  if (!tile) {
    tile = rows.items;
    for (int i = 1; i < rows.count; i++)
      if (rows.items[i].age < tile->age)
        tile = rows.items + i;
  }
  if (!tile->texture) {
    tile->texture =
        SDL_CreateTexture(ui.renderer, SDL_PIXELFORMAT_ARGB8888,
                          SDL_TEXTUREACCESS_STATIC, rows.width, rows.step);
    if (!tile->texture)
      return NULL;
    SDL_SetTextureBlendMode(tile->texture, SDL_BLENDMODE_NONE);
  }
  cairo_surface_t *surface =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, rows.width, rows.step);
  if (cairo_surface_status(surface)) {
    cairo_surface_destroy(surface);
    return NULL;
  }
  ui.c = cairo_create(surface);
  ui.line = pango_cairo_create_layout(ui.c);
  ui.font = pango_font_description_from_string("Inter, Sans");
  cairo_set_line_cap(ui.c, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(ui.c, CAIRO_LINE_JOIN_ROUND);
  color(ui.back, 1);
  cairo_paint(ui.c);
  int width = (rows.width - 46 - 18 * (rows.cols - 1)) / rows.cols;
  for (int j = 0; j < rows.cols; j++) {
    int i = index * rows.cols + j;
    if (i >= rows.feed->count)
      break;
    if (rows.related)
      related_view(rows.feed->v + i);
    else
      card_view(rows.feed->v + i, 23 + j * (width + 18), width);
  }
  g_object_unref(ui.line);
  pango_font_description_free(ui.font);
  cairo_destroy(ui.c);
  cairo_surface_flush(surface);
  int rc = SDL_UpdateTexture(tile->texture, NULL,
                             cairo_image_surface_get_data(surface),
                             cairo_image_surface_get_stride(surface));
  cairo_surface_destroy(surface);
  if (rc < 0) {
    SDL_DestroyTexture(tile->texture);
    *tile = (struct RowTile){0};
    return NULL;
  }
  tile->row = index;
  tile->age = ++rows.age;
  tile->content = id;
  rows.paints++;
  return tile->texture;
}
static void show_rows(void) {
  if (!rows.enabled)
    return;
  ui.asked_image = false;
  SDL_Rect view = rows.clip;
  int pos = rows.feed->offset;
  int first = pos / rows.step,
      last = MIN((pos + view.h - 1) / rows.step, rows.rows - 1);
  SDL_SetRenderDrawColor(ui.renderer, ui.back >> 16, (ui.back >> 8) & 255,
                         ui.back & 255, 255);
  SDL_RenderFillRect(ui.renderer, &view);
  for (int j = first; j <= last; j++) {
    SDL_Texture *art = row_art(j);
    int top = j * rows.step - pos, start = MAX(0, -top);
    int height = MIN(rows.step - start, view.h - MAX(0, top));
    if (art && height > 0) {
      SDL_Rect from = {0, start, view.w, height};
      SDL_Rect to = {view.x, view.y + MAX(0, top), view.w, height};
      SDL_RenderCopy(ui.renderer, art, &from, &to);
    }
  }
  // Draw a 3-pixel scroll thumb instead of uploading the view again.
  if ((ui.dragging || ui.coast) && rows.feed->max > 0) {
    int hi = MAX(22, view.h * view.h / (rows.feed->max + view.h));
    int dy = (view.h - hi) * pos / rows.feed->max;
    SDL_SetRenderDrawColor(ui.renderer, 133, 133, 141, 255);
    SDL_Rect mark = {view.x + view.w - 5, view.y + dy, 3, hi};
    SDL_RenderFillRect(ui.renderer, &mark);
  }
  rows.frames++;
  if (!ui.dragging && !ui.coast && !ui.down && !ui.popup && !ui.input &&
      !ui.watch && rows.feed->count) {
    // A bounded overscan row on each side. Settle all visible thumbnails
    // first. The idle callback queues at most one extra row at a time.
    rows.idle = (last + 1 < rows.rows && !find_row(last + 1)) ||
                (first > 0 && !find_row(first - 1));
    if (!ui.asked_image && last + 1 < rows.rows && find_row(last + 1))
      row_art(last + 1);
    if (!ui.asked_image && first > 0 && find_row(first - 1))
      row_art(first - 1);
  } else
    rows.idle = false;
}
static void prepare_margin(void) {
  if (!rows.enabled || !rows.idle || ui.down || ui.dragging || ui.coast ||
      ui.watch || ui.input || ui.popup)
    return;
  int first = rows.feed->offset / rows.step,
      last =
          MIN((rows.feed->offset + rows.clip.h - 1) / rows.step, rows.rows - 1);
  rows.idle = false;
  if (last + 1 < rows.rows && !find_row(last + 1)) {
    row_art(last + 1);
    rows.idle = first > 0 && !find_row(first - 1);
  } else if (first > 0 && !find_row(first - 1))
    row_art(first - 1);
}
static bool scroll_rows(void) {
  if (!rows.enabled || ui.popup || ui.input ||
      ui.scroll.offset != &rows.feed->offset)
    return false;
  if (ui.scroll.max > *ui.scroll.offset && rows.feed->loading == false &&
      *rows.feed->cursor && *ui.scroll.offset + rows.clip.h > ui.scroll.max)
    request_more(rows.feed);
  ui.present = true;
  return true;
}
