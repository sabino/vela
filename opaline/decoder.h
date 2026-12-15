// SPDX-License-Identifier: GPL-3.0-only
#ifndef OPALINE_DECODER_H
#define OPALINE_DECODER_H
#include <stdbool.h>
#include <stdint.h>

typedef struct OpDecoder OpDecoder;
typedef enum { OP_UA_LINUX, OP_UA_ANDROID, OP_UA_IOS, OP_UA_OPALINE } OpAgent;
// read_at runs serially on the decoder worker. It returns a positive
// byte count (short reads are valid), 0 at EOF or a negative value on
// failure. Poll cancelled(token) while waiting. The token and buffer are
// borrowed for this invocation only.
typedef bool (*OpCancelled)(void *token);
typedef int (*OpReadAt)(void *context, int track, int64_t offset, uint8_t *dst,
                        int size, OpCancelled cancelled, void *token);
typedef struct {
  void *context;
  int64_t size[2]; // Exact byte sizes. Track 1 is zero for muxed video.
  OpReadAt read_at;
  void (*destroy)(void *context);
} OpSource;
typedef enum {
  OP_BUFFERING,
  OP_PLAYING,
  OP_PAUSED,
  OP_ENDED,
  OP_ERROR
} OpStatus;
typedef struct {
  // New image only when data[0] is non-NULL. The decoder owns each
  // plane until the next poll or close. Keep the previous texture otherwise.
  const uint8_t *data[3];
  int linesize[3], width, height, next_ms;
  int64_t position_ms, duration_ms, pts_ms, buffered_ms;
  bool has_audio, nv12; // NV12 uses two planes. Otherwise three-plane IYUV.
  unsigned dropped;
  int late_ms; // how far decoded pictures have fallen behind the audio clock
  const char *error; // static, safe for display, never contains URLs
} OpFrame;

// Call once, after dropping privileges and before creating any threads.
// Optional. Programs that omit this call use only the software decoder.
void op_decoder_configure_device(void);
bool op_decoder_has_device(void);

// One UI thread. Initialize libcurl and SDL audio first. Input strings are
// copied. NULL audio_url selects the audio track in the video container.
// An allocation, URL or worker failure returns NULL. Other errors arrive
// via poll. All playback controls are asynchronous.
OpDecoder *op_decoder_open(const char *video_url, const char *audio_url);
OpDecoder *op_decoder_open_agent(const char *video_url, const char *audio_url,
                                 OpAgent agent);
// On success the decoder owns input->context and calls destroy exactly
// once on the worker during teardown. A NULL result leaves ownership with
// the caller. The struct itself is copied.
OpDecoder *op_decoder_open_source(const OpSource *input);
void op_decoder_pause(OpDecoder *decoder, bool pause);
void op_decoder_seek(OpDecoder *decoder, int64_t ms);
// Replace only the video track for a split stream of the same movie. This
// keeps the audio device and worker. False asks the UI to reopen normally.
bool op_decoder_quality(OpDecoder *decoder, const char *video_url, int64_t ms);
void op_decoder_mute(OpDecoder *decoder, bool muted);
OpStatus op_decoder_poll(OpDecoder *decoder, OpFrame *frame);
void op_decoder_close(OpDecoder *decoder);
// Call once before SDL_Quit and curl_global_cleanup at application exit.
void op_decoder_shutdown(void);
#endif
