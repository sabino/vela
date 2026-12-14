// Small, interoperable MJPEG AVI clips. Only the offset table stays in RAM.
// A clip has a hard time and space limit on this 512 MiB device. No audio.
#define CLIP_FRAMES 900
struct clip_index {
  uint32_t id, flags, offset, bytes;
};
struct clip {
  int fd, w, h, count, used;
  int64_t first, next;
  char path[640];
  struct clip_index index[CLIP_FRAMES];
};
static struct clip movie = {.fd = -1};
static void patch32(uint8_t *p, uint32_t n) {
  n = GUINT32_TO_LE(n);
  memcpy(p, &n, 4);
}
static inline uint32_t unpack32(const uint8_t *p) {
  uint32_t n;
  memcpy(&n, p, 4);
  return GUINT32_FROM_LE(n);
}
static void clip_header(uint8_t *p, int frames, int bytes, int us, int w,
                        int h) {
  memset(p, 0, 224);
  memcpy(p, "RIFF", 4);
  patch32(p + 4, bytes + 224 + (frames * 16 + 8) - 8);
  memcpy(p + 8, "AVI LIST", 8);
  patch32(p + 16, 192);
  memcpy(p + 20, "hdrlavih", 8);
  patch32(p + 28, 56);
  patch32(p + 32, us);
  patch32(p + 36, 3000000);
  patch32(p + 44, 16);
  patch32(p + 48, frames);
  patch32(p + 56, 1);
  patch32(p + 60, w * h * 3);
  patch32(p + 64, w);
  patch32(p + 68, h);
  memcpy(p + 88, "LIST", 4);
  patch32(p + 92, 116);
  memcpy(p + 96, "strlstrh", 8);
  patch32(p + 104, 56);
  memcpy(p + 108, "vidsMJPG", 8);
  patch32(p + 128, us);
  patch32(p + 132, 1000000);
  patch32(p + 140, frames);
  patch32(p + 144, w * h * 3);
  patch32(p + 148, UINT32_MAX);
  patch32(p + 160, w | ((uint32_t)h << 16));
  memcpy(p + 164, "strf", 4);
  patch32(p + 168, 40);
  patch32(p + 172, 40);
  patch32(p + 176, w);
  patch32(p + 180, h);
  patch32(p + 184, 1 | (24 << 16));
  memcpy(p + 188, "MJPG", 4);
  patch32(p + 192, w * h * 3);
  memcpy(p + 212, "LIST", 4);
  patch32(p + 216, 4 + bytes);
  memcpy(p + 220, "movi", 4);
}
static bool finish_clip(void) {
  if (movie.fd < 0)
    return false;
  int fd = movie.fd;
  movie.fd = -1;
  int us =
      CLAMP((ms() - movie.first) * 1000 / MAX(1, movie.count), 33333, 1000000);
  uint8_t p[224];
  clip_header(p, movie.count, movie.used, us, movie.w, movie.h);
  uint8_t tail[8] = "idx1";
  patch32(tail + 4, movie.count * 16);
  bool ok = movie.count > 0 && lseek(fd, 224 + movie.used, SEEK_SET) >= 0 &&
            write(fd, tail, 8) == 8 &&
            write(fd, movie.index, movie.count * 16) == movie.count * 16 &&
            pwrite(fd, p, sizeof p, 0) == sizeof p && !fsync(fd);
  close(fd);
  if (!ok)
    unlink(movie.path);
  message(ok ? "Video saved to Photos." : "Could not save the clip.");
  return ok;
}
static bool clip_frame(cairo_surface_t *s) {
  if (movie.fd < 0)
    return false;
  if (movie.count == CLIP_FRAMES || movie.used >= 96 * 1024 * 1024 ||
      ms() - movie.first >= 60000) {
    finish_clip();
    return false;
  }
  char *bytes = NULL;
  gsize n = 0;
  int w = cairo_image_surface_get_width(s),
      h = cairo_image_surface_get_height(s);
  if (w != movie.w || h != movie.h || !encode_photo(s, &bytes, &n, "78")) {
    finish_clip();
    return false;
  }
  uint8_t header[8] = "00dc";
  patch32(header + 4, n);
  bool ok = write(movie.fd, header, 8) == 8 &&
            write(movie.fd, bytes, n) == (ssize_t)n &&
            (!(n & 1) || write(movie.fd, "", 1) == 1);
  g_free(bytes);
  if (!ok) {
    finish_clip();
    return false;
  }
  struct clip_index *entry = movie.index + movie.count++;
  memcpy(&entry->id, "00dc", 4);
  entry->flags = GUINT32_TO_LE(16);
  entry->offset = GUINT32_TO_LE(4 + movie.used);
  entry->bytes = GUINT32_TO_LE(n);
  movie.used += 8 + n + (n & 1);
  return true;
}
