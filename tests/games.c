#include <assert.h>
#include <stdio.h>
#define run pairs_run
#include "../apps/pairs.c"
#undef run
#define run glow_run
#define moves glow_moves
#include "../apps/glow.c"
#undef moves
#undef run
#define run trio_run
#include "../apps/trio.c"
#undef run
int main(void) {
  Mini v = {.w = 1024, .h = 728, .now = 1155};
  for (int j = 0; j < 50; j++) {
    pairs_run(&v, 950, 0, 0);
    for (int k = 0; k < 8; k++) {
      int pair[2], n = 0;
      for (int i = 0; i < 16; i++)
        if (deck[i] == k) {
          assert(n < 2);
          pair[n++] = i;
        }
      assert(n == 2);
      pairs_run(&v, 920 + pair[0], 0, 0);
      pairs_run(&v, 920 + pair[0], 0, 0);
      pairs_run(&v, 920 + pair[1], 0, 0);
    }
    assert(wins == 8 && moves == 8 && found == 65535);
    v.now += 773;
  }
  for (level = 1; level < 1000; level++) {
    start();
    assert(board && board < (1u << 25));
    unsigned state = initial;
    flip(0);
    assert((state ^ board) == 35);
    flip(0);
    assert(board == state);
    flip(12);
    assert((state ^ board) ==
           ((1u << 7) | (1u << 11) | (1u << 12) | (1u << 13) | (1u << 17)));
    glow_run(&v, 950, 0, 0);
    assert(board == initial && !glow_moves);
    unsigned r = level;
    for (int i = 0; i < 3 + level % 11; i++) {
      r = r * 1103515245u + 12345;
      flip((r >> 9) % 25);
    }
    if (board)
      assert(board ==
             ((1u << 7) | (1u << 11) | (1u << 12) | (1u << 13) | (1u << 17)));
  }
  trio_run(&v, 920, 0, 0);
  assert(cells[0] == 1 && cells[4] == 2);
  trio_run(&v, 951, 0, 0);
  assert(two && !cells[4]);
  int series[] = {0, 3, 1, 4, 2, 8};
  for (int i = 0; i < 6; i++)
    trio_run(&v, 920 + series[i], 0, 0);
  assert(result == 1 && cells[8] == 0);
  trio_run(&v, 950, 0, 0);
  int draw[] = {0, 4, 1, 2, 6, 3, 5, 7, 8};
  for (int i = 0; i < 9; i++)
    trio_run(&v, 920 + draw[i], 0, 0);
  assert(result == 3);
  puts("PASS Pairs 50 shuffles, Glow 999 boards, Trio solo, win, draw and "
       "restart");
}
