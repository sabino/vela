// Exercise every native surface with disposable inputs. Never call a system
// app, a real microphone, camera, online account or weather service here.
#define main mini_entry
#include "mini.c"
#undef main
#include <assert.h>
static cairo_surface_t *image;
static void check_view(void) {
  draw(image);
  assert(nh && nh < COUNT(hits));
  for (int i = 0; i < nh; i++) {
    struct Hit a = hits[i];
    int real = at(a.x + a.w * .5, a.y + a.h * .5);
    if (a.x < 0 || a.y < 0 || a.w <= 0 || a.h <= 0 || a.x + a.w > W + .5 ||
        a.y + a.h > H + .5 || real != a.id) {
      fprintf(stderr,
              "Target %d at %g,%g %gx%g maps to %d on page %d (edit %d, tab "
              "%d, size %d)\n",
              a.id, a.x, a.y, a.w, a.h, real, page, edit, clock_app.tab, W);
      abort();
    }
  }
}
static void keyboard_text(const char *text) {
  check_view();
  add(text);
  check_view();
  action(SAVE);
  assert(!edit);
  check_view();
}
static void notebook_checks(void) {
  go(NOTES);
  check_view();
  action(NOTE_NEW);
  add("Café");
  action(NOTE_LEFT);
  add("f");
  assert(!strcmp(input, "Caffé"));
  edit_key(31);
  assert(!strcmp(input, "Café"));
  action(NOTE_RIGHT);
  action(NOTE_CHECK);
  keyboard_text("First task");
  assert(strstr(notes[book], "☐ First task"));
  bool toggle = false;
  for (int i = 0; i < nh; i++)
    if (hits[i].id == NOTE_TOGGLE) {
      toggle = true;
      assert(note.line_offsets[0] == strstr(notes[book], "☐") - notes[book]);
      action(at(hits[i].x + 16, hits[i].y + 12));
      break;
    }
  assert(toggle);
  assert(strstr(notes[book], "☑ First task"));
  action(NOTE_STAR);
  assert(note_flags[book] & 1);
  action(NOTE_PINNED);
  check_view();
  action(NOTE_FIND);
  add("task");
  check_view();
  action(RESULT);
  assert(page == NOTES && !panel);
  action(NOTE_REMOVE);
  action(NOTE_BIN);
  check_view();
  assert(note_in_bin(book));
  action(NOTE_RESTORE);
  check_view();
  assert(!note_in_bin(book));
  int types[] = {CONTACTS, REMINDERS, JOURNAL};
  for (int j = 0; j < COUNT(types); j++) {
    go(types[j]);
    check_view();
    action(RECORD_ADD);
    keyboard_text("Sample\nRecord");
    int i = records.which;
    assert(*records.text[i]);
    if (page == REMINDERS) {
      action(RECORD_CHECK + i);
      assert(records.done[i]);
    }
    go(HOME);
    go(types[j]);
    assert(*records.text[i]);
    check_view();
    action(RECORD_DELETE);
    assert(*records.text[i]);
    action(RECORD_DELETE);
    assert(!*records.text[i]);
  }
  go(CALENDAR);
  action(DAY + 10);
  action(DAY_EVENT);
  keyboard_text("Lunch at noon");
  char event[96];
  day_text(event, sizeof event);
  assert(!strcmp(event, "Lunch at noon"));
  action(UP);
  action(DAY + 10);
  day_text(event, sizeof event);
  assert(!*event);
}
static void time_checks(void) {
  go(CALC);
  digit(0);
  strcpy(calc.entry, "90");
  action(SCI + 2);
  assert(!strcmp(calc.entry, "1"));
  action(SCI + 1);
  assert(!strcmp(calc.entry, "1"));
  go(CLOCK);
  for (int j = WORLD_TIME; j <= COUNTDOWN_TAB; j++) {
    action(j);
    check_view();
  }
  action(TIMER_PRESET);
  action(START_TIMER);
  assert(clock_app.deadline && seconds_left() == 60);
  action(START_TIMER);
  assert(!clock_app.deadline && seconds_left() == 60);
  action(START_TIMER);
  clock_update(clock_app.deadline);
  assert(clock_app.ringing);
  check_view();
  action(DISMISS_ALARM);
  action(ALARM_TAB);
  action(SAVE_ALARM);
  assert(clock_app.alarm > time(NULL));
  action(ALARM_CANCEL);
  assert(!clock_app.alarm);
  action(STOPWATCH_TAB);
  action(TIMER);
  action(LAP);
  check_view();
  assert(clock_app.lap_count == 1);
  action(TIMER);
  action(RESET);
  assert(!clock_app.lap_count && !elapsed);
  go(SHORTCUTS);
  check_view();
  action(SHORTCUT_EDIT);
  check_view();
  action(SHORTCUT_PICK + 5);
  assert(quick_choice(0) == 5);
  action(SHORTCUT_TILE);
  assert(page == FILES);
  go(TIPS);
  for (int i = 0; i < COUNT(tips); i++) {
    check_view();
    action(TIP_NEXT);
  }
}
static void content_checks(void) {
  setenv("VELA_DEMO_FILES", config, 1);
  assert(!g_mkdir_with_parents(pref("Projects"), 0700));
  assert(store("Projects/Readme.md", "A sample project"));
  go(FILES);
  check_view();
  assert(files.count == 1);
  action(DOC_CHOOSE);
  check_view();
  assert(files.text && strstr(files.text, "sample"));
  action(DOC_BACK);
  action(DOC_PLACE + 1);
  assert(files.count == 0);
  go(BOOKS);
  check_view();
  go(FREEFORM);
  check_view();
  action(PEN_CLEAR);
  action(PEN_CLEAR);
  check_view();
  begin(120, 207);
  assert(board.down);
  motion(270, 406);
  end(270, 406, false);
  assert(board.count == 2 && !board.down);
  action(PEN_UNDO);
  assert(!board.count);
  action(PEN_REDO);
  assert(board.count == 2);
  go(HOME);
  go(FREEFORM);
  assert(board.count == 2);
  check_view();
  action(BOARD_TAB + 1);
  assert(!board.count);
  action(BOARD_TAB);
  assert(board.count == 2);
  assert(store("drawing-1", ""));
  go(HOME);
  go(WEATHER);
  check_view();
  action(LOCATION);
  check_view();
  action(CANCEL);
  go(MEMOS);
  action(MEMO_TOGGLE);
  assert(!audio.pid && !audio.recording);
  go(MUSIC);
  check_view();
}
static void codex_checks(void) {
  go(CODEX);
  action(NEW_CHAT);
  check_view();
  action(CHAT_TOOLS);
  check_view();
  action(SHOW_CHAT);
  action(RECORD_INFO);
  check_view();
  action(SHOW_CHAT);
  action(START_BUILD);
  check_view();
  action(SAVE);
  strcpy(chat.question, "How can I build an app?");
  strcpy(chat.reply, "Try **Vela** and a short \x60test()\x60 function.");
  archive_exchange();
  check_view();
  action(WRITE_CHAT);
  check_view();
  action(SAVE);
  action(SHOW_RECENT);
  check_view();
  action(SHOW_CHAT);
  action(NEW_CHAT);
}
int main(void) {
  offline = true;
  inter();
  tick();
  for (int i = 0; i < 2; i++) {
    char folder[] = "./pages-XXXXXX";
    config = mkdtemp(folder);
    assert(config);
    prefs();
    W = i ? 768 : 1024;
    H = i ? 984 : 728;
    image = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    for (int j = 0; j < 2; j++) {
      action(j ? MODE_DARK : MODE_LIGHT);
      for (int k = 0; k < COUNT(defaults); k++) {
        int id = defaults[k];
        if (id == WEB || id == TERMINAL || id == MAPS || !available(id))
          continue;
        go(id);
        check_view();
      }
      go(HOME);
    }
    notebook_checks();
    time_checks();
    content_checks();
    codex_checks();
    cairo_surface_destroy(image);
  }
  puts("PASS native apps, cursor & UTF-8, notes, calendar, contacts, journal, "
       "reminders, clocks, shortcuts, files, drawings, chats");
  return 0;
}
