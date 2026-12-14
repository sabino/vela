// Experimental Codex realtime transport. PCM is signed 16-bit mono, 24 kHz.
// Capture starts only after the remote session is ready. No recording files.
static struct {
  int mic, speaker, serial, level;
  GPid rec, play;
  bool active, muted;
  int64_t speaking_until, mic_due, output_due;
  GString *sound, *pcm;
  char transcript[512];
} voice = {.mic = -1, .speaker = -1};
#include "voice-transport.h"
static void close_audio_pipe(int *fd, GPid *pid) {
  if (*pid > 0) {
    kill(*pid, SIGKILL);
    waitpid(*pid, NULL, 0);
    g_spawn_close_pid(*pid);
  }
  if (*fd >= 0)
    close(*fd);
  *fd = -1;
  *pid = 0;
}
// The video recorder/player use close_audio_pipe on their own worker.
// Live Voice must return to the Wayland caller without joining a child.
static void stop_voice_pipe(int *fd, GPid *pid) {
  if (*fd >= 0)
    close(*fd);
  *fd = -1;
  retire_helper(*pid, false);
  *pid = 0;
}
static void end_voice(void) {
  peer_stop();
  stop_voice_pipe(&voice.mic, &voice.rec);
  stop_voice_pipe(&voice.speaker, &voice.play);
  if (voice.sound) {
    explicit_bzero(voice.sound->str, voice.sound->len);
    g_string_free(voice.sound, TRUE);
  }
  if (voice.pcm) {
    explicit_bzero(voice.pcm->str, voice.pcm->len);
    g_string_free(voice.pcm, TRUE);
  }
  memset(&voice, 0, sizeof voice);
  voice.mic = voice.speaker = -1;
}
#ifndef VELA_MIC
#define VELA_MIC "/usr/bin/arecord"
#define VELA_PLAYER "/usr/bin/aplay"
#endif
static bool pcm_pipe(bool capture, GPid *child, int *fd, bool video) {
  char *args[] = {capture ? VELA_MIC : VELA_PLAYER,
                  "-q",
                  "-D",
                  capture ? "plughw:iPadMiniMic,0" : "default",
                  "-f",
                  "S16_LE",
                  "-r",
                  "24000",
                  "-c",
                  "1",
                  "-t",
                  "raw",
                  video && capture ? "--buffer-time=240000"
                                   : "--buffer-time=120000",
                  video ? "--period-time=20000" : NULL,
                  NULL};
  if (!video)
    return launch_helper(args, capture ? NULL : fd, capture ? fd : NULL, child,
                         false, capture);
  if (!g_spawn_async_with_pipes(NULL, args, NULL,
                                G_SPAWN_STDERR_TO_DEV_NULL |
                                    G_SPAWN_CLOEXEC_PIPES |
                                    G_SPAWN_DO_NOT_REAP_CHILD,
                                NULL, NULL, child, capture ? NULL : fd,
                                capture ? fd : NULL, NULL, NULL))
    return false;
  if (fcntl(*fd, F_SETFL, O_NONBLOCK) == 0)
    return true;
  close_audio_pipe(fd, child);
  return false;
}
static bool open_audio_pipe(bool capture) {
  if (!foreground_chat() || panel || mic_disabled || chat.task != LIVE_VOICE)
    return false;
  if (capture)
    voice.mic_due = ms() + 6500;
  return pcm_pipe(capture, capture ? &voice.rec : &voice.play,
                  capture ? &voice.mic : &voice.speaker, false);
}
static void realtime_offer(const char *sdp) {
  J *p = obj(), *transport = obj();
  put_s(p, "threadId", chat.thread);
  put_s(p, "outputModality", "audio");
  // Starting a fresh voice conversation should not enumerate recent threads
  // or walk the home directory. A resumed conversation keeps its context.
  if (chat.temporary_voice)
    json_object_object_add(p, "includeStartupContext",
                           json_object_new_boolean(false));
  if (sdp) {
    put_s(transport, "type", "webrtc");
    put_s(transport, "sdp", sdp);
    put_s(p, "version", "v3");
  } else
    put_s(transport, "type", "websocket");
  json_object_object_add(p, "transport", transport);
  request(6, "thread/realtime/start", p);
  chat.deadline = sdp ? ms() + 38000 : MIN(chat.deadline, ms() + 25000);
  status_line("Connecting voice…");
}
static void realtime_start(void) { realtime_offer(NULL); }
#include "voice-signaling.h"
static bool reply_audible(void) {
  return voice.active &&
         ((!peer_enabled() && voice.sound->len) || ms() < voice.speaking_until);
}
static void mic_toggle(void) {
  if (!voice.active || !foreground_chat())
    return;
  if (!voice.muted) {
    stop_voice_pipe(&voice.mic, &voice.rec);
    explicit_bzero(voice.pcm->str, voice.pcm->len);
    g_string_truncate(voice.pcm, 0);
    peer_mute();
    voice.muted = true;
    status_line("Microphone off.");
  } else if (open_audio_pipe(true)) {
    voice.muted = false;
    status_line("Listening…");
  } else
    disconnect_chat("Could not reopen the microphone.");
}
static void live_io(short in, short out) {
  if (!voice.active)
    return;
  if (!foreground_chat() || panel || mic_disabled) {
    disconnect_chat("Voice ended.");
    return;
  }
  if (in & (POLLHUP | POLLERR | POLLNVAL)) {
    disconnect_chat("No microphone. Check the capture driver.");
    return;
  }
  if (out & (POLLHUP | POLLERR | POLLNVAL)) {
    disconnect_chat("Speaker unavailable.");
    return;
  }
  if ((out & POLLOUT) && voice.sound->len) {
    ssize_t n = write(voice.speaker, voice.sound->str, voice.sound->len);
    if (n > 0) {
      g_string_erase(voice.sound, 0, n);
      voice.output_due = voice.sound->len ? ms() + 5000 : 0;
      if (!peer_enabled())
        voice.speaking_until = MAX(ms(), voice.speaking_until) + (n + 47) / 48;
    } else if (n < 0 && errno != EAGAIN && errno != EINTR) {
      disconnect_chat("Playback failed.");
      return;
    }
  }
  if (!(in & POLLIN) || voice.muted)
    return;
  int16_t chunk[2400];
  ssize_t n = read(voice.mic, chunk, sizeof chunk);
  if (n < 0 && (errno == EINTR || errno == EAGAIN))
    return;
  if (n <= 0) {
    disconnect_chat("Microphone disconnected.");
    return;
  }
  voice.mic_due = ms() + 5000;
  if ((!peer_enabled() && voice.sound->len) ||
      ms() < voice.speaking_until + 180 || device.key)
    memset(chunk, 0, n); // Maintain the remote clock without acoustic feedback.
  g_string_append_len(voice.pcm, (char *)chunk, n);
  if (peer_enabled()) {
    int level = 0;
    for (int j = 0; j < n / 2; j++)
      level = MAX(level, abs(chunk[j]));
    level = MIN(28, level / 270);
    if (abs(level - voice.level) > 1 || (!level && voice.level)) {
      voice.level = level;
      if (!reduce)
        stream_paint(false);
    }
    while (voice.pcm->len >= VOICE_FRAME) {
      if (!peer_send(voice.pcm->str, VOICE_FRAME)) {
        disconnect_chat("Voice uplink couldn’t keep up.");
        return;
      }
      g_string_erase(voice.pcm, 0, VOICE_FRAME);
    }
    return;
  }
  if (voice.pcm->len < sizeof chunk)
    return;
  if (chat.tx->len > 128 * 1024) {
    disconnect_chat("Network too slow for voice.");
    return;
  }
  memcpy(chunk, voice.pcm->str, sizeof chunk);
  int peak = 0;
  for (int i = 0; i < 2400; i++)
    peak = MAX(peak, abs(chunk[i]));
  int level = MIN(28, peak / 270);
  bool changed = abs(voice.level - level) > 1 || (!level && voice.level);
  if (changed)
    voice.level = level;
  J *p = obj(), *audio = obj();
  char *data = g_base64_encode((guchar *)chunk, sizeof chunk);
  put_s(audio, "data", data);
  g_free(data);
  g_string_erase(voice.pcm, 0, sizeof chunk);
  json_object_object_add(audio, "sampleRate", json_object_new_int(24000));
  json_object_object_add(audio, "numChannels", json_object_new_int(1));
  json_object_object_add(audio, "samplesPerChannel", json_object_new_int(2400));
  put_s(p, "threadId", chat.thread);
  json_object_object_add(p, "audio", audio);
  request(100 + (voice.serial++), "thread/realtime/appendAudio", p);
  if (changed && !reduce)
    stream_paint(false);
}
static void voice_ready(void) {
  if (voice.active)
    return;
  long available = available_memory_kib();
  if (available >= 0 && available < 32 * 1024) {
    disconnect_chat("Not enough free memory for audio. Try again later.");
    return;
  }
  if (!foreground_chat() || panel || mic_disabled || chat.view != RECORD_INFO ||
      ms() >= chat.deadline || !open_audio_pipe(false) ||
      !open_audio_pipe(true)) {
    disconnect_chat("Audio unavailable. Check ALSA.");
    return;
  }
  chat.deadline = ms() + 120000;
  voice.active = true;
  voice.sound = g_string_new(NULL);
  voice.pcm = g_string_new(NULL);
  status_line("Live audio with OpenAI");
}
static void realtime_event(const char *method, J *params) {
  if (!strcmp(method, "thread/realtime/sdp") && peer_enabled()) {
    peer_answer(str(params, "sdp"));
  } else if (!strcmp(method, "thread/realtime/started") && !voice.active) {
    if (peer_enabled())
      peer_voice.started = true;
    if (!peer_enabled() || peer_voice.ready)
      voice_ready();
  } else if (!strcmp(method, "thread/realtime/outputAudio/delta") &&
             voice.active && !peer_enabled()) {
    J *a = field(params, "audio");
    if (json_object_get_int(field(a, "sampleRate")) != 24000 ||
        json_object_get_int(field(a, "numChannels")) != 1 ||
        strlen(str(a, "data")) > 524288) {
      disconnect_chat("Unsupported voice format.");
      return;
    }
    gsize n;
    guchar *data = g_base64_decode(str(a, "data"), &n);
    if (n % 2 || voice.sound->len + n > 1024 * 1024) {
      g_free(data);
      disconnect_chat("Playback could not keep up.");
      return;
    }
    if (n) {
      if (!voice.sound->len) {
        voice.output_due = ms() + 5000;
        if (ms() >= voice.speaking_until)
          dirty = true;
      }
      g_string_append_len(voice.sound, (char *)data, n);
    }
    g_free(data);
  } else if (!strcmp(method, "thread/realtime/transcript/done")) {
    safe_text(voice.transcript, sizeof voice.transcript, str(params, "text"));
    if (chat.temporary_voice && *voice.transcript)
      safe_text(chat.voice_note, sizeof chat.voice_note, voice.transcript);
    dirty = true;
  } else if (!strcmp(method, "thread/realtime/error")) {
    disconnect_chat(
        "Live voice unavailable. Try dictation or check your account.");
  } else if (!strcmp(method, "thread/realtime/closed"))
    disconnect_chat("Voice ended.");
}
