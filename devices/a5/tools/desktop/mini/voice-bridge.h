// WebRTC media only. The UI still owns signalling, permission checks and
// child lifetimes. This worker polls nonblocking descriptors until a call
// ends. It has no access to the desktop, account or network protocols.
#include <sys/eventfd.h>
#include <dlfcn.h>
enum { PCM_BYTES = 960, PCM_SAMPLES = 480, PCM_UP = 8, PCM_DOWN = 12 };
enum {
  CALL_OK,
  CALL_CLOSED,
  CALL_CAPTURE,
  CALL_PLAYBACK,
  CALL_LINK,
  CALL_LOCKED
};
typedef struct {
  void *library, *state;
  void (*process)(void *, const int16_t *, const int16_t *, int16_t *);
  void (*destroy)(void *);
} VoiceEcho;
static void echo_close(VoiceEcho *e) {
  if (e->state)
    e->destroy(e->state);
  if (e->library)
    dlclose(e->library);
  *e = (VoiceEcho){0};
}
static void echo_open(VoiceEcho *e) {
  // Optional on other Cascadia images. The built-in speakers require
  // acoustic suppression when no echo canceller is installed.
  e->library = dlopen("libspeexdsp.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!e->library)
    return;
  void *(*create)(int, int) = dlsym(e->library, "speex_echo_state_init");
  int (*control)(void *, int, void *) = dlsym(e->library, "speex_echo_ctl");
  e->process = dlsym(e->library, "speex_echo_cancellation");
  e->destroy = dlsym(e->library, "speex_echo_state_destroy");
  int rate = 24000;
  enum { SET_SAMPLING_RATE = 24 };
  if (!create || !control || !e->process || !e->destroy ||
      !(e->state = create(PCM_SAMPLES, PCM_SAMPLES * 12)) ||
      control(e->state, SET_SAMPLING_RATE, &rate))
    echo_close(e);
}
typedef struct {
  int control, mic, play, in, out;
  GThread *thread;
  gint stopping, blocked, error, level, speaking, recovering;
#ifdef VELA_TEST_PEER
  gint playback_commits;
#endif
  VoiceEcho echo;
  int64_t heard_until;
  // Only touched by the media worker or while it is joined.
  uint8_t down[PCM_DOWN * PCM_BYTES], up[PCM_UP * PCM_BYTES];
  size_t dn, un;
  unsigned dropped_up, dropped_down;
  int16_t reference[PCM_SAMPLES * 3];
  size_t references;
  int64_t last_far;
} VoiceBridge;
static VoiceBridge *voice_bridge;

static void pcm_remove(void *p, size_t *count, size_t n) {
  *count -= n;
  if (*count)
    memmove(p, (uint8_t *)p + n, *count);
  explicit_bzero((uint8_t *)p + *count, n);
}
static void pcm_append(uint8_t *dst, size_t *len, size_t cap, const void *input,
                       size_t n, unsigned *dropped) {
  // Append even partial samples from read(). Retire only whole, old frames
  // on overflow so that the next packet retains correct sample alignment.
  const uint8_t *src = input;
  if (*len + n > cap) {
    size_t skip = ((*len + n - cap + PCM_BYTES - 1) / PCM_BYTES) * PCM_BYTES;
    *dropped += skip / PCM_BYTES;
    size_t queued = MIN(*len, skip);
    pcm_remove(dst, len, queued);
    skip -= queued;
    n -= skip;
    src += skip;
  }
  memcpy(dst + *len, src, n);
  *len += n;
}
static int pcm_level(const int16_t *samples) {
  int peak = 0;
  for (int i = 0; i < PCM_SAMPLES; ++i)
    peak = MAX(peak, abs((int)samples[i]));
  return peak;
}
static void pcm_reference(VoiceBridge *r, int64_t now) {
  if (r->references == 3) {
    memmove(r->reference, r->reference + PCM_SAMPLES, PCM_BYTES * 2);
    r->references--;
  }
  int16_t *p = r->reference + r->references++ * PCM_SAMPLES;
  memcpy(p, r->down, PCM_BYTES);
  if (pcm_level(p) > 180) {
    r->heard_until = now + 175;
    g_atomic_int_set(&r->speaking, 1);
  }
}
static void pcm_capture(VoiceBridge *r, int16_t *samples, int64_t now) {
  int16_t clean[PCM_SAMPLES];
  static const int16_t silence[PCM_SAMPLES];
  const int16_t *send = samples;
  const int16_t *far = r->references ? r->reference : silence;
  if (pcm_level(far) > 180)
    r->last_far = now;
  if (g_atomic_int_get(&r->blocked)) {
    send = silence;
  } else if (r->echo.state && r->last_far && now - r->last_far < 360) {
    r->echo.process(r->echo.state, samples, far, clean);
    send = clean;
  } else if (now < r->heard_until) {
    send = silence;
  }
  if (r->references) {
    --r->references;
    if (r->references)
      memmove(r->reference, r->reference + PCM_SAMPLES,
              PCM_BYTES * r->references);
    explicit_bzero(r->reference + PCM_SAMPLES * r->references, PCM_BYTES);
  }
  g_atomic_int_set(&r->level, MIN(28, pcm_level(send) / 270));
  pcm_append(r->up, &r->un, sizeof r->up, send, PCM_BYTES, &r->dropped_up);
  explicit_bzero(clean, sizeof clean);
}
// A 20 ms frame fits in PIPE_BUF. Both endpoints use pipes on Linux.
// Do not allow a partial write to rotate the sample boundary on mute.
static int pcm_push(int fd, const uint8_t *data) {
  ssize_t sent = write(fd, data, PCM_BYTES);
  if (sent == PCM_BYTES)
    return 1;
  if (sent < 0 && (errno == EAGAIN || errno == EINTR))
    return 0;
  return -1;
}
static int bridge_loop(VoiceBridge *r) {
  int16_t samples[PCM_SAMPLES] = {0};
  size_t got = 0;
  int64_t capture_due = ms() + 6500, up_wait = 0, down_wait = 0;
  while (!g_atomic_int_get(&r->stopping)) {
    struct pollfd f[] = {{r->control, POLLIN, 0},
                         {r->mic, POLLIN, 0},
                         {r->out, POLLIN, 0},
                         {r->un ? r->in : -1, POLLOUT, 0},
                         {r->dn >= PCM_BYTES ? r->play : -1, POLLOUT, 0}};
    int rc = poll(f, 5, 100);
    if (g_atomic_int_get(&r->stopping) || f[0].revents)
      break;
    if (rc < 0 && errno == EINTR)
      continue;
    if (rc < 0)
      return CALL_CLOSED;
    if (!access(LOCK, F_OK))
      return CALL_LOCKED;
    const short dead = POLLHUP | POLLERR | POLLNVAL;
    if ((f[2].revents | f[3].revents) & dead)
      return CALL_CLOSED;
    if (f[1].revents & dead)
      return CALL_CAPTURE;
    if (f[4].revents & dead)
      return CALL_PLAYBACK;
    int64_t now = ms();
    if (now >= r->heard_until)
      g_atomic_int_set(&r->speaking, 0);
    if (f[2].revents & POLLIN) {
      uint8_t buf[PCM_BYTES * 4];
      for (int i = 0; i < 4; i++) {
        ssize_t n = read(r->out, buf, sizeof buf);
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
          break;
        if (n <= 0)
          return CALL_CLOSED;
        pcm_append(r->down, &r->dn, sizeof r->down, buf, n, &r->dropped_down);
        if (n < (ssize_t)sizeof buf)
          break;
      }
    }
    // Bound work in both directions and drain multiple packets per wake.
    // In particular, playback pressure can never block the microphone.
    for (int i = 0; r->dn >= PCM_BYTES && i < 6; ++i) {
      int sent = pcm_push(r->play, r->down);
      if (sent < 0)
        return CALL_PLAYBACK;
      if (!sent) {
        if (!down_wait)
          down_wait = now;
        break;
      }
      down_wait = 0;
      pcm_reference(r, now);
#ifdef VELA_TEST_PEER
      g_atomic_int_inc(&r->playback_commits);
#endif
      pcm_remove(r->down, &r->dn, PCM_BYTES);
    }
    if (f[1].revents & POLLIN) {
      for (int i = 0; i < 8; i++) {
        ssize_t n = read(r->mic, (uint8_t *)samples + got, PCM_BYTES - got);
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
          break;
        if (n <= 0)
          return CALL_CAPTURE;
        capture_due = now + 5000;
        got += (size_t)n;
        if (got == PCM_BYTES) {
          pcm_capture(r, samples, now);
          explicit_bzero(samples, sizeof samples);
          got = 0;
        }
      }
    }
    if (g_atomic_int_get(&r->blocked) && r->un)
      explicit_bzero(r->up, r->un);
    if (g_atomic_int_get(&r->stopping))
      break;
    for (int i = 0; r->un >= PCM_BYTES && i < PCM_UP; i++) {
      int sent = pcm_push(r->in, r->up);
      if (sent < 0)
        return CALL_CLOSED;
      if (!sent) {
        if (!up_wait)
          up_wait = now;
        break;
      }
      up_wait = 0;
      pcm_remove(r->up, &r->un, PCM_BYTES);
    }
    g_atomic_int_set(&r->recovering, (up_wait && now - up_wait > 360) ||
                                         (down_wait && now - down_wait > 360));
    if (r->mic >= 0 && now > capture_due)
      return CALL_CAPTURE;
    if (down_wait && now - down_wait > 6000)
      return CALL_PLAYBACK;
    if (up_wait && now - up_wait > 12000)
      return CALL_LINK;
  }
  explicit_bzero(samples, sizeof samples);
  return CALL_OK;
}
static gpointer bridge_run(gpointer arg) {
  VoiceBridge *r = arg;
  g_atomic_int_set(&r->error, bridge_loop(r));
  return NULL;
}
static bool bridge_resume(VoiceBridge *r, int mic) {
  uint64_t wake;
  while (read(r->control, &wake, sizeof wake) > 0) {
  }
  r->mic = mic;
  g_atomic_int_set(&r->stopping, 0);
  r->thread = g_thread_try_new("voice-audio", bridge_run, r, NULL);
  return r->thread != NULL;
}
static void bridge_pause(VoiceBridge *r) {
  if (!r || !r->thread)
    return;
  g_atomic_int_set(&r->stopping, 1);
  uint64_t wake = 1;
  (void)!write(r->control, &wake, sizeof wake);
  g_thread_join(r->thread);
  r->thread = NULL;
  pcm_remove(r->up, &r->un, r->un);
  g_atomic_int_set(&r->level, 0);
}
static void bridge_stop(void) {
  VoiceBridge *r = voice_bridge;
  if (!r)
    return;
  bridge_pause(r);
  if (r->control >= 0)
    close(r->control);
  echo_close(&r->echo);
  explicit_bzero(r, sizeof *r);
  g_free(r);
  voice_bridge = NULL;
}
static bool bridge_start(int mic, int play, int in, int out, GString *early,
                         bool suppress) {
  VoiceBridge *r = voice_bridge = g_new0(VoiceBridge, 1);
  r->in = in;
  r->out = out;
  r->play = play;
  r->control = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
  if (r->control < 0)
    goto fail;
  int fds[] = {mic, play, in, out};
  for (unsigned i = 0; i < G_N_ELEMENTS(fds); i++) {
    int flags = fcntl(fds[i], F_GETFL);
    if (flags < 0 || !(flags & O_NONBLOCK))
      goto fail;
    // Bound stale sound in kernel pipes as well as the relay. Failure to
    // shrink a busy pipe is harmless; the user-space queues stay bounded.
    (void)fcntl(fds[i], F_SETPIPE_SZ, 8192);
  }
  if (early && early->len)
    pcm_append(r->down, &r->dn, sizeof r->down, early->str, early->len,
               &r->dropped_down);
  g_atomic_int_set(&r->blocked, suppress);
  echo_open(&r->echo);
  if (bridge_resume(r, mic))
    return true;
fail:
  bridge_stop();
  return false;
}
