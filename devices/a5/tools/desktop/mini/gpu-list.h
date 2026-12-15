// Reuse ARGB rows on the SGX. Draw only within the viewport, clipping by UV
// instead of changing GL scissor state. A changing row replaces one texture.
static struct {
  unsigned generation;
  struct texture plate, indicator;
  struct {
    struct texture image;
    unsigned serial;
  } row[VELA_ROW_LIMIT];
} strips;
static void drop_list_textures(void) {
  if (!strips.plate.id)
    return;
  drop_texture(&strips.plate);
  drop_texture(&strips.indicator);
  for (int i = 0; i < VELA_ROW_LIMIT; i++)
    drop_texture(&strips.row[i].image);
  strips = (typeof(strips)){0};
}
static bool prepare_list_row(int row) {
  VelaListView *view = &collection.view;
  VelaReusableRow *r = vela_list_row(view, row);
  if (!r)
    return false;
  int slot = row % view->capacity;
  if (!strips.row[slot].image.id || strips.row[slot].serial != r->serial) {
    upload(&strips.row[slot].image, r->pixels);
    strips.row[slot].serial = r->serial;
  }
  return true;
}
static bool gpu_list_ready(bool moving) {
  if (!collection.registered || !collection.plate || collection.page != page ||
      !collection.view.capacity || !collection.offset || panel) {
    drop_list_textures();
    return false;
  }
  if (!strips.plate.id || strips.generation != collection.generation) {
    drop_list_textures();
    strips.generation = collection.generation;
    upload(&strips.plate, collection.plate);
    cairo_surface_t *dot =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 3, 8);
    cairo_t *ctx = cairo_create(dot);
    cairo_set_source_rgba(ctx, .52, .53, .57, .74);
    cairo_paint(ctx);
    cairo_destroy(ctx);
    upload(&strips.indicator, dot);
    cairo_surface_destroy(dot);
  }
  VelaListLayout a = collection.view.layout;
  int offset = *collection.offset;
  int last =
      MIN(vela_list_rows(a) - 1, (offset + a.bounds.height - 1) / a.rowHeight);
  for (int i = offset / a.rowHeight; i <= last; i++)
    if (!prepare_list_row(i))
      return false;
  if (moving)
    retarget_cells();
  return true;
}
static void gpu_list_draw(void) {
  VelaListView *v = &collection.view;
  VelaListLayout a = v->layout;
  VelaRect b = a.bounds;
  int offset = *collection.offset;
  double x = b.x + b.width * .5;
  quad(x, b.y + b.height * .5, b.width, b.height, 0, 0, 0, 1, 1);
  flush_batch(strips.plate, false);
  for (int row = offset / a.rowHeight; row < vela_list_rows(a); row++) {
    int y = b.y + row * a.rowHeight - offset;
    int start = MAX(b.y, y), end = MIN(b.y + b.height, y + a.rowHeight);
    if (end <= start)
      break;
    quad(x, (start + end) * .5, b.width, end - start, 0, 0,
         (start - y) / (float)a.rowHeight, 1, (end - y) / (float)a.rowHeight);
    flush_batch(strips.row[row % v->capacity].image, true);
  }
  VelaRect r = vela_list_indicator(b, offset, lists.focus.max);
  quad(r.x + r.width * .5, r.y + r.height * .5, r.width, r.height, 0, 0, 0, 1,
       1);
  flush_batch(strips.indicator, true);
}
// Pay for one nearby row at a time while the opening transition already
// has a frame callback. Never schedule a timer just to prefetch.
static void warm_list(void) {
  VelaListView *v = &collection.view;
  if (!strips.plate.id || !collection.registered || !collection.offset ||
      strips.generation != collection.generation || !v->capacity)
    return;
  VelaListLayout a = v->layout;
  int start = *collection.offset / a.rowHeight;
  int end = MIN(vela_list_rows(a) - 1,
                (*collection.offset + a.bounds.height - 1) / a.rowHeight);
  int extra = v->capacity - (end - start + 1);
  int first =
      CLAMP(start - extra / 3, 0, MAX(0, vela_list_rows(a) - v->capacity));
  for (int i = first; i < first + v->capacity; i++) {
    if (!vela_row_cached(v, i)) {
      prepare_list_row(i);
      return;
    }
  }
}
