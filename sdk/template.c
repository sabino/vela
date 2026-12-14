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
  v->box(cx - 220, cy - 206, 440, 387, 28, VELA_CARD, 1);
  v->text(cx, cy - 124, 20, 620, VELA_SECONDARY, 1, 360, "Counter");
  v->text(cx, cy, 104, 600, VELA_LABEL, 1, 460, label);
  v->button(920, cx - 148, cy + 100, 296, 66, VELA_ACCENT, 0xffffff, "Add one");
  v->button(921, cx - 148, cy + 184, 296, 60, 0xffffff, VELA_ACCENT, "Reset");
  return false;
}
