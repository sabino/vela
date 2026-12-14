// Experimental Codex realtime transport. PCM is signed 16-bit mono, 24 kHz.
// Capture starts only after the remote session is ready. No recording files.
static struct {
  int mic, speaker, serial, level;
  GPid rec, play;
  bool active, muted;
  int64_t speaking_until;
  GString *sound, *pcm;
  char transcript[512];
} voice = {.mic = -1, .speaker = -1};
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
static void end_voice(void) {
  close_audio_pipe(&voice.mic, &voice.rec);
  close_audio_pipe(&voice.speaker, &voice.play);
  if (voice.sound)
    g_string_free(voice.sound, TRUE);
  if (voice.pcm)
    g_string_free(voice.pcm, TRUE);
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
  return pcm_pipe(capture, capture ? &voice.rec : &voice.play,
                  capture ? &voice.mic : &voice.speaker, false);
}
static void realtime_start(void) {
  J *p = obj(), *transport = obj();
  put_s(p, "threadId", chat.thread);
  put_s(p, "outputModality", "audio");
  put_s(transport, "type", "websocket");
  json_object_object_add(p, "transport", transport);
  request(6, "thread/realtime/start", p);
  status_line("Connecting voice…");
}
static void mic_toggle(void) {
  if (!voice.active || !foreground_chat())
    return;
  if (!voice.muted) {
    close_audio_pipe(&voice.mic, &voice.rec);
    g_string_truncate(voice.pcm, 0);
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
  if (!foreground_chat()) {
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
  if (voice.sound->len || ms() < voice.speaking_until + 180 || device.key)
    memset(chunk, 0, n); // Maintain the remote clock without acoustic feedback.
  g_string_append_len(voice.pcm, (char *)chunk, n);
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
  voice.level = MIN(28, peak / 270);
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
  dirty = true;
}
static void realtime_event(const char *method, J *params) {
  if (!strcmp(method, "thread/realtime/started") && !voice.active) {
    if (!foreground_chat() || !open_audio_pipe(false) ||
        !open_audio_pipe(true)) {
      disconnect_chat("Audio unavailable. Check ALSA.");
      return;
    }
    voice.active = true;
    voice.sound = g_string_new(NULL);
    voice.pcm = g_string_new(NULL);
    status_line("Live audio with OpenAI");
  } else if (!strcmp(method, "thread/realtime/outputAudio/delta") &&
             voice.active) {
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
    if (n)
      g_string_append_len(voice.sound, (char *)data, n);
    g_free(data);
  } else if (!strcmp(method, "thread/realtime/transcript/done")) {
    safe_text(voice.transcript, sizeof voice.transcript, str(params, "text"));
    dirty = true;
  } else if (!strcmp(method, "thread/realtime/error")) {
    disconnect_chat(
        "Live voice unavailable. Try dictation or check your account.");
  } else if (!strcmp(method, "thread/realtime/closed"))
    disconnect_chat("Voice ended.");
}
