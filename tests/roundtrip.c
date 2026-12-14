// Same C client as the tablet with a local mock microphone and speaker.
// Only invoke with the dedicated fixture wrapper.
#define VELA_SU "./server"
#define VELA_MIC "./source"
#define VELA_PLAYER "./speaker"
static char work[4096];
#define VELA_CHAT_WORKSPACE work
#define main vela_main
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
static void drive_offline(int task) {
  begin_chat(task);
  int64_t deadline = ms() + 40000;
  while (chat.task && ms() < deadline) {
    codex_maintenance(ms());
    struct pollfd f[] = {{chat.out, POLLIN, 0},
                         {chat.tx && chat.tx->len ? chat.in : -1, POLLOUT, 0}};
    if (poll(f, 2, 100) > 0)
      chat_io(f[0].revents, f[1].revents);
  }
  assert(!chat.task);
}
int main(int argc, char **argv) {
  assert(geteuid() != 0);
  signal(SIGPIPE, SIG_IGN);
  assert(getcwd(work, sizeof work));
  config = "./prefs";
  W = 1024;
  H = 728;
  page = CODEX;
  tick();
  prefs();
  bool live_test = argc > 1 && !strcmp(argv[1], "voice");
  if (argc > 1 && !strcmp(argv[1], "direct")) {
    direct_access = true;
    strcpy(chat.question, "Run the local direct-access check.");
    drive_offline(ASK);
    char contents[48];
    load("arm-test.txt", contents, sizeof contents, "");
    if (strcmp(chat.reply, "Fixture complete") ||
        strcmp(contents, "mini-armv7")) {
      fprintf(stderr, "Direct project action failed: %s\n", chat.state);
      return 2;
    }
    puts("PASS app-server ran a real shell write as the project user");
    return 0;
  }
  strcpy(chat.question, "Check the tablet and open Calculator.");
  chat.view = live_test ? RECORD_INFO : 0;
  if (!live_test) {
    const char *fixture =
        "{\"data\":[{\"model\":\"gpt-5.2\",\"isDefault\":true,"
        "\"defaultReasoningEffort\":\"medium\",\"supportedReasoningEfforts\":[{"
        "\"reasoningEffort\":\"low\"},{\"reasoningEffort\":\"medium\"}]}]}";
    J *data = json_tokener_parse(fixture);
    assert(parse_models(data) && models.count == 1 && models.level == 1);
    json_object_put(data);
    chat_action(MODEL_MENU);
    chat_action(EFFORT_SELECT);
    chat_action(MODEL_DONE);
    assert(models.confirmed && !strcmp(models.effort, "low"));
  }
  begin_chat(live_test ? LIVE_VOICE : ASK);
  int64_t limit = ms() + 70000;
  while (chat.task && ms() < limit) {
    codex_maintenance(ms());
    struct pollfd f[] = {
        {chat.out, POLLIN, 0},
        {chat.tx && chat.tx->len ? chat.in : -1, POLLOUT, 0},
        {voice.mic, POLLIN, 0},
        {voice.sound && voice.sound->len ? voice.speaker : -1, POLLOUT, 0}};
    if (poll(f, 4, 100) > 0) {
      if (voice.active)
        live_io(f[2].revents, f[3].revents);
      if (chat.out >= 0)
        chat_io(f[0].revents, f[1].revents);
    }
    device_poll();
    if (live_test && voice.active) {
      struct stat st;
      if (!stat("result.pcm", &st) && st.st_size >= 4800 &&
          !strcmp(chat.reply, "Checked")) {
        assert(!strcmp(voice.transcript, "Hello Vela"));
        locked = true;
        interrupt_audio();
        assert(!voice.active && voice.mic < 0 && voice.speaker < 0 &&
               !chat.task);
        puts("PASS live audio and transcript through app-server, lock ended "
             "voice");
        return 0;
      }
    }
  }
  fprintf(stderr, "Client state %s, page %d\n", chat.state, page);
  if (live_test || strcmp(chat.reply, "Opened") || page != CALC)
    return 1;
  puts("PASS status and calculator launch through app-server");
  assert(*chat.thread);
  go(CODEX);
  char previous[sizeof chat.thread];
  strcpy(previous, chat.thread);
  *chat.reply = *chat.question = 0;
  drive_offline(REOPEN);
  if (strcmp(chat.reply, "Opened") ||
      !strstr(chat.question, "Check the tablet")) {
    fprintf(stderr, "Restore failed: %s\n", chat.state);
    return 1;
  }
  assert(!strcmp(previous, chat.thread));
  puts(
      "PASS conversation restored through thread/resume and thread/turns/list");
  return 0;
}
