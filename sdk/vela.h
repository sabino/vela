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
// ABI v1 keeps the original primary events. Negative values below PAINT
// encode additional drawing contacts without growing Mini or changing run().
enum { VELA_CONTACTS = 10, VELA_EXTRA_FINGER = -32 };
static inline int vela_contact_event(int slot, int phase) {
  if (slot < 0 || slot >= VELA_CONTACTS || phase < TOUCH || phase > MOVE)
    return 0;
  return slot ? VELA_EXTRA_FINGER - 3 * (slot - 1) - (phase - TOUCH) : phase;
}
static inline int vela_contact_slot(int event) {
  if (event >= TOUCH && event <= MOVE)
    return 0;
  if (event > VELA_EXTRA_FINGER ||
      event <= VELA_EXTRA_FINGER - 3 * (VELA_CONTACTS - 1))
    return -1;
  return 1 + (VELA_EXTRA_FINGER - event) / 3;
}
static inline int vela_contact_phase(int event) {
  return vela_contact_slot(event) > 0 ? TOUCH + (VELA_EXTRA_FINGER - event) % 3
                                      : event;
}
typedef bool (*App)(Mini *, int, double, double);
