// These collections share the same application IDs, installed state and
// actions as the rest of the shell.
enum {
  ADD_GAME = 8700,
  GAME_PREV,
  GAME_NEXT,
  TIP_BACK,
  TIP_NEXT,
  TIP_OPEN,
  SHORTCUT_TILE = 8720,
  SHORTCUT_EDIT = 8740,
  SHORTCUT_PICK = 8760,
  SHORTCUT_CLOSE = 8799
};
static int tip_page;
static const struct tip {
  const char *title, *body, *label;
  int art, target;
} tips[] = {
    {"Make Home yours",
     "Hold a clear spot on Home until the icons jiggle. Drag an icon or widget "
     "to change its position. Pause near an edge to move between pages.",
     "Edit Home Screen", LIBRARY, EDIT_LAYOUT},
    {"Find anything quickly",
     "Pull down in the middle of Home. Try an app name, a setting or a quick "
     "calculation. Your search text stays on this iPad.",
     "Open Search", WEB, SEARCH},
    {"Keep controls handy",
     "Pull down from the top edge. Tap Wi-Fi or Bluetooth for connections, or "
     "slide the brightness control.",
     "Control Center", CONTROL, CONTROL},
    {"Give your icons a new look",
     "Match the system appearance or choose a fixed style. Clear uses "
     "translucent icons. Tinted uses the color you choose.",
     "Customize icons", PHOTOS, HOME_SETTINGS},
    {"Write a checklist",
     "Start a note, then choose Checklist above the keyboard. Tap a box in "
     "your saved note to mark that item complete.",
     "Open Notes", NOTES, NOTES},
    {"Turn an idea into an app",
     "Tell Codex what you want to build. Ask for a touch app with tests, an "
     "icon and support for both appearances.",
     "Open Codex", CODEX, CODEX},
    {"Take a photo",
     "Choose a lens. Tap the 1× button to zoom, or set a short shutter timer. "
     "Record video with sound and play it back in Photos.",
     "Open Photos", CAMERA, PHOTOS},
    {"Move between windows",
     "Tap Home to minimize a Linux window. Use the taskbar over a window or "
     "the tablet’s task switcher to return.",
     "Open Files", FILES, FILES},
};
static void tips_view(void) {
  const struct tip *t = tips + tip_page;
  header("Tips", BG, INK);
  int w = MIN(W - 82, 681), x = (W - w) / 2, y = MAX(90, (H - 521) / 2);
  box(x, y, w, 453, 31, WHITE, 1);
  grad(x, y, w, 183, 31, 0x304acc, 0x44a8f5);
  cairo_save(g);
  path(x, y, w, 183, 31);
  cairo_clip(g);
  for (int i = 1; i < 8; i++)
    ring(W / 2, y + 147, i * 53, 15, 1, WHITE, .095);
  cairo_restore(g);
  icon(t->art, W / 2, y + 91, 101);
  txt(x + 31, y + 226, 29, 700, INK, L, w - 62, t->title);
  paragraph(x + 32, y + 268, w - 64, 92, t->body, 18);
  button(TIP_OPEN, x + 30, y + 374, w - 60, 53, BLUE, WHITE, t->label);
  if (tip_page)
    button(TIP_BACK, x, y + 479, 138, 51, WHITE, BLUE, "Previous");
  if (tip_page + 1 < COUNT(tips))
    button(TIP_NEXT, x + w - 138, y + 479, 138, 51, WHITE, BLUE, "Next");
  for (int i = 0; i < COUNT(tips); i++)
    dot(W / 2 + (i - (COUNT(tips) - 1) * .5) * 17, y + 505, 4, lettering(BLUE),
        i == tip_page ? 1 : .23);
}
static void games_view(void) {
  header("", BG, INK);
  refresh_catalog();
  int ids[MAX_EXTERNAL + 6], n = 0;
  for (int j = 0; j < catalog_count; j++)
    if (catalog[j].game && !catalog[j].alternate && available(EXTERNAL+j))
      ids[n++] = EXTERNAL + j;
  for (int j = PAIRS; j <= TRIO; j++)
    if (installed[j - CONVERT])
      ids[n++] = j;
  int w = MIN(842, W - 70), x = (W - w) / 2;
  txt(x, 105, 36, 735, INK, L, w - 224, "Games");
  button(ADD_GAME, x + w - 160, 80, 160, 52, WHITE, BLUE, "App Store");
  grad(x, 162, w, 148, 28, dark ? 0x102e36 : 0x1759b3,
       dark ? 0x133c31 : 0x00a893);
  txt(x + 30, 214, 28, 710, WHITE, L, w - 218,
      n ? "Your collection" : "Ready to play?");
  txt(x + 31, 264, 17, 500, WHITE, L, w - 212,
      n ? fmt("%d games on this iPad", n) : "Install a game from App Store.");
  if (n)
    icon(ids[0], x + w - 95, 235, 92);
  else
    icon(GAMES, x + w - 95, 235, 91);
  int rows = MAX(2, (H - 434) / 94), per = 2 * rows;
  game_page = CLAMP(game_page, 0, MAX(0, (n - 1) / per));
  for (int j = 0; j < per && game_page * per + j < n; j++) {
    int i = ids[game_page * per + j], xx = x + j % 2 * (w + 12) / 2,
        y = 333 + j / 2 * 94;
    int ww = (w - 12) / 2;
    box(xx, y, ww, 84, 20, WHITE, 1);
    icon(i, xx + 45, y + 42, 60);
    txt(xx + 92, y + 29, 18, 640, INK, L, ww - 114, app_title(i));
    txt(xx + 92, y + 56, 15, 510, BLUE, L, ww - 115, "Play");
    chevron(xx + ww - 23, y + 42, 1, lettering(MUTED));
    hit(i, xx, y, ww, 84);
  }
  if (game_page)
    button(GAME_PREV, x, H - 86, 113, 46, WHITE, BLUE, "Previous");
  if ((game_page + 1) * per < n)
    button(GAME_NEXT, x + w - 119, H - 86, 119, 46, WHITE, BLUE, "Next");
}
static const struct quick {
  int icon;
  const char *label;
  int action;
} quick_actions[] = {{NOTES, "New note", NOTE_NEW},
                     {CODEX, "Ask Codex", WRITE_CHAT},
                     {CLOCK, "Five-minute timer", START_TIMER},
                     {LIBRARY, "Add a widget", OPEN_WIDGETS},
                     {DISPLAY, "Switch appearance", CHANGE_MODE},
                     {FILES, "Open Projects", FILES},
                     {CONTROL, "Control Center", CONTROL},
                     {WEB, "Search", SEARCH},
                     {PHOTOS, "Photo library", PHOTOS},
                     {WEATHER, "Show forecast", WEATHER},
                     {REMINDERS, "New reminder", RECORD_ADD},
                     {WIFI, "Wi-Fi settings", WIFI},
                     {BT, "Bluetooth", BT},
                     {CODEX, "Voice mode", RECORD_INFO},
                     {CLOCK, "World Clock", WORLD_TIME},
                     {STORE, "Open App Store", STORE}};
static int quick_choice(int i) {
  return CLAMP(num(pref(fmt("shortcut-%d", i)), i), 0,
               COUNT(quick_actions) - 1);
}
static void shortcuts_view(void) {
  header("", BG, INK);
  int w = MIN(858, W - 66), x = (W - w) / 2;
  bool editing = shortcut_edit >= 0;
  txt(x, 107, 32, 710, INK, L, w - 161,
      editing ? "Choose an action" : "Shortcuts");
  if (editing) {
    button(SHORTCUT_CLOSE, x + w - 131, 84, 131, 45, WHITE, BLUE, "Cancel");
    for (int j = 0; j < COUNT(quick_actions); j++) {
      int xx = x + j % 2 * (w + 10) / 2, y = 154 + j / 2 * 62,
          ww = (w - 10) / 2;
      box(xx, y, ww, 57, 15, WHITE, 1);
      icon(quick_actions[j].icon, xx + 31, y + 29, 35);
      txt(xx + 64, y + 29, 16, 550, INK, L, ww - 81, quick_actions[j].label);
      hit(SHORTCUT_PICK + j, xx, y, ww, 57);
    }
    return;
  }
  int dx = (w + 12) / 2, dy = MIN((H - 231) / 4, 148);
  for (int j = 0; j < 8; j++) {
    int xx = x + j % 2 * dx, y = 156 + j / 2 * dy, ww = dx - 13, hh = dy - 12;
    const struct quick *q = quick_actions + quick_choice(j);
    Color c = (Color[]){0xd8641b, 0x1664da, 0x6251cd, 0x087c79,
                        0xb6459d, 0x0873a2, 0x3b4fac, 0x5c6675}[j];
    grad(xx, y, ww, hh, 23, mix_color(c, WHITE, .13),
         mix_color(c, 0, dark ? .38 : .10));
    icon(q->icon, xx + 39, y + 32, 36);
    txt(xx + 21, y + hh - 28, 19, 675, WHITE, L, ww - 46, q->label);
    hit(SHORTCUT_TILE + j, xx, y, ww, hh);
    dot(xx + ww - 32, y + 30, 17, WHITE, .21);
    for (int k = -1; k <= 1; k++)
      dot(xx + ww - 32 + k * 6, y + 30, 1.7, WHITE, 1);
    hit(SHORTCUT_EDIT + j, xx + ww - 55, y + 8, 45, 45);
  }
  txt(W / 2, H - 48, 15, 480, MUTED, C, w,
      "Tap a shortcut to run it. Tap ••• to change its action.");
}
static void collection_action(int id) {
  if (id == TIP_BACK && tip_page > 0)
    tip_page--;
  else if (id == TIP_NEXT && tip_page + 1 < COUNT(tips))
    tip_page++;
  else if (id == TIP_OPEN) {
    int target = tips[tip_page].target;
    if (target == HOME_SETTINGS) {
      go(SETTINGS);
      settings_section(target);
    } else if (target == EDIT_LAYOUT)
      preference_action(target);
    else
      action(target);
  } else if (id == ADD_GAME) {
    go(STORE);
    game_tab = true;
  } else if (id == GAME_NEXT || id == GAME_PREV)
    game_page += id == GAME_NEXT ? 1 : -1;
  else if (id == SHORTCUT_CLOSE)
    shortcut_edit = -1;
  else if (id >= SHORTCUT_EDIT && id < SHORTCUT_EDIT + 8)
    shortcut_edit = id - SHORTCUT_EDIT;
  else if (id >= SHORTCUT_PICK && id < SHORTCUT_PICK + COUNT(quick_actions) &&
           shortcut_edit >= 0) {
    char key[35];
    snprintf(key, sizeof key, "shortcut-%d", shortcut_edit);
    if (store(key, fmt("%d", id - SHORTCUT_PICK)))
      shortcut_edit = -1;
  } else if (id >= SHORTCUT_TILE && id < SHORTCUT_TILE + 8) {
    int a = quick_actions[quick_choice(id - SHORTCUT_TILE)].action;
    if (a == NOTE_NEW) {
      go(NOTES);
      notebook_action(a);
    } else if (a == WRITE_CHAT || a == RECORD_INFO) {
      go(CODEX);
      chat_action(SHOW_CHAT);
      chat_action(a);
    } else if (a == START_TIMER || a == WORLD_TIME) {
      go(CLOCK);
      clock_action(a == START_TIMER ? COUNTDOWN_TAB : WORLD_TIME);
      if (a == START_TIMER && !clock_app.deadline && !clock_app.remaining) {
        clock_action(TIMER_PRESET + 2);
        clock_action(a);
      }
    } else if (a == OPEN_WIDGETS)
      preference_action(a);
    else if (a == CHANGE_MODE)
      action(dark ? MODE_LIGHT : MODE_DARK);
    else if (a == RECORD_ADD) {
      go(REMINDERS);
      record_action(RECORD_ADD);
    } else
      action(a);
  }
}
