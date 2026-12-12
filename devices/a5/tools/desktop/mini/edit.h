// Touch editing uses its own rows, independent of application keyboard focus.
static bool shift, symbol;
static const char *keys(unsigned i) {
  static const char *lower[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
  static const char *number[] = {"1234567890", "-/:;()$&@", "!?.,#_+"};
  return symbol ? number[i] : lower[i];
}
static void keypad(void) {
  int w = MIN(880, W - 32), x = (W - w) / 2, y = H - 263;
  box(0, y - 6, W, 270, 0, 0xdde1eb, 1);
  for (int i = 0; i < 3; i++) {
    int n = strlen(keys(i));
    for (int j = 0; j < n; j++) {
      double xx = x + (j + (10 - n) * .5) * w / 10.;
      double yy = y + 7 + i * 63;
      char s[] = {keys(i)[j], 0};
      if (shift)
        s[0] = g_ascii_toupper(s[0]);
      box(xx + 3, yy + 2, w / 10. - 6, 54, 10, 0xa4aab5, 1);
      box(xx + 3, yy, w / 10. - 6, 54, 10, WHITE, 1);
      txt(xx + w / 20., yy + 27, 24, 470, INK, C, 0, s);
      hit(EDIT + 10 * i + j, xx, yy, w / 10., 61);
    }
  }
  int cw = w * .14;
  button(EDIT + 30, x, y + 133, cw, 54, shift ? BLUE : 0xc1c9d7,
         shift ? WHITE : INK, "Shift");
  button(EDIT + 31, x + w - cw, y + 133, cw, 54, 0xc1c9d7, INK, "Delete");
  button(EDIT + 32, x, y + 196, cw, 54, 0xc1c9d7, INK, symbol ? "ABC" : "123");
  button(EDIT + 33, x + cw + 10, y + 196, w - 2 * cw - 22, 54, WHITE, INK,
         "space");
  button(EDIT + 34, x + w - cw, y + 196, cw, 54, 0xc1c9d7, INK,
         edit == NOTES ? "Return" : "Done");
}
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
  src(INK, 1);
  pango_cairo_show_layout(g, p);
  cairo_restore(g);
  g_object_unref(p);
}
static void editor(void) {
  header(edit == NAME          ? "Lock Screen Name"
         : edit == NOTES       ? "Edit Note"
         : edit == CUSTOM_AUTO ? "Auto-lock"
                               : "Turn off after wake",
         BG, INK);
  button(CANCEL, W - 207, 17, 91, 45, WHITE, MUTED, "Cancel");
  button(SAVE, W - 107, 17, 85, 45, BLUE, WHITE, "Save");
  int h = edit == NOTES ? H - 390 : 90;
  box(28, 95, W - 56, h, 19, WHITE, 1);
  char *s = g_strconcat(input, "|", NULL);
  paragraph(53, 118, W - 106, h - 45, s, edit == NAME ? 26 : 21);
  g_free(s);
  if (edit == NAME)
    txt(38, 218, 16, 490, MUTED, L, W - 80,
        "Enter up to 40 characters. This appears every time the iPad wakes.");
  if (edit == CUSTOM_AUTO || edit == CUSTOM_SLEEP)
    txt(38, 218, 16, 490, MUTED, L, W - 80,
        edit == CUSTOM_AUTO ? "Enter 10 to 3600 seconds."
                            : "Enter 3 to 300 seconds.");
  keypad();
}
static void notes_view(void) {
  header("Notes", 0xfffcf4, INK);
  int side = MIN(294, W * .33);
  box(16, 81, side - 20, H - 120, 22, 0xf5f1e7, 1);
  txt(36, 121, 27, 680, INK, L, side - 56, "My notes");
  for (int i = 0; i < 5; i++) {
    int y = 158 + i * 83;
    if (book == i)
      box(26, y, side - 40, 73, 16, 0xffdd73, 1);
    char *s = g_strdup(notes[i]);
    char *p = strchr(s, '\n');
    if (p)
      *p = 0;
    txt(41, y + 25, 17, 630, INK, L, side - 74, *s ? s : "Empty note");
    g_free(s);
    txt(41, y + 50, 14, 480, MUTED, L, side - 76, fmt("Note %d", i + 1));
    hit(BROWSE + i, 26, y, side - 40, 73);
  }
  int x = side + 27;
  txt(x, 116, 18, 620, GOLD, L, 170, fmt("Note %d", book + 1));
  button(NAME, W - 139, 94, 110, 47, 0xffdc74, INK, "Edit");
  if (*notes[book])
    paragraph(x, 177, W - x - 37, H - 238, notes[book], 21);
  else
    txt(x, 194, 20, 465, MUTED, L, W - x - 30, "Tap to start writing.");
  hit(NAME, x, 160, W - x - 24, H - 207);
}
static void start_edit(void) {
  edit = page == NOTES ? NOTES : NAME;
  shift = symbol = false;
  g_strlcpy(input, edit == NAME ? owner : notes[book], sizeof input);
}
static bool commit_edit(void) {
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
  edit = 0;
  prefs();
  message("Saved");
  return true;
}
static void add(const char *s) {
  if ((edit == CUSTOM_AUTO || edit == CUSTOM_SLEEP) &&
      (strlen(input) + strlen(s) > 4 || strspn(s, "0123456789") != strlen(s)))
    return;
  if (edit == NAME && strpbrk(s, "\r\n\t"))
    return;
  if ((edit == NAME && g_utf8_strlen(input, -1) >= 40) ||
      strlen(input) + strlen(s) >= sizeof input) {
    message("No more space in this field.");
    return;
  }
  g_strlcat(input, s, sizeof input);
  shift = false;
}
static void edit_key(int i) {
  if (i == 30)
    shift = !shift;
  else if (i == 31) {
    if (*input)
      *g_utf8_prev_char(input + strlen(input)) = 0;
  } else if (i == 32)
    symbol = !symbol;
  else if (i == 33)
    add(" ");
  else if (i == 34) {
    if (edit != NOTES)
      commit_edit();
    else
      add("\n");
  } else if (i >= 0 && i < 30 && i % 10 < (int)strlen(keys(i / 10))) {
    char s[] = {keys(i / 10)[i % 10], 0};
    if (shift)
      s[0] = g_ascii_toupper(s[0]);
    add(s);
  }
}
