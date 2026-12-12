#define main voice_entry
#include "../native/dictate.c"
#undef main
#include <assert.h>
int main(void) {
  assert(!decode("{\"text\":\"Dictation ✓\"}"));
  assert(decode("{\"text\":\"\"}"));
  assert(decode("{\"error\":\"offline\"}"));
  assert(decode("broken"));
  struct reply out = {0};
  assert(receive("text", 1, 4, &out) == 4 && !strcmp(out.data, "text"));
  assert(!receive("short", 1, 65536, &out));
  puts("PASS voice decoding and bounds");
}
