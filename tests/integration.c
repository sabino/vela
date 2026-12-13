// Run only in an isolated ARM test container, with no device credentials.
#define main vela_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
static void start_client(int task) {
  page = CODEX;
  strcpy(chat.thread, "test-thread");
  chat.task = task;
  chat.tx = g_string_new(NULL);
  chat.rx = g_string_new(NULL);
  chat.deadline = ms() + 60000;
  locked = covered = false;
}
static void tool(const char *name, const char *op, const char *id,
                 const char *value) {
  g_string_truncate(chat.tx, 0);
  J *p = obj(), *a = obj(), *key = json_object_new_int(88);
  put_s(p, "threadId", chat.thread);
  put_s(p, "tool", name);
  put_s(a, "action", op);
  put_s(a, "id", id);
  put_s(a, "value", value);
  json_object_object_add(p, "arguments", a);
  device_call(key, p);
  json_object_put(key);
  json_object_put(p);
}
static void expect_result(bool success, const char *expected) {
  int64_t limit = ms() + 18000;
  while (device.key && ms() < limit) {
    device_poll();
    usleep(5000);
  }
  assert(!device.key);
  J *o = json_tokener_parse(chat.tx->str), *r = field(o, "result");
  assert(o && r && json_object_get_int(field(o, "id")) == 88);
  const char *msg =
      str(json_object_array_get_idx(field(r, "contentItems"), 0), "text");
  if (json_object_get_boolean(field(r, "success")) != success ||
      !strstr(msg, expected)) {
    fprintf(stderr, "expected %s, got %.160s\n", expected, msg);
    abort();
  }
  json_object_put(o);
}
static void check_tools(void) {
  start_client(ASK);
  server_hello();
  assert(strstr(chat.tx->str, "experimentalApi"));
  *chat.thread = 0;
  start_request();
  assert(strstr(chat.tx->str, "vela_device") &&
         strstr(chat.tx->str, "vela_app"));
  strcpy(chat.thread, "test-thread");
  tool("vela_device", "status", "", "");
  expect_result(true, "calculator");
  tool("vela_device", "open", "", "calculator");
  expect_result(true, "Calculator");
  assert(page == CALC);
  go(CODEX);
  tool("vela_device", "open", "", "../../usr/bin/id");
  expect_result(false, "Unknown");
  tool("vela_device", "run", "", "id\nid");
  expect_result(false, "Control");
  locked = true;
  tool("vela_device", "run", "", "id");
  expect_result(false, "unlocked");
  locked = false;
  covered = true;
  tool("vela_device", "run", "", "id");
  expect_result(false, "unlocked");
  covered = false;
  tool("vela_device", "run", "", "touch /tmp/should-never-exist");
  assert(device.key && !device.pid);
  device_allow();
  assert(!device.pid);
  chat_action(DENY_DEVICE);
  expect_result(false, "cancelled");
  assert(access("/tmp/should-never-exist", F_OK));
  tool("vela_device", "run", "", "id -u");
  cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  draw(img);
  cairo_surface_write_to_png(img, "/out/approval.png");
  cairo_surface_destroy(img);
  assert(device.key && !device.pid);
  device.ready = ms() - 1;
  chat_action(ALLOW_DEVICE);
  expect_result(true, "Exit 0\n0");
  tool("vela_device", "run", "", "sleep 5 && touch /tmp/should-never-exist");
  device.ready = ms() - 1;
  device_allow();
  assert(device.pid);
  locked = true;
  interrupt_audio();
  expect_result(false, "cancelled");
  locked = false;
  tool("vela_device", "run", "", "id");
  device.expires = ms();
  device_poll();
  expect_result(false, "cancelled");
  puts("PASS foreground launch, root approval, denial, timeout and lock "
       "cancellation");
  tool("vela_app", "example", "", "");
  expect_result(true, "function icon()");
  tool("vela_app", "create", "../bad", "code");
  expect_result(false, "Check the action");
  char *source = NULL;
  assert(g_file_get_contents("/usr/local/share/vela/counter.lua", &source, NULL,
                             NULL));
  tool("vela_app", "create", "tracker", source);
  expect_result(true, "Installed tracker");
  assert(local_installed("tracker"));
  tool("vela_app", "create", "tracker", source);
  expect_result(false, "already installed");
  tool("vela_app", "update", "tracker", "error('bad test')");
  expect_result(false, "bad test");
  tool("vela_app", "read", "tracker", "");
  expect_result(true, "function test()");
  tool("vela_app", "update", "tracker", source);
  expect_result(true, "Installed tracker");
  tool("vela_app", "list", "", "");
  expect_result(true, "tracker");
  g_free(source);
  disconnect_chat(NULL);
  puts("PASS example, create, icon, validation, conflicts, failed update "
       "preserves app, read, reinstall, list");
}
static void check_voice(void) {
  start_client(LIVE_VOICE);
  realtime_start();
  assert(strstr(chat.tx->str, "websocket") &&
         strstr(chat.tx->str, "outputModality"));
  g_string_truncate(chat.tx, 0);
  int mic[2], spk[2];
  assert(!pipe(mic) && !pipe(spk));
  voice.active = true;
  voice.pcm = g_string_new(NULL);
  voice.sound = g_string_new(NULL);
  voice.mic = mic[0];
  voice.speaker = spk[1];
  int16_t samples[2400], result[2400];
  for (int i = 0; i < 2400; i++)
    samples[i] = i % 336;
  for (int j = 0; j < 2; j++) {
    assert(write(mic[1], samples + j * 1200, 2400) == 2400);
    live_io(POLLIN, 0);
  }
  J *o = json_tokener_parse(chat.tx->str), *p = field(o, "params");
  assert(!strcmp(str(o, "method"), "thread/realtime/appendAudio"));
  assert(json_object_get_int(field(field(p, "audio"), "sampleRate")) == 24000);
  put_s(o, "method", "thread/realtime/outputAudio/delta");
  json_object_object_del(o, "id");
  handle_json(o);
  assert(voice.sound->len == 4800);
  live_io(0, POLLOUT);
  assert(read(spk[0], result, sizeof result) == sizeof result);
  assert(!memcmp(samples, result, sizeof samples));
  json_object_put(o);
  consume_line("{\"method\":\"thread/realtime/transcript/"
               "done\",\"params\":{\"threadId\":\"test-thread\",\"text\":"
               "\"Make an app\"}}");
  assert(!strcmp(voice.transcript, "Make an app"));
  mic_toggle();
  assert(voice.mic == -1 && voice.muted);
  locked = true;
  interrupt_audio();
  assert(!chat.task && voice.mic == -1 && voice.speaker == -1 && !voice.sound);
  close(mic[1]);
  close(spk[0]);
  start_client(LIVE_VOICE);
  consume_line("{\"method\":\"thread/realtime/"
               "error\",\"params\":{\"threadId\":\"test-thread\"}}");
  assert(chat.task == IDLE && strstr(chat.state, "unavailable"));
  puts("PASS 24 kHz PCM byte round trip, transcript, mute, lock teardown and "
       "unavailable service");
}
int main(void) {
  signal(SIGPIPE, SIG_IGN);
  config = "/etc/cascadia";
  inter();
  tick();
  prefs();
  W = 1024;
  H = 728;
  check_tools();
  check_voice();
  assert(access("/tmp/should-never-exist", F_OK));
  return 0;
}
