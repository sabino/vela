// Local text editor shared by Notes, Journal, Contacts, Reminders and the
// calendar. Existing mini-note-N files remain valid UTF-8 plaintext.
enum {
  NOTE_NEW = 6000,
  NOTE_STAR,
  NOTE_REMOVE,
  NOTE_BIN,
  NOTE_BACK,
  NOTE_MORE,
  NOTE_LIST,
  NOTE_BODY,
  NOTE_EDIT,
  NOTE_BULLET,
  NOTE_CHECK,
  NOTE_LEFT,
  NOTE_RIGHT,
  NOTE_COPY,
  NOTE_RESTORE,
  NOTE_FIND,
  NOTE_PINNED,
  NOTE_PREV_LINE,
  NOTE_NEXT_LINE,
  NOTE_TOGGLE = 6050,
  NOTE_ITEM = 6300,
  RECORD_EDIT = 6400,
  RECORD_ADD,
  RECORD_DELETE,
  RECORD_PREV,
  RECORD_NEXT,
  RECORD_CHECK = 6420,
  RECORD_PICK = 6470,
  RECORD_COPY = 6510,
  DAY_EVENT,
  ERASE_EVENT
};
static struct {
  int cursor, scroll, max_scroll, start, filter;
  int line_offsets[128];
} note;
static struct {
  char text[32][512];
  int page, which, start;
  bool done[32], removing;
} records;
static bool writing_text(void) {
  return edit == NOTES || edit == RECORD_EDIT || edit == DAY_EVENT;
}
static void copy_text(const char *);
static void start_edit(void);
static void add(const char *);
static void remember_key(void);
#include "text-system.h"
static bool note_in_bin(int i) { return note_flags[i] & 2; }
static int free_note(void) {
  for (int i = 0; i < COUNT(notes); i++)
    if (!*notes[i])
      return i;
  return -1;
}
static void select_note(int i) {
  if (i < 0 || i >= COUNT(notes))
    return;
  book = i;
  note.scroll = note.max_scroll = 0;
}
static void update_note_flag(int flag) {
  char state[COUNT(notes) + 1];
  for (int j = 0; j < COUNT(notes); j++)
    state[j] = '0' + (note_flags[j] ^ (j == book ? flag : 0));
  state[COUNT(notes)] = 0;
  if (store("note-state", state)) {
    note_flags[book] ^= flag;
    note.start = 0;
    ++widget_generation;
    if (flag == 2) {
      note.filter = 0;
      select_note(0);
    }
  }
}
static PangoLayout *note_layout(cairo_t *cr, int w, const char *s,
                                bool writing) {
  PangoLayout *l = pango_cairo_create_layout(cr);
  PangoFontDescription *f = pango_font_description_from_string("Inter");
  pango_font_description_set_absolute_size(f, (large_type ? 22 : 19) *
                                                  PANGO_SCALE);
  pango_font_description_set_weight(f, bold_type ? PANGO_WEIGHT_MEDIUM
                                                 : PANGO_WEIGHT_NORMAL);
  pango_layout_set_font_description(l, f);
  pango_font_description_free(f);
  pango_layout_set_width(l, w * PANGO_SCALE);
  pango_layout_set_wrap(l, PANGO_WRAP_WORD_CHAR);
  pango_layout_set_spacing(l, 7 * PANGO_SCALE);
  pango_layout_set_text(l, s, -1);
  if ((page == NOTES || page == JOURNAL) && *s) {
    PangoAttrList *attrs = pango_attr_list_new();
    PangoAttribute *a = pango_attr_weight_new(PANGO_WEIGHT_BOLD);
    a->end_index = strcspn(s, "\r\n");
    pango_attr_list_insert(attrs, a);
    a = pango_attr_size_new_absolute((writing ? 25 : 29) * PANGO_SCALE);
    a->end_index = strcspn(s, "\r\n");
    pango_attr_list_insert(attrs, a);
    pango_layout_set_attributes(l, attrs);
    pango_attr_list_unref(attrs);
  }
  return l;
}
static void draw_paper(int x, int y, int w, int h, const char *s,
                       bool writing) {
  int key = writing ? FIELD_INPUT : FIELD_NOTE;
  struct text_target *f = selection.fields + key;
  PangoLayout *p = f->l.layout;
  if (p && f->style == home_style() &&
      pango_layout_get_width(p) == w * PANGO_SCALE &&
      !strcmp(pango_layout_get_text(p), s))
    g_object_ref(p);
  else
    p = note_layout(g, w, s, writing);
  int height = 0;
  pango_layout_get_pixel_size(p, NULL, &height);
  PangoRectangle pos = {0};
  note.max_scroll = MAX(0, height - h + 8);
  if (writing && !selection.manual && !selection.touching) {
    note.cursor = CLAMP(note.cursor, 0, (int)strlen(s));
    pango_layout_get_cursor_pos(p, note.cursor, &pos, NULL);
    int line = pos.y / PANGO_SCALE;
    if (line < note.scroll)
      note.scroll = line;
    if (line + pos.height / PANGO_SCALE > note.scroll + h)
      note.scroll = line + pos.height / PANGO_SCALE - h + 4;
  }
  note.scroll = CLAMP(note.scroll, 0, note.max_scroll);
  text_bind(writing ? FIELD_INPUT : FIELD_NOTE, p,
            (VelaRect){x - 4, y - 3, w + 9, h + 4}, x, y - note.scroll,
            lettering(INK), lettering(WHITE),
            page == NOTES ? (dark ? 0xffcc30 : 0xe49800) : lettering(BLUE),
            &note.scroll, note.max_scroll, !writing && !note_in_bin(book));
  text_body(key, (VelaRect){x - 7, y - 3, w + 19, h + 4}, height + 12);
  if (writing) {
    hit(NOTE_BODY, x, y, w, h);
  } else if (!note_in_bin(book)) {
    hit(NAME, x, y, w, h);
    int k = 0;
    for (const char *start = s;
         start && *start && k < COUNT(note.line_offsets);) {
      if (g_str_has_prefix(start, "☐ ") || g_str_has_prefix(start, "☑ ")) {
        int offset = start - s;
        pango_layout_index_to_pos(p, offset, &pos);
        int cy = y + pos.y / PANGO_SCALE - note.scroll +
                 pos.height / (2 * PANGO_SCALE);
        if (cy > y + 8 && cy < y + h - 8) {
          note.line_offsets[k] = offset;
          hit(NOTE_TOGGLE + k, x - 7, cy - 13, 33, 27);
          k++;
        }
      }
      start = strchr(start, '\n');
      if (start)
        start++;
    }
  }
  g_object_unref(p);
}
static void position_cursor(void) {
  cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
  cairo_t *cr = cairo_create(s);
  PangoLayout *p = note_layout(cr, W - 104, input, true);
  int index = 0, trailing = 0;
  pango_layout_xy_to_index(p, (press_x - 52) * PANGO_SCALE,
                           (press_y - 109 + note.scroll) * PANGO_SCALE, &index,
                           &trailing);
  const char *at = input + CLAMP(index, 0, (int)strlen(input));
  while (*at && trailing-- > 0)
    at = g_utf8_next_char(at);
  note.cursor = at - input;
  g_object_unref(p);
  cairo_destroy(cr);
  cairo_surface_destroy(s);
}
static void writer(void) {
  const char *title = edit == DAY_EVENT  ? "Calendar event"
                      : page == NOTES    ? "Notes"
                      : page == CONTACTS ? "Contact"
                      : page == JOURNAL  ? "Journal"
                                         : "Reminder";
  box(0, 0, W, H, 0, WHITE, 1);
  txt(W / 2, 39, 19, 660, INK, C, W - 317, title);
  button(CANCEL, 22, 15, 106, 46, BG, INK, "Cancel");
  button(SAVE, W - 125, 15, 101, 46, page == NOTES ? 0xffcc38 : BLUE,
         page == NOTES ? 0x271d00 : WHITE, "Save");
  int h = H - keyboard_height() - 187;
  if (!*input)
    txt(58, 123, 18, 480, MUTED, L, W - 120,
        page == CONTACTS    ? "Name, then phone or email on the next line"
        : page == NOTES     ? "Title"
        : page == JOURNAL   ? "Write about today…"
        : edit == DAY_EVENT ? "Add an event for this day…"
                            : "What do you need to do?");
  draw_paper(52, 109, W - 104, h, input, true);
  int yy = H - keyboard_height() - 64;
  button(NOTE_LEFT, 44, yy, 58, 45, BG, INK, "‹");
  button(NOTE_RIGHT, 111, yy, 58, 45, BG, INK, "›");
  if (page == NOTES || page == JOURNAL) {
    button(NOTE_BULLET, 182, yy, 108, 45, BG, GOLD, "•  List");
    button(NOTE_CHECK, 301, yy, 148, 45, BG, GOLD, "☐  Checklist");
  }
  txt(W - 44, yy + 21, 14, 510, MUTED, R, 216,
      fmt("%ld characters", (long)g_utf8_strlen(input, -1)));
  keypad();
}
static int notes_side(void) { return MIN(311, W * .365); }
static int notes_order(int *ids) {
  int n = 0;
  for (int pin = 1; pin >= 0; pin--)
    for (int i = 0; i < COUNT(notes); i++)
      if (*notes[i] && (note_flags[i] & 1) == pin &&
          note_in_bin(i) == (note.filter == 2) && (note.filter != 1 || pin))
        ids[n++] = i;
  int free = free_note();
  if (!note.filter && free >= 0)
    ids[n++] = free;
  return n;
}
static int note_order[COUNT(notes)];
static void note_cell(const VelaCell *cell) {
  int i = note_order[cell->index], side = cell->bounds.width + 20,
      y = cell->bounds.y;
  bool pin = note_flags[i] & 1;
  if (i == book)
    box(23, y, side - 34, 71, 16, dark ? 0x634e17 : 0xffdf83, 1);
  char *s = g_strdup(notes[i]), *body = strchr(s, '\n');
  if (body)
    *body++ = 0;
  if (body) {
    g_strstrip(body);
    body[strcspn(body, "\r\n")] = 0;
  }
  if (pin)
    dot(38, y + 24, 3.5, 0xe39800, 1);
  txt(47, y + 23, 17, 640, INK, L, side - 75,
      *s          ? s
      : *notes[i] ? "Untitled"
                  : "+  New note");
  txt(47, y + 48, 14.5, 460, i == book ? INK : MUTED, L, side - 75,
      body && *body ? body
      : *notes[i]   ? "No additional text"
                    : "Tap to start writing");
  hit(BROWSE + i, 23, y, side - 34, 71);
  g_free(s);
}
static void notes_view(void) {
  int side = notes_side(), *order = note_order, n = notes_order(order);
  bool in_list = false;
  for (int i = 0; i < n; i++)
    if (book == order[i])
      in_list = true;
  if (n && !in_list)
    select_note(order[0]);
  box(0, 0, W, H, 0, WHITE, 1);
  box(12, 11, side - 13, H - 26, 30, dark ? 0x252527 : 0xf4f4f6, 1);
  txt(33, 57, 31, 710, INK, L, side - 60, "Notes");
  box(26, 99, side - 42, 44, 22, dark ? 0x39393d : 0xe8e8ec, 1);
  ring(49, 119, 7, 2, 1, lettering(MUTED), 1);
  line(54, 124, 60, 130, 2, lettering(MUTED), 1);
  txt(71, 121, 16, 500, MUTED, L, side - 100, "Search notes");
  hit(NOTE_FIND, 26, 99, side - 42, 44);
  int tab = (side - 42) / 3;
  for (int j = 0; j < 3; j++) {
    int left = 26 + j * tab;
    if (note.filter == j)
      box(left, 154, tab, 40, 20, dark ? 0x56451b : 0xffdd77, 1);
    txt(left + tab / 2, 174, 14.5, 560, INK, C, tab - 3,
        (const char *[]){"All", "Pinned", "Bin"}[j]);
    hit((int[]){NOTE_LIST, NOTE_PINNED, NOTE_BIN}[j], left, 153, tab, 42);
  }
  uint64_t revision = book + 1;
  for (int j = 0; j < n; j++) {
    int k = order[j];
    revision = (revision ^ (g_str_hash(notes[k]) + 131 * k + note_flags[k])) *
               UINT64_C(0x100000001b3);
  }
  app_list(&note.start, (VelaRect){16, 211, side - 20, H - 292}, n, 1, 75,
           revision, note_cell, false);
  txt(side / 2 + 6, H - 56, 14, 510, MUTED, C, 119,
      fmt("%d notes", n - (!note.filter && free_note() >= 0)));
  int x = side + 34;
  if (!note.filter || note.filter == 1)
    button(NOTE_NEW, W - 132, 21, 110, 46, 0xffcc38, 0x281c00, "+  New");
  if (!n) {
    txt(x + (W - x) / 2, H / 2, 23, 650, MUTED, C, W - x - 30,
        note.filter == 1 ? "No pinned notes" : "The bin is empty");
    return;
  }
  if (note.filter == 2)
    button(NOTE_RESTORE, W - 154, 21, 130, 46, BG, GOLD, "Restore");
  else if (*notes[book]) {
    button(NOTE_STAR, x, 21, 89, 46, BG, GOLD,
           note_flags[book] & 1 ? "Unpin" : "Pin");
    button(NOTE_COPY, x + 99, 21, 94, 46, BG, GOLD, "Copy");
    button(NOTE_REMOVE, x + 203, 21, 93, 46, BG, 0xcd2d40, "Bin");
  }
  if (*notes[book])
    draw_paper(x + 5, 137, W - x - 54, H - 211, notes[book], false);
  else {
    txt(x + 4, 159, 31, 680, INK, L, W - x - 37, "New note");
    txt(x + 4, 212, 19, 460, MUTED, L, W - x - 30, "Tap to start writing.");
    hit(NAME, x, 112, W - x - 30, H - 185);
  }
  box(W * .5 - 70, H - 14, 140, 5, 3, lettering(INK), .76);
  hit(HOME, W * .5 - 100, H - 36, 200, 36);
}
static void notebook_action(int id) {
  if (id == NOTE_FIND) {
    action(SEARCH);
    return;
  }
  if (id == NOTE_BODY) {
    position_cursor();
    return;
  }
  if (id == NOTE_LEFT || id == NOTE_RIGHT) {
    editor_move(id == NOTE_LEFT ? -1 : 1, false);
    return;
  }
  if (id == NOTE_BULLET || id == NOTE_CHECK) {
    remember_key();
    if (note.cursor && input[note.cursor - 1] != '\n')
      add("\n");
    add(id == NOTE_BULLET ? "• " : "☐ ");
    return;
  }
  if (id == NOTE_LIST || id == NOTE_PINNED || id == NOTE_BIN) {
    note.filter = id == NOTE_LIST ? 0 : id == NOTE_PINNED ? 1 : 2;
    note.start = note.scroll = 0;
    return;
  }
  if (id == NOTE_NEW) {
    int i = free_note();
    if (i < 0) {
      message("The notebook is full. Edit an existing note.");
      return;
    }
    select_note(i);
    note.filter = 0;
    start_edit();
    return;
  }
  if (id == NOTE_COPY)
    copy_text(notes[book]);
  if (id == NOTE_REMOVE || id == NOTE_RESTORE)
    update_note_flag(2);
  if (id == NOTE_STAR)
    update_note_flag(1);
  if (id >= NOTE_TOGGLE && id < NOTE_TOGGLE + COUNT(note.line_offsets)) {
    int pos = note.line_offsets[id - NOTE_TOGGLE];
    char *s = g_strdup(notes[book]);
    if (pos >= 0 && pos + 3 <= (int)strlen(s)) {
      if (g_str_has_prefix(s + pos, "☐"))
        memcpy(s + pos, "☑", 3);
      else if (g_str_has_prefix(s + pos, "☑"))
        memcpy(s + pos, "☐", 3);
      if (store(fmt("mini-note-%d", book), s)) {
        notes_stale = true;
        prefs();
      }
    }
    g_free(s);
  }
}
static const char *record_kind(void) {
  return records.page == CONTACTS  ? "contact"
         : records.page == JOURNAL ? "entry"
                                   : "reminder";
}
static void load_records(int app) {
  records = (typeof(records)){.page = app, .which = -1};
  for (int i = 0; i < COUNT(records.text); i++) {
    char buf[520];
    load(pref(fmt("item-%s-%d", record_kind(), i)), buf, sizeof buf, "");
    if (!*buf)
      continue;
    records.done[i] = *buf == '1';
    g_strlcpy(records.text[i], buf + 1, sizeof records.text[i]);
    if (records.which < 0 && *records.text[i])
      records.which = i;
  }
}
static void day_key(char *b, size_t size) {
  struct tm d = tm;
  d.tm_mon += month_delta;
  d.tm_mday = MAX(1, selected);
  d.tm_hour = 12;
  d.tm_isdst = -1;
  mktime(&d);
  strftime(b, size, "event-%Y-%m-%d", &d);
}
static void day_text(char *b, size_t size) {
  char key[64];
  day_key(key, sizeof key);
  load(pref(key), b, size, "");
}
static bool commit_record(void) {
  if (edit == DAY_EVENT) {
    char key[64];
    day_key(key, sizeof key);
    return store(key, input);
  }
  if (records.which < 0 || records.which >= COUNT(records.text))
    return false;
  if (strlen(input) >= sizeof records.text[0]) {
    message("Keep this entry under 512 bytes.");
    return false;
  }
  int i = records.which;
  char *text = g_strconcat(records.done[i] ? "1" : "0", input, NULL);
  bool ok = store(fmt("item-%s-%d", record_kind(), i), text);
  if (ok)
    g_strlcpy(records.text[i], input, sizeof records.text[i]);
  g_free(text);
  return ok;
}
static void record_action(int id) {
  int i = records.which;
  if (id == DAY_EVENT) {
    edit = DAY_EVENT;
    reset_keys();
    day_text(input, sizeof input);
    note.cursor = strlen(input);
    note.scroll = 0;
    return;
  }
  if (id == RECORD_ADD) {
    for (i = 0; i < COUNT(records.text) && *records.text[i]; i++) {
    }
    if (i == COUNT(records.text)) {
      message("This list is full.");
      return;
    }
    records.which = i;
    records.done[i] = false;
    id = RECORD_EDIT;
  }
  if (id == RECORD_EDIT && i >= 0) {
    edit = RECORD_EDIT;
    reset_keys();
    g_strlcpy(input, records.text[i], sizeof input);
    if (page == JOURNAL && !*input)
      strftime(input, sizeof input, "%A, %B %e\n", &tm);
    note.cursor = strlen(input);
    note.scroll = 0;
  }
  if (id == RECORD_DELETE && i >= 0) {
    if (!records.removing) {
      records.removing = true;
      return;
    }
    if (store(fmt("item-%s-%d", record_kind(), i), ""))
      load_records(page);
  }
  records.removing = false;
  if (id == RECORD_COPY && i >= 0)
    copy_text(records.text[i]);
  if (id >= RECORD_PICK && id < RECORD_PICK + COUNT(records.text))
    records.which = id - RECORD_PICK;
  if (id >= RECORD_CHECK && id < RECORD_CHECK + COUNT(records.text)) {
    int k = id - RECORD_CHECK;
    char *v = g_strconcat(records.done[k] ? "0" : "1", records.text[k], NULL);
    if (store(fmt("item-%s-%d", record_kind(), k), v))
      records.done[k] = !records.done[k];
    g_free(v);
  }
}
static int record_order[COUNT(records.text)];
static void record_cell(const VelaCell *cell) {
  bool reminders = page == REMINDERS, contacts = page == CONTACTS;
  Color tint = contacts ? BLUE : reminders ? 0x1478f4 : 0x9850de;
  int k = record_order[cell->index], left = cell->bounds.width + 14,
      y = cell->bounds.y;
  if (k == records.which)
    box(18, y, left - 25, 65, 16, 0xdceaff, 1);
  char *s = g_strdup(records.text[k]), *body = strchr(s, '\n');
  if (body)
    *body++ = 0;
  if (body) {
    g_strstrip(body);
    body[strcspn(body, "\r\n")] = 0;
  }
  if (reminders) {
    ring(48, y + 32, 13, 2, 1, records.done[k] ? tint : 0xacadb1, 1);
    if (records.done[k])
      dot(48, y + 32, 9, tint, 1);
    hit(RECORD_CHECK + k, 22, y + 5, 51, 54);
  } else {
    dot(49, y + 32, 20, contacts ? 0x9ea8b4 : 0xb275dc, 1);
    char *letter = g_utf8_substring(s, 0, *s ? 1 : 0);
    txt(49, y + 32, 18, 620, WHITE, C, 32, letter);
    g_free(letter);
  }
  txt(83, y + (body ? 23 : 32), 17, 600, records.done[k] ? MUTED : INK, L,
      left - 105, *s ? s : "Untitled");
  if (body)
    txt(83, y + 45, 14, 460, MUTED, L, left - 107, body);
  hit(RECORD_PICK + k, 75, y, left - 82, 65);
  g_free(s);
}
static void record_view(void) {
  bool reminders = page == REMINDERS, contacts = page == CONTACTS;
  Color tint = contacts ? BLUE : reminders ? 0x1478f4 : 0x9850de;
  header("", WHITE, INK);
  int left = MIN(362, W * .409);
  txt(36, 115, 31, 700, tint, L, left - 40, names[page]);
  button(RECORD_ADD, W - 162, 15, 135, 49, BLUE, WHITE, "+  Add");
  int *order = record_order, n = 0, done = 0;
  for (int j = 0; j < 2; j++)
    for (int k = 0; k < COUNT(records.text); k++)
      if (*records.text[k] && records.done[k] == j) {
        order[n++] = k;
        done += j;
      }
  if (!n) {
    icon(page, W / 2, H * .40, 89);
    txt(W / 2, H * .40 + 91, 28, 670, INK, C, W - 84,
        contacts    ? "No contacts"
        : reminders ? "No reminders"
                    : "Your journal");
    txt(W / 2, H * .40 + 136, 17, 480, MUTED, C, W - 85,
        contacts ? "Save names, phone numbers and email addresses on this iPad."
        : reminders ? "Keep a checklist here. Items stay on this iPad."
                    : "Write your first entry. Entries stay on this iPad.");
    button(RECORD_ADD, W / 2 - 105, H * .40 + 183, 210, 53, tint, WHITE,
           contacts    ? "Add contact"
           : reminders ? "New reminder"
                       : "Write an entry");
    return;
  }
  if (records.which < 0 || !*records.text[records.which])
    records.which = order[0];
  uint64_t revision = records.which + 1;
  for (int j = 0; j < n; j++) {
    int k = order[j];
    revision =
        (revision ^ (g_str_hash(records.text[k]) + 131 * k + records.done[k])) *
        UINT64_C(0x100000001b3);
  }
  app_list(&records.start, (VelaRect){14, 169, left - 14, H - 265}, n, 1, 70,
           revision, record_cell, false);
  txt(left / 2, H - 68, 14, 490, MUTED, C, left - 146,
      reminders ? fmt("%d left", n - done) : fmt("%d saved", n));
  int x = left + 27, w = W - x - 28;
  box(x, 150, w, H - 279, 25, BG, 1);
  text_field(FIELD_RECORD, (VelaRect){x + 24, 187, w - 50, H - 349},
             records.text[records.which], 20, 450, lettering(INK),
             lettering(WHITE), true, false);
  button(RECORD_EDIT, x, H - 101, w * .29, 53, tint, WHITE, "Edit");
  button(RECORD_COPY, x + w * .31, H - 101, w * .29, 53, BG, tint, "Copy");
  button(RECORD_DELETE, x + w * .62, H - 101, w * .38, 53, 0xffeef2, 0xcd2d40,
         records.removing ? "Confirm delete" : "Delete");
}
