// Codex keeps the transcript in a single column. A compact composer can
// stay open while the user reads older answers or changes reasoning.
static int conversation_y, conversation_bottom;
static Color chat_bg(void) { return dark ? 0x000000 : WHITE; }
static Color chat_fill(void) { return dark ? 0x242426 : 0xf2f2f3; }
static Color chat_ink(void) { return dark ? 0xf8f8f8 : 0x141416; }
static void chat_circle(int id, int x, int y, int r, Color fill, Color fg) {
  dot(x, y + 1, r + 1, 0x000000, .07);
  dot(x, y, r, fill, 1);
  ring(x, y, r, .8, 1, dark ? WHITE : 0x111113, .09);
  if (id == NEW_CHAT || id == CHAT_EDIT) {
    path(x - 9, y - 7, 16, 16, 4);
    src(fg, 1);
    cairo_set_line_width(g, 1.9);
    cairo_stroke(g);
    line(x - 3, y + 3, x + 9, y - 9, 6, fill, 1);
    line(x - 3, y + 3, x + 9, y - 9, 2.5, fg, 1);
  } else if (id == SHOW_RECENT) {
    line(x - 10, y - 5, x + 10, y - 5, 2, fg, 1);
    line(x - 10, y + 4, x + 3, y + 4, 2, fg, 1);
  } else if (id == SHOW_ACCOUNT) {
    ring(x, y - 5, 5, 1.9, 1, fg, 1);
    cairo_arc(g, x, y + 11, 8, M_PI, 2 * M_PI);
    src(fg, 1);
    cairo_set_line_width(g, 1.9);
    cairo_stroke(g);
  } else if (id == CHAT_TOOLS) {
    line(x - 9, y, x + 9, y, 2.1, fg, 1);
    line(x, y - 9, x, y + 9, 2.1, fg, 1);
  } else if (id == STOP_CHAT) {
    bool prev = fixed_art;
    fixed_art = true;
    box(x - 7, y - 7, 14, 14, 3, fg, 1);
    fixed_art = prev;
  } else if (id == SEND_CHAT || id == CHAT_BOTTOM) {
    int d = id == CHAT_BOTTOM ? -1 : 1;
    line(x, y - 9 * d, x, y + 9 * d, 2.5, fg, 1);
    line(x, y - 9 * d, x - 8, y - d, 2.5, fg, 1);
    line(x, y - 9 * d, x + 8, y - d, 2.5, fg, 1);
  } else if (id == RECORD_INFO) {
    for (int i = -2; i <= 2; i++) {
      int h = (int[]){3, 8, 11, 6, 3}[i + 2];
      line(x + i * 4.5, y - h, x + i * 4.5, y + h, 2.6, fg, 1);
    }
  }
  hit(id, x - r - 2, y - r - 2, 2 * r + 4, 2 * r + 4);
}
static void chat_bar(bool composing) {
  Color bg = chat_bg(), ink = chat_ink();
  box(0, 0, W, H, 0, bg, 1);
  chat_circle(SHOW_RECENT, 42, 38, 23, bg, ink);
  if (!composing) {
    chat_circle(NEW_CHAT, W - 41, 38, 23, bg, ink);
    chat_circle(SHOW_ACCOUNT, W - 100, 38, 23, bg, ink);
  } else
    button(SAVE, W - 119, 15, 98, 46, chat_fill(), BLUE, "Hide");
  double cx = W * .5;
  bool chosen = *models.id;
  int y = chosen ? 26 : 37;
  txt(cx - 9, y, 21, 695, INK, C, 136, "Codex");
  line(cx + 32, y - 2, cx + 37, y + 3, 2, ink, 1);
  line(cx + 37, y + 3, cx + 42, y - 2, 2, ink, 1);
  if (chosen)
    txt(cx, 51, 13, 530, MUTED, C, 300,
        *models.effort
            ? fmt("%s  ·  %s", models.title, level_title(models.effort))
            : models.title);
  hit(MODEL_MENU, cx - 149, 8, 298, 58);
}
static void model_cell(const VelaCell *cell) {
  int i = cell->index, x = cell->bounds.x - 18, yy = cell->bounds.y,
      dy = cell->bounds.height, left = cell->bounds.width + 8;
  if (!models.items || i >= models.count)
    return;
  bool active = models.selected == i;
  box(x + 18, yy, left - 15, dy - 3, 14, active ? 0xdceaff : WHITE, 1);
  txt(x + 33, yy + dy * .47, 16, active ? 630 : 510, active ? BLUE : INK, L,
      left - 72, models.items[i].name);
  if (active) {
    int xx = x + left - 26;
    line(xx - 6, yy + dy * .47, xx - 1, yy + dy * .47 + 5, 2.4, lettering(BLUE),
         1);
    line(xx - 1, yy + dy * .47 + 5, xx + 8, yy + dy * .47 - 6, 2.4,
         lettering(BLUE), 1);
  }
  hit(MODEL_SELECT + i, x + 18, yy, left - 15, dy - 2);
}
static void effort_cell(const VelaCell *cell) {
  int i = cell->index, sp = cell->bounds.x, yy = cell->bounds.y,
      dy = cell->bounds.height, ew = cell->bounds.width - 7;
  if (!models.items || models.selected < 0 || models.selected >= models.count)
    return;
  struct model_info *m = &models.items[models.selected];
  if (i >= m->count)
    return;
  bool active = models.level == i;
  box(sp, yy, ew, dy - 3, 14, active ? 0xdceaff : WHITE, 1);
  txt(sp + 16, yy + dy * .47, 16, active ? 630 : 510, active ? BLUE : INK, L,
      ew - 94, level_title(m->levels[i].id));
  if (i == m->normal)
    txt(sp + ew - 49, yy + dy * .47, 13, 510, MUTED, R, 63, "Default");
  ring(sp + ew - 23, yy + dy * .47, 8, 1.5, 1,
       active ? lettering(BLUE) : lettering(MUTED), .75);
  if (active)
    dot(sp + ew - 23, yy + dy * .47, 5, lettering(BLUE), 1);
  hit(EFFORT_SELECT + i, sp, yy, ew, dy - 2);
}
static void model_view(void) {
  int w = MIN(828, W - 56), x = (W - w) / 2, h = MIN(635, H - 56),
      y = (H - h) / 2;
  int left = w * .48, sp = x + left + 16, ew = w - left - 42;
  bool busy = chat.task == MODEL_LIST || chat.task == MODEL_CATALOG;
  box(0, 0, W, H, 0, chat_bg(), 1);
  box(x, y, w, h, 32, dark ? 0x18181a : 0xf6f6f8, 1);
  txt(x + 26, y + 42, 26, 690, INK, L, w - 216, "Model & reasoning");
  if (models.saved_catalog && models.loaded && !busy)
    txt(x + w - 144, y + 43, 14, 480, MUTED, R, 166, "Saved list");
  button(busy ? STOP_CHAT : SHOW_CHAT, x + w - 124, y + 21, 99, 44, WHITE, INK,
         busy ? "Stop" : "Cancel");
  if (!models.loaded) {
    txt(W / 2, y + h * .405, 24, 620, INK, C, w - 46,
        busy ? "Finding models…" : "Models unavailable");
    txt(W / 2, y + h * .50, 17, 480, MUTED, C, w - 46,
        *chat.state ? chat.state
                    : "Connect to the local Codex app server to see models.");
    if (!busy) {
      button(MODEL_RELOAD, W / 2 - 152, y + h * .62, 142, 49, BLUE, WHITE,
             "Try again");
      button(SHOW_ACCOUNT, W / 2 + 8, y + h * .62, 142, 49, WHITE, BLUE,
             "Account");
    }
    return;
  }
  struct model_info *m = &models.items[models.selected];
  txt(x + 28, y + 99, 15, 630, MUTED, L, 180, "Model");
  txt(sp + 6, y + 99, 15, 630, MUTED, L, 181, "Reasoning effort");
  int dy = MIN(50, (h - 273) / 7);
  if (models.start < 0)
    models.start = MAX(0, (-models.start - 3) * dy);
  if (models.level_start < 0)
    models.level_start = MAX(0, (-models.level_start - 3) * dy);
  uint64_t revision = models.selected;
  for (int i = 0; i < models.count; i++)
    revision = revision * 31 + g_str_hash(models.items[i].name);
  app_list(&models.start, (VelaRect){x + 18, y + 121, left - 8, 7 * dy},
           models.count, 1, dy, revision, model_cell, false);
  if (!m->count)
    txt(sp + 10, y + 150, 15, 510, MUTED, L, ew,
        "This model sets its own effort.");
  revision = revision * 31 + models.level;
  revision = revision * 31 + m->normal;
  for (int i = 0; i < m->count; i++)
    revision = revision * 31 + g_str_hash(m->levels[i].id);
  app_list(&models.level_start, (VelaRect){sp, y + 121, ew + 7, 7 * dy},
           m->count, 1, dy, revision, effort_cell, false);
  int info = y + 124 + dy * 7;
  paragraph(x + 30, info + 6, w - 60, h - (info - y) - 97,
            m->count && *m->levels[models.level].hint
                ? m->levels[models.level].hint
                : m->description,
            15);
  button(MODEL_AUTO, x + 22, y + h - 73, 173, 51, WHITE, INK,
         "Use thread setting");
  button(MODEL_RELOAD, x + 206, y + h - 73, 124, 51, WHITE, BLUE, "Refresh");
  button(MODEL_DONE, x + w - 198, y + h - 73, 173, 51, BLUE, WHITE, "Apply");
}
static bool model_action(int id) {
  if (id == MODEL_MENU || id == MODEL_RELOAD) {
    chat.view = MODEL_MENU;
    if (id == MODEL_RELOAD || !models.loaded)
      begin_chat(id == MODEL_MENU && logged_in ? MODEL_CATALOG : MODEL_LIST);
    else {
      int index = models.default_item;
      for (int i = 0; i < models.count; i++)
        if (!strcmp(models.id, models.items[i].id))
          index = i;
      select_model(index);
      models.start = -index;
    }
  } else if (chat.view != MODEL_MENU)
    return false;
  else if (id >= MODEL_SELECT && id < MODEL_SELECT + models.count)
    select_model(id - MODEL_SELECT);
  else if (id >= EFFORT_SELECT && models.loaded &&
           id < EFFORT_SELECT + models.items[models.selected].count)
    models.level = id - EFFORT_SELECT;
  else if (id == MODEL_DONE || id == MODEL_AUTO) {
    if (save_model(id == MODEL_AUTO)) {
      chat.view = 0;
      *chat.state = 0;
    }
  } else
    return false;
  return true;
}
// Only trusted formatting is applied. Never feed model text to Pango as markup.
static PangoLayout *message_layout(const char *s, int width, bool assistant) {
  PangoLayout *p = pango_cairo_create_layout(g);
  pango_font_description_set_absolute_size(font, (large_type ? 21 : 18) *
                                                     PANGO_SCALE);
  pango_font_description_set_weight(font, bold_type ? PANGO_WEIGHT_MEDIUM
                                                    : PANGO_WEIGHT_NORMAL);
  pango_layout_set_font_description(p, font);
  pango_layout_set_width(p, width * PANGO_SCALE);
  pango_layout_set_wrap(p, PANGO_WRAP_WORD_CHAR);
  pango_layout_set_spacing(p, 5 * PANGO_SCALE);
  if (!assistant || !strpbrk(s, "*#\x60")) {
    pango_layout_set_text(p, s, -1);
    return p;
  }
  GString *text = g_string_new(NULL);
  PangoAttrList *attrs = pango_attr_list_new();
  while (*s) {
    bool heading =
        (text->len == 0 || text->str[text->len - 1] == '\n') && *s == '#';
    bool bold = g_str_has_prefix(s, "**");
    bool block = g_str_has_prefix(s, "\x60\x60\x60");
    const char *end = NULL, *start = s;
    if (heading) {
      while (*start == '#')
        start++;
      if (*start == ' ') {
        start++;
        end = strchr(start, '\n');
        if (!end)
          end = start + strlen(start);
      }
    } else if (bold) {
      start = s + 2;
      end = strstr(start, "**");
    } else if (*s == '\x60') {
      start = s + (block ? 3 : 1);
      end = strstr(start, block ? "\x60\x60\x60" : "\x60");
      if (block && end) {
        const char *lf = strchr(start, '\n');
        if (lf && lf < end)
          start = lf + 1;
      }
    }
    if (end) {
      PangoAttribute *a = (heading || bold)
                              ? pango_attr_weight_new(PANGO_WEIGHT_BOLD)
                              : pango_attr_family_new("Monospace");
      a->start_index = text->len;
      g_string_append_len(text, start, end - start);
      a->end_index = text->len;
      pango_attr_list_insert(attrs, a);
      s = end + (heading ? 0 : bold ? 2 : block ? 3 : 1);
    } else {
      g_string_append_c(text, *s);
      s++;
    }
  }
  pango_layout_set_text(p, text->str, text->len);
  pango_layout_set_attributes(p, attrs);
  pango_attr_list_unref(attrs);
  g_string_free(text, true);
  return p;
}
struct message_size {
  int width, height, wrap, style;
  PangoLayout *p;
  VelaTextLines lines;
  char *source;
};
static struct message_size metrics[2 * (COUNT(exchanges) + 1)];
static struct text_row {
  int x, y;
  bool user;
} thread_rows[COUNT(metrics)];
static int thread_count;
static unsigned thread_revision;
static void release_message_layout(struct message_size *m) {
  g_clear_object(&m->p);
  vela_text_lines_clear(&m->lines);
}
static void forget_metric(struct message_size *m) {
  ++thread_revision;
  release_message_layout(m);
  g_clear_pointer(&m->source, g_free);
  *m = (struct message_size){0};
}
static void clear_metrics(void) {
  for (int i = 0; i < COUNT(metrics); i++)
    forget_metric(metrics + i);
}
static void message_strip(const VelaCell *cell) {
  int top = cell->bounds.y, bottom = top + cell->bounds.height;
  for (int i = 0; i < thread_count; i++) {
    struct text_row row = thread_rows[i];
    struct message_size *m = metrics + i;
    int y = top + row.y - cell->row * cell->bounds.height;
    if (y > bottom + 16)
      break;
    if (!m->source || y + m->height < top - 16)
      continue;
    if (!m->p)
      m->p = message_layout(m->source, m->wrap, !row.user);
    if (!m->lines.lines)
      vela_text_lines_build(&m->lines, m->p);
    if (row.user)
      box(row.x - 18, y - 12, m->width + 36, m->height + 24, 23, chat_fill(),
          1);
    src(chat_ink(), 1);
    vela_text_lines_draw(&m->lines, g, m->p, row.x, y, top, bottom);
  }
}
static void draw_thread(int x, int top, int w, int bottom) {
  int n = 0, y = 14;
  for (int j = 0; j <= exchange_count; j++) {
    const char *q = j < exchange_count ? exchanges[j].question : chat.question;
    const char *r = j < exchange_count ? exchanges[j].reply : chat.reply;
    for (int i = 0; i < 2; i++) {
      const char *s = i ? r : q;
      if (!*s)
        continue;
      int wrap = i ? w - 20 : w * .76 - 38,
          style = i + 2 * large_type + 4 * bold_type;
      struct message_size *m = metrics + n;
      if (!m->source || m->wrap != wrap || m->style != style ||
          strcmp(s, m->source)) {
        forget_metric(m);
        m->source = g_strdup(s);
        m->style = style;
        m->wrap = wrap;
        m->p = message_layout(s, wrap, i);
        pango_layout_get_pixel_size(m->p, &m->width, &m->height);
      }
      thread_rows[n++] = (struct text_row){i ? x + 8 : x + w - 27 - m->width,
                                           y + (i ? 2 : 13), !i};
      y += m->height + (i ? 35 : 55);
    }
  }
  for (int i = n; i < COUNT(metrics); i++)
    if (metrics[i].source)
      forget_metric(metrics + i);
  int h = MAX(1, bottom - top);
  chat.max_offset = MAX(0, y + 35 - h);
  chat.offset =
      chat.follow ? chat.max_offset : CLAMP(chat.offset, 0, chat.max_offset);
  thread_count = n;
  enum { CHAT_STRIP = 136 };
  app_list_content(&chat.offset, (VelaRect){3, top, W - 6, h},
                   (y + 35 + CHAT_STRIP - 1) / CHAT_STRIP, 1, CHAT_STRIP,
                   thread_revision, message_strip, false, y + 35);
  // Content and input use the same offsets. Retain layouts only close to
  // the viewport, including an incoming strip in each direction.
  for (int i = 0; i < n; i++) {
    struct text_row row = thread_rows[i];
    struct message_size *m = metrics + i;
    int v = row.y + top - chat.offset;
    if (v + m->height > top - 16 && v < bottom + 16) {
      if (!m->p)
        m->p = message_layout(m->source, m->wrap, !row.user);
      VelaRect box = vela_text_clip(
          (VelaRect){row.x - 5, v - 4, m->width + 12, m->height + 8},
          (VelaRect){x - 13, top, w + 26, h});
      text_bind(FIELD_MESSAGE + i, m->p, box, row.x, v, chat_ink(),
                row.user ? chat_fill() : chat_bg(), lettering(BLUE),
                &chat.offset, chat.max_offset, false);
    } else if (v + m->height < top - 2 * CHAT_STRIP ||
               v > bottom + 2 * CHAT_STRIP)
      release_message_layout(m);
  }
  int controls = top + y - chat.offset - 12;
  if (!chat.task && *chat.reply && controls >= top + 19 &&
      controls < bottom - 17) {
    txt(x + 9, controls, 15, 560, MUTED, L, 82, "Copy");
    hit(CHAT_COPY, x + 3, controls - 20, 70, 40);
    txt(x + 90, controls, 15, 560, MUTED, L, 160, "Edit prompt");
    hit(CHAT_EDIT, x + 76, controls - 20, 127, 40);
  }
  if (chat.max_offset > 0) {
    if (chat.offset + 42 < chat.max_offset)
      chat_circle(CHAT_BOTTOM, W / 2, bottom - 26, 19, chat_fill(), chat_ink());
  }
}
static void history_view(int x, int w) {
  box(0, 0, W, H, 0, chat_bg(), 1);
  button(SHOW_CHAT, x, 22, 107, 46, chat_fill(), INK, "‹  Chat");
  if (!chat.task)
    button(NEW_CHAT, x + w - 126, 22, 126, 46, chat_fill(), INK, "New chat");
  int top = MAX(105, (H - 540) / 2);
  txt(x, top, 33, 690, INK, L, w, "Chats");
  txt(x, top + 44, 16, 490, MUTED, L, w - 8, chat.state);
  for (int i = 0; i < chat.count; i++) {
    int y = top + 82 + 66 * i;
    box(x, y, w, 62, 18, chat_fill(), 1);
    txt(x + 20, y + 31, 17, 550, INK, L, w - 71, chat.names[i]);
    chevron(x + w - 28, y + 31, 1, lettering(MUTED));
    hit(PICK_CHAT + i, x, y, w, 62);
  }
  if (chat.task)
    button(STOP_CHAT, x, top + 430, w, 49, chat_fill(), BLUE, "Stop");
  else if (chat.history_page || *chat.history_cursor[1])
    txt(x + w / 2, top + 447, 15, 510, MUTED, C, w,
        chat.history_page + 1 < COUNT(chat.history_cursor) &&
                *chat.history_cursor[chat.history_page + 1]
            ? "Swipe up for older chats"
            : "Swipe down for newer chats");
}
static void conversation(bool composing) {
  chat_bar(composing);
  int w = MIN(W - 68, 724), x = (W - w) / 2;
  int cy = H - (composing ? keyboard_height() + 94 : 146);
  bool empty = !*chat.question && !*chat.reply && !exchange_count;
  conversation_y = 80;
  conversation_bottom = cy - 12;
  if (empty) {
    int center = (cy + 68) / 2;
    if (!composing) {
      txt(W * .5, center - 57, 34, 650, INK, C, w, "What can I help with?");
      const int acts[] = {START_BUILD, START_LEARN, START_MAP};
      const char *suggestions[] = {"Build an app", "Explore files",
                                   "Check my iPad"};
      int cw = MIN(185, (w - 28) / 3);
      for (int i = 0; i < 3; i++) {
        int xx = W * .5 + (cw + 10) * (i - 1) - cw * .5, yy = center + 4;
        path(xx + .5, yy + .5, cw - 1, 52, 26);
        src(chat_ink(), .15);
        cairo_set_line_width(g, 1);
        cairo_stroke(g);
        Color col = (Color[]){0x9a5ce7, 0x1881ee, 0x19ae78}[i];
        if (!i) {
          chevron(xx + 21, yy + 26, -1, col);
          chevron(xx + 35, yy + 26, 1, col);
        } else if (i == 1) {
          box(xx + 18, yy + 18, 10, 6, 2, col, 1);
          box(xx + 18, yy + 21, 21, 14, 3, col, 1);
        } else {
          path(xx + 17, yy + 16, 17, 21, 3);
          src(col, 1);
          cairo_set_line_width(g, 2);
          cairo_stroke(g);
          dot(xx + 26, yy + 33, 1, col, 1);
        }
        txt(xx + 47, yy + 26, 15.5, 550, INK, L, cw - 52, suggestions[i]);
        hit(acts[i], xx, yy, cw, 53);
      }
    } else
      txt(W * .5, center, 25, 620, INK, C, w, "Ask Codex");
  } else
    draw_thread(x, conversation_y, w, conversation_bottom);
  const char *text = composing ? input : draft;
  Color ink = chat_ink(), bg = chat_bg();
  int mid = cy + 40;
  chat_circle(CHAT_TOOLS, x + 24, mid, 23, chat_fill(), ink);
  int start = x + 60, end = x + w;
  box(start, cy + 3, end - start, 77, 36, chat_fill(), 1);
  if (*text || composing) {
    text_field(composing ? FIELD_INPUT : FIELD_DRAFT,
               (VelaRect){start + 19, cy + 12, end - start - 140, 58}, text, 18,
               450, ink, chat_fill(), true, !composing);
  } else
    txt(start + 24, mid, 19, 470, MUTED, L, w - 251, "Ask Codex");
  hit(WRITE_CHAT, start, cy + 3, w - 178, 77);
  if (chat.task)
    chat_circle(STOP_CHAT, end - 40, mid, 25, ink, bg);
  else {
    if (*text || composing) {
      chat_circle(RECORD_INFO, end - 97, mid, 19, chat_fill(), ink);
      chat_circle(SEND_CHAT, end - 40, mid, 25, *text ? ink : 0x9b9ba2, bg);
    } else {
      path(end - 101, mid - 12, 10, 16, 5);
      src(ink, 1);
      cairo_set_line_width(g, 1.9);
      cairo_stroke(g);
      cairo_arc(g, end - 96, mid, 9, 0, M_PI);
      src(ink, 1);
      cairo_stroke(g);
      line(end - 96, mid + 9, end - 96, mid + 13, 1.8, ink, 1);
      hit(DICTATE_NOW, end - 118, mid - 23, 44, 46);
      chat_circle(RECORD_INFO, end - 40, mid, 25, ink, bg);
    }
  }
  if (composing)
    keypad();
  else if (*chat.state || !logged_in)
    txt(W / 2, cy + 109, 14.5, 500, MUTED, C, w,
        *chat.state ? chat.state : "Sign in under Account to send messages.");
  if (!composing) {
    box(W * .5 - 70, H - 13, 140, 5, 3, lettering(INK), .76);
    hit(HOME, W * .5 - 113, H - 25, 226, 25);
  }
  if (chat.view == CHAT_TOOLS) {
    nh = 0;
    int left = x, yy = cy - 339;
    box(0, 0, W, H, 0, 0x07070b, .20);
    hit(SHOW_CHAT, 0, 0, W, MAX(1, yy - 1));
    hit(SHOW_CHAT, left + 322, yy, W - left - 322, 339);
    hit(SHOW_CHAT, 0, cy, W, H - cy);
    box(left, yy, 320, 330, 28, dark ? 0x27272a : 0xfdfdff, .99);
    const int acts[] = {MODEL_MENU, PROJECT,     SHOW_MY_APPS,
                        PREVIEW,    RECORD_INFO, SHOW_ACCOUNT};
    const char *labels[] = {"Model & reasoning", "Project files",
                            "My apps",           "Preview website",
                            "Voice & dictation", "Account & setup"};
    for (int i = 0; i < 6; i++) {
      int ty = yy + 10 + i * 52;
      txt(left + 23, ty + 25, 17, 550, INK, L, 249, labels[i]);
      chevron(left + 292, ty + 25, 1, lettering(MUTED));
      if (i)
        line(left + 21, ty - 1, left + 298, ty - 1, 1, ink, .10);
      hit(acts[i], left + 7, ty, 306, 51);
    }
  }
}
