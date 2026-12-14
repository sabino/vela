// The app server negotiates the account-bound call. A short-lived unprivileged
// helper handles only an Opus track and the ordered events channel. Up to
// readiness the pipes carry JSON descriptions. After that they carry signed
// little-endian PCM. There is no audio device access in the network helper.
enum { VOICE_FRAME = 960, VOICE_BACKLOG = 48 * 1024 };
static struct peer_state {
  GPid pid;
  int in, out;
  bool offered, answered, ready, started;
  GString *rx, *tx;
} peer_voice = {.in = -1, .out = -1};
static void wipe_wire(GString **value) {
  if (!*value)
    return;
  explicit_bzero((*value)->str, (*value)->len);
  g_string_free(*value, TRUE);
  *value = NULL;
}
static void peer_stop(void) {
  if (peer_voice.in >= 0)
    close(peer_voice.in);
  if (peer_voice.out >= 0)
    close(peer_voice.out);
  retire_helper(peer_voice.pid, false);
  wipe_wire(&peer_voice.tx);
  wipe_wire(&peer_voice.rx);
  peer_voice = (struct peer_state){.in = -1, .out = -1};
}
static bool peer_enabled(void) { return peer_voice.pid > 1; }
static void peer_mute(void) {
  if (!peer_voice.tx || !peer_voice.ready)
    return;
  explicit_bzero(peer_voice.tx->str, peer_voice.tx->len);
  g_string_truncate(peer_voice.tx, 0);
}
static bool peer_send(const void *data, size_t size) {
  if (!peer_voice.ready || !peer_voice.tx ||
      peer_voice.tx->len + size > VOICE_BACKLOG)
    return false;
  g_string_append_len(peer_voice.tx, data, size);
  return true;
}
static void peer_write(short flags) {
  if (!peer_enabled() || !(flags & POLLOUT) || !peer_voice.tx->len)
    return;
  size_t n = peer_voice.ready ? VOICE_FRAME : peer_voice.tx->len;
  if (peer_voice.tx->len < n)
    return;
  ssize_t bytes = write(peer_voice.in, peer_voice.tx->str, n);
  if (bytes > 0) {
    // PCM writes are below PIPE_BUF, so muting can discard whole frames.
    if (peer_voice.ready && (size_t)bytes != n) {
      disconnect_chat("Audio transport interrupted.");
      return;
    }
    g_string_erase(peer_voice.tx, 0, bytes);
  } else if (bytes == 0 || (errno != EINTR && errno != EAGAIN))
    disconnect_chat("Voice stopped.");
}
