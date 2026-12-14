// Time an actual recording job with deterministic moving colour bars and
// a generated microphone clock. No camera, sound device or account is opened.
#define VELA_MIC "./test-feed"
#define VELA_PLAYER "./unused-player"
#define VELA_TEST_MEDIA
#define main vela_main
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
#define SECONDS 4
static int sound_source(void) {
  gint64 t = g_get_monotonic_time();
  int16_t pcm[CLIP_HZ / CLIP_HIGH_FPS];
  for (int j = 0; j < SECONDS * CLIP_HIGH_FPS; j++) {
    int f = 440 + 220 * ((j / CLIP_HIGH_FPS) % 3);
    for (int i = 0; i < (CLIP_HZ / CLIP_HIGH_FPS); ++i)
      pcm[i] = GINT16_TO_LE(
          (int16_t)(sin(2 * M_PI * f * (j * (CLIP_HZ / CLIP_HIGH_FPS) + i) /
                        CLIP_HZ) *
                    16384));
    gint64 delay =
        t + (j + 1) * 1000000LL / CLIP_HIGH_FPS - g_get_monotonic_time();
    if (delay > 0)
      g_usleep(delay);
    if (write(1, pcm, sizeof pcm) != sizeof pcm)
      return 2;
  }
  sleep(6);
  return 0;
}
static int compare_us(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}
static void generate(uint8_t *frame, int k) {
  // Full-range BT.601 red, green, blue. A changing midtone field exercises
  // the codec. Sample only the centre for the independent sync check.
  const uint8_t colours[][3] = {{76, 85, 255}, {150, 44, 21}, {29, 255, 107}};
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 640; x += 2) {
      int i = 2 * (y * 640 + x), v = colours[k][0];
      if (abs(y - 240) > 75 || abs(x - 320) > 75)
        v = CLAMP(v + (((x / 2 * 7 + y / 3 * 19) % 101) - 50), 0, 255);
      frame[i] = frame[i + 2] = v;
      frame[i + 1] = colours[k][1];
      frame[i + 3] = colours[k][2];
    }
}
int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "-q"))
    return sound_source();
  setbuf(stdout, NULL);
  signal(SIGPIPE, SIG_IGN);
  assert(geteuid() != 0 && !access(VELA_MIC, X_OK));
  alarm(25);
  offline = true;
  char dir[] = "./film-XXXXXX";
  config = mkdtemp(dir);
  assert(config && !setenv("VELA_DEMO_PHOTOS", config, 1));
  W = 1024;
  H = 728;
  page = CAMERA;
  cam.video = true;
  cam.fast = argc > 2 && !strcmp(argv[2], "30");
  int rate = movie_rate(cam.fast);
  cam.turn = argc > 1 && !strcmp(argv[1], "portrait");
  cam.lens = cam.mirror = cam.turn;
  cam.dev = (struct camera){
      .fd = -1, .w = 640, .h = 480, .stride = 1280, .frames = 1, .full = true};
  cam.dev.buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 640, 480);
  uint8_t *source[3];
  for (int i = 0; i < 3; i++) {
    source[i] = g_malloc(640 * 480 * 2);
    generate(source[i], i);
  }
  assert(photo_codec());
  camera_convert(&cam.dev, source[0]);
  camera_shutter();
  assert(recording_clip());
  gint64 start = g_get_monotonic_time();
  int samples[200], count = 0;
  while (count < 200 && recording_clip() &&
         g_atomic_int_get(&movie->frames) < SECONDS * rate) {
    gint64 now = g_get_monotonic_time();
    if (now - start > 8000000)
      break;
    if (now - start >= 450000 && now - start < 670000) {
      // Deliberately lose six preview frames. Audio must stay continuous.
      g_usleep(5000);
      continue;
    }
    int k = ((now - start) / 1000000) % 3;
    camera_convert(&cam.dev, source[k]);
    uint32_t *pixels = (uint32_t *)cairo_image_surface_get_data(cam.dev.buf);
    for (int j = 0; j < 480; j++)
      pixels[j * 640 + (count * 5) % 640] = 0xffffff;
    cairo_surface_mark_dirty(cam.dev.buf);
    cam.dev.frames++;
    gint64 sent = g_get_monotonic_time();
    samples[count] = sent - now;
    ++count;
    gint64 delay = now + 33333 - sent;
    if (delay > 0)
      g_usleep(delay);
  }
  long long elapsed = (g_get_monotonic_time() - start) / 1000;
  finish_clip();
  int wait = 0;
  while (!g_atomic_int_get(&movie->save.done) && ++wait < 5000)
    g_usleep(2000);
  assert(g_atomic_int_get(&movie->save.done));
  struct stat st;
  char *file = picture_path(movie->save.name, false);
  assert(movie->save.saved && file && !stat(file, &st));
  qsort(samples, count, sizeof *samples, compare_us);
  printf("elapsed_ms=%lld frames=%d unique_encodes=%d preview_offers=%d "
         "convert_p50_us=%d "
         "convert_p95_us=%d video_bytes=%lld\n",
         elapsed, movie->frames, movie->encoded, count, samples[count / 2],
         samples[(count * 95) / 100], (long long)st.st_size);
  assert(movie->frames == SECONDS * rate && movie->encoded >= 30);
  assert(!poll_media_saves(true));
  camera_end();
  for (int i = 0; i < 3; ++i)
    g_free(source[i]);
  g_free(file);
  puts("PASS four-second synthetic movie with a preview stall");
  return 0;
}
