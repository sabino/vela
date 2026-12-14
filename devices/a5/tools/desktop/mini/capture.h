// The P105 ISP supplies YUYV. Open a camera only while the user is in its
// foreground view. No service, recording, or thumbnail access at startup.
#include <linux/videodev2.h>
#include <sys/ioctl.h>
struct camera {
  int fd, w, h, stride;
  size_t bytes;
  uint8_t *yuyv;
  cairo_surface_t *buf;
  unsigned frames;
};
static void camera_close(struct camera *c) {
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
static bool camera_open(struct camera *c, int lens, int width, int height) {
  camera_close(c);
  if (offline || lens < 0 || lens > 1)
    return false;
  int fd = open(lens ? "/dev/video1" : "/dev/video0",
                O_RDWR | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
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
  c->w = f.fmt.pix.width;
  c->h = f.fmt.pix.height;
  c->stride = f.fmt.pix.bytesperline;
  c->bytes = f.fmt.pix.sizeimage;
  c->yuyv = g_try_malloc(c->bytes);
  c->buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, c->w, c->h);
  if (!c->yuyv || cairo_surface_status(c->buf) != CAIRO_STATUS_SUCCESS) {
    camera_close(c);
    return false;
  }
  return true;
}
static inline uint32_t to_rgb(int y, int r, int green, int b) {
  int l = 298 * (y - 16) + 128;
  return (uint32_t)CLAMP((l + r) >> 8, 0, 255) << 16 |
         (uint32_t)CLAMP((l + green) >> 8, 0, 255) << 8 |
         (uint32_t)CLAMP((l + b) >> 8, 0, 255);
}
static void camera_convert(struct camera *c) {
  cairo_surface_flush(c->buf);
  unsigned char *data = cairo_image_surface_get_data(c->buf);
  int pitch = cairo_image_surface_get_stride(c->buf);
  for (int y = 0; y < c->h; y++) {
    const uint8_t *src = c->yuyv + y * c->stride;
    uint32_t *p = (uint32_t *)(data + y * pitch);
    for (int x = 0; x < c->w; x += 2, src += 4) {
      int u = src[1] - 128, v = src[3] - 128, r = 409 * v,
          green = -100 * u - 208 * v, b = 516 * u;
      p[x] = to_rgb(src[0], r, green, b);
      p[x + 1] = to_rgb(src[2], r, green, b);
    }
  }
  cairo_surface_mark_dirty(c->buf);
}
static int camera_read(struct camera *c) {
  if (c->fd < 0)
    return -1;
  ssize_t n = read(c->fd, c->yuyv, c->bytes);
  if (n < 0 && (errno == EAGAIN || errno == EINTR))
    return 0;
  if (n < c->h * c->stride)
    return -1;
  camera_convert(c);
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
