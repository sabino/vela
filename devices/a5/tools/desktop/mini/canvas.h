// A compact vector sketchbook. Coordinates are normalized for rotation and
// only the user's strokes are saved. The backing image lives while visible.
enum {
  STROKE = 8600,
  PEN_UNDO,
  PEN_REDO,
  PEN_WIDTH,
  PEN_CLEAR,
  PEN_EXPORT,
  PEN_RESET,
  PEN_COLOR = 8610,
  BOARD_TAB = 8620
};
struct mark {
  uint16_t x, y;
  uint8_t ink, width, first, unused;
};
static struct {
  struct mark *marks;
  int count, total, color, weight, tab;
  bool confirm, down, loading, failed, damage;
  int x0, y0, x1, y1;
  cairo_t *pen;
  int width, height;
  cairo_surface_t *sheet;
} board;
static Color pens[] = {0x1a1b20, 0x007aff, 0xff3b30, 0xff9f0a,
                       0x29b65b, 0x8e57dc, 0xffffff};
static int pen_widths[] = {3, 8, 17};
static void discard_sheet(void) {
  if (board.pen)
    cairo_destroy(board.pen);
  board.pen = NULL;
  discard(&board.sheet);
  board.damage = false;
}
#include "drawing-store.h"
static void free_board(void) {
  discard_sheet();
  board.loading = board.failed = false;
  g_clear_pointer(&board.marks, g_free);
  board.count = board.total = 0;
  board.down = false;
}
static void open_board(int tab) {
  if (tab < 0 || tab >= COUNT(drawings))
    return;
  free_board();
  board.tab = tab;
  board.confirm = false;
  board.marks = g_new0(struct mark, 8192);
  load_drawing();
}
static void mark_damage(double x, double y, int margin) {
  int x0 = MAX(0, (int)x - margin), x1 = MIN(board.width, (int)x + margin + 1);
  int y0 = MAX(0, (int)y - margin), y1 = MIN(board.height, (int)y + margin + 1);
  board.x0 = board.damage ? MIN(board.x0, x0) : x0;
  board.y0 = board.damage ? MIN(board.y0, y0) : y0;
  board.x1 = board.damage ? MAX(board.x1, x1) : x1;
  board.y1 = board.damage ? MAX(board.y1, y1) : y1;
  board.damage = true;
}
static bool ink_ready(void) {
  return board.damage && board.sheet && !dirty && page == FREEFORM && !edit &&
         !panel && !clock_app.ringing && !*notice && W == board.width + 50 &&
         H == board.height + 207 &&
         !((board.x0 < 19 || board.x1 > board.width - 19) &&
           (board.y0 < 19 || board.y1 > board.height - 19));
}
static void paint_mark(cairo_t *cr, int i) {
  struct mark p = board.marks[i], prev = i ? board.marks[i - 1] : p;
  Color c = pens[p.ink % COUNT(pens)];
  double x = p.x * board.width / 65535., y = p.y * board.height / 65535.;
  double w = pen_widths[p.width % 3];
  cairo_set_source_rgb(cr, (c >> 16) / 255., ((c >> 8) & 255) / 255.,
                       (c & 255) / 255.);
  if (p.first || !i) {
    cairo_arc(cr, x, y, w * .5, 0, 2 * M_PI);
    cairo_fill(cr);
  } else {
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, w);
    cairo_move_to(cr, prev.x * board.width / 65535.,
                  prev.y * board.height / 65535.);
    cairo_line_to(cr, x, y);
    cairo_stroke(cr);
  }
}
static void board_point(double x, double y, bool first) {
  if (board.loading || board.failed || !board.sheet || !board.marks ||
      (!first && !board.down))
    return;
  if (board.count >= 8192) {
    if (first)
      message("Board full. Use another board or undo a stroke.");
    return;
  }
  int xx = CLAMP((x - 25) / board.width * 65535, 0, 65535),
      yy = CLAMP((y - 92) / board.height * 65535, 0, 65535);
  if (!first && board.count &&
      hypot(board.marks[board.count - 1].x - xx,
            board.marks[board.count - 1].y - yy) < 95)
    return;
  if (first && (!board.count || board.count < board.total || board.confirm))
    dirty = true;
  board.down = true;
  board.confirm = false;
  int radius = pen_widths[board.weight] / 2 + 3;
  if (!first && board.count) {
    struct mark m = board.marks[board.count - 1];
    mark_damage(m.x * board.width / 65535., m.y * board.height / 65535.,
                radius);
  }
  mark_damage(xx * board.width / 65535., yy * board.height / 65535., radius);
  board.marks[board.count] =
      (struct mark){xx, yy, board.color, board.weight, first, 0};
  if (!board.pen)
    board.pen = cairo_create(board.sheet);
  paint_mark(board.pen, board.count++);
  board.total = board.count;
}
static void finish_stroke(bool cancelled) {
  if (!board.down)
    return;
  board.down = false;
  if (board.pen)
    cairo_destroy(board.pen);
  board.pen = NULL;
  if (cancelled) {
    while (board.count && !board.marks[--board.count].first) {
    }
    board.total = board.count;
    discard_sheet();
    dirty = true;
  } else
    save_board();
}
static void board_action(int id) {
  if ((board.loading || board.failed) &&
      (id < BOARD_TAB || id >= BOARD_TAB + 3))
    return;
  if (id != PEN_CLEAR)
    board.confirm = false;
  if (id == PEN_UNDO && board.count) {
    while (board.count && !board.marks[--board.count].first) {
    }
    discard_sheet();
    save_board();
  } else if (id == PEN_REDO && board.count < board.total) {
    do {
      board.count++;
    } while (board.count < board.total && !board.marks[board.count].first);
    discard_sheet();
    save_board();
  } else if (id == PEN_WIDTH)
    board.weight = (board.weight + 1) % 3;
  else if (id == PEN_CLEAR) {
    if (!board.confirm) {
      board.confirm = true;
      return;
    }
    board.count = 0;
    board.confirm = false;
    discard_sheet();
    save_board();
  } else if (id == PEN_EXPORT && board.sheet) {
    if (save_photo(board.sheet))
      message("Saving a copy to Photos…");
  } else if (id >= PEN_COLOR && id < PEN_COLOR + COUNT(pens))
    board.color = id - PEN_COLOR;
  else if (id >= BOARD_TAB && id < BOARD_TAB + 3)
    open_board(id - BOARD_TAB);
}
static void board_view(void) {
  board.damage = false;
  header("", BG, INK);
  txt(89, 39, 23, 680, INK, L, 151, "Freeform");
  for (int i = 0; i < 3; i++)
    segment(BOARD_TAB + i, W * .5 - 87 + 58 * i, 17, 58, fmt("%d", i + 1),
            board.tab == i);
  if (board.loading || board.failed) {
    txt(W * .5, H * .5, 20, 560, MUTED, C, W - 110,
        board.loading ? "Opening board…"
                      : "Tap the board number to try again.");
    return;
  }
  int w = W - 50, h = H - 207;
  if (!board.sheet || w != board.width || h != board.height) {
    discard_sheet();
    board.width = w;
    board.height = h;
    board.sheet = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    cairo_t *cr = cairo_create(board.sheet);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_paint(cr);
    cairo_set_source_rgb(cr, .83, .85, .90);
    for (int j = 14; j < h; j += 26)
      for (int i = 14; i < w; i += 26) {
        cairo_rectangle(cr, i, j, 1.25, 1.25);
      }
    cairo_fill(cr);
    for (int i = 0; i < board.count; i++)
      paint_mark(cr, i);
    cairo_destroy(cr);
  }
  cairo_save(g);
  path(25, 92, w, h, 19);
  cairo_clip(g);
  cairo_set_source_surface(g, board.sheet, 25, 92);
  cairo_paint(g);
  cairo_restore(g);
  hit(STROKE, 25, 92, w, h);
  button(PEN_CLEAR, W - 271, 16, 113, 46, WHITE, 0xcd2d40,
         board.confirm ? "Confirm" : "Clear");
  button(PEN_EXPORT, W - 147, 16, 125, 46, BLUE, WHITE, "Save copy");
  int y = H - 67, u = W / 2 - 330;
  button(PEN_UNDO, u, y - 23, 83, 46, WHITE, board.count ? BLUE : MUTED,
         "Undo");
  button(PEN_REDO, u + 90, y - 23, 83, 46, WHITE,
         board.count < board.total ? BLUE : MUTED, "Redo");
  for (int i = 0; i < COUNT(pens); i++) {
    int cx = u + 210 + i * 49;
    dot(cx, y, 17, pens[i], 1);
    ring(cx, y, 17, 1, 1, MUTED, .20);
    if (board.color == i)
      ring(cx, y, 21, 2.5, 1, lettering(BLUE), 1);
    if (i == 6)
      line(cx - 6, y + 6, cx + 6, y - 6, 6, 0xc4c4cc, 1);
    hit(PEN_COLOR + i, cx - 23, y - 23, 46, 46);
  }
  button(PEN_WIDTH, u + 543, y - 23, 117, 46, WHITE, INK,
         fmt("%d pt", pen_widths[board.weight]));
}
