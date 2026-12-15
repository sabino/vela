// Opus transport for a foreground Codex WebRTC session. The unprivileged
// helper sees only the SDP exchange and PCM over anonymous pipes. Account
// authentication, tool requests and transcripts stay with the app server.
// Neither the microphone nor the speaker is opened by this process.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <json-c/json.h>
#include <limits.h>
#include <opus/opus.h>
#include <poll.h>
#include <rtc/rtc.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>
static atomic_int connected, gathered;
static void gather(int p, rtcGatheringState state, void *data) {
  if (state == RTC_GATHERING_COMPLETE)
    atomic_store(&gathered, 1);
}
static void change(int p, rtcState state, void *data) {
  atomic_store(&connected, state);
}
static int64_t now(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
static int output(const char *key, const char *value) {
  json_object *j = json_object_new_object();
  json_object_object_add(j, key, json_object_new_string(value));
  int n = puts(json_object_to_json_string_ext(j, JSON_C_TO_STRING_PLAIN));
  json_object_put(j);
  return n;
}
static int description(int pc, const char *key) {
  char s[65536];
  int len = rtcGetLocalDescription(pc, s, sizeof s);
  if (len <= 0 || len > (int)sizeof s || !memchr(s, 0, sizeof s) ||
      !strstr(s, "m=audio") || !strstr(s, "m=application") ||
      !strstr(s, "a=candidate:") || !strstr(s, "a=fingerprint:"))
    return 1;
  int res = output(key, s);
  explicit_bzero(s, sizeof s);
  return res == EOF;
}
static int remote(int pc, const char *kind) {
  static char buf[94000];
  if (!fgets(buf, sizeof buf, stdin))
    return 2;
  json_object *obj = json_tokener_parse(buf);
  json_object *item = obj ? json_object_object_get(obj, kind) : NULL;
  if (!item || !json_object_is_type(item, json_type_string))
    return 3;
  const char *s = json_object_get_string(item);
  if (!s || strlen(s) > 65535 || strncmp(s, "v=0", 3) ||
      !strstr(s, "a=fingerprint:") || !strstr(s, "m=application") ||
      !strstr(s, "m=audio"))
    return 4;
  int rc = rtcSetRemoteDescription(pc, s, kind);
  json_object_put(obj);
  explicit_bzero(buf, sizeof buf);
  return rc < 0 ? 5 : 0;
}

enum {
  RATE = 24000,
  FRAME = 480,
  MAX_PCM = 2880,
  PAYLOAD = 111,
  WINDOW = 16,
  MAX_OPUS = 1275
};
struct packet {
  uint16_t sequence, bytes;
  uint8_t data[MAX_OPUS];
};
static int channel_pipe[2] = {-1, -1};
_Static_assert(sizeof(struct packet) <= PIPE_BUF, "atomic packet queue");

// This is the decrypted RTP track callback. Never block the networking
// threads, log packet content or enqueue more than the bounded pipe holds.
static bool unwrap(const uint8_t *p, size_t len, struct packet *frame) {
  if (len < 13 || (p[0] >> 6) != 2 || (p[1] & 127) != PAYLOAD)
    return false;
  size_t header = 12 + 4 * (p[0] & 15);
  if (header >= len)
    return false;
  if (p[0] & 16) {
    if (len - header < 4)
      return false;
    size_t ext = (p[header + 2] << 8) | p[header + 3];
    header += 4 + ext * 4;
    if (header >= len)
      return false;
  }
  if (p[0] & 32) {
    size_t pad = p[len - 1];
    if (!pad || pad >= len - header)
      return false;
    len -= pad;
  }
  if (len - header > MAX_OPUS)
    return false;
  frame->sequence = (uint16_t)(p[2] << 8 | p[3]);
  frame->bytes = (uint16_t)(len - header);
  memcpy(frame->data, p + header, frame->bytes);
  return true;
}
static void incoming(int track, const char *data, int len, void *ctx) {
  struct packet pkt = {0};
  if (len > 0 && data && unwrap((const uint8_t *)data, (size_t)len, &pkt))
    (void)!write(channel_pipe[1], &pkt, sizeof pkt);
}
// The Codex app server consumes the sideband events. Drain the duplicate
// data channel locally so an idle receive queue cannot grow through a call.
static void event_received(int dc, const char *data, int len, void *context) {}
struct queue {
  struct packet slot[WINDOW];
  int count, previous;
  uint16_t next;
  int64_t due;
};
static void insert(struct queue *q, const struct packet *pkt, int64_t at) {
  // Leave room for reordering without adding a long conversational delay.
  int gap = (int16_t)(pkt->sequence - q->next);
  if (!q->due || gap >= WINDOW || at - q->due > 180) {
    *q = (struct queue){
        .next = pkt->sequence, .due = at + 36, .previous = FRAME};
    gap = 0;
  }
  if (gap < 0)
    return;
  struct packet *slot = &q->slot[pkt->sequence % WINDOW];
  if (slot->bytes)
    return;
  *slot = *pkt;
  q->count++;
}
static int playout(struct queue *q, OpusDecoder *decoder, int64_t at) {
  int16_t samples[MAX_PCM];
  if (!q->count || at < q->due)
    return 0;
  struct packet *p = &q->slot[q->next % WINDOW];
  // A missing frame uses Opus packet-loss concealment. A malformed one
  // consumes a slot without extending the playout buffer.
  int n = opus_decode(decoder, p->bytes ? p->data : NULL, p->bytes, samples,
                      p->bytes ? MAX_PCM : q->previous, 0);
  q->next++;
  if (p->bytes) {
    q->count--;
    p->bytes = 0;
  }
  if (n <= 0 || n > MAX_PCM) {
    q->due = at + 20;
    return 0;
  }
  q->previous = n;
  q->due += n * 1000 / RATE;
  if (q->due < at - 60)
    q->due = at;
  int bytes = n * 2;
  for (int offset = 0; offset < bytes;) {
    // Keep every PCM write atomic. A stalled playback pipe must never
    // stop us reading the user's speech or servicing the RTP clock.
    int part = bytes - offset;
    if (part > FRAME * 2)
      part = FRAME * 2;
    ssize_t sent = write(STDOUT_FILENO, (uint8_t *)samples + offset, part);
    if (sent < 0 && errno == EINTR)
      continue;
    if (sent < 0 && errno == EAGAIN)
      break;
    if (sent != part)
      return -1;
    offset += sent;
  }
  return 0;
}
static int exchange(int track, uint32_t ssrc) {
  uint32_t ts = 0;
  if (getrandom(&ts, sizeof ts, 0) != sizeof ts)
    return 14;
  uint16_t sequence = (uint16_t)ts;
  int err;
  OpusEncoder *encoder =
      opus_encoder_create(RATE, 1, OPUS_APPLICATION_VOIP, &err);
  if (!encoder)
    return 15;
  OpusDecoder *decoder = opus_decoder_create(RATE, 1, &err);
  if (!decoder)
    return 15;
  opus_encoder_ctl(encoder, OPUS_SET_BITRATE(24000));
  opus_encoder_ctl(encoder, OPUS_SET_COMPLEXITY(3));
  opus_encoder_ctl(encoder, OPUS_SET_INBAND_FEC(1));
  opus_encoder_ctl(encoder, OPUS_SET_PACKET_LOSS_PERC(5));
  if (pipe2(channel_pipe, O_CLOEXEC | O_NONBLOCK) ||
      rtcSetMessageCallback(track, incoming) < 0)
    return 16;
  struct queue jitter = {0};
  struct pollfd f[] = {{STDIN_FILENO, POLLIN, 0}, {channel_pipe[0], POLLIN, 0}};
  int16_t samples[FRAME];
  size_t got = 0;
  uint8_t rtp[12 + MAX_OPUS] = {0x80, PAYLOAD | 0x80};
  uint32_t id = htonl(ssrc);
  memcpy(rtp + 8, &id, sizeof id);
  alarm(0);
  if (output("transport", "ready") == EOF)
    return 17;
  int flags = fcntl(STDOUT_FILENO, F_GETFL);
  if (flags < 0 || fcntl(STDOUT_FILENO, F_SETFL, flags | O_NONBLOCK) < 0)
    return 17;
  while (atomic_load(&connected) < RTC_FAILED) {
    int64_t delay = jitter.count ? jitter.due - now() : 800;
    int n = poll(f, 2, delay > 0 ? (int)delay : 0);
    if (n < 0 && errno == EINTR)
      continue;
    if (n < 0 || (f[0].revents & (POLLERR | POLLNVAL)))
      return 18;
    if (f[0].revents & (POLLIN | POLLHUP)) {
      ssize_t len = read(0, (uint8_t *)samples + got, sizeof samples - got);
      if (len <= 0)
        break;
      got += len;
      if (got == sizeof samples) {
        got = 0;
        int bytes = opus_encode(encoder, samples, FRAME, rtp + 12, MAX_OPUS);
        if (bytes <= 0)
          return 19;
        uint16_t seq = htons(sequence++);
        memcpy(rtp + 2, &seq, 2);
        uint32_t time = htonl(ts);
        memcpy(rtp + 4, &time, 4);
        // Opus always uses the 48 kHz RTP timebase even for mono 24 kHz PCM.
        ts += FRAME * 2;
        if (rtcSendMessage(track, (const char *)rtp, 12 + bytes) < 0)
          return 20;
        rtp[1] = PAYLOAD;
      }
    }
    if (f[1].revents & POLLIN) {
      struct packet p;
      for (int i = 0;
           i < WINDOW && read(channel_pipe[0], &p, sizeof p) == sizeof p; i++)
        insert(&jitter, &p, now());
    }
    if (playout(&jitter, decoder, now()) < 0)
      return 21;
  }
  opus_decoder_destroy(decoder);
  opus_encoder_destroy(encoder);
  return 0;
}
#ifdef VELA_TRANSPORT_TEST
static atomic_int dc_in = -1, tr_in = -1;
static void channel(int pc, int dc, void *data) { atomic_store(&dc_in, dc); }
static void inbound(int pc, int tr, void *data) { atomic_store(&tr_in, tr); }
#endif
int main(int argc, char **argv) {
  if (getuid() == 0 || isatty(1) || isatty(0))
    return 2;
  alarm(120);
  setbuf(stdout, NULL);
  setbuf(stdin, NULL);
  signal(SIGPIPE, SIG_IGN);
  if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) ||
      prctl(PR_SET_PDEATHSIG, SIGTERM))
    return 2;
  bool answer = false;
#ifdef VELA_TRANSPORT_TEST
  answer = argc == 2 && !strcmp(argv[1], "test-answer");
#endif
  if (argc != 1 && !answer)
    return 2;
  rtcInitLogger(RTC_LOG_NONE, NULL);
  rtcSetThreadPoolSize(2);
  rtcConfiguration config = {.disableAutoNegotiation = true,
                             .forceMediaTransport = true,
                             .maxMessageSize = 65536};
  int pc = rtcCreatePeerConnection(&config);
  if (pc < 0)
    return 3;
  rtcSetStateChangeCallback(pc, change);
  rtcSetGatheringStateChangeCallback(pc, gather);
  int tr = -1, dc = -1;
  uint32_t ssrc = 0;
  if (getrandom(&ssrc, sizeof ssrc, 0) != sizeof ssrc || !ssrc)
    return 11;
  if (!answer) {
    rtcTrackInit t = {.direction = RTC_DIRECTION_SENDRECV,
                      .codec = RTC_CODEC_OPUS,
                      .payloadType = 111,
                      .ssrc = ssrc,
                      .mid = "0",
                      .name = "voice",
                      .msid = "audio",
                      .trackId = "voice"};
    tr = rtcAddTrackEx(pc, &t);
    dc = rtcCreateDataChannel(pc, "oai-events");
    if (tr < 0 || dc < 0)
      return 4;
#ifdef VELA_TRANSPORT_TEST
  } else {
    tr = dc = -1;
    rtcSetDataChannelCallback(pc, channel);
    rtcSetTrackCallback(pc, inbound);
    if (remote(pc, "offer"))
      return 7;
#endif
  }
  if (rtcSetLocalDescription(pc, answer ? "answer" : "offer") < 0)
    return 5;
  int64_t until = now() + 12000;
  while (!atomic_load(&gathered) && now() < until)
    usleep(20000);
  if (!atomic_load(&gathered) || description(pc, answer ? "answer" : "offer"))
    return 6;
  if (!answer && remote(pc, "answer"))
    return 7;
  until = now() + 24500;
  for (;;) {
#ifdef VELA_TRANSPORT_TEST
    if (answer) {
      tr = atomic_load(&tr_in);
      dc = atomic_load(&dc_in);
    }
#endif
    if (atomic_load(&connected) == RTC_CONNECTED && dc >= 0 && tr >= 0 &&
        rtcIsOpen(dc) && rtcIsOpen(tr))
      break;
    if (now() > until || atomic_load(&connected) >= RTC_FAILED)
      return 8;
    usleep(16000);
  }
  if (rtcSetMessageCallback(dc, event_received) < 0)
    return 22;
  int status = exchange(tr, ssrc);
  rtcClosePeerConnection(pc);
  rtcDeletePeerConnection(pc);
  return status;
}
