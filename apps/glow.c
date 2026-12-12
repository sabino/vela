// Every puzzle is built from the solved state by reversible moves.
#include "../sdk/vela.h"
#include <stdio.h>
static unsigned board, initial;
static int level = 1, moves;
static void flip(int i) {
  board ^= 1u << i;
  if (i >= 5)
    board ^= 1u << (i - 5);
  if (i < 20)
    board ^= 1u << (i + 5);
  if (i % 5)
    board ^= 1u << (i - 1);
  if (i % 5 < 4)
    board ^= 1u << (i + 1);
}
static void start(void) {
  board = moves = 0;
  unsigned seed = level;
  for (int k = 0; k < 3 + level % 11; k++) {
    seed = seed * 1103515245u + 12345;
    flip((int)((seed >> 9) % 25));
  }
  if (!board)
    flip(12);
  initial = board;
}
bool run(Mini *v, int id, double x, double y) {
  if (!initial)
    start();
  if (id == 950) {
    moves = 0;
    board = initial;
  }
  if (id == 951) {
    level = level == 999 ? 1 : level + 1;
    start();
  }
  if (id >= 920 && id < 945 && board) {
    flip(id - 920);
    moves++;
  }
  if (id != PAINT)
    return false;
  int d = (v->h - 240) / 5;
  if (d > 112)
    d = 112;
  int l = v->w / 2 - 5 * d / 2, t = (v->h - 5 * d) / 2 + 12;
  char text[96];
  snprintf(text, sizeof text, "Level %d     ·     %d taps", level, moves);
  v->text(v->w / 2, t - 42, 21, 680, 0x272853, 1, 500, text);
  v->box(l - 9, t - 9, 5 * d + 18, 5 * d + 18, 24, 0x0d1730, 1);
  for (int i = 0; i < 25; i++) {
    int xx = l + i % 5 * d, yy = t + i / 5 * d;
    bool lit = board >> i & 1;
    v->box(xx + 4, yy + 4, d - 8, d - 8, 16, lit ? 0x54ebcb : 0x202f4f, 1);
    if (lit)
      v->dot(xx + d / 2, yy + d / 2, d * .14, 0xedffff, .95);
    v->hit(920 + i, xx, yy, d, d);
  }
  int bottom = t + 5 * d + 27;
  v->text(l - 80, bottom + 26, 16, 570, 0x354668, 0, 345,
          board ? "Turn off every light. Taps flip neighbors."
                : "Solved. Try the next grid.");
  v->button(950, l + 5 * d - 160, bottom, 106, 50, 0xffffff, 0x1e50ce, "Reset");
  v->button(951, l + 5 * d - 44, bottom, 106, 50, 0x007568, 0xffffff, "Next");
  return false;
}
