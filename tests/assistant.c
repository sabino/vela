#define main vela_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
static void complete_test(int task) {
  begin_chat(task);
  assert(chat.task == task);
  while (chat.task && ms() < chat.deadline) {
    struct pollfd polls[] = {
        {chat.out, POLLIN, 0},
        {chat.in, chat.tx && chat.tx->len ? POLLOUT : 0, 0}};
    if (poll(polls, 2, 500) > 0)
      chat_io(polls[0].revents, polls[1].revents);
  }
  fprintf(stderr, "task=%d state=%s reply=%s\n", task, chat.state, chat.reply);
  assert(!chat.task);
}
int main(void) {
  signal(SIGPIPE, SIG_IGN);
  signal(SIGCHLD, SIG_IGN);
  strcpy(chat.question, "Create an example.");
  complete_test(ASK);
  assert(!strcmp(chat.reply, "Fixture complete"));
  assert(*chat.thread);
  sleep(1);
  complete_test(HISTORY);
  assert(chat.count == 1);
  assert(!strcmp(chat.ids[0], chat.thread));
  *chat.reply = 0;
  complete_test(REOPEN);
  assert(!strcmp(chat.reply, "Fixture complete"));
  chat.wav = g_string_sized_new(16000);
  g_string_append(chat.wav, "RIFFxxxxWAVE");
  g_string_set_size(chat.wav, 16000);
  complete_test(TRANSCRIBE);
  assert(!chat.wav && !*draft && strstr(chat.state, "failed"));
  puts("PASS: ARM Codex app server, local response, history, resume and "
       "signed-out voice");
}
