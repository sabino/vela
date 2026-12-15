// The shell, the public SDK and both renderers share UTF-8 positions and
// scrolling. Fixtures are generated here, never from the clipboard or Home.
#define main desktop_entry
#include "mini.c"
#undef main
#include <assert.h>
static void render_selection(const char *name) {
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(s);
  assert(cairo_surface_status(s) == CAIRO_STATUS_SUCCESS);
  const char *dir = getenv("GESTURE_PREVIEW");
  if (name && dir) {
    char *path = g_strdup_printf("%s/%s-%d.png", dir, name, W);
    assert(!cairo_surface_write_to_png(s, path));
    g_free(path);
  }
  cairo_surface_destroy(s);
}
static VelaTextPosition point_at(int key, int offset) {
  struct text_target *f = selection.fields + key;
  assert(f->seen && f->l.layout);
  VelaTextPosition p = vela_text_position(&f->l, offset, false);
  p.y += p.height * .5;
  assert(vela_text_inside(f->l.bounds, p.x, p.y));
  return p;
}
static void tap_text(VelaTextPosition p) {
  begin(p.x + 1, p.y);
  end(p.x + 1, p.y, false);
}
static void check_menu_button(VelaTextAction act) {
  VelaTextMenu m = text_menu();
  int x = m.bounds.x;
  for (int i = 0; i < m.count; i++) {
    if (m.action[i] == act) {
      tap_text((VelaTextPosition){x + m.widths[i] * .5, m.bounds.y + 23, 1});
      return;
    }
    x += m.widths[i];
  }
  assert(!"Missing expected text command");
}
static int marks, handles, bars;
static void count_shape(void *ctx, VelaTextPart part, VelaRect r) {
  (void)ctx;
  assert(r.width > 0 && r.height > 0);
  assert(r.x >= 0 && r.y >= 0 && r.x + r.width <= W && r.y + r.height <= H);
  if (part == VELA_TEXT_MARK)
    marks++;
  if (part == VELA_TEXT_DOT)
    handles++;
  if (part == VELA_TEXT_BAR)
    bars++;
}
static void compare_lines(int offset) {
  selection.manual = true;
  selection.split = true;
  note.scroll = offset;
  cairo_surface_t *full = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(full);
  assert(collection.paint == text_strip && collection.view.capacity &&
         collection.offset == &note.scroll && selection.bands.layout);
  PangoLayout *p = selection.bands.layout;
  VelaRect b = collection.view.layout.bounds;
  cairo_surface_t *reference =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  cairo_t *cr = cairo_create(reference);
  vela_text_color(cr, paper(WHITE), 1);
  cairo_paint(cr);
  // Compare the tiled ARGB layer with a single uncropped ARGB layer.
  // Fontconfig on some hosts enables LCD subpixels on opaque targets.
  cairo_surface_t *whole =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H);
  cairo_t *text = cairo_create(whole);
  vela_text_color(text, lettering(INK), 1);
  cairo_move_to(text, 52, 109 - note.scroll);
  pango_cairo_show_layout(text, p);
  cairo_destroy(text);
  cairo_set_source_surface(cr, whole, 0, 0);
  cairo_paint(cr);
  cairo_surface_destroy(whole);
  cairo_destroy(cr);
  cairo_surface_flush(reference);
  int diff = 0, firstX = 0, firstY = 0, lastY = 0, drawn = 0, want = 0;
  for (int y = b.y; y < b.y + b.height; y++) {
    uint8_t *a = cairo_image_surface_get_data(full) +
                 y * cairo_image_surface_get_stride(full);
    uint8_t *z = cairo_image_surface_get_data(reference) +
                 y * cairo_image_surface_get_stride(reference);
    for (int x = b.x; x < b.x + b.width - 9; x++) {
      int bg = paper(WHITE) & 255;
      drawn += abs(a[4 * x] - bg) > 32;
      want += abs(z[4 * x] - bg) > 32;
      if (abs(a[4 * x] - z[4 * x]) > 15 ||
          abs(a[4 * x + 1] - z[4 * x + 1]) > 15 ||
          abs(a[4 * x + 2] - z[4 * x + 2]) > 15) {
        if (!diff) {
          firstX = x;
          firstY = y;
        }
        ++diff;
        lastY = y;
      }
    }
  }
  if (diff >= 16)
    fprintf(stderr,
            "Line mismatch %dx%d at %d, %d pixels (first %d,%d, last y %d), "
            "ink %d vs %d, page %d\n",
            W, H, offset, diff, firstX, firstY, lastY, drawn, want, page);
  assert(want > 100);
  assert(diff < 16);
  selection.split = false;
  cairo_surface_destroy(full);
  cairo_surface_destroy(reference);
}
static void check_notes(void) {
  go(NOTES);
  action(NOTE_NEW);
  assert(edit == NOTES);
  const char *sample =
      "The light on the coast\nCafé by the water. Choose an hour to walk along "
      "the shore, "
      "then watch the sky change colour across the bay. A quiet afternoon.\n"
      "São Paulo • العربية • 日本語\nCafé";
  add(sample);
  render_selection(NULL);
  assert(text_current() && text_current()->l.editable);
  int cafe = strstr(input, "Café") - input;
  VelaTextPosition p = point_at(FIELD_INPUT, cafe + 2);
  tap_text(p);
  tap_text(p);
  assert(selection.view.menu && vela_text_start(&selection.view) == cafe &&
         vela_text_end(&selection.view) == cafe + (int)strlen("Café"));
  render_selection("word");
  VelaTextPosition endpin = vela_text_position(
      &text_current()->l, vela_text_end(&selection.view), true);
  begin(endpin.x, endpin.y + endpin.height + 4);
  assert(selection.view.phase == VELA_TEXT_HANDLE);
  VelaTextPosition to =
      point_at(FIELD_INPUT, strstr(input, "quiet") - input + 3);
  motion(to.x, to.y + to.height * .5 + 4);
  assert(selection.view.magnifying && selection.view.caret > cafe + 40);
  render_selection("selection");
  marks = handles = bars = 0;
  vela_text_decorate(&selection.view, &text_current()->l, count_shape, NULL);
  assert(marks >= 2 && handles == 2 && bars == 2);
  end(to.x, to.y + to.height * .5 + 4, false);
  assert(selection.view.menu && !selection.view.magnifying);
  check_menu_button(VELA_TEXT_SELECT_ALL);
  assert(vela_text_start(&selection.view) == 0 &&
         vela_text_end(&selection.view) == (int)strlen(input));
  remember_key();
  add("A fresh page");
  assert(!strcmp(input, "A fresh page"));
  edit_key(K_UNDO - EDIT);
  assert(!strcmp(input, sample));
  render_selection(NULL);
  edit_key(31);
  assert(g_str_has_suffix(input, "Caf") && g_utf8_validate(input, -1, NULL));
  edit_key(K_UNDO - EDIT);
  render_selection(NULL);
  p = point_at(FIELD_INPUT, cafe + 1);
  begin(p.x, p.y);
  int64_t due = selection.view.due;
  assert(due > 0);
  text_tick(due - 1);
  assert(!selection.view.magnifying);
  text_tick(due);
  assert(selection.view.magnifying && selection.view.phase == VELA_TEXT_CARET);
  to = point_at(FIELD_INPUT, cafe + 3);
  motion(to.x, to.y);
  assert(note.cursor == cafe + 3 && !lists.physics.drag);
  VelaLoupe lens = vela_text_loupe(&selection.view, &text_current()->l, W, H);
  for (int i = -13; i <= 13; i++) {
    motion(to.x, to.y + i);
    assert(lens.frame.y ==
           vela_text_loupe(&selection.view, &text_current()->l, W, H).frame.y);
  }
  motion(to.x, to.y);
  render_selection("loupe");
  end(to.x, to.y, false);
  assert(!selection.view.magnifying && selection.view.menu);
  add("f");
  assert(strstr(input, "Caffé"));
  render_selection(NULL);
  for (int i = 0; i < 34; i++)
    add("\nSunset over the hills.");
  note.cursor = 0;
  selection.manual = false;
  render_selection(NULL);
  assert(note.max_scroll > 200 && !note.scroll);
  compare_lines(0);
  compare_lines(143);
  compare_lines(note.max_scroll);
  compare_lines(0);
  begin(161, 232);
  motion(161, 173);
  assert(lists.physics.drag && !selection.touching && !selection.view.due);
  end(161, 173, false);
  assert(lists.physics.coast);
  list_advance(lists.physics.coast + 36);
  assert(note.scroll > 59);
  render_selection(NULL);
  int stop = note.scroll;
  begin(170, 213);
  end(170, 213, false);
  assert(!lists.physics.coast && note.scroll == stop);
  note.scroll = 0;
  render_selection(NULL);
  p = point_at(FIELD_INPUT, cafe);
  begin(p.x, p.y);
  text_tick(selection.view.due);
  int bottom = text_current()->l.bounds.y + text_current()->l.bounds.height;
  motion(190, bottom - 2);
  assert(selection.scroll_at);
  text_tick(selection.scroll_at + 1);
  assert(note.scroll > 0 && selection.view.magnifying);
  end(190, bottom - 2, true);
  assert(!selection.view.due && !selection.scroll_at && !selection.touching);
  action(CANCEL);
  go(HOME);
  assert(!selection.active && !selection.fields[FIELD_INPUT].l.layout);
}
static void check_reading(void) {
  go(NOTES);
  select_note(0);
  strcpy(notes[0], "Tides\nA narrow channel between two islands.");
  render_selection(NULL);
  VelaTextPosition p = point_at(FIELD_NOTE, 11);
  tap_text(p);
  assert(!edit && selection.open_at);
  tap_text(p);
  assert(!edit && !selection.open_at && selection.view.menu);
  assert(vela_text_start(&selection.view) == 8 &&
         vela_text_end(&selection.view) == 14);
  render_selection("reader");
  assert(text_menu().count == 2);
  check_menu_button(VELA_TEXT_SELECT_ALL);
  assert(vela_text_end(&selection.view) == (int)strlen(notes[0]));
  go(CODEX);
  chat.view = 0;
  g_strlcpy(chat.question, "How long is a day?", sizeof chat.question);
  g_strlcpy(chat.reply, "A solar day lasts about **24 hours**.",
            sizeof chat.reply);
  render_selection(NULL);
  p = point_at(FIELD_MESSAGE + 1, 4);
  tap_text(p);
  tap_text(p);
  assert(selection.view.menu && vela_text_start(&selection.view) == 2 &&
         vela_text_end(&selection.view) == 7);
  render_selection("chat-word");
  action(WRITE_CHAT);
  add("Hello coast");
  render_selection(NULL);
  p = point_at(FIELD_INPUT, 7);
  tap_text(p);
  tap_text(p);
  assert(selection.view.menu && vela_text_start(&selection.view) == 6 &&
         vela_text_end(&selection.view) == 11);
  add("world");
  assert(!strcmp(input, "Hello world"));
  cancel_edit();
  clear_metrics();
  go(HOME);
}
static int draw_calls;
static void draw_test_row(void *ctx, cairo_t *cr, const VelaCell *cell) {
  (void)ctx;
  draw_calls++;
  cairo_set_source_rgb(cr, .3, .5, .9);
  cairo_rectangle(cr, cell->bounds.x, cell->bounds.y, 40, 24);
  cairo_fill(cr);
}
static void check_components(void) {
  VelaListView v = {0};
  VelaListLayout a = {{3, 9, 707, 382}, 100000, 3, 57};
  VelaListDataSource source = {.displayCell = draw_test_row};
  assert(vela_list_configure(&v, a, source, 1));
  assert(v.capacity < 20 && v.capacity > 7);
  cairo_surface_t *s =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 720, 410);
  cairo_t *c = cairo_create(s);
  vela_list_draw(&v, c, 0);
  int first = draw_calls;
  assert(first == 21);
  vela_list_draw(&v, c, 5);
  assert(draw_calls == first);
  vela_list_draw(&v, c, 117);
  assert(draw_calls == first + 6);
  for (int i = 0; i < 18; i++) {
    VelaRect r = vela_list_cell(a, i, 0);
    assert(vela_list_item(a, 0, r.x, r.y) == i);
    assert(vela_list_item(a, 0, r.x + r.width - .01, r.y + r.height - .01) ==
           i);
  }
  assert(vela_list_item(a, 0, 2, 80) == -1);
  vela_list_reload_row(&v, 3);
  vela_list_draw(&v, c, 117);
  assert(draw_calls == first + 9);
  assert(vela_list_configure(&v, a, source, 2) && !vela_row_cached(&v, 3));
  vela_list_dispose(&v);
  cairo_destroy(c);
  cairo_surface_destroy(s);
  VelaScrollView f = {0};
  vela_scroll_configure(&f, 50, 6000, 480);
  vela_scroll_begin(&f, 301, 90);
  assert(!vela_scroll_move(&f, 295, 98));
  assert(vela_scroll_move(&f, 227, 127) && f.drag);
  assert(vela_scroll_end(&f, 130, false, false) && f.coast);
  VelaScrollView slow = f;
  for (int i = 140; i < 430; i += 10)
    vela_scroll_advance(&f, i);
  vela_scroll_advance(&f, 430);
  vela_scroll_advance(&slow, 430);
  assert(fabs(f.offset - slow.offset) < .01 && f.offset > 124);
  vela_scroll_begin(&f, 200, 440);
  assert(vela_scroll_end(&f, 441, false, false) && !f.coast);
  vela_scroll_begin(&f, 500, 450);
  vela_scroll_move(&f, 405, 500);
  assert(vela_scroll_end(&f, 501, false, true) && !f.coast);
}
int main(void) {
  char dir[] = "./vela-text-XXXXXX";
  config = mkdtemp(dir);
  assert(config);
  offline = true;
  assert(!setenv("VELA_DEMO_ROOT", config, 1));
  assert(!setenv("VELA_DEMO_PROJECTS", config, 1));
  inter();
  prefs();
  tick();
  check_components();
  for (int i = 0; i < 2; i++) {
    W = i ? 1024 : 768;
    H = i ? 728 : 984;
    dark = i;
    check_notes();
    check_reading();
  }
  puts("PASS shared cell reuse, deceleration, Unicode, word selection, "
       "handles, magnification, edge scroll, replacement, Undo and Codex text");
  return 0;
}
