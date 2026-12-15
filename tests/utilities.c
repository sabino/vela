// Exercise all actions with the same code linked into the ARM modules.
#include <assert.h>
#include <stdio.h>
#define APP 0
#define run convert_run
#include "../apps/extras.c"
#undef run
#undef APP
#define APP 1
#define run sketch_run
#include "../apps/extras.c"
#undef run
#undef APP
#define APP 2
#define run focus_run
#include "../apps/extras.c"
#undef run
static char last_text[90], clock_text[90];
static int full;
static void text(double x, double y, double size, int weight, unsigned color,
                 int align, double w, const char *s) {
  strcpy(last_text, s);
  if (size == 64)
    strcpy(clock_text, s);
}
static void button(int id, double x, double y, double w, double h, unsigned a,
                   unsigned b, const char *s) {}
static void box(double x, double y, double w, double h, double r, unsigned a,
                double alpha) {}
static void ring(double x, double y, double r, double width, double t,
                 unsigned a, double alpha) {
  assert(t >= 0 && t <= 1);
}
static void msg(const char *s) { full++; }
int main(void) {
  Mini a = {.w = 1024,
            .h = 728,
            .text = text,
            .button = button,
            .box = box,
            .ring = ring,
            .msg = msg,
            .now = 500};
  convert_run(&a, PAINT, 0, 0);
  assert(!strcmp(last_text, "0.62137119 mi"));
  convert_run(&a, 941, 0, 0);
  convert_run(&a, 933, 0, 0);
  convert_run(&a, PAINT, 0, 0);
  assert(!strcmp(last_text, "32 °F"));
  convert_run(&a, 932, 0, 0);
  convert_run(&a, 922, 0, 0);
  convert_run(&a, 921, 0, 0);
  convert_run(&a, PAINT, 0, 0);
  assert(!strcmp(last_text, "0 °C"));
  convert_run(&a, 934, 0, 0);
  convert_run(&a, 931, 0, 0);
  assert(!strcmp(entry, "-3"));
  convert_run(&a, 942, 0, 0);
  convert_run(&a, PAINT, 0, 0);
  assert(fabs(atof(last_text) + 1.360777) < .00001);
  sketch_run(&a, TOUCH, 200, 110);
  sketch_run(&a, MOVE, 1, 2);
  sketch_run(&a, MOVE, 400, 220);
  sketch_run(&a, 921, 0, 0);
  sketch_run(&a, TOUCH, 500, 220);
  assert(n == 3 && p[2].color == 1 && p[1].stroke != p[2].stroke);
  sketch_run(&a, 927, 0, 0);
  assert(n == 2);
  for (int i = 0; i < 12000; i++)
    sketch_run(&a, MOVE, 520, 312);
  assert(n == 10000 && full == 1);
  sketch_run(&a, 928, 0, 0);
  assert(!n);
  assert(sizeof(struct point) == 12 && vela_contact_slot(PAINT) == -1);
  for (int slot = 0; slot < VELA_CONTACTS; slot++) {
    assert(vela_contact_slot(vela_contact_event(slot, TOUCH)) == slot);
    sketch_run(&a, vela_contact_event(slot, TOUCH), 100 + slot * 40, 195);
  }
  for (int slot = 0; slot < VELA_CONTACTS; slot++) {
    sketch_run(&a, vela_contact_event(slot, MOVE), 104 + slot * 40, 238);
    sketch_run(&a, vela_contact_event(slot, RELEASE), 104 + slot * 40, 238);
    assert(n >= 11 && p[slot].stroke == p[slot + 10].stroke &&
           p[slot + 10].slot == slot);
  }
  assert(n == 20);
  for (int i = 0; i < 10; i++) {
    sketch_run(&a, 927, 0, 0);
    assert(n == 18 - i * 2);
  }
  for (int i = 0; i < 4; i++) {
    focus_run(&a, 930 + i, 0, 0);
    focus_run(&a, 920, 0, 0);
    a.now += 2700;
    assert(focus_run(&a, PAINT, 0, 0));
    focus_run(&a, 920, 0, 0);
    int64_t saved = left;
    assert(saved == mins * 60000 - 2700);
    a.now += 60000;
    focus_run(&a, 920, 0, 0);
    assert(until == a.now + saved);
    a.now = until;
    assert(!focus_run(&a, PAINT, 0, 0));
    assert(!strcmp(clock_text, "00:00"));
    focus_run(&a, 920, 0, 0);
    assert(until == a.now + mins * 60000);
    focus_run(&a, 921, 0, 0);
    assert(!until && !left);
  }
  puts("PASS Convert both ways, Sketch undo and cap, Focus pause, resume and "
       "expiry");
}
