// SPDX-License-Identifier: GPL-3.0-only
// Optional VXD390 backend. Feed MP4 samples from the normal demuxer so the
// hardware path cannot open URLs, SDP descriptions or account data. The
// application runs as opaline. It never needs membership in the camera group.
#pragma once
#include <dlfcn.h>
#include <gst/app/gstappsink.h>
#include <gst/app/gstappsrc.h>
#include <gst/video/video.h>
#include <unistd.h>
#if defined(OPALINE_VXD_FIXTURE) && !defined(OPALINE_TEST)
#error "The decoder fixture is for offline tests only"
#endif

// Build against the system headers. Only map these libraries on a tablet with
// an accessible decoder. Keep the normal player usable without GStreamer.
#define OP_GST_CORE(X)                                                         \
  X(gst_init_check)                                                            \
  X(gst_plugin_load_file) X(gst_object_unref) X(gst_parse_launch)              \
      X(gst_bin_get_by_name) X(gst_element_get_bus) X(gst_element_set_state)   \
          X(gst_bus_pop_filtered) X(gst_buffer_new_allocate)                   \
              X(gst_buffer_fill) X(gst_buffer_get_type) X(gst_caps_new_simple) \
                  X(gst_mini_object_unref) X(gst_sample_get_buffer)            \
                      X(gst_sample_get_caps) X(gst_query_add_allocation_meta)  \
                          X(g_error_free)
#define OP_GST_APP(X)                                                          \
  X(gst_app_src_set_caps)                                                      \
  X(gst_app_src_push_buffer) X(gst_app_src_get_current_level_bytes)            \
      X(gst_app_src_end_of_stream) X(gst_app_sink_set_callbacks)               \
          X(gst_app_sink_try_pull_sample) X(gst_app_sink_is_eos)
#define OP_GST_VIDEO(X)                                                        \
  X(gst_video_frame_map)                                                       \
  X(gst_video_frame_unmap) X(gst_video_info_from_caps)                         \
      X(gst_video_meta_api_get_type)
static struct {
#define SYMBOL(fn) __typeof__(&fn) fn;
  OP_GST_CORE(SYMBOL)
  OP_GST_APP(SYMBOL)
  OP_GST_VIDEO(SYMBOL)
#undef SYMBOL
  bool usable;
} media;
static bool vxd_device;
static pthread_once_t media_once = PTHREAD_ONCE_INIT;
#include "m2.h"
typedef struct {
  M2 *scaler;
  bool no_scale;
  GstElement *pipe;
  GstAppSrc *input;
  GstAppSink *output;
  GstBus *bus;
  int pending, width, height;
  GstClockTime last_output;
  bool submitted, received, failed;
} Vxd;

// Called before SDL creates its threads. No registry writes, desktop plug-in
// discovery, scanner process or per-user code. Each library is selected below.
static void vxd_configure(void) {
  for (int k = 0; k < 16; k++) {
    char path[96], name[48] = {0};
    snprintf(path, sizeof path, "/sys/class/video4linux/video%d/name", k);
    FILE *fp = fopen(path, "r");
    if (!fp)
      continue;
    bool found = fgets(name, sizeof name, fp) && !strcmp(name, "apple-vxd\n");
    fclose(fp);
    snprintf(path, sizeof path, "/dev/video%d", k);
    if (found && !access(path, R_OK | W_OK)) {
      vxd_device = true;
      break;
    }
  }
#ifdef OPALINE_VXD_FIXTURE
  vxd_device = true;
#endif
  if (!vxd_device)
    return;
  setenv("GST_PLUGIN_PATH_1_0", "", 1);
  setenv("GST_PLUGIN_SYSTEM_PATH_1_0", "", 1);
  setenv("GST_REGISTRY_DISABLE", "yes", 1);
  setenv("GST_REGISTRY_UPDATE", "no", 1);
  setenv("GST_REGISTRY_FORK", "no", 1);
}
static void vxd_init(void) {
  void *handle = dlopen("libgstapp-1.0.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!handle)
    return;
#define LINK(fn)                                                               \
  if (!(media.fn = (__typeof__(&fn))dlsym(handle, #fn)))                       \
    return;
  OP_GST_CORE(LINK)
  OP_GST_APP(LINK)
  handle = dlopen("libgstvideo-1.0.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!handle)
    return;
  OP_GST_VIDEO(LINK)
#undef LINK
  if (!media.gst_init_check(NULL, NULL, NULL))
    return;
  static const char *const plugins[] = {
      "coreelements",    "app",
      "videoparsersbad",
#ifdef OPALINE_VXD_FIXTURE
      "libav",           "videoconvertscale",
#else
    "v4l2codecs",
#endif
  };
  for (unsigned i = 0; i < sizeof plugins / sizeof plugins[0]; i++) {
    char path[512];
    const char *root = "/usr/lib/gstreamer-1.0";
#ifdef OPALINE_VXD_FIXTURE
    if (getenv("OPALINE_TEST_PLUGINS"))
      root = getenv("OPALINE_TEST_PLUGINS");
#endif
    if (snprintf(path, sizeof path, "%s/libgst%s.so", root, plugins[i]) >=
        (int)sizeof path)
      return;
    GstPlugin *plugin = media.gst_plugin_load_file(path, NULL);
    if (!plugin)
      return;
    media.gst_object_unref(plugin);
  }
  media.usable = true;
}
static void mini_unref(void *p) {
  if (p)
    media.gst_mini_object_unref(p);
}
static void vxd_close(Vxd *v) {
  m2_close(v->scaler);
  if (v->pipe)
    media.gst_element_set_state(v->pipe, GST_STATE_NULL);
  if (v->bus)
    media.gst_object_unref(v->bus);
  if (v->input)
    media.gst_object_unref(v->input);
  if (v->output)
    media.gst_object_unref(v->output);
  if (v->pipe)
    media.gst_object_unref(v->pipe);
  *v = (Vxd){0};
}
static GstBuffer *vxd_copy(const uint8_t *bytes, int len) {
  if (!bytes || len < 1 || len > 4 * 1024 * 1024)
    return NULL;
  GstBuffer *buf = media.gst_buffer_new_allocate(NULL, len, NULL);
  if (buf && media.gst_buffer_fill(buf, 0, bytes, len) != (size_t)len) {
    mini_unref(buf);
    return NULL;
  }
  return buf;
}
static gboolean vxd_allocation(GstAppSink *sink, GstQuery *q, gpointer data) {
  (void)sink;
  (void)data;
  // The chroma offset is after the coded (padded) height. Ask for video
  // metadata explicitly so the decoder can lend us its strided frame.
  media.gst_query_add_allocation_meta(q, media.gst_video_meta_api_get_type(),
                                      NULL);
  return TRUE;
}
static bool vxd_open(Vxd *v, const AVStream *st) {
  const AVCodecParameters *p = st->codecpar;
  if (!vxd_device || !op_dimensions(p->width, p->height) || p->height > 1080 ||
      (p->width | p->height) & 1 || p->extradata_size < 7 ||
      p->extradata_size > 65536 || !p->extradata || p->extradata[0] != 1 ||
      (p->format != AV_PIX_FMT_NONE && p->format != AV_PIX_FMT_YUV420P &&
       p->format != AV_PIX_FMT_YUVJ420P))
    return false;
  pthread_once(&media_once, vxd_init);
  if (!media.usable)
    return false;
  GError *err = NULL;
  v->pipe = media.gst_parse_launch(
      "appsrc name=bytes format=time block=false max-buffers=8 "
      "! h264parse ! "
#ifdef OPALINE_VXD_FIXTURE
      "avdec_h264 max-threads=1 ! videoconvert "
#ifdef OPALINE_VXD_ERROR
      "! identity error-after=8 "
#endif
#else
      "v4l2slh264dec "
#endif
      "! video/x-raw,format=NV12 ! appsink name=images sync=false "
      "async=false max-buffers=2 enable-last-sample=false wait-on-eos=false",
      &err);
  if (err) {
    media.g_error_free(err);
    goto fail;
  }
  if (!v->pipe)
    goto fail;
  v->input = (GstAppSrc *)media.gst_bin_get_by_name((GstBin *)v->pipe, "bytes");
  v->output =
      (GstAppSink *)media.gst_bin_get_by_name((GstBin *)v->pipe, "images");
  v->bus = media.gst_element_get_bus(v->pipe);
  if (!v->input || !v->output || !v->bus)
    goto fail;
  GstBuffer *header = vxd_copy(p->extradata, p->extradata_size);
  if (!header)
    goto fail;
  v->width = p->width;
  v->height = p->height;
  GstCaps *caps = media.gst_caps_new_simple(
      "video/x-h264", "stream-format", G_TYPE_STRING, "avc", "alignment",
      G_TYPE_STRING, "au", "width", G_TYPE_INT, p->width, "height", G_TYPE_INT,
      p->height, "codec_data", media.gst_buffer_get_type(), header, NULL);
  mini_unref(header);
  if (!caps)
    goto fail;
  media.gst_app_src_set_caps(v->input, caps);
  mini_unref(caps);
  GstAppSinkCallbacks callbacks = {.propose_allocation = vxd_allocation};
  media.gst_app_sink_set_callbacks(v->output, &callbacks, NULL, NULL);
  if (media.gst_element_set_state(v->pipe, GST_STATE_PLAYING) !=
      GST_STATE_CHANGE_FAILURE)
    return true;
fail:
  vxd_close(v);
  return false;
}
// Leave room for reordered frames and negative timestamps before the edit list.
#define VXD_BIAS (60 * GST_SECOND)
static GstClockTime vxd_time(const AVStream *st, int64_t start, int64_t ts) {
  int64_t delta;
  if (ts == AV_NOPTS_VALUE || __builtin_sub_overflow(ts, start, &delta))
    return GST_CLOCK_TIME_NONE;
  int64_t ns = av_rescale_q(delta, st->time_base, (AVRational){1, 1000000000});
  if (ns < -(int64_t)VXD_BIAS || ns > OPC_MAX_TIME * 1000000)
    return GST_CLOCK_TIME_NONE;
  return ns + VXD_BIAS;
}
static bool vxd_send(Vxd *v, const AVStream *st, int64_t start,
                     const AVPacket *p) {
  if (!p)
    return media.gst_app_src_end_of_stream(v->input) == GST_FLOW_OK;
  GstBuffer *buf = vxd_copy(p->data, p->size);
  if (!buf)
    return false;
  buf->pts = vxd_time(st, start, p->pts);
  buf->dts = vxd_time(st, start, p->dts);
  if (p->duration > 0)
    buf->duration =
        av_rescale_q(p->duration, st->time_base, (AVRational){1, 1000000000});
  if (!(p->flags & AV_PKT_FLAG_KEY))
    GST_BUFFER_FLAG_SET(buf, GST_BUFFER_FLAG_DELTA_UNIT);
  if (!v->submitted)
    GST_BUFFER_FLAG_SET(buf, GST_BUFFER_FLAG_DISCONT);
  v->submitted = true;
  v->pending++;
  return media.gst_app_src_push_buffer(v->input, buf) == GST_FLOW_OK;
}
typedef struct {
  GstSample *sample;
  GstVideoFrame frame;
} Surface;
static void vxd_release(void *opaque, uint8_t *data) {
  (void)data;
  Surface *s = opaque;
  media.gst_video_frame_unmap(&s->frame);
  mini_unref(s->sample);
  free(s);
}
static bool vxd_map(Vxd *v, GstSample *sample, AVFrame *f, int64_t *pts) {
  GstBuffer *buf = media.gst_sample_get_buffer(sample);
  GstCaps *caps = media.gst_sample_get_caps(sample);
  GstVideoInfo info;
  if (!buf || !caps || buf->pts > VXD_BIAS + OPC_MAX_TIME * 1000000 ||
      !media.gst_video_info_from_caps(&info, caps) ||
      GST_VIDEO_INFO_FORMAT(&info) != GST_VIDEO_FORMAT_NV12 ||
      info.width != v->width || info.height != v->height) {
    mini_unref(sample);
    return false;
  }
  if (!v->no_scale && v->width > 1024 && v->height <= v->width) {
    if (m2_scale(&v->scaler, buf, v->width, v->height, f)) {
      *pts = ((int64_t)buf->pts - (int64_t)VXD_BIAS + 500000) / 1000000;
      mini_unref(sample);
      return true;
    }
    v->no_scale = true;
    m2_close(v->scaler);
    v->scaler = NULL;
  }
  Surface *s = calloc(1, sizeof *s);
  if (!s || !media.gst_video_frame_map(&s->frame, &info, buf, GST_MAP_READ)) {
    mini_unref(sample);
    free(s);
    return false;
  }
  s->sample = sample;
  for (int i = 0; i < 2; i++) {
    f->data[i] = GST_VIDEO_FRAME_PLANE_DATA(&s->frame, i);
    f->linesize[i] = GST_VIDEO_FRAME_PLANE_STRIDE(&s->frame, i);
    if (!f->data[i] || f->linesize[i] < v->width || f->linesize[i] > 8192) {
      vxd_release(s, NULL);
      av_frame_unref(f);
      return false;
    }
  }
  f->buf[0] = av_buffer_create(f->data[0], (size_t)f->linesize[0] * v->height,
                               vxd_release, s, AV_BUFFER_FLAG_READONLY);
  if (!f->buf[0]) {
    vxd_release(s, NULL);
    av_frame_unref(f);
    return false;
  }
  f->width = v->width;
  f->height = v->height;
  f->format = AV_PIX_FMT_NV12;
  *pts = ((int64_t)buf->pts - (int64_t)VXD_BIAS + 500000) / 1000000;
  return true;
}
