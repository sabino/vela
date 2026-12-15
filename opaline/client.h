// SPDX-License-Identifier: GPL-3.0-only
#ifndef OPALINE_CLIENT_H
#define OPALINE_CLIENT_H
#include <curl/curl.h>
#include <json-c/json.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { OP_RESULTS = 32, OP_LEVELS = 6, OP_TOKEN = 4096, OP_MEDIA_URL = 16384 };
typedef struct {
  char id[12], title[300], by[120], channel[25], duration[32], detail[112];
} OpVideo;
typedef struct {
  OpVideo video[OP_RESULTS];
  int count;
  char more[OP_TOKEN];
} OpPage;
typedef struct {
  OpVideo video;
  char picture[OP_LEVELS][OP_MEDIA_URL], sound[OP_MEDIA_URL];
  char description[2500], views[96];
  int quality[OP_LEVELS], actual[OP_LEVELS], fps[OP_LEVELS], count;
  int64_t length;
  bool muxed[OP_LEVELS];
} OpStream;
typedef enum { OP_SEARCH, OP_RELATED, OP_CHANNEL, OP_STREAM } OpRequest;
typedef struct {
  CURL *curl;
  CURLM *multi;
  bool (*cancelled)(void *);
  void *token;
  char message[140], visitor[2048], last_id[12];
} OpHttp;
bool op_valid_id(const char *id);
bool op_video_link(const char *s, char id[12]);
bool op_valid_channel(const char *s);
bool op_page_parse(OpPage *p, json_object *json);
bool op_stream_parse(OpStream *s, json_object *json);
int op_choose(const OpStream *s, int target);
bool op_http_init(OpHttp *h);
void op_http_clear(OpHttp *h);
bool op_request(OpHttp *h, OpRequest request, const char *value,
                const char *cursor, OpPage *page, OpStream *stream);
unsigned char *op_picture(OpHttp *h, const char *id, size_t *size);
#endif
