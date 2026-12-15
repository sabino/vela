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
  PEN_EXPAND,
  PEN_COLOR = 8610,
  BOARD_TAB = 8620
};
struct mark {
  uint16_t x, y;
  uint8_t ink, width, first, unused;
};
struct ink_box {
  int left, top, right, bottom;
};
static struct {
  struct mark *marks;
  int tail[TOUCH_LIMIT], batch;
  struct ink_box patches[TOUCH_LIMIT];
  bool parallel, wide;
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
static int sheet_left(void) { return board.wide ? 0 : 25; }
static int sheet_top(void) { return board.wide ? 0 : 92; }
static int sheet_width(void) { return W - (board.wide ? 0 : 50); }
static int sheet_height(void) { return H - (board.wide ? 0 : 207); }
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
static void mark_damage(int slot, double x, double y, int margin) {
  int x0 = MAX(0, (int)x - margin), x1 = MIN(board.width, (int)x + margin + 1);
  int y0 = MAX(0, (int)y - margin), y1 = MIN(board.height, (int)y + margin + 1);
  if (!board.damage)
    memset(board.patches, 0, sizeof board.patches);
  struct ink_box *patch = &board.patches[slot];
  if (patch->right) {
    patch->left = MIN(patch->left, x0);
    patch->top = MIN(patch->top, y0);
    patch->right = MAX(patch->right, x1);
    patch->bottom = MAX(patch->bottom, y1);
  } else
    *patch = (struct ink_box){x0, y0, x1, y1};
  board.x0 = board.damage ? MIN(board.x0, x0) : x0;
  board.y0 = board.damage ? MIN(board.y0, y0) : y0;
  board.x1 = board.damage ? MAX(board.x1, x1) : x1;
  board.y1 = board.damage ? MAX(board.y1, y1) : y1;
  board.damage = true;
}
static bool ink_ready(void) {
  if (!board.damage || !board.sheet || dirty || page != FREEFORM || edit ||
      panel || clock_app.ringing || *notice || sheet_width() != board.width ||
      sheet_height() != board.height)
    return false;
  for (int i = 0; i < TOUCH_LIMIT; i++) {
    struct ink_box p = board.patches[i];
    if (!p.right)
      continue;
    if (board.wide ? (p.right > W - 82 && p.top < 82)
                   : ((p.left < 19 || p.right > board.width - 19) &&
                      (p.top < 19 || p.bottom > board.height - 19)))
      return false;
  }
  return true;
}
static void paint_mark(cairo_t *cr, int i, int previous) {
  struct mark p = board.marks[i],
              prev = previous >= 0 ? board.marks[previous] : p;
  Color c = pens[p.ink % COUNT(pens)];
  double x = p.x * board.width / 65535., y = p.y * board.height / 65535.;
  double w = pen_widths[p.width % 3];
  cairo_set_source_rgb(cr, (c >> 16) / 255., ((c >> 8) & 255) / 255.,
                       (c & 255) / 255.);
  if (p.first || previous < 0) {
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
static void stroke_point(int slot, double x, double y, bool first) {
  if (board.loading || board.failed || !board.sheet || !board.marks ||
      (!first && !board.down))
    return;
  if (board.count >= 8192) {
    if (first)
      message("Board full. Use another board or undo a stroke.");
    return;
  }
  if (!board.down) {
    board.batch = board.count;
    board.parallel = false;
    for (int i = 0; i < TOUCH_LIMIT; i++)
      board.tail[i] = -1;
  }
  if (slot || (first && board.down))
    board.parallel = true;
  int prev = board.tail[slot];
  int xx = CLAMP((x - sheet_left()) / board.width * 65535, 0, 65535),
      yy = CLAMP((y - sheet_top()) / board.height * 65535, 0, 65535);
  if (!first && (prev < 0 || hypot(board.marks[prev].x - xx,
                                   board.marks[prev].y - yy) < 95))
    return;
  if (first && (!board.count || board.count < board.total || board.confirm))
    dirty = true;
  board.down = true;
  board.confirm = false;
  int radius = pen_widths[board.weight] / 2 + 3;
  if (!first && prev >= 0) {
    struct mark m = board.marks[prev];
    mark_damage(slot, m.x * board.width / 65535., m.y * board.height / 65535.,
                radius);
  }
  mark_damage(slot, xx * board.width / 65535., yy * board.height / 65535.,
              radius);
  board.marks[board.count] =
      (struct mark){xx, yy, board.color, board.weight, first, slot};
  if (!board.pen)
    board.pen = cairo_create(board.sheet);
  paint_mark(board.pen, board.count, prev);
  board.tail[slot] = board.count++;
  board.total = board.count;
}
static void board_point(double x, double y, bool first) {
  stroke_point(0, x, y, first);
}
// The live samples arrive interleaved. Group by stroke in start order once
// when the last finger lifts. This keeps old files readable and gives every
// finger its own Undo without allocating anything for single-finger ink.
static void group_strokes(void) {
  int n = board.count - board.batch;
  if (!board.parallel || !n)
    return;
  struct mark *start = board.marks + board.batch;
  struct mark *out = g_new(struct mark, n);
  uint16_t *next = g_new(uint16_t, n);
  int last[TOUCH_LIMIT] = {0};
  for (int i = 0; i < n; i++) {
    int stream = start[i].unused;
    if (!start[i].first)
      next[last[stream]] = i;
    last[stream] = i;
    next[i] = n;
  }
  int count = 0;
  for (int i = 0; i < n; i++)
    if (start[i].first)
      for (int k = i; k < n; k = next[k]) {
        out[count] = start[k];
        out[count++].unused = 0;
      }
  if (count == n)
    memcpy(start, out, n * sizeof *start);
  g_free(next);
  g_free(out);
}
static void finish_stroke(bool cancelled) {
  if (!board.down)
    return;
  board.down = false;
  if (board.pen)
    cairo_destroy(board.pen);
  board.pen = NULL;
  if (cancelled) {
    board.count = board.total = board.batch;
    discard_sheet();
    dirty = true;
  } else {
    group_strokes();
    save_board();
  }
}
static void board_action(int id) {
  if ((board.loading || board.failed) &&
      (id < BOARD_TAB || id >= BOARD_TAB + 3))
    return;
  if (board.down)
    return;
  if (id == PEN_EXPAND) {
    board.wide = !board.wide;
    board.confirm = false;
    discard_sheet();
    dirty = true;
    return;
  }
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
static void size_control(int x, int y) {
  bool art = fixed_art;
  fixed_art = true;
  dot(x, y + 1, 25, 0x0a2238, .12);
  dot(x, y, 24, WHITE, .96);
  for (int sign = -1; sign <= 1; sign += 2) {
    int a = board.wide ? sign * 2 : sign * 10, b = sign * 7;
    if (!board.wide)
      b = -b;
    line(x + a, y - a, x + a + b, y - a, 2, BLUE, 1);
    line(x + a, y - a, x + a, y - a - b, 2, BLUE, 1);
    line(x + a, y - a, x + a + b, y - a - b, 2, BLUE, 1);
  }
  hit(PEN_EXPAND, x - 27, y - 27, 54, 54);
  fixed_art = art;
}
static void board_view(void) {
  board.damage = false;
  if (!board.wide || board.loading || board.failed) {
    header("", BG, INK);
    txt(32, 39, 23, 680, INK, L, 140, "Freeform");
    for (int i = 0; i < 3; i++)
      segment(BOARD_TAB + i, W * .5 - 87 + 58 * i, 17, 58, fmt("%d", i + 1),
              board.tab == i);
  }
  if (board.loading || board.failed) {
    txt(W * .5, H * .5, 20, 560, MUTED, C, W - 110,
        board.loading ? "Opening board…"
                      : "Tap the board number to try again.");
    return;
  }
  int w = sheet_width(), h = sheet_height();
  if (!board.sheet || w != board.width || h != board.height) {
    discard_sheet();
    board.width = w;
    board.height = h;
    board.sheet = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    if (cairo_surface_status(board.sheet)) {
      discard_sheet();
      message("Free some memory to open this board.");
      return;
    }
    // On ARM a single path of a thousand subpixel rectangles can produce
    // vertical seams. Set the regular grid once, directly in the backing
    // surface. No temporary path and no grid work on subsequent pen moves.
    int stride = cairo_image_surface_get_stride(board.sheet) / 4;
    uint32_t *grid = (uint32_t *)cairo_image_surface_get_data(board.sheet);
    memset(grid, 0xff, (size_t)stride * h * 4);
    for (int j = 13; j + 1 < h; j += 26)
      for (int i = 13; i + 1 < w; i += 26) {
        uint32_t *dot = grid + j * stride + i;
        dot[0] = dot[1] = dot[stride] = dot[stride + 1] = 0xffe0e4eeu;
      }
    cairo_surface_mark_dirty(board.sheet);
    cairo_t *cr = cairo_create(board.sheet);
    int previous[TOUCH_LIMIT] = {0};
    for (int i = 0; i < board.count; i++) {
      int slot = board.down && i >= board.batch ? board.marks[i].unused : 0;
      paint_mark(cr, i, i ? previous[slot] : -1);
      previous[slot] = i;
    }
    cairo_destroy(cr);
  }
  cairo_save(g);
  path(sheet_left(), sheet_top(), w, h, board.wide ? 0 : 19);
  cairo_clip(g);
  cairo_set_source_surface(g, board.sheet, sheet_left(), sheet_top());
  cairo_paint(g);
  cairo_restore(g);
  hit(STROKE, sheet_left(), sheet_top(), w, h);
  if (board.wide) {
    size_control(W - 44, 44);
    return;
  }
  size_control(194, 39);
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
