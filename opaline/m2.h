// SPDX-License-Identifier: GPL-3.0-only
// The A5 M2 scaler imports the decoded NV12 buffer and resamples it to the
// long edge of the display. Any failure falls back to the original picture.
#pragma once
#include <fcntl.h>
#include <gst/allocators/gstdmabuf.h>
#include <gst/video/gstvideometa.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

enum { M2_POOL = 4 };
typedef struct M2 M2;
typedef struct {
  M2 *owner;
  uint8_t *base;
  size_t length;
  _Atomic bool used;
} M2Frame;
struct M2 {
  int fd;
  int iw, ih, pitch, ow, oh;
  bool started;
  atomic_uint refs;
  M2Frame frames[M2_POOL];
};
typedef struct {
  __typeof__(&gst_is_dmabuf_memory) dmabuf;
  __typeof__(&gst_dmabuf_memory_get_fd) fd;
  __typeof__(&gst_buffer_peek_memory) memory;
  __typeof__(&gst_buffer_get_video_meta) meta;
  __typeof__(&gst_buffer_n_memory) count;
  bool ready;
} M2Api;
static M2Api dma;
static pthread_once_t m2_once = PTHREAD_ONCE_INIT;
static void m2_api(void) {
  void *a = dlopen("libgstallocators-1.0.so.0", RTLD_NOW | RTLD_LOCAL);
  void *video = dlopen("libgstvideo-1.0.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!a || !video)
    return;
  dma.dmabuf = dlsym(a, "gst_is_dmabuf_memory");
  dma.fd = dlsym(a, "gst_dmabuf_memory_get_fd");
  dma.memory = dlsym(a, "gst_buffer_peek_memory");
  dma.meta = dlsym(video, "gst_buffer_get_video_meta");
  dma.count = dlsym(a, "gst_buffer_n_memory");
  dma.ready = dma.dmabuf && dma.fd && dma.memory && dma.meta && dma.count;
}
// One reference for the decode worker plus one for each frame lent to SDL.
// A seek can finish closing the scaler before the UI releases its last frame.
static void m2_unref(M2 *s) {
  if (atomic_fetch_sub(&s->refs, 1) != 1)
    return;
  for (int i = 0; i < M2_POOL; i++)
    if (s->frames[i].base)
      munmap(s->frames[i].base, s->frames[i].length);
  free(s);
}
static void m2_frame_done(void *opaque, uint8_t *data) {
  (void)data;
  M2Frame *b = opaque;
  M2 *s = b->owner;
  atomic_store(&b->used, false);
  m2_unref(s);
}
static int m2_ctl(int fd, unsigned long id, void *arg) {
  int ret;
  do
    ret = ioctl(fd, id, arg);
  while (ret == -1 && errno == EINTR);
  return ret;
}
static void m2_close(M2 *s) {
  if (!s)
    return;
  if (s->fd >= 0) {
    if (s->started) {
      int out = V4L2_BUF_TYPE_VIDEO_OUTPUT, cap = V4L2_BUF_TYPE_VIDEO_CAPTURE;
      m2_ctl(s->fd, VIDIOC_STREAMOFF, &out);
      m2_ctl(s->fd, VIDIOC_STREAMOFF, &cap);
    }
    close(s->fd);
    s->fd = -1;
  }
  m2_unref(s);
}
static int m2_open(void) {
  for (int i = 0; i < 16; i++) {
    char path[128], name[64];
    snprintf(path, sizeof path, "/sys/class/video4linux/video%d/name", i);
    FILE *info = fopen(path, "r");
    if (!info)
      continue;
    bool ok =
        fgets(name, sizeof name, info) && !strcmp(name, "apple-m2scaler\n");
    fclose(info);
    if (!ok)
      continue;
    snprintf(path, sizeof path, "/dev/video%d", i);
    int fd = open(path, O_RDWR | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0)
      return -1;
    struct v4l2_capability cap = {0};
    if (!m2_ctl(fd, VIDIOC_QUERYCAP, &cap) &&
        !strncmp((char *)cap.driver, "apple-m2scaler", sizeof cap.driver) &&
        (cap.device_caps & V4L2_CAP_VIDEO_M2M))
      return fd;
    close(fd);
  }
  return -1;
}
static int m2_size(M2 *s, unsigned type, unsigned w, unsigned h,
                   unsigned stride) {
  struct v4l2_format f = {
      .type = type,
      .fmt.pix = {.width = w,
                  .height = h,
                  .pixelformat = V4L2_PIX_FMT_NV12,
                  .field = V4L2_FIELD_NONE,
                  .bytesperline = stride,
                  .colorspace = V4L2_COLORSPACE_REC709,
                  .quantization = V4L2_QUANTIZATION_LIM_RANGE}};
  return !m2_ctl(s->fd, VIDIOC_S_FMT, &f) && f.fmt.pix.width == w &&
         f.fmt.pix.height == h && f.fmt.pix.pixelformat == V4L2_PIX_FMT_NV12 &&
         f.fmt.pix.bytesperline == stride &&
         f.fmt.pix.sizeimage == stride * h * 3 / 2;
}
static M2 *m2_init(int w, int visible, int h, int pitch) {
  M2 *s = calloc(1, sizeof *s);
  if (!s)
    return NULL;
  atomic_init(&s->refs, 1);
  s->fd = m2_open();
  if (s->fd < 0)
    goto fail;
  s->iw = w;
  s->ih = h;
  s->pitch = pitch;
  s->ow = 1024;
  s->oh = 2 * ((visible * 512 + w / 2) / w);
  if (s->oh < 64 || s->oh > 1024)
    goto fail;
  if (!m2_size(s, V4L2_BUF_TYPE_VIDEO_OUTPUT, w, h, pitch))
    goto fail;
  if (visible != h) {
    struct v4l2_selection sel = {.type = V4L2_BUF_TYPE_VIDEO_OUTPUT,
                                 .target = V4L2_SEL_TGT_CROP,
                                 .r = {0, 0, w, visible}};
    if (m2_ctl(s->fd, VIDIOC_S_SELECTION, &sel) || sel.r.width != (unsigned)w ||
        sel.r.height != (unsigned)visible)
      goto fail;
  }
  if (!m2_size(s, V4L2_BUF_TYPE_VIDEO_CAPTURE, s->ow, s->oh, s->ow))
    goto fail;
  struct v4l2_requestbuffers in = {.type = V4L2_BUF_TYPE_VIDEO_OUTPUT,
                                   .memory = V4L2_MEMORY_DMABUF,
                                   .count = 1};
  struct v4l2_requestbuffers cap = {.type = V4L2_BUF_TYPE_VIDEO_CAPTURE,
                                    .memory = V4L2_MEMORY_MMAP,
                                    .count = M2_POOL};
  if (m2_ctl(s->fd, VIDIOC_REQBUFS, &in) || !in.count ||
      m2_ctl(s->fd, VIDIOC_REQBUFS, &cap) || cap.count < M2_POOL)
    goto fail;
  for (int i = 0; i < M2_POOL; i++) {
    M2Frame *b = &s->frames[i];
    b->owner = s;
    atomic_init(&b->used, false);
    struct v4l2_buffer dst = {
        .type = cap.type, .memory = cap.memory, .index = i};
    if (m2_ctl(s->fd, VIDIOC_QUERYBUF, &dst) ||
        dst.length < (unsigned)s->ow * s->oh * 3 / 2 ||
        dst.length > 4 * 1024 * 1024)
      goto fail;
    void *ptr = mmap(NULL, dst.length, PROT_READ | PROT_WRITE, MAP_SHARED,
                     s->fd, dst.m.offset);
    if (ptr == MAP_FAILED)
      goto fail;
    b->base = ptr;
    b->length = dst.length;
  }
  return s;
fail:
  m2_close(s);
  return NULL;
}
#ifdef OPALINE_M2_TEST
#define M2_FAILURE()                                                           \
  do {                                                                         \
    fprintf(stderr, "M2 fallback at %d errno=%d\n", __LINE__, errno);          \
    return false;                                                              \
  } while (0)
#else
#define M2_FAILURE() return false
#endif
static bool m2_scale(M2 **ps, GstBuffer *buf, int width, int height,
                     AVFrame *f) {
  pthread_once(&m2_once, m2_api);
  if (!dma.ready || dma.count(buf) != 1)
    M2_FAILURE();
  GstVideoMeta *meta = dma.meta(buf);
  GstMemory *mem = dma.memory(buf, 0);
  if (!meta || !mem || !dma.dmabuf(mem) || mem->offset || meta->n_planes != 2 ||
      meta->format != GST_VIDEO_FORMAT_NV12 || meta->offset[0] ||
      meta->stride[0] != meta->stride[1] || meta->stride[0] < width ||
      meta->stride[0] > 4096 || meta->offset[1] % meta->stride[0])
    M2_FAILURE();
  // The chroma plane follows all padded rows, for example 1088 lines
  // when the actual 1080-line picture needs a separate crop rectangle.
  int h = (int)(meta->offset[1] / meta->stride[0]);
  if (h < height || h > 1088 || (h & 1) ||
      mem->size < (size_t)h * meta->stride[0] * 3 / 2)
    M2_FAILURE();
  int source = dma.fd(mem);
  if (source < 0)
    M2_FAILURE();
  if (!*ps)
    *ps = m2_init(width, height, h, meta->stride[0]);
  M2 *s = *ps;
  if (!s || s->iw != width || s->ih != h || s->pitch != meta->stride[0])
    M2_FAILURE();
  int i = 0;
  while (i < M2_POOL && atomic_load(&s->frames[i].used))
    i++;
  if (i == M2_POOL)
    M2_FAILURE();
  M2Frame *b = &s->frames[i];
  unsigned length = (unsigned)s->pitch * h * 3 / 2;
  struct v4l2_buffer in = {.type = V4L2_BUF_TYPE_VIDEO_OUTPUT,
                           .memory = V4L2_MEMORY_DMABUF,
                           .m.fd = source,
                           .length = length,
                           .bytesused = length};
  struct v4l2_buffer dst = {.type = V4L2_BUF_TYPE_VIDEO_CAPTURE,
                            .memory = V4L2_MEMORY_MMAP,
                            .index = i};
  if (m2_ctl(s->fd, VIDIOC_QBUF, &dst) || m2_ctl(s->fd, VIDIOC_QBUF, &in))
    M2_FAILURE();
  if (!s->started) {
    s->started = true;
    if (m2_ctl(s->fd, VIDIOC_STREAMON, &in.type) ||
        m2_ctl(s->fd, VIDIOC_STREAMON, &dst.type))
      M2_FAILURE();
#ifdef OPALINE_M2_TEST
    fprintf(stderr, "M2 active DMA %d x %d to %d x %d\n", width, height, s->ow,
            s->oh);
#endif
  }
  struct pollfd ready = {.fd = s->fd, .events = POLLIN};
  if (poll(&ready, 1, 220) < 1 || !(ready.revents & POLLIN) ||
      m2_ctl(s->fd, VIDIOC_DQBUF, &dst) || m2_ctl(s->fd, VIDIOC_DQBUF, &in) ||
      dst.index != (unsigned)i || (dst.flags & V4L2_BUF_FLAG_ERROR) ||
      (in.flags & V4L2_BUF_FLAG_ERROR))
    M2_FAILURE();
  AVBufferRef *ref = av_buffer_create(b->base, b->length, m2_frame_done, b,
                                      AV_BUFFER_FLAG_READONLY);
  if (!ref)
    M2_FAILURE();
  atomic_fetch_add(&s->refs, 1);
  atomic_store(&b->used, true);
  f->buf[0] = ref;
  f->width = s->ow;
  f->height = s->oh;
  f->format = AV_PIX_FMT_NV12;
  f->linesize[0] = f->linesize[1] = s->ow;
  f->data[0] = b->base;
  f->data[1] = b->base + s->ow * s->oh;
  return true;
}
#undef M2_FAILURE
