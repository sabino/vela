// SPDX-License-Identifier: GPL-3.0-only
// Test-only build. No account, network provider, screen or audio hardware.
#include "decoder.h"
#include <SDL2/SDL.h>
#include <curl/curl.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <sys/resource.h>
#include <time.h>
#include <stdatomic.h>
static int64_t now(void) { return SDL_GetTicks64(); }
static OpStatus poll_decoder(OpDecoder *d, OpFrame *f) {
  OpStatus status = op_decoder_poll(d, f);
  if (status == OP_ERROR)
    fprintf(stderr, "decoder: %s\n", f->error);
  assert(status != OP_ERROR);
  assert(f->next_ms >= 1 && f->next_ms <= 150);
  return status;
}
static void expect_error(const char *file) {
  OpDecoder *d = op_decoder_open(file, NULL);
  assert(d);
  OpFrame f;
  int64_t deadline = now() + 3500;
  OpStatus status;
  do {
    status = op_decoder_poll(d, &f);
    SDL_Delay(5);
  } while (status == OP_BUFFERING && now() < deadline);
  assert(status == OP_ERROR && f.error && !strstr(f.error, "http"));
  op_decoder_close(d);
  op_decoder_shutdown();
}
static void check_media(const char *kind, const char *video, const char *audio,
                        bool sound, const OpSource *source) {
  int64_t start = now(), last = -1, first = -1, oldpts = -1;
  int frames = 0, max_skew = 0;
  unsigned hash = 0;
  bool paused = false;
  OpDecoder *d =
      source ? op_decoder_open_source(source) : op_decoder_open(video, audio);
  assert(d);
  assert(now() - start < 250);
  OpFrame f;
  OpStatus status;
#ifdef OPALINE_VXD_ERROR
  int hardware = 0, software = 0;
#endif
  do {
    status = poll_decoder(d, &f);
    assert(f.position_ms >= last);
    last = f.position_ms;
    if (f.data[0]) {
      if (first < 0)
        first = now() - start;
      assert(f.has_audio == sound && f.data[1]);
#ifdef OPALINE_VXD_ERROR
      if (f.nv12) {
        assert(!software && !f.data[2]);
        ++hardware;
      } else {
        assert(f.data[2]);
        ++software;
      }
#elif defined(OPALINE_VXD_FIXTURE)
      assert(f.nv12 && !f.data[2] && f.linesize[1] >= f.width);
#else
      assert(!f.nv12 && f.data[2]);
#endif
      assert(f.width == 480 && f.height == 270 && f.linesize[0] >= f.width);
      assert(f.duration_ms >= 3900 && f.duration_ms <= 4100);
      assert(oldpts <= f.pts_ms);
      oldpts = f.pts_ms;
      int skew = (int)llabs(f.pts_ms - f.position_ms);
      if (skew > max_skew)
        max_skew = skew;
      hash = hash * 31 + f.data[0][f.linesize[0] * 90 + 100];
      frames++;
    }
    if (!paused && f.position_ms >= 400 && frames >= 3) {
      op_decoder_pause(d, true);
      paused = true;
      assert(poll_decoder(d, &f) == OP_PAUSED);
      int64_t pos = f.position_ms;
      SDL_Delay(125);
      assert(poll_decoder(d, &f) == OP_PAUSED && f.position_ms == pos);
      // A rapid quality change and scrub must resolve to the last target,
      // with the same audio device and pause state.
      assert(!op_decoder_quality(d, "file:///movie", 100));
      if (audio && !source) {
        assert(op_decoder_quality(d, video,1180));
        assert(op_decoder_quality(d, video,2010));
      } else {
        assert(!op_decoder_quality(d,"https://r1.googlevideo.com/test",1180));
        op_decoder_seek(d, 1180);
      }
      op_decoder_seek(d, 2130);
      int64_t deadline = now() + 4500;
      do {
        SDL_Delay(10);
        assert(poll_decoder(d, &f) == OP_PAUSED);
      } while (!f.data[0] && now() < deadline);
      assert(f.data[0] && f.pts_ms >= 2120 && f.pts_ms < 2240);
      assert(f.position_ms == 2130);
      op_decoder_pause(d, false);
    }
    if (status != OP_ENDED)
      SDL_Delay(f.next_ms);
  } while (status != OP_ENDED && now() < start + 12500);
  printf("%s frames=%d dropped=%u first_ms=%lld elapsed_ms=%lld "
         "max_clock_skew_ms=%d\n",
         kind, frames, f.dropped, (long long)first, (long long)(now() - start),
         max_skew);
  fflush(stdout);
  if (status != OP_ENDED)
    fprintf(stderr,"incomplete: state=%d position=%lld duration=%lld queue=%lld\n",status,(long long)f.position_ms,(long long)f.duration_ms,(long long)f.buffered_ms);
  assert(status == OP_ENDED && frames >= 30 && paused && hash &&
         max_skew < 230);
#ifdef OPALINE_VXD_ERROR
  assert(hardware && software >= 20);
  printf("PASS live fallback, %d NV12 frames and %d software frames\n", hardware, software);
#endif
  op_decoder_seek(d, 0);
  int64_t limit = now() + 3000;
  do {
    SDL_Delay(10);
    poll_decoder(d, &f);
  } while (!f.data[0] && now() < limit);
  assert(f.data[0] && f.pts_ms < 250);
  start = now();
  op_decoder_close(d);
  assert(now() - start < 250);
  op_decoder_shutdown();
}
typedef struct {
  FILE *file[2];
  int calls[2], destroyed;
  bool slow;
  atomic_bool entered;
} Fixture;
static int test_read_at(void *context, int track, int64_t offset, uint8_t *dst,
                        int size, OpCancelled cancelled, void *token) {
  Fixture *input = context;
  atomic_store(&input->entered, true);
  assert(track >= 0 && track <= 1 && size > 0 && size <= 192 * 1024 &&
         offset >= 0);
  if (input->slow) {
    while (!cancelled(token))
      SDL_Delay(5);
    return -1;
  }
  if (cancelled(token))
    return -1;
  input->calls[track]++;
  FILE *file = input->file[track];
  assert(!fseeko(file, offset, SEEK_SET));
  return (int)fread(dst, 1, size > 7777 ? 7777 : size, file);
}
static void destroy_test_input(void *context) {
  Fixture *input = context;
  for (int i = 0; i < 2; i++)
    if (input->file[i])
      fclose(input->file[i]);
  input->destroyed++;
}
static void check_callback(void) {
  Fixture f = {0};
  OpSource source = {
      .context = &f, .read_at = test_read_at, .destroy = destroy_test_input};
  assert(!op_decoder_open_source(&source) && !f.destroyed);
  for (int i = 0; i < 2; i++) {
    f.file[i] = fopen(i ? "audio-fragments.mp4" : "video-fragments.mp4", "rb");
    assert(f.file[i] && !fseeko(f.file[i], 0, SEEK_END));
    source.size[i] = ftello(f.file[i]);
  }
  check_media("fragmented", NULL, NULL, true, &source);
  assert(f.destroyed == 1 && f.calls[0] > 2 && f.calls[1] > 1);
  Fixture wait = {.slow = true};
  source.context = &wait;
  OpDecoder *d = op_decoder_open_source(&source);
  assert(d);
  int64_t limit = now() + 2500;
  while (!atomic_load(&wait.entered) && now() < limit)
    SDL_Delay(2);
  assert(atomic_load(&wait.entered));
  int64_t start = now();
  op_decoder_close(d);
  op_decoder_shutdown();
  assert(wait.destroyed == 1 && now() - start < 250);
  puts("PASS random reads, split fragmented tracks, cancellation and callback "
       "lifetime");
}
int main(int argc, char **argv) {
  op_decoder_configure_device();
  assert(!curl_global_init(CURL_GLOBAL_DEFAULT));
  SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
  SDL_setenv("SDL_AUDIO_DRIVER", "dummy", 1);
  assert(SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER) == 0);
  const char *invalid[] = {"http://r1.googlevideo.com/x",
                           "https://googlevideo.com.evil.invalid/a",
                           "https://evilgooglevideo.com/q",
                           "https://r1.googlevideo.com@127.0.0.1/x",
                           "https://googlevideo.com:8000/b",
                           "https://.googlevideo.com/b",
                           "https://r1.googlevideo.com\\@elsewhere/b",
                           "file:///source.mp4"};
  for (unsigned i = 0; i < sizeof invalid / sizeof *invalid; i++)
    assert(!op_decoder_open(invalid[i], NULL));
  if (argc == 2 && !strcmp(argv[1], "http")) {
    const char *base = getenv("OPALINE_TEST_BASE");
    assert(base);
    char main[192], slow[192], escape[192], broken[192];
    snprintf(main, sizeof main, "%s/clip", base);
    snprintf(slow, sizeof slow, "%s/slow", base);
    snprintf(escape, sizeof escape, "%s/escape", base);
    snprintf(broken, sizeof broken, "%s/broken", base);
    check_media("range", main, NULL, true, NULL);
    snprintf(main, sizeof main, "%s/hd", base);
    OpDecoder *hd = op_decoder_open(main, NULL);
    assert(hd);
    int pictures = 0;
    int64_t until = now() + 8500;
    while (pictures < 12 && now() < until) {
      OpFrame picture;
      if (poll_decoder(hd, &picture) == OP_ENDED)
        break;
      if (picture.data[0]) {
        assert(picture.width == 1280 && picture.height == 720 && !picture.has_audio);
        pictures++;
      }
      SDL_Delay(5);
    }
    assert(pictures == 12);
    op_decoder_close(hd);
    op_decoder_shutdown();
    expect_error(escape);
    expect_error(broken);
    OpDecoder *d = op_decoder_open(slow, NULL);
    assert(d);
    SDL_Delay(120);
    int64_t start = now();
    op_decoder_close(d);
    op_decoder_shutdown();
    printf("cancel_ms=%lld\n", (long long)(now() - start));
    assert(now() - start < 250);
  } else if (argc == 2 && !strcmp(argv[1], "source")) {
    check_callback();
  } else {
    char *mux = realpath("av.mp4", NULL), *v = realpath("v.mp4", NULL),
         *a = realpath("a.m4a", NULL);
    assert(mux && v && a);
    check_media("mux", mux, NULL, true, NULL);
    check_media("split", v, a, true, NULL);
    check_media("silent", v, NULL, false, NULL);
    expect_error(a);
    free(mux);
    free(v);
    free(a);
  }
  struct rusage ru;
  if (!getrusage(RUSAGE_SELF, &ru))
    printf("maxrss_kib=%ld\n", ru.ru_maxrss);
  SDL_Quit();
  curl_global_cleanup();
  return 0;
}
