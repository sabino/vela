// Drive live async drawing persistence on an isolated profile. Hold a commit
// until the test has finished drawing and switching boards.
#define main mini_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
static gint blocked, started, writes;
extern gboolean __real_g_file_set_contents_full(const gchar *, const gchar *,
                                                gssize, GFileSetContentsFlags,
                                                gint, GError **);
gboolean __wrap_g_file_set_contents_full(const gchar *name, const gchar *p,
                                         gssize n, GFileSetContentsFlags flags,
                                         gint mode, GError **err) {
  assert(strstr(name, "/drawing-") || strstr(name, "/key-popouts") ||
         strstr(name, "/camera-grid"));
  g_atomic_int_inc(&writes);
  g_atomic_int_set(&started, 1);
  while (g_atomic_int_get(&blocked))
    g_usleep(1000);
  return __real_g_file_set_contents_full(name, p, n, flags, mode, err);
}
static void select_board(int tab) {
  open_board(tab);
  int64_t until = ms() + 5000;
  while (board.loading && ms() < until) {
    drawing_poll(ms());
    g_usleep(500);
  }
  assert(!board.loading && !board.failed);
  cairo_surface_t *view = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(view);
  cairo_surface_destroy(view);
}
static void stroke(int x) {
  board_point(x, 150, true);
  board_point(x + 7, 164, false);
  finish_stroke(false);
  assert(board.damage && !board.down && !board.pen);
}
int main(void) {
  alarm(18);
  W = 1024;
  H = 728;
  page = FREEFORM;
  char root[] = "./drawing-XXXXXX";
  config = mkdtemp(root);
  assert(config);
  inter();
  select_board(1);
  select_board(0);
  for (int i = 0; i < 80; i++) {
    stroke(100 + i);
    drawing_poll(ms());
  }
  assert(board.count == 160 && drawings[0].due &&
         g_atomic_int_get(&writes) == 0);
  g_atomic_int_set(&blocked, 1);
  drawing_poll(drawings[0].due);
  while (!g_atomic_int_get(&started))
    g_usleep(1000);
  int64_t start = g_get_monotonic_time();
  for (int i = 0; i < 250; ++i)
    stroke(200 + i);
  printf("250 pen lifts while disk blocked: %lld us\n",
         (long long)(g_get_monotonic_time() - start));
  assert(board.count == 660 && g_atomic_int_get(&writes) == 1);
  select_board(1);
  stroke(104);
  assert(board.count == 2);
  select_board(0);
  assert(board.count == 660);
  stroke(302);
  assert(ink_ready() && board.x1 - board.x0 <= 22 && board.y1 - board.y0 <= 30);
  board_point(350, 330, true);
  finish_stroke(true);
  assert(board.count == 662);
  select_board(0);
  assert(board.count == 662);
  board_action(PEN_UNDO);
  assert(board.count == 660);
  board_action(PEN_REDO);
  assert(board.count == 662);
  GBytes *want = g_bytes_ref(drawings[0].data);
  free_board();
  g_atomic_int_set(&blocked, 0);
  finish_drawing_writes();
  assert(g_atomic_int_get(&writes) == 3 && drawing_timeout(9999, ms()) == 9999);
  GBytes *on_disk = read_board_file(pref("drawing-0"));
  assert(on_disk && g_bytes_equal(on_disk, want));
  g_bytes_unref(want);
  g_bytes_unref(on_disk);
  select_board(1);
  assert(board.count == 2);
  board_action(PEN_CLEAR);
  board_action(PEN_CLEAR);
  assert(!board.count);
  free_board();
  finish_drawing_writes();
  select_board(1);
  assert(!board.count);
  free_board();
  finish_drawing_writes();
  assert(!visual_preference("codex-direct") &&
         !visual_preference("mic-disabled") &&
         !visual_preference("camera-disabled"));
  g_atomic_int_set(&writes, 0);
  g_atomic_int_set(&started, 0);
  g_atomic_int_set(&blocked, 1);
  for (int i = 0; i < 50; ++i)
    assert(store("key-popouts", i % 2 ? "0" : "1"));
  assert(!num(pref("key-popouts"), 1));
  poll_preferences(INT64_MAX, false);
  while (!g_atomic_int_get(&started))
    g_usleep(1000);
  assert(store("key-popouts", "1") && store("camera-grid", "1"));
  assert(num(pref("key-popouts"), 0) == 1);
  g_atomic_int_set(&blocked, 0);
  poll_preferences(0, true);
  assert(g_atomic_int_get(&writes) == 3 && !current_prefs.count &&
         !queued_prefs.count);
  assert(num(pref("key-popouts"), 0) == 1 && num(pref("camera-grid"), 0) == 1);
  puts("PASS settings coalescing, in-flight reads and permission separation");
  puts("PASS coalesced two boards, ink damage, immediate reopen, undo/redo, "
       "clear, blocked storage and exact reload");
  return 0;
}
