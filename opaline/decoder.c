// SPDX-License-Identifier: GPL-3.0-only
// One demux/decode worker, bounded YUV references and SDL's PCM device clock.
// No FFmpeg URL protocols, process arguments, credential files or media logs.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "decoder.h"
#include "video-size.h"
#include <SDL2/SDL.h>
#include <curl/curl.h>
#include <errno.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#ifdef OPALINE_TEST
#include <sys/stat.h>
#endif

enum {
  OPC_FRAMES = 5,
  OPC_RANGE = 192 * 1024,
  OPC_IO = 32 * 1024,
  OPC_RATE = 48000,
  OPC_BYTES = 4,
  OPC_MAX_URL = 16384,
  OPC_MAX_PCM = 16384
};
#define OPC_MAX_FILE (INT64_C(8) * 1024 * 1024 * 1024)
#define OPC_MAX_TIME (INT64_C(24) * 60 * 60 * 1000)
static const AVRational milliseconds = {1, 1000};
#ifdef OPALINE_VXD
#include "vxd.h"
#endif
void op_decoder_configure_device(void) {
#ifdef OPALINE_VXD
  vxd_configure();
#endif
}
bool op_decoder_has_device(void) {
#ifdef OPALINE_VXD
  return vxd_device;
#else
  return false;
#endif
}
typedef struct {
  struct OpDecoder *owner;
  char *url;
  CURL *curl;
  CURLM *multi;
  struct curl_slist *headers;
  AVIOContext *io;
  AVFormatContext *format;
  uint8_t *cache, *resident;
  int64_t offset, base, size, first, last, total, fetch_at;
  size_t bytes, limit, valid;
  bool eof, fetching, hd_range;
#ifdef OPALINE_TEST
  FILE *file;
#endif
} Source;
typedef struct {
  Source *src;
  AVCodecContext *codec;
  AVStream *stream;
  int64_t start, next;
  bool high_rate;
} Track;
struct OpDecoder {
  pthread_mutex_t lock;
  pthread_cond_t wake;
  atomic_bool stop;
  atomic_uint requested;
  unsigned epoch;
  Source video, audio;
  OpSource input;
  OpAgent agent;
  bool split;
  Track picture, sound;
#ifdef OPALINE_VXD
  Vxd vxd;
  bool software_only;
#endif
  char *pending_video;
  bool replacing;
  AVFrame *q[OPC_FRAMES], *display, *scratch;
  AVPacket *packet;
  int count, head, capacity, late_ms;
  unsigned dropped;
  int64_t position, duration, target, clock_at, audio_end;
  bool paused, started, ended, seeking, ready, audio_eof, muted;
  const char *error;
  SDL_AudioDeviceID device;
  SwrContext *swr;
  int swr_rate, swr_channels, swr_format;
  uint8_t pcm[OPC_MAX_PCM * OPC_BYTES];
};
static pthread_mutex_t lifetime = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t idle = PTHREAD_COND_INITIALIZER;
static unsigned workers;
static void queue_seek(OpDecoder *d, int64_t ms);
static pthread_once_t lib_once = PTHREAD_ONCE_INIT;
static void configure_ffmpeg(void) {
  av_log_set_level(AV_LOG_QUIET);
  av_max_alloc(12 * 1024 * 1024);
}
static int64_t now_ms(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static bool allowed_url(const char *url) {
  if (!url || !*url || strnlen(url, OPC_MAX_URL + 1) > OPC_MAX_URL)
    return false;
#ifdef OPALINE_TEST
  if (url[0] == '/')
    return true;
  if (!strncmp(url, "http://127.0.0.1:", 17)) {
    const char *v = url + 17;
    while (*v >= '0' && *v <= '9')
      v++;
    return v > url + 17 && *v == '/' && !strpbrk(v, "\\\r\n");
  }
#endif
  if (strncasecmp(url, "https://", 8) || strpbrk(url, "\\#\r\n\t "))
    return false;
  const char *name = url + 8, *end = strchr(name, '/');
  if (!end)
    return false;
  size_t n = (size_t)(end - name);
  if (n >= 4 && !memcmp(end - 4, ":443", 4))
    n -= 4;
  const char domain[] = "googlevideo.com";
  size_t dn = sizeof domain - 1;
  if (n < dn || n > 253 || strncasecmp(name + n - dn, domain, dn) ||
      (n > dn && name[n - dn - 1] != '.'))
    return false;
  for (size_t i = 0; i < n; i++) {
    char c = name[i];
    if (c == '.' && (!i || name[i - 1] == '.'))
      return false;
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
          (c >= '0' && c <= '9') || c == '-' || c == '.'))
      return false;
  }
  return true;
}
static bool interrupted(const OpDecoder *d) {
  return atomic_load(&d->stop) ||
         (d->ready && !d->replacing && atomic_load(&d->requested) != d->epoch);
}
static bool input_cancelled(void *token) { return interrupted(token); }
static int io_abort(void *opaque) { return interrupted(opaque); }
static size_t consume_header(char *raw, size_t size, size_t n, void *opaque) {
  size_t len = size * n;
  Source *s = opaque;
  if (len >= 14 && !strncasecmp(raw, "Content-Range:", 14)) {
    char line[120];
    if (len >= sizeof line)
      return 0;
    memcpy(line, raw, len);
    line[len] = 0;
    long long a, b, c;
    if (sscanf(line + 14, " bytes %lld-%lld/%lld", &a, &b, &c) != 3 || a < 0 ||
        b < a || c <= b || c > OPC_MAX_FILE)
      return 0;
    s->first = a;
    s->last = b;
    s->total = c;
  }
  return len;
}
static size_t consume_bytes(char *raw, size_t size, size_t n, void *opaque) {
  Source *s = opaque;
  size_t len = size * n;
  if (interrupted(s->owner) || len > s->limit - s->bytes)
    return 0;
  memcpy(s->cache + s->bytes, raw, len);
  s->bytes += len;
  return len;
}
static void cancel_fetch(Source *s) {
  if (!s->fetching)
    return;
  curl_multi_remove_handle(s->multi, s->curl);
  int remaining;
  while (curl_multi_info_read(s->multi, &remaining)) {
  }
  s->fetching = false;
}
static bool start_fetch(Source *s, int64_t start) {
  int64_t end = start +
                (s->size < 0   ? 65536
                 : s->hd_range ? 2 * OPC_RANGE
                               : OPC_RANGE) -
                1;
  if (s->size >= 0 && end >= s->size)
    end = s->size - 1;
  if (end < start)
    return false;
  char range[64];
  snprintf(range, sizeof range, "%lld-%lld", (long long)start, (long long)end);
  s->fetch_at = start;
  s->limit = (size_t)(end - start + 1);
  s->bytes = 0;
  s->first = s->last = s->total = -1;
  s->fetching = curl_easy_setopt(s->curl, CURLOPT_URL, s->url) == CURLE_OK &&
                curl_easy_setopt(s->curl, CURLOPT_RANGE, range) == CURLE_OK &&
                curl_multi_add_handle(s->multi, s->curl) == CURLM_OK;
  return s->fetching;
}
// Advance the next range without a second thread. A suspended session
// stops issuing requests, and a timed-out prefetch is retried on demand.
static void pump_fetch(Source *s) {
  int active;
  if (s->fetching && curl_multi_perform(s->multi, &active) != CURLM_OK)
    cancel_fetch(s);
}
static bool finish_fetch(Source *s) {
  bool ok = false;
  int active = 1;
  while (!interrupted(s->owner)) {
    if (curl_multi_perform(s->multi, &active) != CURLM_OK)
      break;
    if (!active) {
      int pending;
      CURLMsg *msg;
      while ((msg = curl_multi_info_read(s->multi, &pending)))
        if (msg->msg == CURLMSG_DONE && msg->easy_handle == s->curl)
          ok = msg->data.result == CURLE_OK;
      break;
    }
    if (curl_multi_poll(s->multi, NULL, 0, 35, NULL) != CURLM_OK)
      break;
  }
  cancel_fetch(s);
  return ok;
}
static int fill_range(Source *s) {
  int64_t start = s->offset;
  if (s->fetching && s->fetch_at != start)
    cancel_fetch(s);
  bool retry = s->fetching;
  for (int hop = 0; hop <= 3 && !interrupted(s->owner); hop++) {
    if (!s->fetching && !start_fetch(s, start))
      break;
    if (!finish_fetch(s)) {
      if (retry) {
        retry = false;
        continue;
      }
      break;
    }
    long code = 0;
    curl_easy_getinfo(s->curl, CURLINFO_RESPONSE_CODE, &code);
    if (code == 206 && s->first == start &&
        s->last < start + (int64_t)s->limit &&
        s->bytes == (size_t)(s->last - start + 1) &&
        (s->size < 0 || s->total == s->size)) {
      s->size = s->total;
    } else if (code == 200 && !start && s->bytes &&
               (s->size < 0 || s->size == (int64_t)s->bytes)) {
      s->size = (int64_t)s->bytes;
    } else {
      if (code < 300 || code >= 400)
        break;
      char *redirect = NULL;
      curl_easy_getinfo(s->curl, CURLINFO_REDIRECT_URL, &redirect);
      if (!redirect || !allowed_url(redirect))
        break;
      char *next = strdup(redirect);
      if (!next)
        break;
      free(s->url);
      s->url = next;
      continue;
    }
    uint8_t *previous = s->resident;
    s->resident = s->cache;
    s->cache = previous;
    s->base = start;
    s->valid = s->bytes;
    return 0;
  }
  return AVERROR(EIO);
}
static int read_media(void *opaque, uint8_t *dest, int amount) {
  Source *s = opaque;
  if (interrupted(s->owner))
    return AVERROR_EXIT;
  if (s->size >= 0 && s->offset >= s->size)
    return AVERROR_EOF;
  OpDecoder *d = s->owner;
  if (d->input.read_at) {
    int track = s == &d->audio;
    int limit = FFMIN(FFMIN(amount, OPC_RANGE), s->size - s->offset);
    if (limit <= 0)
      return AVERROR(EINVAL);
    int n = d->input.read_at(d->input.context, track, s->offset, dest, limit,
                             input_cancelled, d);
    if (interrupted(d))
      return AVERROR_EXIT;
    if (n <= 0 || n > limit)
      return AVERROR(EIO);
    s->offset += n;
    return n;
  }
#ifdef OPALINE_TEST
  if (s->file) {
    if (fseeko(s->file, s->offset, SEEK_SET))
      return AVERROR(EIO);
    size_t n = fread(dest, 1, (size_t)amount, s->file);
    s->offset += n;
    return n ? (int)n : AVERROR_EOF;
  }
#endif
  if (s->offset < s->base || s->offset >= s->base + (int64_t)s->valid) {
    int r = fill_range(s);
    if (r < 0)
      return r;
  }
  size_t inside = (size_t)(s->offset - s->base);
  size_t n = FFMIN(s->valid - inside, (size_t)amount);
  if (!n)
    return AVERROR_EOF;
  memcpy(dest, s->resident + inside, n);
  s->offset += n;
  int64_t next = s->base + (int64_t)s->valid;
  if (!s->fetching && next < s->size &&
      (s->hd_range || inside + n >= s->valid / 3))
    start_fetch(s, next);
  pump_fetch(s);
  return (int)n;
}
static int64_t seek_media(void *opaque, int64_t value, int whence) {
  Source *s = opaque;
  whence &= ~AVSEEK_FORCE;
  if (whence == AVSEEK_SIZE)
    return s->size >= 0 ? s->size : AVERROR(ENOSYS);
  if (value > OPC_MAX_FILE || value < -OPC_MAX_FILE)
    return AVERROR(EINVAL);
  if (whence == SEEK_CUR)
    value += s->offset;
  else if (whence == SEEK_END && s->size >= 0)
    value += s->size;
  else if (whence != SEEK_SET)
    return AVERROR(EINVAL);
  if (value < 0 || value > OPC_MAX_FILE || (s->size >= 0 && value > s->size))
    return AVERROR(EINVAL);
  return s->offset = value;
}
static int refuse_external(AVFormatContext *f, AVIOContext **pb,
                           const char *url, int flags, AVDictionary **opts) {
  (void)f;
  (void)pb;
  (void)url;
  (void)flags;
  (void)opts;
  return AVERROR(EACCES);
}
static const char *agent_name(OpAgent agent) {
  switch (agent) {
  case OP_UA_ANDROID:
    return "com.google.android.youtube/21.26.364 (Linux; U; Android 11) gzip";
  case OP_UA_OPALINE:
    return "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) "
           "AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 "
           "Safari/605.1.15";
  case OP_UA_IOS:
    return "com.google.ios.youtube/20.10.4 (iPhone16,2; U; CPU iOS 18_3_2 like "
           "Mac OS X;)";
  default:
    return "Mozilla/5.0 (X11; Linux armv7l) AppleWebKit/537.36 "
           "Chrome/131.0.0.0 Safari/537.36";
  }
}
static bool prepare_source(Source *s, OpDecoder *d) {
  s->owner = d;
  s->size = -1;
  if (d->input.read_at)
    s->size = d->input.size[s == &d->audio];
  else
#ifdef OPALINE_TEST
      if (s->url[0] == '/') {
    struct stat st;
    s->file = fopen(s->url, "rb");
    if (!s->file || fstat(fileno(s->file), &st) || !S_ISREG(st.st_mode) ||
        st.st_size <= 0 || st.st_size > OPC_MAX_FILE)
      return false;
    s->size = st.st_size;
  } else
#endif
  {
    s->cache = malloc(OPC_RANGE);
    s->resident = malloc(OPC_RANGE);
    if (!s->multi)
      s->multi = curl_multi_init();
    s->curl = curl_easy_init();
    if (!s->cache || !s->resident || !s->multi || !s->curl)
      return false;
#define OPT(option, value)                                                     \
  if (curl_easy_setopt(s->curl, CURLOPT_##option, value) != CURLE_OK)          \
  return false
#ifdef OPALINE_TEST
    OPT(PROTOCOLS_STR, "https,http");
#else
    OPT(PROTOCOLS_STR, "https");
#endif
    OPT(PROXY, "");
    OPT(NOSIGNAL, 1L);
    OPT(FOLLOWLOCATION, 0L);
    OPT(SSL_VERIFYPEER, 1L);
    OPT(SSL_VERIFYHOST, 2L);
    OPT(CONNECTTIMEOUT_MS, 6500L);
    OPT(TIMEOUT_MS, 15000L);
    OPT(LOW_SPEED_LIMIT, 1024L);
    OPT(LOW_SPEED_TIME, 8L);
    OPT(BUFFERSIZE, 65536L);
    OPT(USERAGENT, agent_name(d->agent));
    if (d->agent == OP_UA_OPALINE) {
      s->headers = curl_slist_append(NULL, "X-YouTube-Client-Name: 101");
      if (!s->headers)
        return false;
      struct curl_slist *both =
          curl_slist_append(s->headers, "X-YouTube-Client-Version: 1.02");
      if (!both)
        return false;
      s->headers = both;
      OPT(HTTPHEADER, s->headers);
    }
    OPT(WRITEFUNCTION, consume_bytes);
    OPT(WRITEDATA, s);
    OPT(HEADERFUNCTION, consume_header);
    OPT(HEADERDATA, s);
#undef OPT
  }
  uint8_t *buf = av_malloc(OPC_IO);
  if (!buf)
    return false;
  s->io = avio_alloc_context(buf, OPC_IO, 0, s, read_media, NULL, seek_media);
  if (!s->io) {
    av_free(buf);
    return false;
  }
  s->format = avformat_alloc_context();
  if (!s->format)
    return false;
  s->format->pb = s->io;
  s->format->flags |= AVFMT_FLAG_CUSTOM_IO | AVFMT_FLAG_DISCARD_CORRUPT;
  s->format->max_streams = 8;
  s->format->max_index_size = 4 * 1024 * 1024;
  s->format->probesize = 192 * 1024;
  s->format->io_open = refuse_external;
  s->format->interrupt_callback = (AVIOInterruptCB){io_abort, d};
  const AVInputFormat *mov = av_find_input_format("mov");
  return mov && avformat_open_input(&s->format, NULL, mov, NULL) >= 0;
}
static void release_source(Source *s) {
  avformat_close_input(&s->format);
  if (s->io)
    av_freep(&s->io->buffer);
  avio_context_free(&s->io);
  cancel_fetch(s);
  if (s->curl)
    curl_easy_cleanup(s->curl);
  curl_slist_free_all(s->headers);
  if (s->multi)
    curl_multi_cleanup(s->multi);
#ifdef OPALINE_TEST
  if (s->file)
    fclose(s->file);
#endif
  free(s->cache);
  free(s->resident);
  free(s->url);
}

static AVStream *find_stream(Source *s, enum AVCodecID id) {
  for (unsigned i = 0; i < s->format->nb_streams; i++) {
    AVStream *st = s->format->streams[i];
    if (st->codecpar->codec_id == id &&
        !(st->disposition & AV_DISPOSITION_ATTACHED_PIC))
      return st;
  }
  return NULL;
}
static bool open_track(Track *t, Source *s, AVStream *st) {
  if (!st || st->time_base.num <= 0 || st->time_base.den <= 0)
    return false;
  AVCodecParameters *p = st->codecpar;
  if (p->codec_id == AV_CODEC_ID_H264) {
    if (!op_dimensions(p->width, p->height))
      return false;
  } else if (p->sample_rate < 8000 || p->sample_rate > 96000 ||
             p->ch_layout.nb_channels > 2)
    return false;
  t->src = s;
  t->stream = st;
  t->start = st->start_time == AV_NOPTS_VALUE ? 0 : st->start_time;
  const AVCodec *codec = avcodec_find_decoder(p->codec_id);
  if (!codec || !(t->codec = avcodec_alloc_context3(codec)) ||
      avcodec_parameters_to_context(t->codec, p) < 0)
    return false;
  bool hd = p->codec_id == AV_CODEC_ID_H264 &&
            (int64_t)p->width * p->height > 960 * 540;
  // A high bitrate fragment can run out of data before the next round trip
  // completes. Start the next video request early. Grow only this track's
  // two existing buffers and retain the original limits on allocation failure.
  if (hd && s->cache && s->resident && !s->hd_range) {
    uint8_t *larger = realloc(s->cache, 2 * OPC_RANGE);
    if (larger) {
      s->cache = larger;
      uint8_t *second = realloc(s->resident, 2 * OPC_RANGE);
      if (second) {
        s->resident = second;
        s->hd_range = true;
      }
    }
  }
  t->codec->thread_count = hd ? 2 : 1;
  t->codec->thread_type = hd ? FF_THREAD_FRAME : 0;
  t->codec->max_pixels = OP_MAX_CODED_PIXELS;
  t->codec->pkt_timebase = st->time_base;
  if (p->codec_id == AV_CODEC_ID_H264) {
    AVRational rate =
        st->avg_frame_rate.num > 0 ? st->avg_frame_rate : st->r_frame_rate;
    t->high_rate = hd && rate.den > 0 && (int64_t)rate.num > 30LL * rate.den;
    // Keep the original timestamps. On high-rate sources the A5 can
    // discard pictures which are not needed to decode any future picture.
    if (t->high_rate)
      t->codec->skip_frame = AVDISCARD_NONREF;
    // For Full HD the A5 is decode-bound. Keep reference frames but
    // trade the in-loop smoothing pass for shorter frame times.
    if (t->high_rate || (int64_t)p->width * p->height > 1280 * 720) {
      t->codec->skip_loop_filter = AVDISCARD_ALL;
      t->codec->flags2 |= AV_CODEC_FLAG2_FAST;
    } else {
      t->codec->skip_loop_filter = AVDISCARD_NONREF;
    }
  }
#ifdef OPALINE_VXD
  // Wait to allocate the FFmpeg H.264 workers and reference pool until
  // software decoding is actually needed, including a mid-stream fallback.
  if (p->codec_id == AV_CODEC_ID_H264 && vxd_device)
    return true;
#endif
  return avcodec_open2(t->codec, codec, NULL) >= 0;
}
static void choose_video_path(OpDecoder *d) {
  int capacity = d->picture.codec->thread_count > 1 ? 3 : OPC_FRAMES;
#ifdef OPALINE_VXD
  if (!d->software_only &&
#ifndef OPALINE_VXD_FIXTURE
      (int64_t)d->picture.codec->width * d->picture.codec->height > 640 * 360 &&
#endif
      vxd_open(&d->vxd, d->picture.stream)) {
    // Bound the number of hardware capture buffers lent to the UI.
    capacity = 2;
  }
#endif
  pthread_mutex_lock(&d->lock);
  d->capacity = capacity;
  pthread_mutex_unlock(&d->lock);
}
static const char *prepare(OpDecoder *d) {
  if (!prepare_source(&d->video, d))
    return "Could not read the video stream.";
  AVStream *video = find_stream(&d->video, AV_CODEC_ID_H264);
  if (!open_track(&d->picture, &d->video, video))
    return "Choose a smaller H.264 MP4 video.";
  choose_video_path(d);
  int64_t length =
      video->duration > 0
          ? av_rescale_q(video->duration, video->time_base, milliseconds)
      : d->video.format->duration > 0 ? d->video.format->duration / 1000
                                      : 0;
  if (length < 0 || length > OPC_MAX_TIME)
    return "Unsupported video length.";
  bool split = d->split;
  Source *a = split ? &d->audio : &d->video;
  if (split && !prepare_source(a, d))
    return "Could not read the audio stream.";
  AVStream *audio = find_stream(a, AV_CODEC_ID_AAC);
  if (!audio && split)
    return "AAC audio required.";
  if (!audio && !split) {
    for (unsigned i = 0; i < a->format->nb_streams; i++)
      if (a->format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO)
        return "Unsupported audio format.";
  }
  if (audio && !open_track(&d->sound, a, audio))
    return "Unsupported audio format.";
  d->packet = av_packet_alloc();
  d->scratch = av_frame_alloc();
  if (!d->packet || !d->scratch)
    return "Not enough memory.";
  for (int i = 0; i < OPC_FRAMES; i++)
    if (!(d->q[i] = av_frame_alloc()))
      return "Not enough memory.";
  SDL_AudioDeviceID device = 0;
  if (audio && !atomic_load(&d->stop)) {
    SDL_AudioSpec desired = {.freq = OPC_RATE,
                             .format = AUDIO_S16SYS,
                             .channels = 2,
                             .samples = d->capacity < OPC_FRAMES ? 2048 : 1024};
    device = SDL_OpenAudioDevice(NULL, 0, &desired, NULL, 0);
    if (!device)
      return "Audio output is unavailable.";
  }
  pthread_mutex_lock(&d->lock);
  d->device = device;
  d->duration = length;
  d->ready = true;
  pthread_mutex_unlock(&d->lock);
  return NULL;
}
static int64_t frame_time(Track *t, AVFrame *f) {
  int64_t ts = f->best_effort_timestamp;
  if (ts == AV_NOPTS_VALUE)
    ts = f->pts;
  if (ts == AV_NOPTS_VALUE)
    return t->next;
  int64_t delta;
  if (__builtin_sub_overflow(ts, t->start, &delta))
    return INT64_MIN;
  return av_rescale_q(delta, t->stream->time_base, milliseconds);
}
static int queued_ms(OpDecoder *d) {
  return d->device ? (int)(SDL_GetQueuedAudioSize(d->device) / (OPC_BYTES * 48))
                   : 0;
}
static bool queue_picture(OpDecoder *d, AVFrame *f, int64_t pts) {
  if (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P &&
      f->format != AV_PIX_FMT_NV12)
    return false;
  if (!op_dimensions(f->width, f->height))
    return false;
  d->picture.next =
      pts + (f->duration > 0
                 ? av_rescale_q(f->duration, d->picture.stream->time_base,
                                milliseconds)
                 : 33);
  pthread_mutex_lock(&d->lock);
  while (!interrupted(d) && d->count == d->capacity)
    pthread_cond_wait(&d->wake, &d->lock);
  if (!interrupted(d) && pts >= d->target - 10) {
    if (d->started && pts < d->position - 92) {
      d->late_ms = (int)FFMIN(60000, d->position - pts);
      d->dropped++;
    } else {
      d->late_ms = 0;
      f->pts = pts;
      av_frame_move_ref(d->q[(d->head + d->count) % OPC_FRAMES], f);
      d->count++;
      d->seeking = false;
    }
  }
  pthread_mutex_unlock(&d->lock);
  return true;
}
static bool queue_audio(OpDecoder *d, AVFrame *f, int64_t pts) {
  if (f->sample_rate < 8000 || f->sample_rate > 96000 ||
      f->ch_layout.nb_channels < 1 || f->ch_layout.nb_channels > 2 ||
      f->nb_samples <= 0 || f->nb_samples > 4096)
    return false;
  AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
  if (d->swr && (d->swr_rate != f->sample_rate || d->swr_format != f->format ||
                 d->swr_channels != f->ch_layout.nb_channels))
    return false;
  d->swr_rate = f->sample_rate;
  d->swr_format = f->format;
  d->swr_channels = f->ch_layout.nb_channels;
  if (!d->swr && (swr_alloc_set_opts2(&d->swr, &stereo, AV_SAMPLE_FMT_S16,
                                      OPC_RATE, &f->ch_layout, f->format,
                                      f->sample_rate, 0, NULL) < 0 ||
                  swr_init(d->swr) < 0))
    return false;
  uint8_t *output = d->pcm;
  int samples = swr_convert(d->swr, &output, OPC_MAX_PCM,
                            (const uint8_t **)f->extended_data, f->nb_samples);
  if (samples < 0)
    return false;
  d->sound.next = pts + av_rescale(f->nb_samples, 1000, f->sample_rate);
  pthread_mutex_lock(&d->lock);
  bool ok = true;
  if (!interrupted(d)) {
    int64_t start = pts * 48;
    int64_t trim = d->target * 48 - start;
    int skip = trim > 0 ? (int)FFMIN(trim, samples) : 0;
    if (samples > skip) {
      // Align the first packet to the video timeline. Counting converted
      // samples thereafter avoids A/V drift from rounded AAC timestamps.
      if (!d->audio_end)
        d->audio_end = start + skip;
      int n = samples - skip;
      if (d->muted)
        memset(output, 0, (size_t)samples * OPC_BYTES);
      if (queued_ms(d) > 2000 ||
          SDL_QueueAudio(d->device, output + skip * OPC_BYTES, n * OPC_BYTES) <
              0)
        ok = false;
      else
        d->audio_end += n;
    }
  }
  pthread_mutex_unlock(&d->lock);
  return ok;
}
#ifdef OPALINE_VXD
static bool hardware_packet(OpDecoder *d, const AVPacket *packet) {
  Vxd *v = &d->vxd;
  if (!vxd_send(v, d->picture.stream, d->picture.start, packet))
    return false;
  // A stateless decoder may need several inputs before returning anything.
  // Don't let a driver failure or a very long reorder queue grow without bound.
  int64_t since = now_ms();
  while (!interrupted(d)) {
    bool limit = !packet || v->pending >= 12 ||
                 media.gst_app_src_get_current_level_bytes(v->input) >= 2097152;
    GstSample *sample = media.gst_app_sink_try_pull_sample(
        v->output, limit ? 12 * GST_MSECOND : 0);
    // A failed pipeline may still have pictures in its output queue.
    // Do not present these after the device has reported an error.
    GstMessage *error = media.gst_bus_pop_filtered(v->bus, GST_MESSAGE_ERROR);
    if (error) {
      mini_unref(error);
      mini_unref(sample);
      return false;
    }
    if (!sample) {
      if (!packet && media.gst_app_sink_is_eos(v->output))
        return v->received;
      if (!limit)
        return true;
      if (now_ms() - since > 1400)
        return false;
      continue;
    }
    if (v->pending > 0)
      v->pending--;
    // VXD still decodes every reference. At 48/50/60 Hz send alternate
    // pictures to the renderer, before any CPU mapping or scaling. DASH
    // fragments can lack frame-rate metadata, so use presentation times.
    GstBuffer *current = media.gst_sample_get_buffer(sample);
    GstClockTime stamp = current ? current->pts : GST_CLOCK_TIME_NONE;
    if (v->received && stamp >= v->last_output &&
        stamp - v->last_output < 24 * GST_MSECOND) {
      mini_unref(sample);
      if (packet)
        return true;
      continue;
    }
    AVFrame *f = d->scratch;
    int64_t pts;
    if (!vxd_map(v, sample, f, &pts))
      return false;
    v->received = true;
    v->last_output = stamp;
    bool ok = queue_picture(d, f, pts);
    av_frame_unref(f);
    if (!ok)
      return false;
    // The main loop tops up the separate audio track before decoding more.
    if (packet)
      return true;
    since = now_ms();
  }
  return true;
}
#endif
static bool decode_packet(OpDecoder *d, Track *t, AVPacket *packet) {
#ifdef OPALINE_VXD
  if (t == &d->picture && d->vxd.pipe) {
    if (hardware_packet(d, packet))
      return true;
    d->vxd.failed = true;
    return false;
  }
  if (!avcodec_is_open(t->codec) &&
      avcodec_open2(t->codec, t->codec->codec, NULL) < 0)
    return false;
#endif
  int code = avcodec_send_packet(t->codec, packet);
  if (code < 0 && code != AVERROR_EOF)
    return false;
  while (!interrupted(d)) {
    AVFrame *f = d->scratch;
    code = avcodec_receive_frame(t->codec, f);
    if (code == AVERROR(EAGAIN) || code == AVERROR_EOF)
      return true;
    if (code < 0)
      return false;
    int64_t pts = frame_time(t, f);
    bool ok =
        pts >= -60000 && pts <= OPC_MAX_TIME &&
        (t == &d->picture ? queue_picture(d, f, pts) : queue_audio(d, f, pts));
    av_frame_unref(f);
    if (!ok)
      return false;
  }
  return true;
}
static bool read_packet(OpDecoder *d, Source *s) {
  AVPacket *p = d->packet;
  pump_fetch(&d->video);
  pump_fetch(&d->audio);
  int err = av_read_frame(s->format, p);
  if (err == AVERROR_EOF) {
    if (s->io->error < 0 && s->io->error != AVERROR_EOF)
      return false;
    s->eof = true;
    if (s == d->picture.src && !decode_packet(d, &d->picture, NULL))
      return false;
    if (s == d->sound.src) {
      if (!decode_packet(d, &d->sound, NULL))
        return false;
      pthread_mutex_lock(&d->lock);
      d->audio_eof = true;
      pthread_mutex_unlock(&d->lock);
    }
    return true;
  }
  if (err < 0)
    return false;
  Track *t = s == d->picture.src && p->stream_index == d->picture.stream->index
                 ? &d->picture
             : s == d->sound.src && p->stream_index == d->sound.stream->index
                 ? &d->sound
                 : NULL;
  bool ok = !t || (p->size >= 0 && p->size <= 4 * 1024 * 1024 &&
                   decode_packet(d, t, p));
  av_packet_unref(p);
  return ok;
}
static bool seek_track(Track *t, int64_t ms) {
  Source *s = t->src;
  s->eof = false;
  cancel_fetch(s);
  s->io->error = 0;
  s->io->eof_reached = 0;
  int64_t ts;
  if (__builtin_add_overflow(
          t->start, av_rescale_q(ms, milliseconds, t->stream->time_base), &ts))
    return false;
  return av_seek_frame(s->format, t->stream->index, ts, AVSEEK_FLAG_BACKWARD) >=
         0;
}
static bool reposition(OpDecoder *d, int64_t ms) {
#ifdef OPALINE_VXD
  // A seek must discard reorder state and every pending hardware timestamp.
  if (d->vxd.pipe && d->vxd.submitted) {
    vxd_close(&d->vxd);
    if (!vxd_open(&d->vxd, d->picture.stream))
      d->software_only = true;
  }
#endif
  if (avcodec_is_open(d->picture.codec))
    avcodec_flush_buffers(d->picture.codec);
  if (d->sound.codec)
    avcodec_flush_buffers(d->sound.codec);
  swr_free(&d->swr);
  d->picture.next = d->sound.next = ms;
  return seek_track(&d->picture, ms) &&
         (!d->split || seek_track(&d->sound, ms));
}
// Called on the decode worker only. Keep the allowed-host HTTP connection
// pool and the existing audio track. Release old H.264 reference pictures
// before opening the new decoder, never allocate two HD frame pools.
static bool replace_picture(OpDecoder *d, char *url) {
#ifdef OPALINE_VXD
  vxd_close(&d->vxd);
#endif
  avcodec_free_context(&d->picture.codec);
  d->picture = (Track){0};
  Source *s = &d->video;
  cancel_fetch(s);
  CURLM *pool = s->multi;
  s->multi = NULL;
  release_source(s);
  *s = (Source){.url = url, .multi = pool};
  // A second seek or quality tap is handled immediately after opening.
  // Shutdown still interrupts every network wait.
  d->replacing = true;
  bool ok = prepare_source(s, d) &&
            open_track(&d->picture, s, find_stream(s, AV_CODEC_ID_H264));
  d->replacing = false;
  if (ok)
    choose_video_path(d);
  return ok;
}
static void *worker(void *opaque) {
  OpDecoder *d = opaque;
  const char *failure = prepare(d);
  while (!failure && !atomic_load(&d->stop)) {
    pthread_mutex_lock(&d->lock);
    bool finished = d->video.eof && (!d->split || d->audio.eof);
    if (finished && !interrupted(d)) {
      d->ended = true;
      d->seeking = false;
    }
    while (!interrupted(d) &&
           ((d->paused && !d->seeking) || finished ||
            (d->count == d->capacity && (!d->split || queued_ms(d) > 280)) ||
            (queued_ms(d) > 950 && (d->count > 0 || d->started))))
      pthread_cond_wait(&d->wake, &d->lock);
    if (atomic_load(&d->stop)) {
      pthread_mutex_unlock(&d->lock);
      break;
    }
    if (d->epoch != atomic_load(&d->requested)) {
      d->epoch = atomic_load(&d->requested);
      int64_t target = d->target;
      d->ended = d->audio_eof = false;
      char *video = d->pending_video;
      d->pending_video = NULL;
      pthread_mutex_unlock(&d->lock);
      if (video && !replace_picture(d, video))
        failure = "Couldn’t switch quality. Try a smaller picture.";
      else if (!interrupted(d) && !reposition(d, target) && !interrupted(d))
        failure = "Cannot seek in this video.";
      continue;
    }
    int ahead = queued_ms(d);
    bool audio = d->split && !d->audio.eof &&
                 (d->video.eof || ahead < 270 ||
                  (d->count == d->capacity && ahead < 450));
    if (!audio && !d->picture.high_rate)
      d->picture.codec->skip_frame =
          d->seeking || (d->started && d->picture.next < d->position - 70)
              ? AVDISCARD_NONREF
              : AVDISCARD_DEFAULT;
    pthread_mutex_unlock(&d->lock);
    if (!read_packet(d, audio ? &d->audio : &d->video)) {
#ifdef OPALINE_VXD
      if (d->vxd.failed) {
        // Retry at the current position on the CPU, once per playback.
        // A simultaneous quality tap or seek from the UI takes precedence.
        d->software_only = true;
        pthread_mutex_lock(&d->lock);
        if (!interrupted(d))
          queue_seek(d, d->position);
        d->capacity = d->picture.codec->thread_count > 1 ? 3 : OPC_FRAMES;
        pthread_mutex_unlock(&d->lock);
        vxd_close(&d->vxd);
        continue;
      }
#endif
      if (!interrupted(d))
        failure = "The stream stopped or has an unsupported format.";
    }
  }
  pthread_mutex_lock(&d->lock);
  if (failure) {
    d->error = failure;
    if (d->device)
      SDL_PauseAudioDevice(d->device, 1);
  }
  while (!atomic_load(&d->stop))
    pthread_cond_wait(&d->wake, &d->lock);
  pthread_mutex_unlock(&d->lock);
  if (d->device)
    SDL_CloseAudioDevice(d->device);
  for (int i = 0; i < OPC_FRAMES; i++)
    av_frame_free(&d->q[i]);
  av_frame_free(&d->display);
  av_frame_free(&d->scratch);
#ifdef OPALINE_VXD
  vxd_close(&d->vxd);
#endif
  av_packet_free(&d->packet);
  avcodec_free_context(&d->picture.codec);
  avcodec_free_context(&d->sound.codec);
  swr_free(&d->swr);
  release_source(&d->video);
  release_source(&d->audio);
  free(d->pending_video);
  if (d->input.destroy)
    d->input.destroy(d->input.context);
  pthread_cond_destroy(&d->wake);
  pthread_mutex_destroy(&d->lock);
  free(d);
  pthread_mutex_lock(&lifetime);
  workers--;
  pthread_cond_broadcast(&idle);
  pthread_mutex_unlock(&lifetime);
  return NULL;
}
static OpDecoder *open_decoder(const char *video, const char *audio,
                               OpAgent agent, const OpSource *input) {
  pthread_once(&lib_once, configure_ffmpeg);
  OpDecoder *d = calloc(1, sizeof *d);
  if (!d)
    return NULL;
  d->agent = agent;
  if (input)
    d->input = *input;
  d->split = input ? input->size[1] > 0 : audio != NULL;
  if ((video && !(d->video.url = strdup(video))) ||
      (audio && !(d->audio.url = strdup(audio))) ||
      !(d->display = av_frame_alloc()))
    goto fail;
  if (pthread_mutex_init(&d->lock, NULL))
    goto fail;
  if (pthread_cond_init(&d->wake, NULL)) {
    pthread_mutex_destroy(&d->lock);
    goto fail;
  }
  atomic_init(&d->stop, false);
  atomic_init(&d->requested, 0);
  pthread_t thread;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_attr_setstacksize(&attr, 1024 * 1024);
  pthread_mutex_lock(&lifetime);
  int err = workers >= 2 ? EBUSY : pthread_create(&thread, &attr, worker, d);
  if (!err)
    workers++;
  pthread_mutex_unlock(&lifetime);
  pthread_attr_destroy(&attr);
  if (!err)
    return d;
  pthread_cond_destroy(&d->wake);
  pthread_mutex_destroy(&d->lock);
fail:
  av_frame_free(&d->display);
  free(d->video.url);
  free(d->audio.url);
  free(d);
  return NULL;
}
OpDecoder *op_decoder_open_source(const OpSource *input) {
  if (!input || !input->read_at || input->size[0] <= 0 ||
      input->size[0] > OPC_MAX_FILE || input->size[1] < 0 ||
      input->size[1] > OPC_MAX_FILE)
    return NULL;
  return open_decoder(NULL, NULL, OP_UA_LINUX, input);
}
OpDecoder *op_decoder_open_agent(const char *video, const char *audio,
                                 OpAgent agent) {
  if (!allowed_url(video) || (audio && !allowed_url(audio)))
    return NULL;
  return open_decoder(video, audio, agent, NULL);
}
OpDecoder *op_decoder_open(const char *video, const char *audio) {
  return op_decoder_open_agent(video, audio, OP_UA_LINUX);
}
void op_decoder_close(OpDecoder *d) {
  if (!d)
    return;
  pthread_mutex_lock(&d->lock);
  atomic_store(&d->stop, true);
  if (d->device)
    SDL_PauseAudioDevice(d->device, 1);
  pthread_cond_signal(&d->wake);
  pthread_mutex_unlock(&d->lock);
}
void op_decoder_shutdown(void) {
  pthread_mutex_lock(&lifetime);
  while (workers)
    pthread_cond_wait(&idle, &lifetime);
  pthread_mutex_unlock(&lifetime);
}
void op_decoder_mute(OpDecoder *d, bool muted) {
  if (!d)
    return;
  pthread_mutex_lock(&d->lock);
  if (d->device && muted && !d->muted) {
    // Preserve the queued duration, and therefore the playback clock.
    Uint32 bytes = SDL_GetQueuedAudioSize(d->device);
    SDL_ClearQueuedAudio(d->device);
    static const unsigned char silent[4096] = {0};
    while (bytes) {
      Uint32 n = FFMIN(bytes, sizeof silent);
      if (SDL_QueueAudio(d->device, silent, n))
        break;
      bytes -= n;
    }
  }
  d->muted = muted;
  pthread_mutex_unlock(&d->lock);
}
void op_decoder_pause(OpDecoder *d, bool pause) {
  if (!d)
    return;
  pthread_mutex_lock(&d->lock);
  if (d->paused != pause) {
    d->paused = pause;
    d->clock_at = now_ms();
    if (d->device)
      SDL_PauseAudioDevice(d->device, pause || !d->started);
    pthread_cond_signal(&d->wake);
  }
  pthread_mutex_unlock(&d->lock);
}
static void queue_seek(OpDecoder *d, int64_t ms) {
  int64_t limit = d->duration ? d->duration : OPC_MAX_TIME;
  d->position = d->target = FFMAX(0, FFMIN(ms, limit));
  d->late_ms = d->dropped = 0;
  d->seeking = true;
  d->started = d->ended = false;
  d->audio_end = 0;
  for (int i = 0; i < d->count; i++)
    av_frame_unref(d->q[(d->head + i) % OPC_FRAMES]);
  d->head = d->count = 0;
  if (d->device) {
    SDL_PauseAudioDevice(d->device, 1);
    SDL_ClearQueuedAudio(d->device);
  }
  atomic_fetch_add(&d->requested, 1);
  pthread_cond_signal(&d->wake);
}
void op_decoder_seek(OpDecoder *d, int64_t ms) {
  if (!d)
    return;
  pthread_mutex_lock(&d->lock);
  queue_seek(d, ms);
  pthread_mutex_unlock(&d->lock);
}
bool op_decoder_quality(OpDecoder *d, const char *video, int64_t ms) {
  if (!d || !d->split || d->input.read_at || !allowed_url(video))
    return false;
  char *copy = strdup(video);
  if (!copy)
    return false;
  pthread_mutex_lock(&d->lock);
  bool ok = d->ready && !d->error && !atomic_load(&d->stop);
  if (ok) {
    free(d->pending_video);
    d->pending_video = copy;
    queue_seek(d, ms);
  } else
    free(copy);
  pthread_mutex_unlock(&d->lock);
  return ok;
}
OpStatus op_decoder_poll(OpDecoder *d, OpFrame *f) {
  if (!f)
    return OP_ERROR;
  *f = (OpFrame){.next_ms = 25};
  if (!d) {
    f->error = "No playable stream.";
    return OP_ERROR;
  }
  pthread_mutex_lock(&d->lock);
  av_frame_unref(d->display);
  int64_t now = now_ms();
  int audio = queued_ms(d);
  bool ready = d->count >= 2 && (!d->device || audio >= 65 || d->audio_eof);
  if (!d->started && !d->paused && !d->seeking && !d->error &&
      (ready || (d->ready && d->count == d->capacity) || d->ended)) {
    d->started = true;
    d->clock_at = now;
    if (d->device)
      SDL_PauseAudioDevice(d->device, 0);
  }
  if (d->started && !d->paused && !d->error) {
    if (d->device && audio) {
      int64_t played = d->audio_end / 48 - audio;
      d->position = FFMAX(d->position, played);
    } else if (d->ended || d->count) {
      d->position += now - d->clock_at;
    } else if (!d->ended) {
      d->started = false;
      if (d->device)
        SDL_PauseAudioDevice(d->device, 1);
    }
    d->clock_at = now;
  }
  while (d->count && (d->started || d->paused)) {
    AVFrame *frame = d->q[d->head];
    // Some DASH fragments retain tail PTS after the edit-list duration.
    // Once both tracks end, wall clock clamping must not block that frame.
    bool drain =
        d->ended && audio == 0 && d->duration > 0 && d->position >= d->duration;
    if (!drain && frame->pts > d->position + 8 && !(d->paused && !d->started))
      break;
    if (d->display->data[0])
      d->dropped++;
    av_frame_unref(d->display);
    av_frame_move_ref(d->display, frame);
    d->head = (d->head + 1) % OPC_FRAMES;
    d->count--;
    if (d->paused)
      break;
  }
  if (d->display->data[0]) {
    f->nv12 = d->display->format == AV_PIX_FMT_NV12;
    for (int i = 0; i < 3; i++) {
      f->data[i] = d->display->data[i];
      f->linesize[i] = d->display->linesize[i];
    }
    f->pts_ms = d->display->pts;
    f->width = d->display->width;
    f->height = d->display->height;
  }
  f->buffered_ms =
      d->count ? FFMAX(0, d->q[(d->head + d->count - 1) % OPC_FRAMES]->pts -
                              d->position)
               : 0;
  if (d->device && !d->audio_eof)
    f->buffered_ms = FFMIN(f->buffered_ms, audio);
  f->duration_ms = d->duration;
  if (d->duration)
    d->position = FFMIN(d->duration, d->position);
  f->position_ms = d->position;
  f->dropped = d->dropped;
  f->late_ms = d->late_ms;
  f->has_audio = d->device != 0;
  f->error = d->error;
  OpStatus status = d->error                          ? OP_ERROR
                    : d->paused                       ? OP_PAUSED
                    : d->ended && !d->count && !audio ? OP_ENDED
                    : !d->started || d->seeking       ? OP_BUFFERING
                                                      : OP_PLAYING;
  if (status == OP_ENDED && d->duration)
    f->position_ms = d->duration;
  if (status == OP_PLAYING && d->count)
    f->next_ms = (int)FFMAX(4, FFMIN(24, d->q[d->head]->pts - d->position));
  else if (status == OP_PAUSED || status == OP_ENDED)
    f->next_ms = 110;
  pthread_cond_signal(&d->wake);
  pthread_mutex_unlock(&d->lock);
  return status;
}
