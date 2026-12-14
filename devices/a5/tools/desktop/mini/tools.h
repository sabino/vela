static struct tm month(void) {
  struct tm d = tm;
  d.tm_mday = 1;
  d.tm_mon += month_delta;
  d.tm_hour = 12;
  d.tm_isdst = -1;
  mktime(&d);
  return d;
}
static void calendar_view(void) {
  header("Calendar", WHITE, INK);
  struct tm d = month();
  char title[56];
  strftime(title, sizeof title, "%B %Y", &d);
  txt(42, 117, 34, 710, INK, L, W - 359, title);
  button(DOWN, W - 292, 91, 60, 52, BG, BLUE, "‹");
  button(TODAY, W - 220, 91, 106, 52, BG, BLUE, "Today");
  button(UP, W - 102, 91, 60, 52, BG, BLUE, "›");
  const char *n[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  int dx = (W - 72) / 7, dy = (H - 280) / 6;
  for (int i = 0; i < 7; i++)
    txt(36 + (i + .5) * dx, 183, 16, 625,
        (i + monday_start) % 7 == 0 || (i + monday_start) % 7 == 6 ? 0xe84e54
                                                                   : MUTED,
        C, dx, n[(i + monday_start) % 7]);
  int first = (d.tm_wday + 7 - monday_start) % 7;
  struct tm end = d;
  end.tm_mday = 0;
  end.tm_mon++;
  mktime(&end);
  for (int i = 0; i < 6; i++)
    line(32, 207 + dy * i, W - 32, 207 + dy * i, 1, INK, .09);
  for (int i = 1; i <= end.tm_mday; i++) {
    int n = i - 1 + first, cx = 36 + (n % 7 + .5) * dx,
        cy = 207 + (n / 7 + .5) * dy;
    bool today = !month_delta && i == tm.tm_mday, picked = i == selected;
    if (today || picked)
      dot(cx, cy, MIN(25, dy * .42), picked ? BLUE : 0xfc4152, 1);
    txt(cx, cy, 22, 520, today || picked ? WHITE : INK, C, dx, fmt("%d", i));
    struct stat event;
    if (!stat(pref(fmt("event-%04d-%02d-%02d", d.tm_year + 1900, d.tm_mon + 1,
                       i)),
              &event) &&
        event.st_size > 1)
      dot(cx, cy + MIN(28, dy * .43), 3, 0xff3b30, 1);
    hit(DAY + i, cx - dx / 2, cy - dy / 2, dx, dy);
  }
  if (selected) {
    d.tm_mday = selected;
    mktime(&d);
    strftime(title, sizeof title, "%A, %B %e", &d);
    char event[4097];
    day_text(event, sizeof event);
    event[strcspn(event, "\r\n")] = 0;
    txt(43, H - 54, 16, 570, BLUE, L, 241, title);
    txt(288, H - 54, 16, 560, INK, L, W - 480, event);
    button(DAY_EVENT, W - 170, H - 79, 138, 47, BG, BLUE,
           *event ? "Edit event" : "+  Event");
  }
}
#include "timepiece.h"
static int transfer = -1;
static bool game_tab;
static const char *desc[] = {"Length, temperature and weight",
                             "A pocket drawing board",
                             "A quiet countdown for focused work",
                             "Find all eight matching pairs",
                             "Turn out the lights",
                             "Three in a row, solo or together"};
static int pending_remove = -1;
#include "storefront.h"
static void codex_view(void) {
  header("Codex", BG, INK);
  int w = MIN(W - 80, 685), x = (W - w) / 2;
  icon(CODEX, x + 50, 152, 93);
  txt(x + 122, 135, 32, 700, INK, L, w - 130, "Codex");
  txt(x + 122, 177, 17, 490, MUTED, L, w - 280,
      codex_ok ? (logged_in ? "Local sign-in found" : "Ready for sign-in")
               : "CLI unavailable on this system");
  button(SHOW_SETUP, x + w - 136, 127, 132, 50, WHITE, BLUE, "Setup");
  txt(x, 252, 19, 650, INK, L, w, "Workspace");
  row(x, 279, w, "Open terminal session", "~/Projects", CODERUN);
  row(x, 349, w, "Resume a session", "History", RESUME);
  row(x, 419, w, "Open device sign-in", "Browser", DEVICE_URL);
  txt(x, 524, 19, 650, INK, L, w, "Account");
  button(LOGIN, x, 551, w * .56 - 7, 55, BLUE, WHITE,
         "Sign in with device code");
  button(CHECK, x + w * .56 + 7, 551, w * .44 - 7, 55, WHITE, BLUE,
         "Check sign-in");
  if (logged_in)
    button(SIGNOUT, x + w - 136, 218, 132, 46, 0xffe5e9, 0xc32140, "Sign out");
  txt(x + 1, 644, 15, 470, MUTED, L, w,
      "Online service. Only send work you want to share with OpenAI.");
}
