#define main vela_entry
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
// Exercise production credential handling in the disposable ARM test
// image, before the app server fixture starts. No account files are read.
static void check_service_identity(void) {
  codex_device_init();
  assert(codex_device.uid && codex_device.gid);
  int nullfd = open("/dev/null", O_RDONLY);
  assert(nullfd >= 0);
  int inherited = fcntl(nullfd, F_DUPFD, 55);
  assert(inherited >= 55);
  close(nullfd);
  assert(!setenv("VELA_INHERIT_TEST", "parent-only", 1));
  char command[800];
  int len = snprintf(
      command, sizeof command,
      "test \"$(id -un)\" = codexmini && test \"$(id -u)\" = %u && "
      "test \"$(id -g)\" = %u && "
      "grep -q '^Groups:[[:space:]]*$' /proc/self/status && "
      "test \"$(pwd)\" = /home/mini/Projects && "
      "test \"$HOME\" = /home/mini && test \"$USER\" = codexmini && "
      "test \"$LOGNAME\" = codexmini && test \"$SHELL\" = /bin/sh && "
      "test \"$PATH\" = /usr/local/bin:/usr/bin:/bin && "
      "test -z \"$VELA_INHERIT_TEST\" && test ! -e /proc/self/fd/%d && "
      "printf checked",
      (unsigned)codex_device.uid, (unsigned)codex_device.gid, inherited);
  assert(len > 0 && (size_t)len < sizeof command);
  char *args[] = {"/bin/sh", "-ec", command, NULL};
  int output;
  pid_t pid;
  assert(launch_helper(args, NULL, &output, &pid, true, false));
  close(inherited);
  unsetenv("VELA_INHERIT_TEST");
  struct pollfd p = {output, POLLIN, 0};
  assert(poll(&p, 1, 10000) > 0);
  char marker[7];
  assert(read(output, marker, sizeof marker) == 7 &&
         !memcmp(marker, "checked", 7));
  close(output);
  int status;
  assert(waitpid(pid, &status, 0) == pid && WIFEXITED(status) &&
         !WEXITSTATUS(status));
  puts("PASS codexmini identity, zero supplementary groups, clean environment, "
       "workspace and private descriptors");
}
static void complete_test(int task) {
  begin_chat(task);
  if (chat.task != task)
    fprintf(stderr, "start refused task=%d available=%ld KiB status=%s\n", task,
            available_memory_kib(), chat.state);
  assert(chat.task == task);
  while (chat.task && ms() < chat.deadline) {
    codex_maintenance(ms());
    struct pollfd polls[] = {
        {chat.out, POLLIN, 0},
        {chat.in, chat.tx && chat.tx->len ? POLLOUT : 0, 0}};
    if (poll(polls, 2, device.key ? 20 : 500) > 0)
      chat_io(polls[0].revents, polls[1].revents);
    device_poll();
  }
  fprintf(stderr, "task=%d state=%s reply=%s\n", task, chat.state, chat.reply);
  assert(!chat.task);
}
int main(void) {
  signal(SIGPIPE, SIG_IGN);
  page = CODEX;
  W = 1024;
  H = 728;
  config = "/etc/cascadia";
  check_service_identity();
#ifdef CHECK_SETUP
  action(SHOW_ACCOUNT);
  action(SHOW_SETUP);
  assert(chat.view == SHOW_SETUP && skill_count() == 4);
  complete_test(SELF_CHECK);
  assert(shell_check == 1);
  puts("PASS Setup workspace checks passed with four skills");
  action(SHOW_CHAT);
#endif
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
#ifndef CHECK_SETUP
  assert(page == CALC);
  go(CODEX);
  strcpy(chat.question, "Change the heading to This week.");
  *chat.reply = 0;
  complete_test(ASK);
  assert(!strcmp(chat.reply, "Fixture complete"));
#endif
  chat.wav = g_string_sized_new(16000);
  g_string_append(chat.wav, "RIFFxxxxWAVE");
  g_string_set_size(chat.wav, 16000);
  complete_test(TRANSCRIBE);
  assert(!chat.wav && !*draft && strstr(chat.state, "failed"));
  puts("PASS: ARM Codex app server, local response, history, resume and "
       "signed-out voice");
}
