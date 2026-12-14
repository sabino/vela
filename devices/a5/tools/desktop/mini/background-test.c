// Only children created by this test are ever touched.
#define VELA_WL_PASTE "./sample-paste"
#define main desktop_entry
#include "mini.c"
#undef main
#include <assert.h>
static void paste_wait(void) {
  int64_t t = ms() + 5000;
  while (paste_job.pid && ms() < t) {
    paste_step(ms());
    usleep(4000);
  }
  assert(!paste_job.pid);
}
int main(void) {
  alarm(32);
  char root[] = "./isolated-client-XXXXXX";
  config = mkdtemp(root);
  assert(config && !chdir(config));
  assert(g_file_set_contents(VELA_WL_PASTE, "#!/bin/sh\nprintf 'seven'\n", -1,
                             NULL));
  assert(!chmod(VELA_WL_PASTE, 0700));
  if (!session_lock()) {
    edit = CODEX;
    page = CODEX;
    start_edit();
    paste_key();
    assert(paste_job.pid);
    paste_wait();
    assert(!strcmp(input, "seven"));
    paste_key();
    remember_key();
    add("!");
    paste_wait();
    assert(!strcmp(input, "seven!"));
    paste_key();
    locked = true;
    paste_wait();
    assert(!strcmp(input, "seven!"));
    locked = false;
    cancel_edit();
  }
  struct win foreground = {.active = true, .serial = 1};
  strcpy(foreground.key, "desktop/neverball.desktop");
  wins = &foreground;
  launch("/bin/sleep", "25");
  launch("/bin/sleep", "22");
  struct app_job *game = &clients[0], *other = clients + 1;
  assert(game->pid > 1 && other->pid > 1);
  strcpy(game->key, foreground.key);
  game->game = true;
  pid_t a = game->pid, b = other->pid;
  int64_t t = ms();
  page = HOME;
  assert(!strcmp(starting_app(), "Game"));
  const char *alias = other_tux_entry("desktop/supertux2.desktop");
  assert(alias && !strcmp(alias, "desktop/supertux-screenpad.desktop"));
  assert(!strcmp(other_tux_entry(alias), "desktop/supertux2.desktop"));
  background_step(t);
  assert(!game->paused && game->has_window && !starting_app());
  foreground.active = false;
  foreground.minimized = true;
  background_step(t + 1);
  assert(!game->paused);
  background_step(t + 425);
  assert(game_paused(foreground.key));
  int st = 0;
  assert(waitpid(a, &st, WUNTRACED) == a && WIFSTOPPED(st));
  assert(waitpid(b, &st, WUNTRACED | WNOHANG) == 0);
  resume_game(foreground.key);
  assert(waitpid(a, &st, WCONTINUED) == a && WIFCONTINUED(st));
  foreground.closing = true;
  background_step(t + 500);
  background_step(t + 950);
  assert(!game->paused);
  assert(client_signal(game, SIGTERM) && client_signal(other, SIGTERM));
  t = ms() + 3000;
  while ((game->pid || other->pid) && ms() < t) {
    retire_clients();
    usleep(4000);
  }
  assert(!game->pid && !other->pid);
  assert(waitpid(a, NULL, WNOHANG) < 0 && errno == ECHILD);
  assert(waitpid(b, NULL, WNOHANG) < 0 && errno == ECHILD);
  wins = NULL;
  close_clients();
  codex_shutdown();
  reap_helpers(INT64_MAX);
  puts("PASS owned child pause/resume/cleanup, independent client unaffected "
       "and stale clipboard rejected");
}
