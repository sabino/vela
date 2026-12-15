// The P105 ISP supplies YUYV. Open a camera only while the user is in its
// foreground view. No service, recording, or thumbnail access at startup.
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif
#define CAMERA_BUFFERS 4
struct camera {
  int fd, w, h, stride;
  size_t bytes;
  uint8_t *yuyv; // Only allocated for drivers without streaming I/O.
  cairo_surface_t *buf;
  void (*before_reuse)(struct camera *);
  unsigned frames, skipped;
  bool full, streaming, restore_priority;
  int old_priority;
  struct {
    void *address;
    size_t bytes;
  } pool[CAMERA_BUFFERS];
};
static void camera_unmap(struct camera *c) {
  enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
  if (c->streaming) {
    ioctl(c->fd, VIDIOC_STREAMOFF, &type);
    c->streaming = false;
  }
  for (int i = 0; i < CAMERA_BUFFERS; i++)
    if (c->pool[i].address) {
      munmap(c->pool[i].address, c->pool[i].bytes);
      c->pool[i].address = NULL;
    }
}
static bool camera_stream(struct camera *c, gint *cancel) {
  struct v4l2_requestbuffers req = {.count = CAMERA_BUFFERS,
                                    .type = V4L2_BUF_TYPE_VIDEO_CAPTURE,
                                    .memory = V4L2_MEMORY_MMAP};
  if (ioctl(c->fd, VIDIOC_REQBUFS, &req) < 0)
    return false;
  if (req.count < 2 || req.count > CAMERA_BUFFERS)
    goto fallback;
  for (unsigned i = 0; i < req.count; ++i) {
    struct v4l2_buffer b = {.type = req.type, .memory = req.memory, .index = i};
    if (ioctl(c->fd, VIDIOC_QUERYBUF, &b) < 0 || b.length < c->bytes ||
        b.length > 16 * 1024 * 1024)
      goto fallback;
    void *addr = mmap(NULL, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, c->fd,
                      b.m.offset);
    if (addr == MAP_FAILED)
      goto fallback;
    c->pool[i].address = addr;
    c->pool[i].bytes = b.length;
    if (ioctl(c->fd, VIDIOC_QBUF, &b) < 0)
      goto fallback;
  }
  if (!g_atomic_int_get(cancel) &&
      ioctl(c->fd, VIDIOC_STREAMON, &req.type) == 0)
    return c->streaming = true;
fallback:
  camera_unmap(c);
  req.count = 0;
  ioctl(c->fd, VIDIOC_REQBUFS, &req);
  return false;
}
static void camera_close(struct camera *c) {
  camera_unmap(c);
  if (c->fd >= 0 && c->restore_priority) {
    struct v4l2_control ctrl = {.id = V4L2_CID_EXPOSURE_AUTO_PRIORITY,
                                .value = c->old_priority};
    ioctl(c->fd, VIDIOC_S_CTRL, &ctrl);
  }
  if (c->fd >= 0)
    close(c->fd);
  if (c->yuyv) {
    explicit_bzero(c->yuyv, c->bytes);
    g_free(c->yuyv);
  }
  if (c->buf) {
    cairo_surface_flush(c->buf);
    explicit_bzero(cairo_image_surface_get_data(c->buf),
                   cairo_image_surface_get_stride(c->buf) * c->h);
    cairo_surface_destroy(c->buf);
  }
  *c = (struct camera){.fd = -1};
}
// Video codecs, the scaler and both sensors share the videoN namespace.
// Registration order can change after a cold boot. Only open the requested
// sensor, then verify its driver and capabilities on that exact descriptor.
static int camera_sensor(int lens, gint *cancel) {
  const char *wanted = lens ? "Front camera" : "Rear camera";
  for (int i = 0; i < 16 && !g_atomic_int_get(cancel); ++i) {
    char path[64], name[48];
    snprintf(path, sizeof path, "/sys/class/video4linux/video%d/name", i);
    int info = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
    if (info < 0)
      continue;
    ssize_t n = read(info, name, sizeof name - 1);
    close(info);
    if (n <= 0)
      continue;
    name[n] = 0;
    if (name[n - 1] == '\n')
      name[n - 1] = 0;
    if (strcmp(name, wanted))
      continue;
    snprintf(path, sizeof path, "/dev/video%d", i);
    int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0)
      return -1;
    struct v4l2_capability cap = {0};
    if (ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0 &&
        !strncmp((char *)cap.driver, "apple-h4isp", sizeof cap.driver) &&
        !strncmp((char *)cap.card, wanted, sizeof cap.card) &&
        (cap.device_caps & V4L2_CAP_VIDEO_CAPTURE))
      return fd;
    close(fd);
  }
  errno = ENODEV;
  return -1;
}
static bool camera_open(struct camera *c, int lens, int width, int height,
                        bool auto_rate, gint *cancel) {
  camera_close(c);
  if (offline || lens < 0 || lens > 1)
    return false;
  int fd = camera_sensor(lens, cancel);
  if (fd < 0)
    return false;
  struct v4l2_format f = {.type = V4L2_BUF_TYPE_VIDEO_CAPTURE};
  f.fmt.pix.width = width;
  f.fmt.pix.height = height;
  f.fmt.pix.pixelformat = V4L2_PIX_FMT_YUYV;
  f.fmt.pix.field = V4L2_FIELD_NONE;
  if (ioctl(fd, VIDIOC_S_FMT, &f) < 0 ||
      f.fmt.pix.pixelformat != V4L2_PIX_FMT_YUYV || f.fmt.pix.width < 2 ||
      f.fmt.pix.width % 2 || f.fmt.pix.width > 2592 || f.fmt.pix.height < 2 ||
      f.fmt.pix.height > 1944 || f.fmt.pix.bytesperline > 8192 ||
      f.fmt.pix.bytesperline < f.fmt.pix.width * 2 ||
      f.fmt.pix.sizeimage > 16 * 1024 * 1024 ||
      f.fmt.pix.sizeimage < f.fmt.pix.bytesperline * f.fmt.pix.height) {
    close(fd);
    return false;
  }
  c->fd = fd;
  // Cascadia normally lets auto-exposure halve the sensor frame rate.
  // Change it only when advertised and restore the previous value on close.
  struct v4l2_control ctrl = {.id = V4L2_CID_EXPOSURE_AUTO_PRIORITY};
  if (ioctl(fd, VIDIOC_G_CTRL, &ctrl) == 0 && ctrl.value != auto_rate) {
    c->old_priority = ctrl.value;
    ctrl.value = auto_rate;
    c->restore_priority = ioctl(fd, VIDIOC_S_CTRL, &ctrl) == 0;
  }
  c->w = f.fmt.pix.width;
  c->h = f.fmt.pix.height;
  c->stride = f.fmt.pix.bytesperline;
  c->bytes = f.fmt.pix.sizeimage;
  c->full = f.fmt.pix.quantization == V4L2_QUANTIZATION_FULL_RANGE;
  c->buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, c->w, c->h);
  if (cairo_surface_status(c->buf) != CAIRO_STATUS_SUCCESS ||
      (!camera_stream(c, cancel) &&
       (g_atomic_int_get(cancel) || !(c->yuyv = g_try_malloc(c->bytes))))) {
    camera_close(c);
    return false;
  }
  return true;
}
// H4ISP reports full-range BT.601. Use six fractional bits on both paths.
// The scaler saturates before narrowing, including over-range YUV samples.
static inline uint32_t to_rgb(int l, int r, int green, int b) {
  l += 32;
  return (uint32_t)CLAMP((l + r) >> 6, 0, 255) << 16 |
         (uint32_t)CLAMP((l + green) >> 6, 0, 255) << 8 |
         (uint32_t)CLAMP((l + b) >> 6, 0, 255);
}
#ifdef __ARM_NEON
static inline uint8x16_t channel16(int16x8_t even, int16x8_t odd,
                                   int16x8_t bias) {
  uint8x8x2_t x = vzip_u8(vqrshrun_n_s16(vqaddq_s16(even, bias), 6),
                          vqrshrun_n_s16(vqaddq_s16(odd, bias), 6));
  return vcombine_u8(x.val[0], x.val[1]);
}
#endif
static void camera_convert(struct camera *c, const uint8_t *yuyv) {
  if (c->before_reuse)
    c->before_reuse(c);
  cairo_surface_flush(c->buf);
  unsigned char *data = cairo_image_surface_get_data(c->buf);
  int pitch = cairo_image_surface_get_stride(c->buf);
  const int ky = c->full ? 64 : 74, y0 = c->full ? 0 : 16,
            kr = c->full ? 90 : 102, kg1 = c->full ? -22 : -25,
            kg2 = c->full ? -46 : -52, kb = c->full ? 113 : 129;
  for (int y = 0; y < c->h; y++) {
    const uint8_t *src = yuyv + y * c->stride;
    uint32_t *p = (uint32_t *)(data + y * pitch);
    int x = 0;
#ifdef __ARM_NEON
    for (; x + 16 <= c->w; x += 16, src += 32) {
      uint8x8x4_t a = vld4_u8(src);
      int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(a.val[1], vdup_n_u8(128)));
      int16x8_t v = vreinterpretq_s16_u16(vsubl_u8(a.val[3], vdup_n_u8(128)));
      int16x8_t l0 = vmulq_n_s16(
          vreinterpretq_s16_u16(vsubl_u8(a.val[0], vdup_n_u8(y0))), ky);
      int16x8_t l1 = vmulq_n_s16(
          vreinterpretq_s16_u16(vsubl_u8(a.val[2], vdup_n_u8(y0))), ky);
      uint8x16x4_t bgra;
      bgra.val[0] = channel16(l0, l1, vmulq_n_s16(u, kb));
      bgra.val[1] = channel16(l0, l1, vmlaq_n_s16(vmulq_n_s16(u, kg1), v, kg2));
      bgra.val[2] = channel16(l0, l1, vmulq_n_s16(v, kr));
      bgra.val[3] = vdupq_n_u8(0);
      vst4q_u8((uint8_t *)(p + x), bgra);
    }
#endif
    for (; x < c->w; x += 2, src += 4) {
      int u = src[1] - 128, v = src[3] - 128, r = kr * v,
          green = kg1 * u + kg2 * v, b = kb * u;
      p[x] = to_rgb((src[0] - y0) * ky, r, green, b);
      p[x + 1] = to_rgb((src[2] - y0) * ky, r, green, b);
    }
  }
  cairo_surface_mark_dirty(c->buf);
}
static int camera_read(struct camera *c) {
  if (c->fd < 0)
    return -1;
  if (c->streaming) {
    // Drop only stale frames. Always bound the drain so touch wins over video.
    struct v4l2_buffer latest = {0};
    bool have = false;
    for (int i = 0; i < CAMERA_BUFFERS; i++) {
      struct v4l2_buffer b = {.type = V4L2_BUF_TYPE_VIDEO_CAPTURE,
                              .memory = V4L2_MEMORY_MMAP};
      if (ioctl(c->fd, VIDIOC_DQBUF, &b) < 0) {
        if (errno == EAGAIN || errno == EINTR)
          break;
        return -1;
      }
      if (b.index >= CAMERA_BUFFERS || !c->pool[b.index].address)
        return -1;
      if ((b.flags & V4L2_BUF_FLAG_ERROR) ||
          b.bytesused < (unsigned)(c->stride * c->h)) {
        if (ioctl(c->fd, VIDIOC_QBUF, &b) < 0)
          return -1;
        continue;
      }
      if (have) {
        if (ioctl(c->fd, VIDIOC_QBUF, &latest) < 0)
          return -1;
        c->skipped++;
      }
      latest = b;
      have = true;
    }
    if (!have)
      return 0;
    camera_convert(c, c->pool[latest.index].address);
    if (ioctl(c->fd, VIDIOC_QBUF, &latest) < 0)
      return -1;
  } else {
    ssize_t n = read(c->fd, c->yuyv, c->bytes);
    if (n < 0 && (errno == EAGAIN || errno == EINTR))
      return 0;
    if (n < c->h * c->stride)
      return -1;
    camera_convert(c, c->yuyv);
  }
  c->frames++;
  return 1;
}
#include "photographic.h"
#ifndef FAST_PHOTOS
// The existing GTK image codecs are loaded only when needed. The desktop
// does not have to initialize GTK, connect a second seat or link WebKit.
static struct {
  void *lib;
  void *(*from_data)(const unsigned char *, int, int, int, int, int, int,
                     void *, void *);
  gboolean (*save)(void *, char **, gsize *, const char *, GError **, ...);
  void *(*load)(const char *, int, int, gboolean, GError **);
  unsigned char *(*pixels)(void *);
  int (*stride)(void *), (*width)(void *), (*height)(void *),
      (*channels)(void *);
  void *(*orient)(void *);
} codecs;
static bool photo_codec(void) {
  if (codecs.lib)
    return true;
  void *lib = dlopen("libgdk_pixbuf-2.0.so.0", RTLD_NOW | RTLD_LOCAL);
  if (!lib)
    return false;
#define PIX(member, symbol)                                                    \
  if (!(codecs.member = dlsym(lib, "gdk_pixbuf_" #symbol))) {                  \
    dlclose(lib);                                                              \
    return false;                                                              \
  }
  PIX(from_data, new_from_data)
  PIX(save, save_to_buffer)
  PIX(load, new_from_file_at_scale)
  PIX(pixels, get_pixels)
  PIX(stride, get_rowstride)
  PIX(width, get_width)
  PIX(height, get_height)
  PIX(channels, get_n_channels)
  PIX(orient, apply_embedded_orientation)
#undef PIX
  codecs.lib = lib;
  return true;
}
static bool encode_photo(cairo_surface_t *s, char **jpg, gsize *len,
                         const char *quality) {
  if (!photo_codec() || !s || cairo_surface_status(s))
    return false;
  cairo_surface_flush(s);
  int w = cairo_image_surface_get_width(s),
      h = cairo_image_surface_get_height(s);
  unsigned char *rgb = g_try_malloc_n(3 * w, h),
                *data = cairo_image_surface_get_data(s);
  if (!rgb)
    return false;
  for (int y = 0; y < h; y++) {
    uint32_t *row = (uint32_t *)(data + y * cairo_image_surface_get_stride(s));
    uint8_t *p = rgb + y * w * 3;
    for (int x = 0; x < w; x++, p += 3) {
      uint32_t a = row[x];
      p[0] = a >> 16;
      p[1] = a >> 8;
      p[2] = a;
    }
  }
  void *pb = codecs.from_data(rgb, 0, 0, 8, w, h, w * 3, NULL, NULL);
  bool ok =
      pb && codecs.save(pb, jpg, len, "jpeg", NULL, "quality", quality, NULL);
  if (pb)
    g_object_unref(pb);
  explicit_bzero(rgb, w * h * 3);
  g_free(rgb);
  return ok;
}
#endif
