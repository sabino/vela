// Host or ARM Linux. No network, account, Wayland display or audio device.
// Each executable is an inert, disposable process in a private directory.
#define VELA_SU "./server"
#define VELA_MIC "./microphone"
#define VELA_PLAYER "./speaker"
#define VELA_TEST_PEER "./peer"
#define VELA_WL_COPY "./clipboard"
#define VELA_WL_PASTE "./paste"
#define main vela_entry
#include "mini.c"
#undef main
#include <assert.h>

static void fake_helper(const char *name, const char *body) {
  GError *error = NULL;
  if (!g_file_set_contents(name, body, -1, &error)) {
    fprintf(stderr, "Cannot create fixture %s: %s\n", name,
            error ? error->message : "unknown error");
    g_clear_error(&error);
    abort();
  }
  assert(!chmod(name, 0700));
}
static void drain_voice_helpers(void) {
  int64_t until = ms() + 5000;
  while (closing_count && ms() < until) {
    reap_helpers(ms());
    if (closing_count)
      usleep(5000);
  }
  assert(!closing_count);
}
static void fake_voice(bool resume) {
  locked = covered = false;
  page = CODEX;
  chat.view = RECORD_INFO;
  strcpy(chat.thread, resume ? "saved" : "");
  begin_chat(LIVE_VOICE);
  assert(chat.task == LIVE_VOICE && chat.pid > 1);
  assert(chat.in >= 0 && chat.out >= 0 && chat.tx && chat.rx);
  assert((fcntl(chat.in, F_GETFL) & O_NONBLOCK) &&
         (fcntl(chat.out, F_GETFL) & O_NONBLOCK));
  assert(!voice.rec && !voice.play);
  assert(chat.deadline - chat.since == 45000);
  g_string_truncate(chat.tx, 0);
  start_request();
  J *request_json = json_tokener_parse(chat.tx->str);
  assert(request_json);
  J *params = field(request_json, "params");
  assert(params);
  if (resume) {
    assert(!strcmp(str(request_json, "method"), "thread/resume"));
    assert(!strcmp(str(params, "threadId"), "saved"));
    assert(!field(params, "ephemeral"));
  } else {
    assert(!strcmp(str(request_json, "method"), "thread/start"));
    assert(json_object_get_boolean(field(params, "ephemeral")));
    strcpy(chat.thread, "temporary");
  }
  json_object_put(request_json);
  g_string_truncate(chat.tx, 0);
  realtime_start();
  request_json = json_tokener_parse(chat.tx->str);
  assert(request_json);
  params = field(request_json, "params");
  assert(!strcmp(str(request_json, "method"), "thread/realtime/start"));
  assert(resume ? !field(params, "includeStartupContext")
                : (field(params, "includeStartupContext") &&
                   !json_object_get_boolean(
                       field(params, "includeStartupContext"))));
  json_object_put(request_json);
  assert(chat.deadline - ms() <= 25000);
}
static void start_fake_audio(void) {
  realtime_event("thread/realtime/started", NULL);
  assert(voice.active && voice.rec > 1 && voice.play > 1);
  assert(voice.mic >= 0 && voice.speaker >= 0);
  assert(voice.mic_due > ms());
}
static void poll_peer(void) {
  struct pollfd f[] = {{peer_voice.out, POLLIN, 0},
                       {peer_voice.tx->len ? peer_voice.in : -1, POLLOUT, 0}};
  if (poll(f, 2, 100) > 0)
    peer_io(f[0].revents, f[1].revents);
}
static void test_audio_route(void) {
  // The account selects the transport. A signalling acknowledgement
  // alone must never turn on the microphone.
  assert(mkfifo("mic-in", 0600) == 0 && mkfifo("out-pcm", 0600) == 0);
  int mic = open("mic-in", O_RDWR | O_NONBLOCK | O_CLOEXEC);
  int sink = open("out-pcm", O_RDWR | O_NONBLOCK | O_CLOEXEC);
  assert(mic >= 0 && sink >= 0);
  fake_helper("microphone", "#!/bin/sh\nexec cat mic-in\n");
  fake_helper("speaker", "#!/bin/sh\nexec cat >out-pcm\n");
  fake_voice(false);
  g_string_truncate(chat.tx, 0);
  J *account = json_tokener_parse("{\"account\":{\"type\":\"chatgpt\"}}");
  voice_account(account);
  json_object_put(account);
  assert(peer_enabled() && !voice.active && !voice.rec && !voice.play);
  pid_t pid = peer_voice.pid;
  int64_t deadline = ms() + 5000;
  while (peer_enabled() && !peer_voice.offered && ms() < deadline)
    poll_peer();
  assert(peer_voice.offered && !voice.active);
  J *req = json_tokener_parse(chat.tx->str);
  J *params = field(req, "params");
  assert(!strcmp(str(params, "version"), "v3"));
  assert(!strcmp(str(field(params, "transport"), "type"), "webrtc"));
  assert(!strcmp(str(field(params, "transport"), "sdp"), "local-offer"));
  assert(!json_object_get_boolean(field(params, "includeStartupContext")));
  json_object_put(req);
  realtime_event("thread/realtime/started", NULL);
  assert(peer_voice.started && !voice.active && !voice.rec && !voice.play);
  J *answer = json_tokener_parse("{\"sdp\":\"local-answer\"}");
  realtime_event("thread/realtime/sdp", answer);
  json_object_put(answer);
  while (peer_enabled() && !voice.active && ms() < deadline)
    poll_peer();
  assert(peer_voice.ready && voice.active && voice.rec && voice.play);
  assert(voice_bridge && voice_bridge->thread && !peer_voice.tx &&
         !peer_voice.rx);
  // The Wayland loop does no media work. Simulate a busy UI while both
  // directions continue to run and the first audio packet is delivered.
  int16_t tone[PCM_SAMPLES] = {0}, received[PCM_SAMPLES];
  for (int active = 0; active <= 1; active++) {
    tone[0] = active ? 3240 : 0;
    struct pollfd f = {sink, POLLIN, 0};
    assert(write(mic, tone, PCM_BYTES) == PCM_BYTES);
    assert(poll(&f, 1, 2500) == 1);
    assert(read(sink, received, PCM_BYTES) == PCM_BYTES);
    assert(!memcmp(received, tone, PCM_BYTES));
    // Pipe delivery wakes the reader before the media worker can finish
    // measuring the same frame. Synchronize the fixture with that commit.
    // Keep both the byte comparison and the actual UI assertion.
    int64_t committed_by = ms() + 1000;
    while (g_atomic_int_get(&voice_bridge->playback_commits) < active + 1 &&
           ms() < committed_by)
      usleep(500);
    assert(g_atomic_int_get(&voice_bridge->playback_commits) == active + 1);
    codex_maintenance(ms());
    assert(reply_audible() == !!active);
  }
  mic_toggle();
  assert(voice.muted && !voice.rec && voice_bridge && voice_bridge->mic == -1);
  assert(voice_bridge->thread);
  locked = true;
  codex_maintenance(ms());
  assert(!chat.task && !voice.active && !peer_enabled() && !voice.play);
  locked = false;
  drain_voice_helpers();
  assert(waitpid(pid, NULL, WNOHANG) == -1 && errno == ECHILD);
  assert(!voice_bridge);
  close(mic);
  close(sink);
  assert(!unlink("mic-in") && !unlink("out-pcm"));
  fake_helper("microphone", "#!/bin/sh\nexec sleep 30\n");
  fake_helper("speaker", "#!/bin/sh\nexec sleep 30\n");
  puts("PASS WebRTC v3, readiness, silent and audible replies, mute and lock");
}
static void check_voice_lifecycle(void) {
  fake_voice(false);
  start_fake_audio();
  mic_toggle();
  assert(voice.muted && !voice.rec && voice.mic < 0);
  mic_toggle();
  assert(!voice.muted && voice.rec > 1);
  consume_line("{\"method\":\"thread/realtime/transcript/done\",\"params\":"
               "{\"threadId\":\"temporary\",\"text\":\"Test transcript\"}}");
  strcpy(chat.reply, "Temporary handoff");
  pid_t service = chat.pid, mic = voice.rec, speaker = voice.play;
  stop_turn();
  assert(!chat.task && !voice.rec && !voice.play && !chat.pid);
  assert(!*chat.thread && !*chat.reply &&
         !strcmp(chat.voice_note, "Test transcript"));
  interrupt_audio();
  assert(!*chat.voice_note);
  drain_voice_helpers();
  assert(waitpid(service, NULL, WNOHANG) == -1 && errno == ECHILD);
  assert(waitpid(mic, NULL, WNOHANG) == -1 && errno == ECHILD);
  assert(waitpid(speaker, NULL, WNOHANG) == -1 && errno == ECHILD);
  assert(kill(-service, 0) == -1 && errno == ESRCH);
  assert(kill(-mic, 0) == -1 && errno == ESRCH);
  assert(kill(-speaker, 0) == -1 && errno == ESRCH);

  fake_voice(true);
  start_fake_audio();
  locked = true;
  codex_maintenance(ms());
  assert(!voice.active && !chat.task && !chat.pid && !voice.rec && !voice.play);
  assert(!strcmp(chat.thread, "saved"));
  drain_voice_helpers();

  fake_voice(false);
  locked = true;
  realtime_event("thread/realtime/started", NULL);
  assert(!chat.task && !voice.rec && !voice.play && !*chat.thread);
  drain_voice_helpers();

  fake_voice(false);
  chat.deadline = ms() - 1;
  codex_maintenance(ms());
  assert(!chat.task && !voice.rec && !voice.play && !*chat.thread);
  drain_voice_helpers();

  fake_voice(false);
  start_fake_audio();
  voice.mic_due = ms() - 1;
  codex_maintenance(ms());
  assert(!chat.task && strstr(chat.state, "microphone"));
  drain_voice_helpers();

  fake_voice(false);
  start_fake_audio();
  voice.output_due = ms() - 1;
  codex_maintenance(ms());
  assert(!chat.task && strstr(chat.state, "Speaker"));
  drain_voice_helpers();

  fake_voice(false);
  start_fake_audio();
  live_io(0, POLLERR);
  assert(!chat.task && !voice.rec && strstr(chat.state, "Speaker"));
  drain_voice_helpers();

  fake_voice(false);
  chat_io(0, POLLERR);
  assert(!chat.task && !chat.pid);
  drain_voice_helpers();

  begin_chat(CAPTURE);
  assert(chat.task == CAPTURE && chat.pid > 1 && chat.in < 0 && chat.out >= 0);
  covered = true;
  codex_maintenance(ms());
  assert(!chat.task && !chat.pid && !chat.wav);
  covered = false;
  drain_voice_helpers();
}
static void check_helper_lifecycle(void) {
  int tmp = open("/dev/null", O_RDONLY);
  assert(tmp >= 0);
  int extra = fcntl(tmp, F_DUPFD, 60);
  close(tmp);
  assert(extra >= 60);
  char command[180];
  snprintf(command, sizeof command,
           "test ! -e /proc/self/fd/%d || exit 90; printf ready; exec sleep 30",
           extra);
  char *args[] = {"/bin/sh", "-c", command, NULL};
  pid_t child;
  int fd;
  assert(launch_helper(args, NULL, &fd, &child, true, false));
  close(extra);
  struct pollfd awake = {fd, POLLIN, 0};
  assert(poll(&awake, 1, 5000) > 0 && (awake.revents & POLLIN));
  char marker[5];
  assert(read(fd, marker, sizeof marker) == 5 && !memcmp(marker, "ready", 5));
  close(fd);
  retire_helper(child, true);
  assert(closing_count == 1);
  assert(codex_poll_timeout(-1, ms()) > 0);
  reap_helpers(ms() + 9000);
  drain_voice_helpers();
}
static void check_clipboard_bytes(void) {
  char contents[24577];
  for (unsigned i = 0; i < sizeof contents - 1; i++)
    contents[i] = 'A' + i % 26;
  contents[sizeof contents - 1] = 0;
  copy_text(contents);
  assert(copy_job.pid > 1);
  char *got = NULL;
  gsize n = 0;
  int64_t stop = ms() + 5000;
  while (ms() < stop) {
    codex_maintenance(ms());
    if (copy_job.fd < 0 && g_file_get_contents("copied", &got, &n, NULL))
      break;
    usleep(5000);
  }
  assert(got && n == strlen(contents) && !memcmp(got, contents, n));
  g_free(got);
  assert(copy_job.pid > 1 && !copy_job.text);
  locked = true;
  codex_maintenance(ms());
  assert(!copy_job.pid && copy_job.fd < 0);
  drain_voice_helpers();
}
static void fixture_selection(void) {
  cairo_surface_t *canvas =
      cairo_image_surface_create(CAIRO_FORMAT_RGB24, 440, 96);
  draw_start(canvas);
  text_begin_frame();
  text_field(FIELD_INPUT, (VelaRect){0, 0, 420, 80}, input, 18, 500, INK, WHITE,
             false, false);
  text_end_frame();
  draw_end();
  cairo_surface_destroy(canvas);
}
static void check_selection_clipboard(void) {
  // The fake selection owner is the same inert helper as in the byte test.
  // Both directions use files in this fixture, never the live clipboard.
  fake_helper("paste", "#!/bin/sh\nexec cat copied\n");
  locked = covered = false;
  W = 768;
  H = 984;
  page = edit = CODEX;
  strcpy(input, "Café by the sea");
  note.cursor = strlen("Café");
  fixture_selection();
  selection.view.anchor = 0;
  assert(text_shortcut(XKB_KEY_x, true, false));
  gint64 deadline = ms() + 3500;
  while (ms() < deadline && (copy_job.fd >= 0 || access("copied", F_OK))) {
    codex_maintenance(ms());
    usleep(3000);
  }
  assert(!strcmp(input, " by the sea") && note.cursor == 0);
  fixture_selection();
  assert(text_shortcut(XKB_KEY_v, true, false));
  while (ms() < deadline && paste_job.pid) {
    codex_maintenance(ms());
    usleep(3000);
  }
  assert(!paste_job.pid && !strcmp(input, "Café by the sea"));
  assert(text_shortcut(XKB_KEY_z, true, false));
  assert(!strcmp(input, " by the sea"));
  assert(text_shortcut(XKB_KEY_z, true, true));
  assert(!strcmp(input, "Café by the sea"));
  fixture_selection();
  assert(text_shortcut(XKB_KEY_a, true, false));
  assert(text_shortcut(XKB_KEY_v, true, false));
  editor_move(-1, false);
  while (ms() < deadline && paste_job.pid) {
    codex_maintenance(ms());
    usleep(3000);
  }
  assert(!paste_job.pid && !strcmp(input, "Café by the sea"));
  clipboard_stop(false);
  drain_voice_helpers();
  cancel_edit();
  assert(!unlink("paste"));
  puts("PASS UTF-8 cut, paste, undo, redo and changed-caret rejection");
}
static void check_serial_start(void) {
  page = CODEX;
  locked = covered = false;
  begin_chat(MODEL_LIST);
  assert(chat.pid > 1);
  pid_t first = chat.pid;
  disconnect_chat(NULL);
  assert(draining_server == first);
  begin_chat(MODEL_LIST);
  assert(!chat.pid && chat.waiting_for_exit && chat.task == MODEL_LIST);
  assert(kill(first, 0) == 0);
  stop_turn();
  assert(!chat.task && !chat.waiting_for_exit);
  begin_chat(MODEL_LIST);
  assert(chat.waiting_for_exit);
  helper_kill(first);
  int64_t end = ms() + 5000;
  while (chat.waiting_for_exit && ms() < end) {
    codex_maintenance(ms());
    usleep(5000);
  }
  assert(!draining_server && !chat.waiting_for_exit && chat.pid > 1);
  assert(waitpid(first, NULL, WNOHANG) == -1 && errno == ECHILD);
  stop_turn();
  drain_voice_helpers();
  assert(!draining_server);
}
int main(void) {
  signal(SIGPIPE, SIG_IGN);
  assert(!session_lock());
  assert(!service_fits(96 * 1024, false));
  assert(service_fits(230 * 1024, false));
  assert(!service_fits(230 * 1024, true));
  assert(service_fits(260 * 1024, true));
  assert(service_fits(-1, true));
  int parent = open(".", O_DIRECTORY | O_RDONLY | O_CLOEXEC);
  assert(parent >= 0);
  char dir[] = "./vela-process-XXXXXX";
  assert(mkdtemp(dir) && !chdir(dir));
  fake_helper("server", "#!/bin/sh\nexec sleep 30\n");
  fake_helper("microphone", "#!/bin/sh\nexec sleep 30\n");
  fake_helper("speaker", "#!/bin/sh\nexec sleep 30\n");
  fake_helper("peer",
              "#!/bin/sh\nprintf '%s\\n' '{\"offer\":\"local-offer\"}'\n"
              "read line\ncase \"$line\" in *local-answer*) ;;*)exit 2;;esac\n"
              "printf '%s\\n' '{\"transport\":\"ready\"}'\nexec cat\n");
  fake_helper("clipboard", "#!/bin/sh\nset -e\ntest \"$1\" = --foreground\n"
                           "cat > copying\nmv copying copied\nexec sleep 30\n");
  pid_t unrelated = fork();
  assert(unrelated >= 0);
  if (!unrelated)
    _exit(43);
  check_helper_lifecycle();
  check_serial_start();
  test_audio_route();
  check_voice_lifecycle();
  check_clipboard_bytes();
  assert(!unlink("copied"));
  check_selection_clipboard();
  int status;
  assert(waitpid(unrelated, &status, 0) == unrelated && WIFEXITED(status) &&
         WEXITSTATUS(status) == 43);
  codex_shutdown();
  drain_voice_helpers();
  assert(!unlink("server") && !unlink("microphone") && !unlink("speaker"));
  assert(!unlink("peer"));
  assert(!unlink("clipboard") && !unlink("copied"));
  assert(!fchdir(parent) && !close(parent) && !rmdir(dir));
  puts("PASS voice startup, mute, temporary and durable sessions, lock, "
       "timeout, child ownership, clipboard bytes and memory guard");
  return 0;
}
