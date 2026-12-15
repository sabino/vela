// SPDX-License-Identifier: GPL-3.0-only
// Native adaptation of Opaline Legacy's anonymous player client and video
// renderers. See NOTICE.md. No Google sign-in, browser state, JS service,
// HTTP listener, persistent media cache, or access to the Codex account.
#include "client.h"
#include "video-size.h"
#include <ctype.h>
#include <glib.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef json_object J;
static J *field(J *j, const char *key) {
  J *v = NULL;
  if (j && json_object_is_type(j, json_type_object))
    json_object_object_get_ex(j, key, &v);
  return v;
}
static int length(J *j) {
  return j && json_object_is_type(j, json_type_array)
             ? (int)json_object_array_length(j)
             : 0;
}
static J *idx(J *j, int k) {
  return k >= 0 && k < length(j) ? json_object_array_get_idx(j, k) : NULL;
}
static const char *string(J *j) {
  return j && json_object_is_type(j, json_type_string)
             ? json_object_get_string(j)
             : "";
}
static const char *str(J *j, const char *k) { return string(field(j, k)); }
static int number(J *j, const char *k) {
  J *n = field(j, k);
  return n && (json_object_is_type(n, json_type_string) ||
               json_object_is_type(n, json_type_int))
             ? json_object_get_int(n)
             : 0;
}
static void text_copy(char *dst, size_t cap, const char *text) {
  if (!cap)
    return;
  if (!text)
    text = "";
  g_strlcpy(dst, text, cap);
  const char *end;
  if (!g_utf8_validate(dst, -1, &end))
    dst[end - dst] = 0;
  for (unsigned char *p = (unsigned char *)dst; *p; p++)
    if (*p < 32 && *p != '\n')
      *p = ' ';
  g_strstrip(dst);
}
#define COPY(dst, src) text_copy(dst, sizeof(dst), (src))
static const char *label(J *j) {
  const char *v = string(j);
  if (!*v)
    v = str(j, "simpleText");
  if (!*v)
    v = str(j, "content");
  if (!*v)
    v = str(idx(field(j, "runs"), 0), "text");
  return v;
}
static bool token(const char *s, size_t n) {
  return s && strlen(s) == n &&
         strspn(s, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVW"
                   "XYZ-_") == n;
}
bool op_valid_id(const char *id) { return token(id, 11); }
bool op_valid_channel(const char *s) {
  return token(s, 24) && s[0] == 'U' && s[1] == 'C';
}
bool op_video_link(const char *s, char id[12]) {
  if (!s)
    return false;
  if (op_valid_id(s)) {
    memcpy(id, s, 12);
    return true;
  }
  if (!strncasecmp(s, "https://", 8))
    s += 8;
  else if (!strncasecmp(s, "http://", 7))
    s += 7;
  if (!strncasecmp(s, "www.", 4))
    s += 4;
  else if (!strncasecmp(s, "m.", 2))
    s += 2;
  if (!strncasecmp(s, "youtu.be/", 9))
    s += 9;
  else if (!strncasecmp(s, "youtube.com/", 12)) {
    s += 12;
    if (!strncmp(s, "watch?", 6)) {
      s += 6;
      while (strncmp(s, "v=", 2)) {
        s = strchr(s, '&');
        if (!s)
          return false;
        s++;
      }
      s += 2;
    } else if (!strncmp(s, "shorts/", 7))
      s += 7;
    else if (!strncmp(s, "embed/", 6))
      s += 6;
    else if (!strncmp(s, "live/", 5))
      s += 5;
    else
      return false;
  } else
    return false;
  if (strcspn(s, "?&/# ") != 11)
    return false;
  char candidate[12] = {0};
  memcpy(candidate, s, 11);
  if (!op_valid_id(candidate))
    return false;
  memcpy(id, candidate, 12);
  return true;
}
static J *find_key(J *j, const char *key, int depth) {
  if (!j || depth <= 0)
    return NULL;
  J *result = field(j, key);
  if (result)
    return result;
  if (json_object_is_type(j, json_type_object)) {
    json_object_object_foreach(j, k, v) {
      (void)k;
      if ((result = find_key(v, key, depth - 1)))
        return result;
    }
  } else
    for (int i = 0; i < length(j); i++)
      if ((result = find_key(idx(j, i), key, depth - 1)))
        return result;
  return NULL;
}
static void meta(OpVideo *v, const char *one, const char *two) {
  char temp[420];
  snprintf(temp, sizeof temp, "%s%s%s", one, *one && *two ? "  ·  " : "", two);
  COPY(v->detail, temp);
}
static void read_video(OpPage *p, J *r, bool lockup) {
  if (!r || p->count >= OP_RESULTS)
    return;
  const char *id = str(r, lockup ? "contentId" : "videoId");
  if (!op_valid_id(id))
    return;
  for (int i = 0; i < p->count; i++)
    if (!strcmp(p->video[i].id, id))
      return;
  OpVideo v = {0};
  COPY(v.id, id);
  if (lockup) {
    J *data = field(field(r, "metadata"), "lockupMetadataViewModel");
    COPY(v.title, label(field(data, "title")));
    J *rows =
        field(find_key(data, "contentMetadataViewModel", 5), "metadataRows");
    J *owner = idx(field(idx(rows, 0), "metadataParts"), 0);
    COPY(v.by, label(field(owner, "text")));
    J *info = field(idx(rows, 1), "metadataParts");
    meta(&v, label(field(idx(info, 0), "text")),
         label(field(idx(info, 1), "text")));
    J *badge =
        find_key(field(r, "contentImage"), "thumbnailBadgeViewModel", 10);
    COPY(v.duration, label(field(badge, "text")));
  } else {
    COPY(v.title, label(field(r, "title")));
    COPY(v.by, label(field(r, "ownerText")));
    if (!*v.by)
      COPY(v.by, label(field(r, "shortBylineText")));
    if (!*v.by)
      COPY(v.by, label(field(r, "longBylineText")));
    COPY(v.duration, label(field(r, "lengthText")));
    if (!*v.duration)
      COPY(v.duration,
           label(field(find_key(r, "thumbnailOverlayTimeStatusRenderer", 6),
                       "text")));
    meta(&v, label(field(r, "shortViewCountText")),
         label(field(r, "publishedTimeText")));
  }
  const char *channel = string(find_key(r, "browseId", 15));
  if (op_valid_channel(channel))
    COPY(v.channel, channel);
  if (*v.title && strcasecmp(v.duration, "LIVE"))
    p->video[p->count++] = v;
}
static void collect(OpPage *p, J *j, int depth) {
  if (!j || depth > 48)
    return;
  if (json_object_is_type(j, json_type_object)) {
    if (field(j, "adSlotRenderer") || field(j, "promotedVideoRenderer") ||
        field(j, "adPlacementRenderer"))
      return;
    if (field(j, "videoRenderer")) {
      read_video(p, field(j, "videoRenderer"), false);
      return;
    }
    if (field(j, "compactVideoRenderer")) {
      read_video(p, field(j, "compactVideoRenderer"), false);
      return;
    }
    if (field(j, "lockupViewModel")) {
      read_video(p, field(j, "lockupViewModel"), true);
      return;
    }
    if (field(j, "continuationItemRenderer")) {
      J *cont = field(
          field(field(j, "continuationItemRenderer"), "continuationEndpoint"),
          "continuationCommand");
      const char *value = str(cont, "token");
      if (*value && strlen(value) < sizeof p->more)
        COPY(p->more, value);
      return;
    }
    json_object_object_foreach(j, k, v) {
      if (strcmp(k, "trackingParams") && strcmp(k, "responseContext") &&
          strcmp(k, "frameworkUpdates") && strcmp(k, "engagementPanels") &&
          strcmp(k, "playerOverlays"))
        collect(p, v, depth + 1);
    }
  } else
    for (int i = 0; i < length(j); i++)
      collect(p, idx(j, i), depth + 1);
}
bool op_page_parse(OpPage *p, J *json) {
  *p = (OpPage){0};
  J *r = field(json, "contents");
  if (!r)
    r = field(json, "onResponseReceivedActions");
  if (!r)
    r = field(json, "onResponseReceivedCommands");
  if (!r)
    r = field(json, "onResponseReceivedEndpoints");
  collect(p, r, 0);
  return p->count > 0;
}
// Accept YouTube's own HTTPS media URLs only. No redirects, DRM or
// deciphering. Invalid or account-only videos receive an explicit message.
static bool media_url(const char *s) {
  if (!s || strncmp(s, "https://", 8) || strlen(s) >= OP_MEDIA_URL)
    return false;
  s += 8;
  const char *end = strchr(s, '/');
  const char *tail = ".googlevideo.com";
  if (!end || end - s <= (ptrdiff_t)strlen(tail) ||
      strncasecmp(end - strlen(tail), tail, strlen(tail)))
    return false;
  for (const char *q = s; q < end; q++)
    if (!(g_ascii_isalnum(*q) || *q == '.' || *q == '-'))
      return false;
  return strcspn(end, " \t\n\r#\\") == strlen(end);
}
static bool safe_format(J *f) {
  return !field(f, "drmFamilies") && !field(f, "drmTrackType") &&
         !field(f, "signatureCipher") && media_url(str(f, "url"));
}
bool op_stream_parse(OpStream *s, J *j) {
  memset(s, 0, sizeof *s);
  if (strcmp(str(field(j, "playabilityStatus"), "status"), "OK"))
    return false;
  J *d = field(j, "videoDetails"), *a = field(j, "streamingData");
  if (!op_valid_id(str(d, "videoId")) ||
      json_object_get_boolean(field(d, "isLive")))
    return false;
  COPY(s->video.id, str(d, "videoId"));
  COPY(s->video.title, str(d, "title"));
  COPY(s->video.by, str(d, "author"));
  if (op_valid_channel(str(d, "channelId")))
    COPY(s->video.channel, str(d, "channelId"));
  COPY(s->description, str(d, "shortDescription"));
  int seconds = number(d, "lengthSeconds");
  if (seconds < 0 || seconds > 86400)
    return false;
  s->length = seconds * 1000LL;
  if (seconds >= 3600)
    snprintf(s->video.duration, sizeof s->video.duration, "%d:%02d:%02d",
             seconds / 3600, seconds / 60 % 60, seconds % 60);
  else
    snprintf(s->video.duration, sizeof s->video.duration, "%d:%02d",
             seconds / 60, seconds % 60);
  uint64_t views = g_ascii_strtoull(str(d, "viewCount"), NULL, 10);
  if (views >= 1000000)
    snprintf(s->views, sizeof s->views, "%.1fM views", views / 1000000.);
  else if (views >= 1000)
    snprintf(s->views, sizeof s->views, "%.1fK views", views / 1000.);
  else if (views)
    snprintf(s->views, sizeof s->views, "%" PRIu64 " views", views);
  COPY(s->video.detail, s->views);
  J *formats = field(a, "adaptiveFormats");
  int best = -1;
  for (int i = 0; i < length(formats); i++) {
    J *f = idx(formats, i);
    const char *type = str(f, "mimeType");
    if (strncmp(type, "audio/mp4", 9) || !strstr(type, "mp4a.40.2") ||
        !safe_format(f))
      continue;
    J *track = field(f, "audioTrack");
    int rank =
        (json_object_get_boolean(field(track, "audioIsDefault")) ? 10 : 0) +
        (number(f, "itag") == 140 ? 2 : 1);
    if (rank > best) {
      COPY(s->sound, str(f, "url"));
      best = rank;
    }
  }
  const int levels[OP_LEVELS] = {144, 240, 360, 480, 720, 1080};
  for (int k = 0; k < OP_LEVELS; k++) {
    int pos = s->count, rate = 0;
    for (int pass = 0; pass < 2; pass++) {
      if (!pass && !*s->sound)
        continue;
      J *list = pass ? field(a, "formats") : formats;
      for (int i = 0; i < length(list); i++) {
        J *f = idx(list, i);
        const char *type = str(f, "mimeType");
        int w = number(f, "width"), h = number(f, "height"),
            fps = number(f, "fps");
        if (strncmp(type, "video/mp4", 9) || !strstr(type, "avc1") ||
            (pass && !strstr(type, "mp4a")) || !op_dimensions(w, h) ||
            fps < 0 || fps > 60 || !safe_format(f))
          continue;
        int level = MIN(w, h);
        if (level > levels[k] || (k && level <= levels[k - 1]))
          continue;
        int br = number(f, "bitrate");
        // Prefer the lower frame rate when the same HD level has two
        // variants. On A5, preserving audio timing matters more than 60 fps.
        bool fast = fps > 30, previous_fast = s->fps[pos] > 30;
        if (*s->picture[pos] && (level < s->actual[pos] ||
                                 (level == s->actual[pos] &&
                                  (fast != previous_fast ? fast : br >= rate))))
          continue;
        s->quality[pos] = levels[k];
        s->actual[pos] = level;
        s->fps[pos] = fps;
        s->muxed[pos] = pass;
        COPY(s->picture[pos], str(f, "url"));
        rate = br;
      }
    }
    if (*s->picture[pos])
      s->count++;
  }
  return s->count > 0;
}
int op_choose(const OpStream *s, int target) {
  int index = 0;
  for (int i = 0; i < s->count; i++)
    if (s->actual[i] <= target)
      index = i;
  return s->count ? index : -1;
}

struct body {
  unsigned char *data;
  size_t used, capacity, limit;
};
static size_t receive(char *data, size_t n, size_t size, void *arg) {
  struct body *b = arg;
  if (n && size > (b->limit - b->used) / n)
    return 0;
  size_t count = n * size;
  if (!count)
    return 0;
  size_t need = b->used + count + 1;
  if (need > b->capacity) {
    size_t cap = MIN(b->limit + 1, MAX(need, MAX(32768, b->capacity * 2)));
    void *p = realloc(b->data, cap);
    if (!p)
      return 0;
    b->data = p;
    b->capacity = cap;
  }
  memcpy(b->data + b->used, data, count);
  b->used += count;
  b->data[b->used] = 0;
  return count;
}
bool op_http_init(OpHttp *h) {
  *h = (OpHttp){.curl = curl_easy_init(), .multi = curl_multi_init()};
  if (h->multi && h->curl) {
    curl_multi_setopt(h->multi, CURLMOPT_MAXCONNECTS, 3L);
    return true;
  }
  op_http_clear(h);
  return false;
}
void op_http_clear(OpHttp *h) {
  if (h->curl)
    curl_easy_cleanup(h->curl);
  if (h->multi)
    curl_multi_cleanup(h->multi);
  *h = (OpHttp){0};
}
static bool stopped(OpHttp *h) {
  return h->cancelled && h->cancelled(h->token);
}
static bool send_http(OpHttp *h, const char *url, bool player, J *request,
                      struct body *body) {
  if (!h || !h->curl || !h->multi || stopped(h))
    return false;
  h->message[0] = 0;
  CURL *curl = h->curl;
  curl_easy_reset(curl);
  struct curl_slist *headers = NULL;
  CURLcode result = CURLE_FAILED_INIT;
  long status = 0;
  const char *ua = player
                       ? "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) "
                         "AppleWebKit/605.1.15 (KHTML, like Gecko) "
                         "Version/26.0 Safari/605.1.15"
                       : "Mozilla/5.0 (X11; Linux armv7l) AppleWebKit/537.36 "
                         "(KHTML, like Gecko) Chrome/132.0.0.0 Safari/537.36";
#define SET(opt, val)                                                          \
  if (curl_easy_setopt(curl, CURLOPT_##opt, (val)) != CURLE_OK)                \
  goto cleanup
  SET(URL, url);
  SET(PROTOCOLS_STR, "https");
  SET(NOSIGNAL, 1L);
  SET(ACCEPT_ENCODING, "");
  SET(CONNECTTIMEOUT_MS, 6000L);
  SET(TIMEOUT_MS, request ? 16000L : 7200L);
  SET(WRITEFUNCTION, receive);
  SET(WRITEDATA, body);
  SET(USERAGENT, ua);
  SET(MAXFILESIZE_LARGE, (curl_off_t)body->limit);
  if (request) {
    const char *fields[] = {
        "Content-Type: application/json", "Origin: https://www.youtube.com",
        player ? "X-YouTube-Client-Name: 101" : "X-YouTube-Client-Name: 1",
        player ? "X-YouTube-Client-Version: 1.02"
               : "X-YouTube-Client-Version: 2.20260206.01.00",
        "Expect:"};
    for (size_t i = 0; i < G_N_ELEMENTS(fields); i++) {
      struct curl_slist *next = curl_slist_append(headers, fields[i]);
      if (!next)
        goto cleanup;
      headers = next;
    }
    if (player && *h->visitor) {
      char header[2112];
      snprintf(header, sizeof header, "X-Goog-Visitor-Id: %s", h->visitor);
      struct curl_slist *next = curl_slist_append(headers, header);
      if (!next)
        goto cleanup;
      headers = next;
    }
    SET(HTTPHEADER, headers);
    SET(POSTFIELDS,
        json_object_to_json_string_ext(request, JSON_C_TO_STRING_PLAIN));
  }
#undef SET
  if (curl_multi_add_handle(h->multi, curl) != CURLM_OK)
    goto cleanup;
  int running;
  while (!stopped(h)) {
    if (curl_multi_perform(h->multi, &running) != CURLM_OK)
      break;
    if (!running) {
      int pending;
      CURLMsg *m;
      while ((m = curl_multi_info_read(h->multi, &pending)))
        if (m->msg == CURLMSG_DONE && m->easy_handle == curl)
          result = m->data.result;
      break;
    }
    if (curl_multi_poll(h->multi, NULL, 0, 50, NULL) != CURLM_OK)
      break;
  }
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
  curl_multi_remove_handle(h->multi, curl);
cleanup:
  curl_slist_free_all(headers);
  if (status == 200 && result == CURLE_OK && body->used)
    return true;
  if (status == 429)
    COPY(h->message, "YouTube is busy. Try again later.");
  else if (status >= 400)
    COPY(h->message, "YouTube couldn’t load this item.");
  else if (result == CURLE_OPERATION_TIMEDOUT)
    COPY(h->message, "The connection timed out. Try again.");
  else
    COPY(h->message, "Can’t reach YouTube. Check Wi-Fi and try again.");
  return false;
}
static void add(J *obj, const char *name, const char *value) {
  json_object_object_add(obj, name, json_object_new_string(value));
}
static J *branch(J *obj, const char *name) {
  J *child = json_object_new_object();
  json_object_object_add(obj, name, child);
  return child;
}
bool op_request(OpHttp *h, OpRequest r, const char *value, const char *cursor,
                OpPage *page, OpStream *stream) {
  if (!h || !value)
    return false;
  bool video = r == OP_STREAM;
  COPY(h->message, "This link isn’t valid.");
  if (video || r == OP_RELATED) {
    if (!op_valid_id(value))
      return false;
  } else if (r == OP_CHANNEL) {
    if (!op_valid_channel(value))
      return false;
  } else if (r != OP_SEARCH || !*value || strlen(value) > 512 ||
             !g_utf8_validate(value, -1, NULL))
    return false;
  if ((cursor && strlen(cursor) >= OP_TOKEN) || (video ? !stream : !page))
    return false;
  // The public watch request returns both the related shelf and the
  // anonymous visitor context used by the original Opaline playback client.
  // Neither survives this worker. Never send account cookies.
  if (video && (page || strcmp(h->last_id, value) || !*h->visitor)) {
    OpPage *related = page ? page : g_new0(OpPage, 1);
    *h->visitor = 0;
    op_request(h, OP_RELATED, value, NULL, related, NULL);
    if (!page)
      g_free(related);
    if (stopped(h))
      return false;
  }
  const char *route = r == OP_SEARCH    ? "search"
                      : r == OP_CHANNEL ? "browse"
                      : video           ? "player"
                                        : "next";
  char url[112];
  snprintf(url, sizeof url,
           "https://www.youtube.com/youtubei/v1/%s?prettyPrint=false", route);
  J *req = json_object_new_object(),
    *client = branch(branch(req, "context"), "client");
  add(client, "clientName", video ? "VISIONOS" : "WEB");
  add(client, "clientVersion", video ? "1.02" : "2.20260206.01.00");
  add(client, "hl", "en");
  add(client, "gl", "US");
  if (video) {
    add(client, "deviceMake", "Apple");
    add(client, "deviceModel", "RealityDevice14,1");
    add(client, "osName", "visionOS");
    add(client, "osVersion", "1.0.2.21O209");
    add(client, "timeZone", "UTC");
    json_object_object_add(client, "utcOffsetMinutes", json_object_new_int(0));
    add(client, "userAgent",
        "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 "
        "(KHTML, like Gecko) Version/26.0 Safari/605.1.15");
    add(branch(branch(req, "playbackContext"), "contentPlaybackContext"),
        "html5Preference", "HTML5_PREF_WANTS");
    add(req, "videoId", value);
  } else if (cursor && *cursor)
    add(req, "continuation", cursor);
  else if (r == OP_SEARCH)
    add(req, "query", value);
  else if (r == OP_CHANNEL) {
    add(req, "browseId", value);
    add(req, "params", "EgZ2aWRlb3PyBgQKAjoA");
  } else
    add(req, "videoId", value);
  struct body b = {.limit = 3 * 1024 * 1024};
  bool ok = send_http(h, url, video, req, &b);
  json_object_put(req);
  if (ok) {
    struct json_tokener *tok = json_tokener_new_ex(96);
    J *j = tok ? json_tokener_parse_ex(tok, (const char *)b.data, (int)b.used)
               : NULL;
    if (tok)
      json_tokener_free(tok);
    if (!j) {
      COPY(h->message, "The response was incomplete. Try again.");
      ok = false;
    } else if (video) {
      ok = op_stream_parse(stream, j) && !strcmp(stream->video.id, value);
      if (ok) {
        for (int index = 0; index <= stream->count; index++) {
          char *url =
              index == stream->count ? stream->sound : stream->picture[index];
          if (*url && strchr(url, '?') && !strstr(url, "&cver=") &&
              !strstr(url, "?cver=") && strlen(url) + 12 < OP_MEDIA_URL)
            g_strlcat(url, "&cver=1.02", OP_MEDIA_URL);
        }
      }
      if (!ok)
        COPY(h->message,
             (!strcmp(str(field(j, "playabilityStatus"), "status"),
                      "LOGIN_REQUIRED")
                  ? "This video needs sign-in. Choose a public video."
                  : "No compatible public H.264 stream is available."));
    } else {
      if (r == OP_RELATED) {
        const char *visitor = str(field(j, "responseContext"), "visitorData");
        if (*visitor && strlen(visitor) < sizeof h->visitor &&
            !strpbrk(visitor, "\r\n \t")) {
          COPY(h->visitor, visitor);
          COPY(h->last_id, value);
        }
      }
      ok = op_page_parse(page, j);
      if (!ok)
        COPY(h->message, r == OP_SEARCH
                             ? "No videos found. Try a different search."
                             : "No more public videos here.");
    }
    if (j)
      json_object_put(j);
  }
  free(b.data);
  return ok;
}
unsigned char *op_picture(OpHttp *h, const char *id, size_t *size) {
  *size = 0;
  if (!op_valid_id(id))
    return NULL;
  char url[80];
  snprintf(url, sizeof url, "https://i.ytimg.com/vi/%s/mqdefault.jpg", id);
  struct body b = {.limit = 192 * 1024};
  if (send_http(h, url, false, NULL, &b) && b.used > 3 && b.data[0] == 255 &&
      b.data[1] == 216) {
    *size = b.used;
    return b.data;
  }
  free(b.data);
  return NULL;
}
