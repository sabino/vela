// Link with --wrap=open,--wrap=ioctl. Simulate the single-owner P105 ISP
// with memory-mapped frames and controlled start and stop delays.
#define main vela_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
#define FRAME_SIZE (640 * 480 * 2)
static int priority = 1;
static int nodes[4] = {0, 1, 2, 3};
static int gate, starting, stopping, active_lens = -1, sensor_opened,
                                     sensor_closed, queued[4], remaining;
extern int __real_open(const char *, int, ...);
int __wrap_open(const char *path, int flags, ...) {
  int node;
  if (sscanf(path, "/sys/class/video4linux/video%d/name", &node) == 1) {
    const char *names[] = {"Rear camera\n", "Front camera\n", "apple-vxd\n",
                           "apple-m2scaler\n"};
    if (node < 0 || node >= 4)
      return -1;
    const char *name = names[nodes[node]];
    int f = memfd_create("video-name", MFD_CLOEXEC);
    assert(f >= 0);
    assert(write(f, name, strlen(name)) == (ssize_t)strlen(name));
    assert(!lseek(f, 0, SEEK_SET));
    return f;
  }
  if (strncmp(path, "/dev/video", 10)) {
    mode_t mode = 0;
    if (flags & O_CREAT) {
      va_list args;
      va_start(args, flags);
      mode = va_arg(args, mode_t);
      va_end(args);
    }
    return __real_open(path, flags, mode);
  }
  assert(active_lens == -1);
  assert(sscanf(path, "/dev/video%d", &node) == 1 && node >= 0 && node < 4);
  active_lens = nodes[node];
  assert(active_lens == 0 || active_lens == 1);
  int fd = memfd_create("fake-isp", MFD_CLOEXEC);
  assert(fd >= 0 && !ftruncate(fd, 4 * FRAME_SIZE));
  for (int i = 0; i < 4; i++) {
    uint8_t *pixels = mmap(NULL, FRAME_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED,
                           fd, i * FRAME_SIZE);
    assert(pixels != MAP_FAILED);
    for (int k = 0; k < FRAME_SIZE; k += 2) {
      pixels[k] = 40 * (i + 1);
      pixels[k + 1] = 128;
    }
    munmap(pixels, FRAME_SIZE);
  }
  remaining = 3;
  sensor_opened++;
  return fd;
}
int __wrap_ioctl(int fd, unsigned long op, ...) {
  va_list args;
  va_start(args, op);
  void *data = va_arg(args, void *);
  va_end(args);
  assert(fd >= 0);
  struct v4l2_buffer *b = data;
  switch (op) {
  case VIDIOC_QUERYCAP: {
    struct v4l2_capability *cap = data;
    strcpy((char *)cap->driver, "apple-h4isp");
    strcpy((char *)cap->card, active_lens ? "Front camera" : "Rear camera");
    cap->device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
    return 0;
  }
  case VIDIOC_G_CTRL:
    ((struct v4l2_control *)data)->value = priority;
    return 0;
  case VIDIOC_S_CTRL:
    priority = ((struct v4l2_control *)data)->value;
    return 0;
  case VIDIOC_S_FMT: {
    struct v4l2_format *f = data;
    f->fmt.pix.bytesperline = 1280;
    f->fmt.pix.sizeimage = FRAME_SIZE;
    f->fmt.pix.quantization = V4L2_QUANTIZATION_FULL_RANGE;
    return 0;
  }
  case VIDIOC_REQBUFS:
    assert(((struct v4l2_requestbuffers *)data)->count == 4);
    return 0;
  case VIDIOC_QUERYBUF:
    assert(b->index < 4);
    b->m.offset = FRAME_SIZE * b->index;
    b->length = FRAME_SIZE;
    return 0;
  case VIDIOC_QBUF:
    assert(b->index < 4 && !queued[b->index]);
    queued[b->index] = 1;
    return 0;
  case VIDIOC_STREAMON:
    g_atomic_int_set(&starting, 1);
    while (g_atomic_int_get(&gate) == 1)
      g_usleep(1000);
    g_atomic_int_set(&starting, 0);
    return 0;
  case VIDIOC_DQBUF:
    if (!remaining) {
      errno = EAGAIN;
      return -1;
    }
    b->index = 3 - remaining--;
    assert(queued[b->index]);
    queued[b->index] = 0;
    b->bytesused = FRAME_SIZE;
    return 0;
  case VIDIOC_STREAMOFF:
    g_atomic_int_set(&stopping, 1);
    while (g_atomic_int_get(&gate) == 2)
      g_usleep(1000);
    for (int i = 0; i < 4; ++i) {
      assert(queued[i]);
      queued[i] = 0;
    }
    sensor_closed++;
    active_lens = -1;
    g_atomic_int_set(&stopping, 0);
    return 0;
  default:
    abort();
  }
}
static void ready(void) {
  for (int i = 0; i < 3000 && (sensor.thread || !cam.dev.frames); i++) {
    camera_pump(ms());
    g_usleep(1000);
  }
  assert(cam.dev.frames == 1 && cam.dev.skipped == 2 && cam.dev.streaming &&
         cam.dev.full);
  uint32_t *p = (uint32_t *)cairo_image_surface_get_data(cam.dev.buf);
  assert(p[0] == 0x787878);
}
int main(void) {
  alarm(18);
  char temp[] = "./isp-XXXXXX";
  config = mkdtemp(temp);
  assert(config);
  page = CAMERA;
  g_atomic_int_set(&gate, 1);
  camera_begin();
  camera_pump(ms());
  for (int i = 0; i < 2000 && !g_atomic_int_get(&starting); ++i)
    g_usleep(1000);
  assert(g_atomic_int_get(&starting) && !cam.dev.frames);
  locked = true;
  camera_pump(ms());
  assert(!cam.active && !cam.dev.frames);
  g_atomic_int_set(&gate, 0);
  sensor_shutdown();
  assert(active_lens == -1 && !camera_indicator());
  // The decoder and scaler appeared first, then the front and rear sensors.
  memcpy(nodes, (int[]){2, 3, 1, 0}, sizeof nodes);
  locked = false;
  camera_begin();
  ready();
  assert(active_lens == 0 && !priority);
  g_atomic_int_set(&gate, 2);
  cam.lens = 1;
  camera_begin();
  for (int i = 0; i < 2000 && !g_atomic_int_get(&stopping); i++)
    g_usleep(1000);
  assert(g_atomic_int_get(&stopping) && cam.active && !cam.dev.frames);
  g_atomic_int_set(&gate, 0);
  ready();
  assert(active_lens == 1);
  covered = true;
  camera_pump(ms());
  sensor_shutdown();
  assert(!sensor.thread && !camera_indicator() && !cam.dev.buf &&
         sensor_opened == 3 && sensor_closed == 3);
  assert(priority == 1);
  puts("PASS codec nodes skipped, mmap newest-frame selection, requeue, lock during startup, lens "
       "switch during shutdown, covered camera cleanup");
}
