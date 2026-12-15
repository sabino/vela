// SPDX-License-Identifier: GPL-3.0-only
#include "client.h"
#include "decoder.h"
#include <SDL.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void offline(void) {
  char id[12];
  assert(op_video_link("https://youtu.be/aqz-KE-bpKQ?t=8", id));
  assert(!strcmp(id, "aqz-KE-bpKQ"));
  assert(
      op_video_link("https://m.youtube.com/watch?list=test&v=aqz-KE-bpKQ", id));
  assert(!op_video_link("file:///etc/passwd", id) &&
         !op_video_link("https://youtube.com.evil/watch?v=aqz-KE-bpKQ", id));
  assert(!op_video_link("../aqz-KE-bpKQ", id));
  OpPage p;
  json_object *j = json_tokener_parse(
      "{\"contents\":[{\"videoRenderer\":{\"title\":{\"runs\":[{\"text\":\"A "
      "title\"}]},\"videoId\":\"aqz-KE-bpKQ\"}},{\"lockupViewModel\":{"
      "\"contentId\":\"aqz-KE-bpKQ\",\"metadata\":{\"lockupMetadataViewModel\":"
      "{\"title\":{\"content\":\"Duplicate\"}}}}},{\"videoRenderer\":{"
      "\"videoId\":\"../"
      "\"}},{\"continuationItemRenderer\":{\"continuationEndpoint\":{"
      "\"continuationCommand\":{\"token\":\"opaque\"}}}}]}");
  assert(op_page_parse(&p, j));
  assert(p.count == 1 && !strcmp(p.video[0].title, "A title") &&
         !strcmp(p.more, "opaque"));
  json_object_put(j);
  OpStream *s = calloc(1, sizeof *s);
  j = json_tokener_parse(
      "{\"playabilityStatus\":{\"status\":\"OK\"},\"videoDetails\":{"
      "\"videoId\":\"aqz-KE-bpKQ\"},\"streamingData\":{\"adaptiveFormats\":[{"
      "\"url\":\"https://r1.googlevideo.com/v\",\"mimeType\":\"video/mp4; "
      "codecs=avc1\",\"height\":360,\"width\":640},{\"url\":\"https://"
      "r1.googlevideo.com/a\",\"mimeType\":\"audio/mp4; "
      "codecs=mp4a.40.2\"},{\"url\":\"https://evilgooglevideo.com/"
      "a\",\"mimeType\":\"video/mp4; "
      "codecs=avc1\",\"height\":480,\"width\":760}]}}");
  assert(op_stream_parse(s, j) && s->count == 1 && s->actual[0] == 360 &&
         *s->sound);
  json_object *formats = json_object_object_get(
      json_object_object_get(j, "streamingData"), "adaptiveFormats");
  assert(formats);
  // Each line is a public-format fixture. No URL is opened here.
  const int choices[][4] = {
      {1920, 1080, 60, 1800}, {1080, 1920, 30, 2400}, {1280, 720, 60, 800},
      {1280, 720, 30, 1500},  {854, 480, 30, 900},    {426, 240, 30, 600},
      {256, 144, 24, 300},    {3840, 2160, 25, 80},   {1920, 1081, 25, 60},
      {1920, 1080, 120, 30},  {1081, 1081, 30, 20}};
  for (unsigned i = 0; i < sizeof choices / sizeof *choices; i++) {
    char json[512];
    const int *a = choices[i];
    snprintf(
        json, sizeof json,
        "{\"url\":\"https://r1.googlevideo.com/%u\",\"mimeType\":\"video/mp4; "
        "codecs=avc1\",\"width\":%d,\"height\":%d,\"fps\":%d,\"bitrate\":%d}",
        i, a[0], a[1], a[2], a[3]);
    assert(!json_object_array_add(formats, json_tokener_parse(json)));
  }
  assert(op_stream_parse(s, j) && s->count == OP_LEVELS);
  assert(op_choose(s, 720) == 4 && s->fps[4] == 30 && s->actual[4] == 720);
  assert(op_choose(s, 1080) == 5 && s->fps[5] == 30 && s->actual[5] == 1080);
  assert(!strcmp(s->picture[5], "https://r1.googlevideo.com/1") &&
         !strcmp(s->picture[4], "https://r1.googlevideo.com/3"));
  assert(op_choose(s, 719) == 3 && s->actual[3] == 480);
  json_object_put(j);
  j = json_tokener_parse(
      "{\"playabilityStatus\":{\"status\":\"LOGIN_REQUIRED\"}}");
  assert(!op_stream_parse(s, j) && !s->count && !*s->sound);
  json_object_put(j);
  free(s);
  puts("PASS links, search, six quality levels including HD, frame-rate "
       "selection and restricted videos");
}
static int sample(const char *id, int quality, int seek_s, int duration) {
  OpHttp http;
  if (!op_http_init(&http))
    return 1;
  OpStream *s = calloc(1, sizeof *s);
  OpPage list;
  int rc = 2;
  size_t bytes = 0;
  OpDecoder *d = NULL;
  if (!op_request(&http, OP_SEARCH, "Blender Studio open movies", NULL, &list,
                  NULL))
    goto done;
  printf("Search rows=%d more=%d channel=%d\n", list.count, !!*list.more,
         !!*list.video[0].channel);
  unsigned char *img = op_picture(&http, list.video[0].id, &bytes);
  free(img);
  printf("JPEG thumbnail=%zu bytes\n", bytes);
  if (*list.more) {
    char next[OP_TOKEN];
    memcpy(next, list.more, sizeof next);
    if (op_request(&http, OP_SEARCH, "Blender Studio open movies", next, &list,
                   NULL))
      printf("Next batch=%d videos\n", list.count);
  }
  if (op_request(&http, OP_RELATED, id, NULL, &list, NULL))
    printf("Related=%d channel=%d\n", list.count, !!*list.video[0].by);
  if (!op_request(&http, OP_STREAM, id, NULL, NULL, s))
    goto done;
  int k = op_choose(s, quality);
  printf("Stream options=%d selected=%dp audio=%s\n", s->count, s->actual[k],
         s->muxed[k] ? "muxed" : "separate");
  uint64_t start = SDL_GetTicks64(), first = 0, expiry = start + 55000;
  d = op_decoder_open_agent(s->picture[k], s->muxed[k] ? NULL : s->sound,
                            OP_UA_OPALINE);
  if (!d)
    goto done;
  int frames = 0, waits = 0;
  bool sought = seek_s <= 0;
  OpFrame f = {0};
  while (SDL_GetTicks64() < expiry) {
    OpStatus st = op_decoder_poll(d, &f);
    if (st == OP_ERROR) {
      printf("Error %s\n", f.error ? f.error : "unknown");
      break;
    }
    if (f.data[0]) {
      if (!first) {
        first = SDL_GetTicks64();
        printf("First frame %dx%d ready after %llums audio=%d\n", f.width,
               f.height, (unsigned long long)(first - start), f.has_audio);
      }
      frames++;
    }
    if (first && st == OP_BUFFERING)
      waits++;
    if (!sought && f.position_ms >= 1200) {
      op_decoder_seek(d, seek_s * 1000LL);
      frames = 0;
      sought = true;
    }
    if (sought && frames >= 5 && f.has_audio &&
        f.position_ms >= (duration + seek_s) * 1000LL) {
      rc = 0;
      break;
    }
    if (st == OP_ENDED)
      break;
    SDL_Delay(f.next_ms > 0 ? f.next_ms : 2);
  }
  printf("Played %d frames, position %lldms, dropped %u, buffer polls %d\n",
         frames, (long long)f.position_ms, f.dropped, waits);
done:
  if (rc && *http.message)
    printf("Network: %s\n", http.message);
  if (d)
    op_decoder_close(d);
  free(s);
  op_http_clear(&http);
  return rc;
}
int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  offline();
  if (argc < 2)
    return 0;
  if (!op_valid_id(argv[1]))
    return 2;
  if (curl_global_init(CURL_GLOBAL_DEFAULT) ||
      SDL_Init(SDL_INIT_AUDIO | SDL_INIT_TIMER))
    return 3;
  int rc = sample(argv[1], argc > 2 ? atoi(argv[2]) : 240,
                  argc > 3 ? atoi(argv[3]) : 0, argc > 4 ? atoi(argv[4]) : 4);
  op_decoder_shutdown();
  SDL_Quit();
  curl_global_cleanup();
  return rc;
}
