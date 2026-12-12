#include "../sdk/vela.h"
static int cells[9], turn = 1, result;
static bool two;
static const int rows[][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6},
                              {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};
static int winner(void) {
  for (int i = 0; i < 8; i++) {
    const int *r = rows[i];
    if (cells[r[0]] && cells[r[0]] == cells[r[1]] && cells[r[0]] == cells[r[2]])
      return cells[r[0]];
  }
  for (int i = 0; i < 9; i++)
    if (!cells[i])
      return 0;
  return 3;
}
static void play(int i) {
  cells[i] = turn;
  turn = 3 - turn;
  result = winner();
}
static int bot(void) {
  for (int k = 2; k >= 1; k--)
    for (int j = 0; j < 9; j++)
      if (!cells[j]) {
        cells[j] = k;
        int r = winner();
        cells[j] = 0;
        if (r == k)
          return j;
      }
  const int style[] = {4, 0, 8, 6, 2, 1, 3, 5, 7};
  for (int i = 0; i < 9; i++)
    if (!cells[style[i]])
      return style[i];
  return 0;
}
bool run(Mini *v, int id, double px, double py) {
  if (id == 950 || id == 951) {
    if (id == 951)
      two = !two;
    for (int i = 0; i < 9; i++)
      cells[i] = 0;
    result = 0;
    turn = 1;
  }
  if (!result && id >= 920 && id < 929 && !cells[id - 920]) {
    play(id - 920);
    if (!result && !two)
      play(bot());
  }
  if (id != PAINT)
    return false;
  int d = (v->h - 245) / 3;
  if (d > 175)
    d = 175;
  int l = v->w / 2 - 3 * d / 2, t = v->h / 2 - 3 * d / 2 + 18;
  const char *status = result == 3   ? "Draw"
                       : result == 1 ? "Cross wins"
                       : result == 2 ? "Circle wins"
                       : turn == 1   ? "Cross to play"
                                     : "Circle to play";
  v->text(v->w / 2, t - 44, 25, 670, 0x171730, 1, 380, status);
  for (int k = 0; k < 9; k++) {
    int x = l + k % 3 * d, y = t + k / 3 * d;
    v->box(x + 5, y + 5, d - 10, d - 10, 22, 0xffffff, 1);
    v->hit(k + 920, x, y, d, d);
    if (cells[k] == 1)
      for (int s = -1; s <= 1; s += 2)
        v->line(x + d * .29, y + d * (.5 - s * .21), x + d * .71,
                y + d * (.5 + s * .21), 10, 0xe8496d, 1);
    if (cells[k] == 2)
      v->ring(x + d * .5, y + d * .5, d * .23, 10, 1, 0x3a4cdb, 1);
  }
  v->button(951, l, t + 3 * d + 14, 1.5 * d - 7, 54, 0xe0e8ff, 0x2141bd,
            two ? "Play solo" : "Two players");
  v->button(950, l + 1.5 * d + 7, t + 3 * d + 14, 1.5 * d - 7, 54, 0x3349db,
            0xffffff, "New round");
  return false;
}
