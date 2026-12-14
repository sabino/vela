// Motion JPEG + little-endian mono PCM. One audio block per picture.
// The microphone is the clock, so camera jitter cannot stretch the soundtrack.
#define CLIP_FPS 15
#define CLIP_HIGH_FPS 30
#define CLIP_FRAMES (60 * CLIP_HIGH_FPS)
#define CLIP_HZ 24000
#define CLIP_PCM (2 * CLIP_HZ / CLIP_FPS)
#define CLIP_LIMIT (28 * 1024 * 1024)
#define CLIP_HEADER 324

struct avi {
  uint8_t *data;
  int frames, used, w, h;
  bool fast;
  uint8_t index[CLIP_FRAMES * 32];
};
static int movie_rate(bool fast) { return fast ? CLIP_HIGH_FPS : CLIP_FPS; }
static int audio_bytes(bool fast) { return fast ? CLIP_PCM / 2 : CLIP_PCM; }
static void patch32(uint8_t *p, uint32_t n) {
  n = GUINT32_TO_LE(n);
  memcpy(p, &n, 4);
}
static inline uint32_t unpack32(const uint8_t *p) {
  uint32_t n;
  memcpy(&n, p, 4);
  return GUINT32_FROM_LE(n);
}
static void clip_header(struct avi *a) {
  uint8_t *p = a->data;
  int fps = movie_rate(a->fast);
  const int w = a->w, h = a->h, frames = a->frames, bytes = a->used;
  memset(p, 0, CLIP_HEADER);
  memcpy(p, "RIFF", 4);
  patch32(p + 4, CLIP_HEADER + bytes + frames * 32);
  memcpy(p + 8, "AVI LIST", 8);
  patch32(p + 16, 292);
  memcpy(p + 20, "hdrlavih", 8);
  patch32(p + 28, 56);
  patch32(p + 32, (1000000 + fps / 2) / fps);
  patch32(p + 36, 3000000);
  patch32(p + 44, 0x110);
  patch32(p + 48, frames);
  patch32(p + 56, 2);
  patch32(p + 60, w * h * 3);
  patch32(p + 64, w);
  patch32(p + 68, h);
  memcpy(p + 88, "LIST", 4);
  patch32(p + 92, 116);
  memcpy(p + 96, "strlstrh", 8);
  patch32(p + 104, 56);
  memcpy(p + 108, "vidsMJPG", 8);
  patch32(p + 128, 1);
  patch32(p + 132, fps);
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
  patch32(p + 216, 92);
  memcpy(p + 220, "strlstrh", 8);
  patch32(p + 228, 56);
  memcpy(p + 232, "auds", 4);
  patch32(p + 252, 2);
  patch32(p + 256, CLIP_HZ * 2);
  patch32(p + 264, frames * (audio_bytes(a->fast) / 2));
  patch32(p + 268, audio_bytes(a->fast));
  patch32(p + 272, UINT32_MAX);
  patch32(p + 276, 2);
  memcpy(p + 288, "strf", 4);
  patch32(p + 292, 16);
  patch32(p + 296, 1 | (1 << 16));
  patch32(p + 300, CLIP_HZ);
  patch32(p + 304, CLIP_HZ * 2);
  patch32(p + 308, 2 | (16 << 16));
  memcpy(p + 312, "LIST", 4);
  patch32(p + 316, bytes + 4);
  memcpy(p + 320, "movi", 4);
}
static void avi_add(struct avi *a, const void *bytes, int n, bool sound) {
  const char *id = sound ? "01wb" : "00dc";
  uint8_t *dest = a->data + CLIP_HEADER + a->used;
  uint8_t *item = a->index + a->frames * 32 + (sound ? 16 : 0);
  memcpy(dest, id, 4);
  patch32(dest + 4, n);
  memcpy(dest + 8, bytes, n);
  if (n & 1)
    dest[8 + n] = 0;
  memcpy(item, id, 4);
  patch32(item + 4, 16);
  patch32(item + 8, 4 + a->used);
  patch32(item + 12, n);
  a->used += 8 + n + (n & 1);
}
static bool avi_pair(struct avi *a, const void *image, gsize n,
                     const uint8_t *pcm) {
  if (!image || !n || n > 4 * 1024 * 1024 || !pcm ||
      a->frames >= 60 * movie_rate(a->fast) ||
      CLIP_HEADER + a->used + 16 + n + (n & 1) + audio_bytes(a->fast) + 8 +
              (a->frames + 1) * 32 >
          CLIP_LIMIT)
    return false;
  avi_add(a, image, n, false);
  avi_add(a, pcm, audio_bytes(a->fast), true);
  a->frames++;
  return true;
}
// One gain for the complete take, never a per-frame compressor. Leave loud
// clips unchanged and keep normalized peaks below -1 dBFS. No mixer changes.
static int adjust_movie_gain(struct avi *a) {
  int peak = 0;
  for (int i = 0; i < a->frames; ++i) {
    const uint8_t *pcm = a->data + 320 + unpack32(a->index + 32 * i + 24) + 8;
    for (int k = 0; k < audio_bytes(a->fast); k += 2) {
      int v = (int16_t)(pcm[k] | (pcm[k + 1] << 8));
      peak = MAX(peak, abs(v));
    }
  }
  if (!peak || peak >= 29000)
    return peak;
  int gain = MIN(4 * 4096, (29000 * 4096) / peak);
  for (int i = 0; i < a->frames; ++i) {
    uint8_t *pcm = a->data + 320 + unpack32(a->index + 32 * i + 24) + 8;
    for (int k = 0; k < audio_bytes(a->fast); k += 2) {
      int v = (int16_t)(pcm[k] | (pcm[k + 1] << 8));
      int scaled = v * gain / 4096;
      pcm[k] = scaled;
      pcm[k + 1] = (uint16_t)scaled >> 8;
    }
  }
  return peak;
}
static int avi_finish(struct avi *a) {
  if (!a->frames)
    return 0;
  clip_header(a);
  uint8_t *tail = a->data + CLIP_HEADER + a->used;
  memcpy(tail, "idx1", 4);
  patch32(tail + 4, a->frames * 32);
  memcpy(tail + 8, a->index, a->frames * 32);
  return CLIP_HEADER + a->used + 8 + a->frames * 32;
}

// Limit playback to Vela's two AVI layouts. Validate every chunk before
// attempting JPEG decompression or sending any bytes to the sound card.
struct avi_reader {
  int fd, frames, us, base, block;
  bool audio;
  off_t tail;
  uint8_t *index;
};
static void avi_close(struct avi_reader *v) {
  if (v->fd >= 0)
    close(v->fd);
  g_free(v->index);
  *v = (struct avi_reader){.fd = -1};
}
static bool avi_open(struct avi_reader *v, int fd, off_t length) {
  uint8_t p[CLIP_HEADER], idx[8];
  if (fd < 0 || length < 248 || length > 105 * 1024 * 1024)
    return false;
  ssize_t n = pread(fd, p, sizeof p, 0);
  if (n < 224 || memcmp(p, "RIFF", 4) || memcmp(p + 8, "AVI LIST", 8) ||
      memcmp(p + 108, "vidsMJPG", 8) ||
      unpack32(p + 4) != (uint32_t)(length - 8))
    return false;
  uint32_t frames = unpack32(p + 48), streams = unpack32(p + 56);
  if (!frames || frames > CLIP_FRAMES || (streams != 1 && streams != 2))
    return false;
  int base = streams == 1 ? 220 : 320;
  if (n < base + 4 || memcmp(p + base, "movi", 4))
    return false;
  uint32_t rate = unpack32(p + 132);
  int block = audio_bytes(rate == CLIP_HIGH_FPS);
  if (streams == 2 &&
      (memcmp(p + 232, "auds", 4) || unpack32(p + 296) != 65537 ||
       unpack32(p + 300) != CLIP_HZ || unpack32(p + 304) != CLIP_HZ * 2 ||
       unpack32(p + 308) != (2 | (16 << 16)) ||
       unpack32(p + 264) != frames * (block / 2) || unpack32(p + 128) != 1 ||
       (rate != CLIP_FPS && rate != CLIP_HIGH_FPS) || frames > 60 * rate ||
       unpack32(p + 32) != (1000000 + rate / 2) / rate ||
       unpack32(p + 268) != (uint32_t)block))
    return false;
  int bytes = frames * 16 * streams;
  off_t pos = length - bytes - 8;
  if (pos < base + 4 || pos != base + (off_t)unpack32(p + base - 4) ||
      pread(fd, idx, sizeof idx, pos) != sizeof idx || memcmp(idx, "idx1", 4) ||
      unpack32(idx + 4) != (uint32_t)bytes)
    return false;
  uint8_t *index = g_try_malloc(bytes);
  if (!index || pread(fd, index, bytes, pos + 8) != bytes) {
    g_free(index);
    return false;
  }
  int copy = fcntl(fd, F_DUPFD_CLOEXEC, 3);
  if (copy < 0) {
    g_free(index);
    return false;
  }
  *v = (struct avi_reader){
      copy, frames, CLAMP(unpack32(p + 32), 33333u, 1000000u),
      base, block,  streams == 2,
      pos,  index};
  return true;
}
static int avi_read(const struct avi_reader *v, int frame, bool audio,
                    void *buf, int cap) {
  if (!v->index || frame < 0 || frame >= v->frames || (audio && !v->audio))
    return -1;
  const uint8_t *item = v->index + 16 * ((1 + v->audio) * frame + audio);
  uint32_t offset = unpack32(item + 8), n = unpack32(item + 12);
  if (memcmp(item, audio ? "01wb" : "00dc", 4) || offset < 4 ||
      offset > 105 * 1024 * 1024 ||
      (audio ? n != (uint32_t)v->block : !n || n > 4 * 1024 * 1024) ||
      n > (unsigned)cap)
    return -1;
  off_t from = v->base + (off_t)offset;
  uint8_t header[8];
  if (from + 8 + n > v->tail || pread(v->fd, header, 8, from) != 8 ||
      memcmp(header, item, 4) || unpack32(header + 4) != n)
    return -1;
  if (!buf)
    return n;
  return pread(v->fd, buf, n, from + 8) == (ssize_t)n ? (int)n : -1;
}
#ifdef FAST_PHOTOS
static cairo_surface_t *avi_image(const struct avi_reader *v, int frame,
                                  int edge) {
  int n = avi_read(v, frame, false, NULL, 4 * 1024 * 1024);
  if (n <= 0)
    return NULL;
  uint8_t *bytes = g_try_malloc(n);
  cairo_surface_t *s = NULL;
  if (bytes && avi_read(v, frame, false, bytes, n) == n)
    s = load_jpeg(bytes, n, edge);
  g_free(bytes);
  return s;
}
#endif
