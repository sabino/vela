// Pairs. The next tap turns mismatched cards back over.
#include "../sdk/vela.h"
#include <stdio.h>
static int deck[16], first = -1, second = -1, moves, wins;
static unsigned found, seed;
static void shuffle(Mini *v) {
  first = second = -1;
  found = moves = wins = 0;
  seed ^= (unsigned)v->now | 1;
  for (int i = 0; i < 16; i++) {
    seed = seed * 1664525u + 1013904223u;
    int j = (seed >> 8) % (i + 1);
    deck[i] = deck[j];
    deck[j] = i % 8;
  }
}
bool run(Mini *v, int id, double x, double y) {
  if (!seed || id == 950)
    shuffle(v);
  if (id >= 920 && id < 936) {
    int i = id - 920;
    if (second >= 0)
      first = second = -1;
    if ((found >> i & 1) || first == i)
      return false;
    if (first < 0)
      first = i;
    else {
      second = i;
      moves++;
      if (deck[first] == deck[i]) {
        found |= (1u << first) | (1u << i);
        wins++;
        first = second = -1;
      }
    }
  }
  if (id != PAINT)
    return false;
  int l = (v->h - 212) / 4;
  if (l > 139)
    l = 139;
  int left = (v->w - 4 * l) / 2, top = (v->h - 4 * l) / 2 + 25;
  char text[72];
  snprintf(text, sizeof text, "%s    %d / 8    ·    %d turns",
           wins == 8 ? "Complete" : "Matches", wins, moves);
  v->text(left, top - 37, 20, 650, 0x293252, 0, 4 * l - 125, text);
  v->button(950, left + 4 * l - 111, top - 61, 105, 46, 0xe1e6ff, 0x323fc5,
            "Shuffle");
  const unsigned palette[] = {0x007968, 0x293fcc, 0xe84e73, 0x9740bb,
                              0x995c1e, 0x1b6ab4, 0x4f7431, 0x9d3d51};
  const char *words[] = {"Sea",  "Sky",  "Rose", "Iris",
                         "Sand", "Rain", "Fern", "Clay"};
  for (int i = 0; i < 16; i++) {
    double xx = left + i % 4 * l + 5, yy = top + i / 4 * l + 5, w = l - 10;
    bool done = (found >> i) & 1, up = done || first == i || second == i;
    v->box(xx, yy, w, w, 21, up ? palette[deck[i]] : 0x3840ad, done ? .76 : 1);
    if (up)
      v->text(xx + w / 2, yy + w / 2, 24, 680, 0xffffff, 1, w - 6,
              words[deck[i]]);
    else {
      v->ring(xx + w / 2 - 6, yy + w / 2, 13, 4, .98, 0x99e2ff, .94);
      v->ring(xx + w / 2 + 6, yy + w / 2, 13, 4, .98, 0xffffff, .94);
    }
    v->hit(920 + i, xx, yy, w, w);
  }
  return false;
}
