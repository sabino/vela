// The card grid can span many pages, but at most two pages intersect the
// display. Keep those as sprites only while the switcher is in front.
// The settled frame remains a complete image for transitions back into apps.
static struct {
  struct texture backdrop, dots;
  struct {
    struct texture image;
    int index, width, height, id, serial;
    int64_t used;
    cairo_surface_t *preview;
  } tiles[12];
  int width, height;
} grid_gpu;
static void drop_task_grid(void) {
  drop_texture(&grid_gpu.backdrop);
  drop_texture(&grid_gpu.dots);
  for (int i = 0; i < COUNT(grid_gpu.tiles); i++)
    drop_texture(&grid_gpu.tiles[i].image);
}
static void prepare_task_wall(void) {
  if (grid_gpu.backdrop.id && W == grid_gpu.width && H == grid_gpu.height)
    return;
  drop_task_grid();
  grid_gpu.width = W;
  grid_gpu.height = H;
  int count = nh;
  bool art = fixed_art;
  fixed_art = true;
  cairo_surface_t *bg = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw_start(bg);
  task_chrome(false);
  draw_end();
  upload(&grid_gpu.backdrop, bg);
  cairo_surface_destroy(bg);
  cairo_surface_t *dots =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 16, 16 * 9);
  draw_start(dots);
  for (int i = 0; i <= 8; i++)
    dot(8, 8 + i * 16, 3.35 + i * .65 / 8, WHITE, .36 + i * .58 / 8);
  draw_end();
  upload(&grid_gpu.dots, dots);
  cairo_surface_destroy(dots);
  fixed_art = art;
  nh = count;
}
static bool task_sprite(int i, struct task_rect box, bool paint) {
  struct card c = tasks.cards[i];
  typeof(grid_gpu.tiles[0]) *tile = &grid_gpu.tiles[i % COUNT(grid_gpu.tiles)];
  int w = box.w + 20, h = box.h + 80;
  cairo_surface_t *preview = task_preview(&c);
  bool refresh = !tile->image.id || tile->index != i || tile->width != w ||
                 tile->height != h || tile->id != c.id ||
                 tile->serial != c.serial || tile->used != c.used ||
                 tile->preview != preview;
  if (refresh) {
    bool art = fixed_art;
    int count = nh;
    fixed_art = true;
    cairo_surface_t *image =
        cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    draw_start(image);
    draw_task_card(c, 10, 70, box.w, box.h);
    draw_end();
    upload(&tile->image, image);
    cairo_surface_destroy(image);
    tile->index = i;
    tile->width = w;
    tile->height = h;
    tile->id = c.id;
    tile->serial = c.serial;
    tile->used = c.used;
    tile->preview = preview;
    fixed_art = art;
    nh = count;
  }
  if (paint) {
    quad(box.x - 10 + w * .5, box.y - 70 + h * .5, w, h, 0, 0, 0, 1, 1);
    flush_batch(tile->image, true);
  }
  return refresh;
}
static void gpu_task_grid(bool paint) {
  if (!grid_gpu.backdrop.id && !paint) {
    prepare_task_wall();
    return;
  }
  prepare_task_wall();
  if (paint)
    full(grid_gpu.backdrop);
  int focused = tasks.dy ? tasks.held : -1;
  for (int i = 0; i < tasks.total; i++) {
    struct task_rect box = task_rect_at(i);
    if (i == focused || box.x >= W + 10 || box.x + box.w <= -10)
      continue;
    // Warm at most one sprite on each frame of the entry animation.
    if (task_sprite(i, box, paint) && !paint)
      return;
  }
  if (!paint) {
    // Cache the leading column of the next page first. A horizontal drag
    // can then expose both rows without two simultaneous rasterizations.
    // This uses the same two-page ring, at most one new tile per frame.
    int batch = switch_count(), cols = switch_columns(),
        first = tasks.first + batch;
    bool backwards = first >= tasks.total;
    if (backwards)
      first = tasks.first - batch;
    if (first >= 0)
      for (int k = 0; k < batch; k++) {
        int col = backwards ? cols - 1 - k / 2 : k / 2;
        int i = first + col + (k % 2) * cols;
        if (i < tasks.total && task_sprite(i, task_rect_at(i), false))
          break;
      }
    return;
  }
  if (focused >= 0 && focused < tasks.total)
    task_sprite(focused, task_rect_at(focused), true);
  int n = task_pages();
  if (n <= 1)
    return;
  double now = CLAMP(task_offset(), 0., n - 1.);
  int from = CLAMP((int)round(now) - 5, 0, MAX(0, n - 11)),
      to = MIN(n, from + 11);
  for (int i = from; i < to; i++) {
    int step = round(8 * MAX(0., 1. - fabs(i - now)));
    quad(W * .5 + (i - (from + to - 1) * .5) * 17, H - 54, 16, 16, 0, 0,
         step / 9.f, 1, (step + 1) / 9.f);
  }
  flush_batch(grid_gpu.dots, true);
}
