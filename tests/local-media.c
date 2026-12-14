// Launch the same memo/player pipeline against temporary fake binaries.
// The only audio in this test is a locally generated, low-amplitude tone.
#define VELA_PLAYER "./fake-play"
#define VELA_MIC "./fake-record"
#define main mini_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
static void fake(const char *name, const char *src) {
  assert(g_file_set_contents(name, src, -1, NULL));
  assert(!chmod(name, 0700));
}
int main(void) {
  assert(geteuid() != 0);
  offline = true;
  config = "profile";
  page = MEMOS;
  setenv("VELA_DEMO_AUDIO", ".", 1);
  refresh_tracks();
  uint8_t tone[32044] = {0};
  memcpy(tone, "RIFF", 4);
  patch32(tone + 4, sizeof tone - 8);
  memcpy(tone + 8, "WAVEfmt ", 8);
  patch32(tone + 16, 16);
  patch32(tone + 20, 65537);
  patch32(tone + 24, 16000);
  patch32(tone + 28, 32000);
  patch32(tone + 32, 16 * 65536 + 2);
  memcpy(tone + 36, "data", 4);
  patch32(tone + 40, 32000);
  for (int i = 0; i < 16000; i++) {
    int16_t sample =
        GINT16_TO_LE((int16_t)(sin(2 * M_PI * 200 * i / 16000) * 1100));
    memcpy(tone + 44 + i * 2, &sample, 2);
  }
  assert(g_file_set_contents("audio.wav", (char *)tone, sizeof tone, NULL));
  fake(VELA_MIC, "#!/bin/sh\ncat ./audio.wav\n");
  fake(VELA_PLAYER, "#!/bin/sh\ncat >played.pcm\n");
  offline = false;
  mic_disabled = true;
  start_memo();
  assert(!audio.pid);
  mic_disabled = false;
  start_memo();
  assert(audio.recording && audio.pid);
  offline = true; /* Reads the fixture catalog after the helper exits. */
  int64_t deadline = ms() + 12000;
  while (audio.pid && ms() < deadline) {
    sound_tick(ms());
    usleep(5000);
  }
  assert(!audio.pid && !audio.recording && audio.count == 1);
  offline = false;
  play_track(0, 0);
  assert(audio.pid && audio.duration == 1000);
  while (audio.pid && ms() < deadline) {
    sound_tick(ms());
    usleep(5000);
  }
  assert(!audio.pid);
  char *played = NULL;
  gsize n = 0;
  assert(g_file_get_contents("played.pcm", &played, &n, NULL));
  assert(n == 32000 && !memcmp(played, tone + 44, n));
  g_free(played);
  puts("PASS synthetic Voice Memos creation, microphone permission and local "
       "music decoding");
  fake(VELA_MIC, "#!/bin/sh\nexec sleep 20\n");
  sleep(1);
  start_memo();
  assert(audio.pid);
  offline = true;
  lock_changed(true);
  assert(!audio.pid && !audio.recording);
  puts("PASS active recording ends on lock");
  release_tracks();
  return 0;
}
