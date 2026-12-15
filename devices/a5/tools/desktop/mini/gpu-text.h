// A small atlas and the existing app texture are sufficient for selection.
// No glReadPixels, compositor screenshot or re-layout on a caret drag.
enum { INK_WIDTH = 64, INK_HEIGHT = 16, TEXT_PAD = 12 };
static struct {
  struct texture atlas, glass, menu;
  Color accent, paper;
  int style;
  VelaTextMenu geometry;
  VelaTextAction action;
  bool menuDark;
} ink_text;

static void drop_text_textures(void) {
  drop_texture(&ink_text.atlas);
  drop_texture(&ink_text.glass);
  drop_texture(&ink_text.menu);
  ink_text = (typeof(ink_text)){0};
}
static void prepare_text_ink(struct text_target *f) {
  if (ink_text.atlas.id && ink_text.accent == f->accent &&
      ink_text.paper == f->paper)
    return;
  ink_text.accent = f->accent;
  ink_text.paper = f->paper;
  cairo_surface_t *s =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, INK_WIDTH, INK_HEIGHT);
  cairo_t *cr = cairo_create(s);
  VelaTextInk ink = {cr, f->accent};
  vela_text_shape(&ink, VELA_TEXT_MARK, (VelaRect){0, 0, 16, 16});
  vela_text_shape(&ink, VELA_TEXT_BAR, (VelaRect){16, 0, 16, 16});
  vela_text_shape(&ink, VELA_TEXT_DOT, (VelaRect){34, 2, 12, 12});
  vela_text_color(cr, f->paper, 1);
  cairo_rectangle(cr, 48, 0, 16, 16);
  cairo_fill(cr);
  cairo_destroy(cr);
  upload(&ink_text.atlas, s);
  cairo_surface_destroy(s);
}
static void gpu_text_part(void *context, VelaTextPart part, VelaRect r) {
  (void)context;
  if (gpu.vertices > COUNT(gpu.triangles) - 6)
    flush_batch(ink_text.atlas, true);
  float u = (8 + 16 * part) / (float)INK_WIDTH;
  if (part == VELA_TEXT_DOT)
    quad(r.x + r.width * .5, r.y + r.height * .5, 16, 16, 0, 32.f / INK_WIDTH,
         0, 48.f / INK_WIDTH, 1);
  else
    quad(r.x + r.width * .5, r.y + r.height * .5, r.width, r.height, 0, u, .5,
         u, .5);
}
static void draw_text_glass(struct text_target *f) {
  VelaLoupe lens = vela_text_loupe(&selection.view, &f->l, W, H);
  VelaRect b = lens.frame, r = lens.source;
  int w = b.width + 2 * TEXT_PAD, h = b.height + 2 * TEXT_PAD;
  if (!b.width)
    return;
  int style = dark + b.width * 2 + b.height * 512;
  if (!ink_text.glass.id || ink_text.style != style) {
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(s);
    vela_text_glass(cr, (VelaRect){TEXT_PAD, TEXT_PAD, b.width, b.height},
                    dark);
    cairo_destroy(cr);
    upload(&ink_text.glass, s);
    cairo_surface_destroy(s);
    ink_text.style = style;
  }
  // Clip to this field. Even on the first line a nearby control cannot be
  // magnified. A matching paper color fills the rest of the lens.
  VelaRect clip = vela_text_clip(r, f->l.bounds);
  if (clip.width < r.width || clip.height < r.height) {
    double u = 56. / INK_WIDTH;
    rounded_region(ink_text.atlas, b.x, b.y, b.width, b.height, b.height * .5,
                   u, .5, 0, 0);
    api.glEnable(GL_SCISSOR_TEST);
    api.glScissor(b.x + (clip.x - r.x) * 2,
                  H - b.y - (clip.y - r.y + clip.height) * 2, clip.width * 2,
                  clip.height * 2);
  }
  rounded_region(gpu.app, b.x, b.y, b.width, b.height, b.height * .5,
                 r.x / (double)W, r.y / (double)H, r.width / (double)W,
                 r.height / (double)H);
  api.glDisable(GL_SCISSOR_TEST);
  int top = MAX(b.y + 3, (int)round(lens.cursorTop)),
      bottom = MIN(b.y + b.height - 3, (int)round(lens.cursorBottom));
  if (bottom > top && lens.cursorX > b.x + 12 &&
      lens.cursorX < b.x + b.width - 12) {
    gpu_text_part(
        NULL, VELA_TEXT_BAR,
        (VelaRect){(int)round(lens.cursorX) - 1, top, 3, bottom - top});
    flush_batch(ink_text.atlas, true);
  }
  quad(b.x + b.width * .5, b.y + b.height * .5, w, h, 0, 0, 0, 1, 1);
  flush_batch(ink_text.glass, true);
}
static void gpu_text_menu(void) {
  VelaTextMenu m = text_menu();
  if (!m.count)
    return;
  int x = m.bounds.x, y = m.bounds.y;
  int w = m.bounds.width + 2 * TEXT_PAD, h = m.bounds.height + 2 * TEXT_PAD;
  m.bounds.x = m.bounds.y = TEXT_PAD;
  if (!ink_text.menu.id || ink_text.action != selection.menu ||
      ink_text.menuDark != dark || memcmp(&m, &ink_text.geometry, sizeof m)) {
    cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    cairo_t *cr = cairo_create(s);
    vela_text_paint_menu(cr, m, dark, selection.menu);
    cairo_destroy(cr);
    upload(&ink_text.menu, s);
    cairo_surface_destroy(s);
    ink_text.geometry = m;
    ink_text.action = selection.menu;
    ink_text.menuDark = dark;
  }
  quad(x + m.bounds.width * .5, y + m.bounds.height * .5, w, h, 0, 0, 0, 1, 1);
  flush_batch(ink_text.menu, true);
}
static void gpu_text_draw(void) {
  struct text_target *f = text_current();
  if (!f)
    return;
  prepare_text_ink(f);
  vela_text_decorate(&selection.view, &f->l, gpu_text_part, NULL);
  flush_batch(ink_text.atlas, true);
  if (selection.view.magnifying)
    draw_text_glass(f);
  else if (selection.view.menu)
    gpu_text_menu();
}
