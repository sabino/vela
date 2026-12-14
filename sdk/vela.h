// Vela SDK. Native, event-driven application ABI v1.
#pragma once
#include <stdbool.h>
#include <stdint.h>
// Semantic colors follow the host appearance. No runtime ABI additions.
enum {
  VELA_LABEL = 0x151518,
  VELA_SECONDARY = 0x67676e,
  VELA_ACCENT = 0x007aff,
  VELA_CARD = 0xffffff,
  VELA_BACKGROUND = 0xf2f2f7,
  VELA_GREEN = 0x34c759
};
typedef struct {
  int w, h;
  int64_t now;
  bool (*key)(int id); // Reserved for a future physical-key mapping.
  void (*text)(double, double, double, int, unsigned, int, double,
               const char *);
  void (*button)(int, double, double, double, double, unsigned, unsigned,
                 const char *);
  void (*box)(double, double, double, double, double, unsigned, double);
  void (*line)(double, double, double, double, double, unsigned, double);
  void (*dot)(double, double, double, unsigned, double);
  void (*ring)(double, double, double, double, double, unsigned, double);
  void (*hit)(int, double, double, double, double);
  void (*msg)(const char *);
} Mini;
enum { PAINT = -1, TOUCH = 910, RELEASE = 911, MOVE = 912 };
typedef bool (*App)(Mini *, int, double, double);
