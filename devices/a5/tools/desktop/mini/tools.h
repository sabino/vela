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
    txt(36 + (i + .5) * dx, 183, 16, 625, i == 0 || i == 6 ? 0xe84e54 : MUTED,
        C, dx, n[i]);
  int first = d.tm_wday;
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
    hit(DAY + i, cx - dx / 2, cy - dy / 2, dx, dy);
  }
  if (selected) {
    d.tm_mday = selected;
    mktime(&d);
    strftime(title, sizeof title, "%A, %B %e", &d);
    txt(W / 2, H - 53, 17, 580, BLUE, C, W - 80, title);
  }
}
static void clock_view(void) {
  header("Clock", 0x10111a, WHITE);
  txt(W / 2, H * .278, 106, 340, WHITE, C, W - 50, when);
  txt(W / 2, H * .398, 22, 510, 0xbfcbdf, C, W - 50,
      fmt("%s, %s %d", day, mon, tm.tm_mday));
  int x = (W - 510) / 2, y = H * .51;
  box(x, y, 510, 247, 31, 0x232633, 1);
  txt(W / 2, y + 39, 19, 550, 0xc9cedb, C, 470, "Stopwatch");
  int64_t secs = (elapsed + (watch_at ? ms() - watch_at : 0)) / 1000;
  txt(W / 2, y + 102, 54, 435, WHITE, C, 463,
      fmt("%02lld:%02d:%02d", (long long)secs / 3600, (int)(secs / 60 % 60),
          (int)secs % 60));
  button(RESET, x + 30, y + 163, 216, 54, 0x393d4c, WHITE, "Reset");
  button(TIMER, x + 264, y + 163, 216, 54, watch_at ? 0x712532 : 0x114b39,
         watch_at ? 0xffb3bb : 0x75ffb0,
         watch_at  ? "Stop"
         : elapsed ? "Resume"
                   : "Start");
}
static int transfer = -1;
static bool game_tab;
static const char *desc[] = {"Length, temperature and weight",
                             "A pocket drawing board",
                             "A quiet countdown for focused work",
                             "Find all eight matching pairs",
                             "Turn out the lights",
                             "Three in a row, solo or together"};
static int pending_remove = -1;
static void appstore(void) {
  header("App Store", WHITE, INK);
  int w = MIN(W - 80, 800), x = (W - w) / 2;
  txt(x, 109, 31, 720, INK, L, w - 280, "Vela Store");
  segment(APPTAB, x + w - 247, 85, 120, "Apps", !game_tab);
  segment(GAMETAB, x + w - 121, 85, 121, "Games", game_tab);
  grad(x, 151, w, 156, 25, game_tab ? 0x0a263b : 0x2430b3,
       game_tab ? 0x00625e : 0x5e42e9);
  cairo_save(g);
  path(x, 151, w, 156, 25);
  cairo_clip(g);
  for (int j = 0; j < 6; j++)
    ring(x + w - 111, 218, 42 + j * 25, 13, 1, 0xc3dfff, .14);
  cairo_restore(g);
  icon(game_tab ? GLOW : STORE, x + w - 110, 230, 101);
  txt(x + 29, 199, 29, 700, WHITE, L, w - 220,
      game_tab ? "Pocket arcade" : "Small essentials");
  txt(x + 30, 246, 17, 480, 0xe3eaff, L, w - 210,
      game_tab ? "Three touch games. No accounts or ads."
               : "Install from the built-in collection.");
  txt(x + 30, 271, 17, 480, 0xe3eaff, L, w - 210,
      game_tab ? "Verified download with an offline copy."
               : "No account or download needed.");
  int step = MIN((H - 380) / 3, 124);
  for (int j = 0; j < 3; j++) {
    int i = j + (game_tab ? 3 : 0);
    int cy = 329 + step * j + step / 2;
    if (j)
      line(x + 90, cy - step * .5, x + w, cy - step * .5, 1, INK, .12);
    icon(CONVERT + i, x + 37, cy, 69);
    txt(x + 91, cy - 13, 20, 630, INK, L, w - 303, names[CONVERT + i]);
    txt(x + 91, cy + 15, 15, 480, MUTED, L, w - 298, desc[i]);
    if (installed[i]) {
      bool confirm = pending_remove == i;
      button(REMOVE + i, x + w - 198, cy - 24, 98, 48, 0xffeef2, 0xcd2d40,
             confirm ? "Confirm" : "Remove");
    }
    button(PRICE + i, x + w - 92, cy - 24, 92, 48, 0xeaf2ff, BLUE,
           transfer == i  ? "Getting…"
           : installed[i] ? "Open"
                          : "Get");
  }
  txt(W / 2, H - 51, 14, 490, MUTED, C, w,
      pending_remove >= 0
          ? "Tap Confirm to remove the app. Tap outside to cancel."
          : "New apps appear on Home and in the App Library.");
}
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
