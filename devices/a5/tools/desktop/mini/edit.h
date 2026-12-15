#include "keyboard.h"
enum { FOLDER_NAME = 4000 };
static bool save_folder_name(void);
static void folder_editor(void);
static void paragraph(double x, double y, int w, int h, const char *s,
                      int size) {
  PangoLayout *p = pango_cairo_create_layout(g);
  pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
  pango_font_description_set_weight(font, PANGO_WEIGHT_NORMAL);
  pango_layout_set_font_description(p, font);
  pango_layout_set_wrap(p, PANGO_WRAP_WORD_CHAR);
  pango_layout_set_width(p, w * PANGO_SCALE);
  pango_layout_set_text(p, s, -1);
  pango_layout_set_spacing(p, 5 * PANGO_SCALE);
  int hh;
  pango_layout_get_pixel_size(p, NULL, &hh);
  cairo_save(g);
  cairo_rectangle(g, x, y, w, h);
  cairo_clip(g);
  cairo_move_to(g, x, y - MAX(0, hh - h));
  src(lettering(INK), 1);
  pango_cairo_show_layout(g, p);
  cairo_restore(g);
  g_object_unref(p);
}
#include "notebook.h"
static void editor(void) {
  if (edit == FOLDER_NAME) {
    folder_editor();
    return;
  }
  if (writing_text()) {
    writer();
    return;
  }
  if (edit == LOCATION) {
    header("Find a city", BG, INK);
    button(CANCEL, W - 213, 16, 96, 46, WHITE, INK, "Cancel");
    button(SAVE, W - 106, 16, 91, 46, BLUE, WHITE, "Find");
    box(52, 106, W - 104, 74, 25, WHITE, 1);
    if (!*input)
      txt(79, 143, 23, 490, MUTED, L, W - 141, "City or town");
    text_field(FIELD_INPUT, (VelaRect){75, 120, W - 150, 46}, input, 22, 500,
               lettering(INK), lettering(WHITE), false, false);
    txt(59, 222, 16, 470, MUTED, L, W - 119,
        "Open-Meteo receives your search. Vela doesn’t request GPS access.");
    keypad();
    return;
  }
  header(edit == NAME          ? "Lock Screen Name"
         : edit == NOTES       ? "Edit Note"
         : edit == CUSTOM_AUTO ? "Auto-lock"
                               : "Turn off after wake",
         BG, INK);
  button(CANCEL, W - 207, 17, 91, 45, WHITE, MUTED, "Cancel");
  button(SAVE, W - 107, 17, 85, 45, BLUE, WHITE, "Save");
  int h = edit == NOTES ? H - keyboard_height() - 115 : 90;
  box(28, 95, W - 56, h, 19, WHITE, 1);
  text_field(FIELD_INPUT, (VelaRect){51, 117, W - 102, h - 44}, input,
             edit == NAME ? 26 : 21, 450, lettering(INK), lettering(WHITE),
             false, false);
  if (edit == NAME)
    txt(38, 218, 16, 490, MUTED, L, W - 80,
        "Enter up to 40 characters. This appears every time the iPad wakes.");
  if (edit == CUSTOM_AUTO || edit == CUSTOM_SLEEP)
    txt(38, 218, 16, 490, MUTED, L, W - 80,
        edit == CUSTOM_AUTO ? "Enter 10 to 3600 seconds."
                            : "Enter 3 to 300 seconds.");
  keypad();
}
static void start_edit(void) {
  ++editor_revision;
  edit = page == NOTES ? NOTES : NAME;
  reset_keys();
  g_strlcpy(input, edit == NAME ? owner : notes[book], sizeof input);
  note.cursor = strlen(input);
}
static void join_password(void);
static void finish_query(void);
static void voice_keyboard(void);
static void cancel_edit(void) {
  ++editor_revision;
  explicit_bzero(input, sizeof input);
  reset_keys();
  edit = 0;
}
static bool commit_edit(void) {
  if (edit == FOLDER_NAME) {
    if (!save_folder_name())
      return false;
    cancel_edit();
    return true;
  }
  if (edit == LOCATION) {
    if (!weather_search_name(g_strstrip(input)))
      return false;
    cancel_edit();
    return true;
  }
  if (edit == PASSWORD || edit == QUERY) {
    cancel_edit();
    return true;
  }
  if (edit == RECORD_EDIT || edit == DAY_EVENT) {
    if (!commit_record())
      return false;
    cancel_edit();
    message("Saved");
    return true;
  }
  if (edit == CODEX) {
    g_strlcpy(draft, input, sizeof draft);
    edit = 0;
    return true;
  }
  if (!edit)
    return true;
  if (edit == CUSTOM_AUTO || edit == CUSTOM_SLEEP) {
    bool first = edit == CUSTOM_AUTO;
    long t = strtol(input, NULL, 10);
    if (t < (first ? 10 : 3) || t > (first ? 3600 : 300)) {
      message(first ? "Enter 10 to 3600 seconds." : "Enter 3 to 300 seconds.");
      return false;
    }
    if (!store(first ? "lock-timeout-seconds" : "lock-screen-timeout-seconds",
               fmt("%ld", t)))
      return false;
    int pid = num("/run/cascadia-idle-watch.pid", -1);
    if (first && !offline && pid > 1)
      kill(pid, SIGHUP);
    prefs();
    edit = 0;
    message("Saved");
    return true;
  }
  char *s = g_strdup(input);
  if (edit == NAME) {
    g_strstrip(s);
    if (!*s || g_utf8_strlen(s, -1) > 40 || strchr(s, '\n')) {
      message("Enter a name of 1 to 40 characters.");
      g_free(s);
      return false;
    }
  }
  bool ok =
      store(edit == NAME ? "lock-screen-name" : fmt("mini-note-%d", book), s);
  g_free(s);
  if (!ok)
    return false;
  if (edit == NOTES)
    notes_stale = true;
  edit = 0;
  prefs();
  note.scroll = 0;
  message("Saved");
  return true;
}
static void add(const char *s) {
  if (!s || !*s || !g_utf8_validate(s, -1, NULL))
    return;
  bool insertion = text_editing();
  int old = (int)strlen(input);
  int lo = insertion ? CLAMP(note.cursor, 0, old) : old, hi = lo;
  int first = 0, last = 0;
  if (text_range(&first, &last)) {
    lo = first;
    hi = last;
  }
  size_t n = strlen(s);
  if ((edit == CUSTOM_AUTO || edit == CUSTOM_SLEEP) &&
      (old - (hi - lo) + n > 4 || strspn(s, "0123456789") != n))
    return;
  if ((edit == NAME || edit == FOLDER_NAME || edit == PASSWORD ||
       edit == QUERY || edit == LOCATION) &&
      strpbrk(s, "\r\n\t"))
    return;
  if (old - (hi - lo) + n >= sizeof input ||
      ((edit == FOLDER_NAME || edit == NAME) &&
       g_utf8_strlen(input, lo) + g_utf8_strlen(input + hi, -1) +
               g_utf8_strlen(s, -1) >
           (edit == FOLDER_NAME ? 24 : 40))) {
    message("No more space in this field.");
    return;
  }
  memmove(input + lo + n, input + hi, old - hi + 1);
  memcpy(input + lo, s, n);
  note.cursor = lo + (int)n;
  text_changed();
  if (!symbol)
    shift = false;
}
static void remember_key(void) {
  ++editor_revision;
  if (edit == PASSWORD)
    return;
  g_strlcpy(undo_text, input, sizeof undo_text);
  can_undo = true;
  can_redo = false;
}
static void paste_key(void);
static void edit_key(int i) {
  ++editor_revision;
  if (i == K_CAPS - EDIT) {
    shift = false;
    caps_lock = !caps_lock;
    symbol = false;
  } else if (i == 30) {
    if (!symbol && shift && !caps_lock && ms() - last_shift < 340)
      caps_lock = true;
    else {
      shift = !shift && !caps_lock;
      caps_lock = false;
    }
    last_shift = ms();
  } else if (i == 31) {
    if (*input) {
      remember_key();
      int first = 0, last = 0;
      if (text_range(&first, &last))
        text_remove(first, last);
      else {
        int at = text_editing() ? CLAMP(note.cursor, 0, (int)strlen(input))
                                : (int)strlen(input);
        if (at > 0)
          text_remove(editor_step(at, -1), at);
      }
    }
  } else if (i == 32) {
    symbol = !symbol;
    shift = caps_lock = false;
  } else if (i == 34) {
    if (edit == QUERY)
      finish_query();
    else if (edit == PASSWORD)
      join_password();
    else if (!writing_text() && edit != CODEX)
      commit_edit();
    else {
      remember_key();
      add("\n");
    }
  } else if (i == K_UNDO - EDIT && can_undo) {
    g_strlcpy(redo_text, input, sizeof redo_text);
    g_strlcpy(input, undo_text, sizeof input);
    note.cursor = strlen(input);
    text_changed();
    can_redo = true;
    can_undo = false;
  } else if (i == K_REDO - EDIT && can_redo) {
    g_strlcpy(undo_text, input, sizeof undo_text);
    g_strlcpy(input, redo_text, sizeof input);
    note.cursor = strlen(input);
    text_changed();
    can_undo = true;
    can_redo = false;
  } else if (i == K_PASTE - EDIT)
    paste_key();
  else if (i == K_HIDE - EDIT)
    commit_edit();
  else if (i == K_GLOBE - EDIT) {
    portuguese = !portuguese;
    store("keyboard-pt", portuguese ? "1" : "0");
  } else if (i == K_VOICE - EDIT && edit != PASSWORD)
    voice_keyboard();
  else if (i == 33 || i == K_TAB - EDIT || (i >= 0 && i < 30)) {
    remember_key();
    add(i == 33 ? " " : i == K_TAB - EDIT ? "\t" : legend(i, false));
  }
}
