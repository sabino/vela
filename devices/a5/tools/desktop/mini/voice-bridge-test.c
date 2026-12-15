// Synthetic pipe and echo tests. No network, audio hardware, account or UI.
#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <math.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define LOCK "fixture-locked"
static int64_t ms(void) { return g_get_monotonic_time() / 1000; }
#include "voice-bridge.h"

static void send_test_frame(int fd, int value) {
  int16_t frame[PCM_SAMPLES];
  for (int i = 0; i < PCM_SAMPLES; i++)
    frame[i] = value;
  struct pollfd f = {fd, POLLOUT, 0};
  assert(poll(&f, 1, 1800) == 1);
  assert(write(fd, frame, PCM_BYTES) == PCM_BYTES);
}
static int receive_test_frame(int fd) {
  int16_t frame[PCM_SAMPLES];
  struct pollfd f = {fd, POLLIN, 0};
  assert(poll(&f, 1, 2000) == 1);
  assert(read(fd, frame, PCM_BYTES) == PCM_BYTES);
  for (int i = 1; i < PCM_SAMPLES; i++)
    assert(frame[i] == frame[0]);
  return frame[0];
}
static int drain_until(int fd, int last) {
  int value = -1, n = 0;
  while (value != last) {
    int v = receive_test_frame(fd);
    assert(v > value && v <= last && ++n <= 32);
    value = v;
  }
  return n;
}
static void test_stalls(void) {
  int mic[2], speaker[2], sender[2], receiver[2];
  int flags = O_NONBLOCK | O_CLOEXEC;
  assert(pipe2(mic, flags) == 0 && pipe2(speaker, flags) == 0 &&
         pipe2(sender, flags) == 0 && pipe2(receiver, flags) == 0);
  GString *prefix = g_string_new_len("\0", 1);
  assert(
      bridge_start(mic[0], speaker[1], sender[1], receiver[0], prefix, false));
  g_string_free(prefix, true);
  VoiceBridge *r = voice_bridge;
  // Split a signed sample and a frame across the JSON to PCM handoff.
  uint8_t zeros[PCM_BYTES - 1] = {0};
  assert(write(receiver[1], zeros, sizeof zeros) == sizeof zeros);
  assert(receive_test_frame(speaker[0]) == 0);
  // Keep the return path responsive during a much longer uplink stall
  // than the old one-second disconnect threshold. Use sub-gate test values.
  for (int j = 1; j <= 90; j++) {
    send_test_frame(mic[1], j);
    send_test_frame(receiver[1], j);
    assert(receive_test_frame(speaker[0]) == j);
    g_usleep(16000);
  }
  assert(g_atomic_int_get(&r->recovering) && !g_atomic_int_get(&r->error));
  int nu = drain_until(sender[0], 90);
  for (int j = 1; j <= 90; j++) {
    send_test_frame(receiver[1], j);
    send_test_frame(mic[1], j);
    assert(receive_test_frame(sender[0]) == j);
    g_usleep(16000);
  }
  assert(g_atomic_int_get(&r->recovering) && !g_atomic_int_get(&r->error));
  int nd = drain_until(speaker[0], 90);
  send_test_frame(mic[1], 101);
  assert(receive_test_frame(sender[0]) == 101);
  bridge_pause(r);
  assert(!g_atomic_int_get(&r->error) && r->dropped_up && r->dropped_down);
  assert(!r->un && nu <= PCM_UP + 9 && nd <= PCM_DOWN + 9);
  printf("PASS bounded relay, two 1.44 s stalls, pending frames %d up and %d "
         "down\n",
         nu, nd);
  assert(bridge_resume(r, -1));
  send_test_frame(receiver[1], 111);
  assert(receive_test_frame(speaker[0]) == 111);
  bridge_pause(r);
  g_atomic_int_set(&r->blocked, 1);
  assert(bridge_resume(r, mic[0]));
  send_test_frame(mic[1], 99);
  assert(receive_test_frame(sender[0]) == 0);
  g_atomic_int_set(&r->blocked, 0);
  send_test_frame(mic[1], 103);
  assert(receive_test_frame(sender[0]) == 103);
  close(receiver[1]);
  int64_t end = ms() + 1600;
  while (!g_atomic_int_get(&r->error) && ms() < end)
    g_usleep(4000);
  assert(g_atomic_int_get(&r->error) == CALL_CLOSED);
  bridge_stop();
  assert(!voice_bridge);
  close(receiver[0]);
  close(mic[0]);
  close(mic[1]);
  close(speaker[0]);
  close(speaker[1]);
  close(sender[0]);
  close(sender[1]);
  puts("PASS continued playback while muted, approval suppression and EOF "
       "cleanup");
}
static void test_echo(void) {
  VoiceBridge *r = g_new0(VoiceBridge, 1);
  echo_open(&r->echo);
  if (!r->echo.state) {
    int16_t near[PCM_SAMPLES] = {5000};
    r->heard_until = 1250;
    pcm_capture(r, near, 1030);
    assert(!memcmp(r->up, (uint8_t[PCM_BYTES]){0}, PCM_BYTES));
    puts("PASS no DSP installed, speaker fallback suppressed echo");
  } else {
    uint32_t noise = 50231;
    int16_t history[4][PCM_SAMPLES] = {0};
    int64_t before = 0, after = 0;
    for (int k = 0; k < 240; k++) {
      int16_t near[PCM_SAMPLES], ref[PCM_SAMPLES];
      for (int i = 0; i < PCM_SAMPLES; i++) {
        noise = 1664525u * noise + 1013904223;
        ref[i] = (int)(noise >> 18) - 8192;
        near[i] = history[k % 4][i] / 2;
        if (k >= 200)
          near[i] += (int16_t)(6000 * sin(2 * M_PI * i / 40.));
      }
      memcpy(history[k % 4], ref, PCM_BYTES);
      memcpy(r->down, ref, PCM_BYTES);
      pcm_reference(r, 1 + 20 * k);
      pcm_capture(r, near, 1 + 20 * k);
      int16_t sample[PCM_SAMPLES];
      memcpy(sample, r->up, sizeof sample);
      pcm_remove(r->up, &r->un, PCM_BYTES);
      if (k >= 150 && k < 200) {
        for (int i = 0; i < PCM_SAMPLES; i++) {
          before += (int32_t)near[i] * near[i];
          after += (int32_t)sample[i] * sample[i];
        }
      }
      if (k > 209)
        assert(pcm_level(sample) > 1000);
    }
    printf(
        "Simulated 80 ms echo energy ratio %.4f, local speech still present\n",
        (double)after / before);
    assert(after < before / 2);
    echo_close(&r->echo);
  }
  g_free(r);
}
int main(void) {
  signal(SIGPIPE, SIG_IGN);
  test_stalls();
  test_echo();
  return 0;
}
