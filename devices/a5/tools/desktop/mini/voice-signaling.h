// The WebSocket path remains available for API-key providers. A ChatGPT
// account uses the app server's WebRTC v3 flow with its existing sign-in.
static void voice_ready(void);
static bool voice_needs_setup;
static pid_t voice_installer;
static int64_t voice_install_check;
static void voice_install(void) {
  if (offline || !voice_needs_setup || voice_installer || page != CODEX ||
      covered || panel || locked || session_lock() || chat.task)
    return;
  char *argv[] = {"/usr/local/libexec/vela-install-voice", NULL};
  if (!launch_helper(argv, NULL, NULL, &voice_installer, false, false)) {
    voice_installer = 0;
    status_line("Couldn’t start setup.");
    return;
  }
  voice_install_check = ms() + 400;
  status_line("Downloading voice support…");
}
static void voice_install_poll(int64_t now) {
  if (!voice_installer || now < voice_install_check)
    return;
  voice_install_check = now + 850;
  int status = 0;
  int ended = waitpid(voice_installer, &status, WNOHANG);
  if (ended == 0 || (ended < 0 && errno == EINTR))
    return;
  voice_needs_setup = ended < 0 || !WIFEXITED(status) || WEXITSTATUS(status);
  voice_installer = 0;
  if (chat.view == RECORD_INFO && !chat.task)
    status_line(voice_needs_setup ? "Check Wi-Fi and storage, then try again."
                                  : "Voice is ready. Tap Start live voice.");
  dirty = true;
}
static void voice_route(void) {
#ifdef VELA_SU
  realtime_start();
#else
  J *p = obj();
  json_object_object_add(p, "refreshToken", json_object_new_boolean(false));
  request(9, "account/read", p);
  status_line("Checking voice connection…");
#endif
}
static void voice_account(J *res) {
  if (chat.task != LIVE_VOICE || voice.active || peer_enabled())
    return;
  const char *kind = str(field(res, "account"), "type");
  if (!g_ascii_strncasecmp(kind, "chatgpt", 7)) {
    if (!foreground_chat() || panel || mic_disabled || session_lock()) {
      disconnect_chat("Voice cancelled.");
      return;
    }
#ifdef VELA_TEST_PEER
    char *args[] = {VELA_TEST_PEER, NULL};
#else
    if (access("/usr/local/lib/vela-rtc-024/ready", R_OK) &&
        access("/usr/lib/libdatachannel.so.0.24", R_OK)) {
      voice_needs_setup = true;
      disconnect_chat("Install the audio libraries to use live voice.");
      return;
    }
    char *args[] = {"/usr/local/libexec/mini-session", "peer", NULL};
#endif
    if (!launch_helper(args, &peer_voice.in, &peer_voice.out, &peer_voice.pid,
                       true, false)) {
      disconnect_chat("Couldn’t start the voice connection.");
      return;
    }
    peer_voice.rx = g_string_sized_new(2048);
    peer_voice.tx = g_string_sized_new(2048);
    chat.deadline = ms() + 42000;
    status_line("Opening a voice connection…");
  } else
    realtime_start();
}
static void peer_answer(const char *s) {
  if (!peer_enabled() || !peer_voice.offered || peer_voice.answered || !*s ||
      strlen(s) > 65535) {
    disconnect_chat("Invalid voice response.");
    return;
  }
  J *o = obj();
  put_s(o, "answer", s);
  g_string_append(peer_voice.tx,
                  json_object_to_json_string_ext(o, JSON_C_TO_STRING_PLAIN));
  g_string_append_c(peer_voice.tx, '\n');
  json_object_put(o);
  peer_voice.answered = true;
  status_line("Connecting audio…");
}
static void peer_description(const char *line) {
  J *data = json_tokener_parse(line);
  const char *s = str(data, "offer");
  if (!peer_voice.offered && *s && strlen(s) <= 65535) {
    peer_voice.offered = true;
    realtime_offer(s);
  } else if (peer_voice.answered && !peer_voice.ready && !peer_voice.tx->len &&
             !strcmp(str(data, "transport"), "ready")) {
    peer_voice.ready = true;
    if (peer_voice.started)
      voice_ready();
  } else
    disconnect_chat("Couldn’t negotiate voice.");
  if (data)
    json_object_put(data);
}
static void peer_audio(const void *data, size_t length) {
  if (!length || !voice.active || !voice.sound)
    return;
  if (voice.sound->len + length > VOICE_BACKLOG * 2) {
    disconnect_chat("Voice playback couldn’t keep up.");
    return;
  }
  if (!voice.sound->len)
    voice.output_due = ms() + 5000;
  g_string_append_len(voice.sound, data, length);
  // A remote peer can keep sending digital silence between utterances.
  // Only audible output should duck the microphone and animate the orb.
  const uint8_t *p = data;
  for (size_t i = 0; i + 1 < length; i += 2) {
    int16_t sample;
    memcpy(&sample, p + i, 2);
    if (abs((int)sample) > 180) {
      if (ms() >= voice.speaking_until)
        dirty = true;
      voice.speaking_until = ms() + (voice.sound->len + 47) / 48 + 65;
      break;
    }
  }
}
static void peer_io(short input, short output) {
  if (!peer_enabled())
    return;
  if (chat.task != LIVE_VOICE || !foreground_chat() || panel || mic_disabled ||
      session_lock()) {
    disconnect_chat("Voice ended.");
    return;
  }
  if ((input | output) & (POLLERR | POLLNVAL | POLLHUP)) {
    disconnect_chat(peer_voice.ready
                        ? "Voice connection closed."
                        : "Voice unavailable. Check Wi-Fi or try dictation.");
    return;
  }
  peer_write(output);
  if (!peer_enabled() || !(input & POLLIN))
    return;
  for (int batch = 0; batch < 8 && peer_enabled(); batch++) {
    uint8_t data[8192];
    ssize_t n = read(peer_voice.out, data, sizeof data);
    if (n < 0 && (errno == EINTR || errno == EAGAIN))
      break;
    if (n <= 0) {
      disconnect_chat("Voice connection closed.");
      break;
    }
    if (peer_voice.ready) {
      peer_audio(data, n);
      continue;
    }
    g_string_append_len(peer_voice.rx, (const char *)data, n);
    if (peer_voice.rx->len > 96000) {
      disconnect_chat("Voice response was too large.");
      break;
    }
    char *line = peer_voice.rx->str,
         *nl = memchr(line, '\n', peer_voice.rx->len);
    if (!nl)
      continue;
    size_t consumed = nl - line + 1;
    *nl = 0;
    peer_description(line);
    if (!peer_enabled())
      break;
    if (peer_voice.ready && consumed < peer_voice.rx->len)
      peer_audio(line + consumed, peer_voice.rx->len - consumed);
    if (peer_enabled()) {
      explicit_bzero(peer_voice.rx->str, peer_voice.rx->len);
      g_string_truncate(peer_voice.rx, 0);
    }
  }
}
