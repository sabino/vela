#include "../sdk/vela.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define WHITE 0xffffff
#define INK 0x151628
#define BLUE 0x0968f0
#define MUTED 0x596174
#define CENTER 1
#if APP == 0
static int type;
static bool reverse;
static char entry[20] = "1";
bool run(Mini *a, int id, double px, double py) {
  const char *keys[] = {"1", "2", "3", "4", "5", "6",
                        "7", "8", "9", ".", "0", "⌫"};
  if (id >= 920 && id < 932) {
    int n = strlen(entry);
    if (id == 931) {
      if (n)
        entry[n - 1] = 0;
      if (!*entry || !strcmp(entry, "-"))
        strcpy(entry, "0");
    } else if (n < 10 && (id != 929 || !strchr(entry, '.'))) {
      if (!strcmp(entry, "0") && id != 929)
        entry[0] = 0;
      strcat(entry, keys[id - 920]);
    }
  }
  if (id == 932)
    reverse = !reverse;
  if (id == 933)
    strcpy(entry, "0");
  if (id == 934) {
    if (entry[0] == '-')
      memmove(entry, entry + 1, strlen(entry));
    else {
      memmove(entry + 1, entry, strlen(entry) + 1);
      entry[0] = '-';
    }
  }
  if (id >= 940 && id <= 942)
    type = id - 940;
  if (id != PAINT)
    return false;
  int x = (a->w - 600) / 2;
  const char *from[] = {"km", "°C", "kg"}, *to[] = {"mi", "°F", "lb"};
  for (int i = 0; i < 3; i++)
    a->button(940 + i, x + i * 202, 96, 194, 49, i == type ? BLUE : WHITE,
              i == type ? WHITE : BLUE,
              ((char *[]){"Distance", "Temperature", "Weight"})[i]);
  double val = atof(entry),
         factor = type == 0   ? .621371192
                  : type == 1 ? 1.8
                              : 2.20462262,
         add = type == 1 ? 32 : 0;
  double out = reverse ? (val - add) / factor : val * factor + add;
  char v[80];
  snprintf(v, sizeof v, "%s %s", entry, reverse ? to[type] : from[type]);
  a->box(x, 170, 600, 126, 21, WHITE, 1);
  a->text(x + 128, 233, 29, 560, INK, CENTER, 243, v);
  snprintf(v, sizeof v, "%.8g %s", out, reverse ? from[type] : to[type]);
  a->text(x + 468, 233, 29, 610, BLUE, CENTER, 241, v);
  a->button(932, x + 260, 203, 80, 58, 0xe6f0fd, BLUE, "Swap");
  int step = (a->h - 434) / 4;
  if (step > 98)
    step = 98;
  for (int i = 0; i < 12; i++)
    a->button(920 + i, x + i % 3 * 202, 320 + i / 3 * step, 194, step - 8,
              WHITE, INK, keys[i]);
  a->button(934, x, 330 + 4 * step, 290, 55, WHITE, BLUE, "±");
  a->button(933, x + 303, 330 + 4 * step, 292, 55, BLUE, WHITE, "Clear");
  return false;
}
#elif APP == 1
struct point {
  float x, y;
  uint16_t stroke;
  uint8_t color, slot;
};
static struct point p[10000];
static int n, pen;
static uint16_t drawing[VELA_CONTACTS];
bool run(Mini *a, int id, double px, double py) {
  static const unsigned c[] = {0x1b2840, 0x1761ff, 0x08b17b,
                               0xffa722, 0xf63551, 0x9221c3};
  if (id >= 920 && id <= 925)
    pen = id - 920;
  if (id == 927 && n) {
    // Starts are numbered by first sample. Parallel strokes can interleave,
    // so remove every point of the most recently started stroke.
    int last = 0, keep = 0;
    for (int i = 0; i < n; i++)
      if (p[i].stroke > last)
        last = p[i].stroke;
    for (int i = 0; i < n; i++)
      if (p[i].stroke != last)
        p[keep++] = p[i];
    n = keep;
    for (int i = 0; i < VELA_CONTACTS; i++)
      if (drawing[i] == last)
        drawing[i] = 0;
  }
  if (id == 928) {
    n = 0;
    memset(drawing, 0, sizeof drawing);
  }
  double w = a->w - 80, h = a->h - 220;
  int slot = vela_contact_slot(id);
  id = vela_contact_phase(id);
  if (id == RELEASE)
    drawing[slot] = 0;
  if (slot >= 0 && (id == TOUCH || id == MOVE) && px >= 40 && px <= 40 + w &&
      py >= 97 && py <= 97 + h && n < 10000) {
    if (id == TOUCH || !drawing[slot])
      drawing[slot] = n + 1;
    p[n++] =
        (struct point){(px - 40) / w, (py - 97) / h, drawing[slot], pen, slot};
    if (n == 10000)
      a->msg("Sketch is full. Undo a stroke to continue.");
  }
  if (id != PAINT)
    return false;
  a->box(32, 89, w + 16, h + 16, 18, WHITE, 1);
  a->hit(TOUCH, 40, 97, w, h);
  int tail[VELA_CONTACTS] = {0};
  for (int i = 0; i < n; i++) {
    double x = 40 + p[i].x * w, y = 97 + p[i].y * h;
    int prev = tail[p[i].slot] - 1;
    if (prev < 0 || p[i].stroke != p[prev].stroke)
      a->dot(x, y, 2.5, c[p[i].color], 1);
    else
      a->line(40 + p[prev].x * w, 97 + p[prev].y * h, x, y, 5, c[p[i].color],
              1);
    tail[p[i].slot] = i + 1;
  }
  for (int i = 0; i < 6; i++) {
    int x = 60 + 56 * i, y = a->h - 69;
    a->dot(x, y, 18, c[i], 1);
    if (pen == i)
      a->ring(x, y, 23, 2.2, 1, c[i], 1);
    a->hit(920 + i, x - 26, y - 26, 52, 52);
  }
  a->button(927, a->w - 275, a->h - 95, 115, 52, WHITE, BLUE, "Undo");
  a->button(928, a->w - 150, a->h - 95, 115, 52, WHITE, 0xe13244, "Clear");
  return false;
}
#else
static int mins = 25;
static int64_t until, left;
bool run(Mini *a, int id, double px, double py) {
  if (id == 920) {
    if (until) {
      left = until - a->now;
      until = 0;
    } else {
      until = a->now + (left > 0 ? left : mins * 60000);
      left = 0;
    }
  }
  if (id == 921) {
    until = left = 0;
  }
  if (id >= 930 && id <= 933) {
    mins = ((int[]){5, 10, 25, 45})[id - 930];
    until = left = 0;
  }
  if (id != PAINT)
    return false;
  int x = a->w / 2, y = a->h * .45;
  int64_t remain = until ? until - a->now : left ? left : mins * 60000;
  if (remain < 0)
    remain = 0;
  int t = (remain + 999) / 1000;
  char s[60];
  snprintf(s, sizeof s, "%02d:%02d", t / 60, t % 60);
  a->ring(x, y, 150, 14, 1, 0xffded7, 1);
  if (t)
    a->ring(x, y, 150, 14, (double)remain / (mins * 60000), 0xff612b, 1);
  a->text(x, y - 10, 64, 500, INK, CENTER, 275, s);
  a->text(x, y + 51, 18, 530, MUTED, CENTER, 270,
          !t      ? "Time is up"
          : until ? "Focusing"
          : left  ? "Paused"
                  : "Ready");
  for (int i = 0; i < 4; i++)
    a->button(930 + i, x - 260 + 132 * i, y + 188, 124, 48, WHITE, BLUE,
              ((char *[]){"5 min", "10 min", "25 min", "45 min"})[i]);
  a->button(920, x - 260, y + 255, 252, 58, 0xf25429, WHITE,
            !t      ? "Again"
            : until ? "Pause"
            : left  ? "Resume"
                    : "Start");
  a->button(921, x + 6, y + 255, 253, 58, WHITE, INK, "Reset");
  if (!t) {
    left = -1;
    until = 0;
  }
  return until > 0;
}
#endif
