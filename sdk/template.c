#include "vela.h"
#include <stdio.h>
static int count;
bool run(Mini *v, int id, double x, double y) {
  if (id == 920)
    count++;
  if (id == 921)
    count = 0;
  if (id != PAINT)
    return false;
  char label[32];
  snprintf(label, sizeof label, "%d", count);
  double cx = v->w * .5, cy = v->h * .46;
  v->text(cx, cy - 124, 20, 620, 0x565d72, 1, 360, "Counter");
  v->text(cx, cy, 104, 600, 0x162550, 1, 460, label);
  v->button(920, cx - 148, cy + 100, 296, 66, 0x0060e8, 0xffffff, "Add one");
  v->button(921, cx - 148, cy + 184, 296, 60, 0xffffff, 0x1052ae, "Reset");
  return false;
}
