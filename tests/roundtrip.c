// Same C client as the tablet with a local mock microphone and speaker.
// Only invoke with the dedicated fixture wrapper.
#define VELA_SU "./server"
#define VELA_MIC "./source"
#define VELA_PLAYER "./speaker"
#define main vela_main
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
int main(int argc, char **argv) {
  assert(geteuid() != 0);
  signal(SIGPIPE, SIG_IGN);
  config = "./prefs";
  W = 1024;
  H = 728;
  page = CODEX;
  tick();
  prefs();
  bool live_test = argc > 1 && !strcmp(argv[1], "voice");
  strcpy(chat.question, "Check the tablet and open Calculator.");
  chat.view = live_test ? RECORD_INFO : 0;
  begin_chat(live_test ? LIVE_VOICE : ASK);
  int64_t limit = ms() + 70000;
  while (chat.task && ms() < limit) {
    struct pollfd f[] = {
        {chat.out, POLLIN, 0},
        {chat.tx->len ? chat.in : -1, POLLOUT, 0},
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
  return 0;
}
