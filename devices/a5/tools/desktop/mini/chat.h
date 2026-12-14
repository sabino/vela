static void chat_body(int x, int y, int w, int h, const char *s) {
  PangoLayout *p = pango_cairo_create_layout(g);
  pango_font_description_set_absolute_size(font, 18 * PANGO_SCALE);
  pango_font_description_set_weight(font, PANGO_WEIGHT_NORMAL);
  pango_layout_set_font_description(p, font);
  pango_layout_set_width(p, (w - 68) * PANGO_SCALE);
  pango_layout_set_wrap(p, PANGO_WRAP_WORD_CHAR);
  pango_layout_set_spacing(p, 5 * PANGO_SCALE);
  pango_layout_set_text(p, s, -1);
  int height;
  pango_layout_get_pixel_size(p, NULL, &height);
  chat.offset = CLAMP(chat.offset, 0, MAX(0, height - h));
  cairo_save(g);
  cairo_rectangle(g, x, y, w - 66, h);
  cairo_clip(g);
  cairo_move_to(g, x, y - chat.offset);
  src(lettering(INK), 1);
  pango_cairo_show_layout(g, p);
  cairo_restore(g);
  g_object_unref(p);
  if (height > h && h >= 96) {
    button(RESULT_UP, x + w - 52, y, 50, 44, BG, BLUE, "Up");
    button(RESULT_DOWN, x + w - 52, y + h - 44, 50, 44, BG, BLUE, "Dn");
  }
}
static void setup_view(void) {
  header("Codex setup", BG, INK);
  int w = MIN(W - 80, 688), x = (W - w) / 2, y = MAX(85, (H - 548) / 2);
  bool running = chat.task == SELF_CHECK;
  if (!running)
    button(SHOW_ACCOUNT, W - 149, 15, 124, 48, WHITE, BLUE, "Account");
  txt(x, y + 21, 20, 650, INK, L, w, "On this iPad");
  row(x, y + 52, w, "Codex CLI", codex_ok ? "Installed" : "Missing", 0);
  row(x, y + 119, w, "Vela skills", fmt("%d of 4 present", skill_count()), 0);
  row(x, y + 186, w, "App builder",
      !access("/usr/local/bin/vela-app", X_OK) ? "Installed" : "Missing", 0);
  row(x, y + 253, w, "Microphone card",
      !mic_driver()                      ? "Driver unavailable"
      : access("/usr/bin/arecord", X_OK) ? "Install ALSA utilities"
                                         : "Detected",
      0);
  row(x, y + 320, w, "Speaker software",
      !access("/usr/bin/aplay", X_OK) ? "Installed" : "Install ALSA utilities",
      0);
  txt(x, y + 421, 20, 650, INK, L, w, "Shell permissions");
  txt(x, y + 453, 16, 490, MUTED, L, w,
      running           ? "Testing a private folder as the project user…"
      : shell_check > 0 ? "Passed. Project writes worked and writes outside "
                          "the folder were blocked."
      : shell_check < 0 ? "Failed. Check bubblewrap and kernel namespaces. My "
                          "apps still works."
                        : "Test workspace access offline. This uses temporary "
                          "files and no microphone.");
  if (!running)
    button(TEST_SHELL, x, y + 482, w, 54, BLUE, WHITE,
           shell_check ? "Test again" : "Test workspace");
  else
    txt(W / 2, y + 509, 18, 610, BLUE, C, w, "Checking…");
}
static void chat_view(void) {
  if (chat.view == SHOW_SETUP) {
    setup_view();
    return;
  }
  if (chat.view == SHOW_ACCOUNT) {
    codex_view();
    button(SHOW_CHAT, W - 149, 15, 124, 48, WHITE, BLUE, "Chat");
    return;
  }
  bool composing = edit == CODEX;
  header("Codex", WHITE, INK);
  if (device.key && !device.project) {
    int x = MAX(35, (W - 724) / 2), w = W - 2 * x, y = MAX(88, (H - 460) / 2);
    box(x, y, w, 444, 31, BG, 1);
    txt(x + 30, y + 46, 15, 720, 0xb62d47, L, w - 60,
        "SYSTEM ACCESS   /   ROOT");
    txt(x + 30, y + 95, 29, 680, INK, L, w - 60,
        device.pid ? "Running approved command" : "Allow this command once?");
    txt(x + 30, y + 139, 17, 500, MUTED, L, w - 60,
        "Full access to the iPad. Output goes to Codex.");
    box(x + 24, y + 173, w - 48, 148, 18, 0x151d30, 1);
    PangoLayout *cmd = pango_cairo_create_layout(g);
    PangoFontDescription *fixed =
        pango_font_description_from_string("Monospace 16px");
    pango_layout_set_font_description(cmd, fixed);
    pango_layout_set_text(cmd, device.command, -1);
    pango_layout_set_width(cmd, (w - 86) * PANGO_SCALE);
    pango_layout_set_wrap(cmd, PANGO_WRAP_CHAR);
    int width, height;
    pango_layout_get_pixel_size(cmd, &width, &height);
    bool fits = height <= 124 && width <= w - 86;
    if (!fits)
      pango_layout_set_text(cmd, "Too long to review. Cancel this request.",
                            -1);
    cairo_move_to(g, x + 43, y + 188);
    src(WHITE, 1);
    pango_cairo_show_layout(g, cmd);
    pango_font_description_free(fixed);
    g_object_unref(cmd);
    button(DENY_DEVICE, x + 25, y + 354, (w - 68) / 2, 58, WHITE, INK,
           device.pid ? "Stop" : "Deny");
    if (!device.pid && fits)
      button(ALLOW_DEVICE, x + 42 + (w - 68) / 2, y + 354, (w - 68) / 2, 58,
             0xc62b48, WHITE, "Allow once");
    return;
  }
  if (!composing && !chat.task && chat.view != RECORD_INFO) {
    button(NEW_CHAT, W - 135, 15, 113, 48, BG, BLUE, "New chat");
  } else if (composing)
    button(SAVE, W - 141, 15, 120, 48, BG, BLUE, "Done");
  int w = MIN(W - 80, 760), x = (W - w) / 2;
  if (chat.view == RECORD_INFO) {
    button(SHOW_CHAT, x, 94, 110, 47, BG, BLUE, "‹  Chat");
    int y = H / 2 - 78;
    bool recording = chat.task == CAPTURE, working = chat.task == TRANSCRIBE;
    bool live = chat.task == LIVE_VOICE;
    bool speaking =
        voice.active && (voice.sound->len || ms() < voice.speaking_until);
    bool hearing = voice.active && !voice.muted && !speaking;
    for (int i = -10; i <= 10; i++) {
      double h =
          7 + fabs((hearing ? 9 + voice.level : 32) * sin(i * .77 + .2)) *
                  cos(i * .108);
      line(W / 2 + i * 12, y - h - 52, W / 2 + i * 12, y + h - 52, 6,
           recording || hearing ? 0xf24372 : 0x396af1, 1);
    }
    txt(W / 2, y + 38, 35, 670, INK, C, w,
        live        ? (!voice.active ? "Connecting…"
                       : speaking    ? "Codex is speaking"
                       : voice.muted ? "Microphone off"
                                     : "Listening…")
        : recording ? "Listening…"
        : chat.wav  ? "Recording ready"
        : working   ? "Transcribing…"
                    : "Talk with Codex");
    txt(W / 2, y + 99, 18, 510, MUTED, C, w,
        live ? (*voice.transcript
                    ? voice.transcript
                    : "Speak naturally. Ask Codex to work on this iPad.")
        : chat.wav || working || recording
            ? "Transcribe sends this clip to OpenAI for review."
            : "Live voice sends audio to OpenAI and plays spoken replies.");
    txt(W / 2, y + 130, 17, 470, MUTED, C, w,
        live ? "Voice ends when you leave Codex or lock the screen."
        : chat.wav || working || recording
            ? "Review the text before sending your message."
            : "Or dictate an eight-second message and review it first.");
    if (live) {
      if (voice.active)
        button(MIC_TOGGLE, W / 2 - 217, y + 174, 204, 60, BG, BLUE,
               voice.muted ? "Unmute" : "Mute");
      button(STOP_CHAT, W / 2 + 13, y + 174, 204, 60, 0xc53050, WHITE,
             "End voice");
    } else if (!chat.task && !chat.wav) {
      button(LIVE_START, W / 2 - 227, y + 174, 214, 60, BLUE, WHITE,
             "Start live voice");
      button(RECORD, W / 2 + 13, y + 174, 214, 60, BG, BLUE, "Dictate");
    } else if (!chat.task)
      button(chat.wav ? UPLOAD : RECORD, W / 2 - 150, y + 174, 300, 60, BLUE,
             WHITE, chat.wav ? "Transcribe" : "Record");
    if (!live && (chat.task || chat.wav))
      button(DISCARD, W / 2 - 105, y + 250, 210, 47, BG, 0xc63050, "Discard");
    txt(W / 2, H - 62, 16, 530, MUTED, C, w, chat.state);
    return;
  }
  if (chat.view == SHOW_RECENT) {
    button(SHOW_CHAT, x, 97, 110, 47, BG, BLUE, "‹  Chat");
    txt(x, 207, 33, 680, INK, L, w, "Recent conversations");
    txt(x, 250, 17, 520, MUTED, L, w, chat.state);
    for (int i = 0; i < chat.count; i++)
      row(x, 291 + 69 * i, w, chat.names[i], "", PICK_CHAT + i);
    return;
  }
  int cy = H - (composing ? keyboard_height()+96 : 160);
  bool empty = !*chat.question && !*chat.reply;
  if (!composing) {
    const int shortcuts[] = {SHOW_RECENT, PROJECT, SHOW_MY_APPS, PREVIEW,
                             SHOW_ACCOUNT};
    const char *labels[] = {"History", "Files", "My apps", "Preview site",
                            "Account"};
    for (int i = 0; i < 5; i++)
      button(shortcuts[i], x + i * w / 5, 87, w / 5 - 7, 46, BG, 0x30436d,
             labels[i]);
    if (empty) {
      int y = 178 + (H - 728) / 3;
      for (int i = 3; i; i--)
        dot(W / 2, y + 44, 47 + 10 * i, 0x446bff, .035);
      icon(CODEX, W / 2, y + 44, 78);
      txt(W / 2, y + 145, 36, 665, INK, C, w, "What should we make?");
      txt(W / 2, y + 186, 17, 480, MUTED, C, w,
          "Your workspace is on this iPad. Codex runs when you ask.");
      const char *titles[] = {"Make an app", "Explore files", "Check my iPad"};
      const char *captions[] = {"A habit tracker", "See my projects",
                                "Battery and storage"};
      for (int i = 0; i < 3; i++) {
        int xx = x + i * w / 3, yy = y + 239;
        box(xx, yy, w / 3 - 9, 102, 22,
            (Color[]){0xeaf3ff, 0xeff8f5, 0xf5f0ff}[i], 1);
        txt(xx + 17, yy + 35, 18, 665,
            (Color[]){0x105ac1, 0x007c6d, 0x7045c9}[i], L, w / 3 - 39,
            titles[i]);
        txt(xx + 17, yy + 68, 15, 480, MUTED, L, w / 3 - 38, captions[i]);
        hit(START_BUILD + i, xx, yy, w / 3 - 9, 102);
      }
    }
  }
  if (!empty) {
    int top = composing ? 80 : 155;
    box(x + w * .13, top, w * .87, 58, 23, 0xe9f1ff, 1);
    txt(x + w - 22, top + 29, 17, 550, INK, R, w * .87 - 42, chat.question);
    icon(CODEX, x + 15, top + 97, 30);
    txt(x + 42, top + 97, 16, 665, INK, L, w - 60, "Codex");
    chat_body(x, top + 130, w, cy - top - 143,
              *chat.reply ? chat.reply : chat.state);
  } else if (composing) {
    txt(W / 2, cy - 110, 25, 620, INK, C, w,
        "Describe what you want to build.");
    txt(W / 2, cy - 68, 17, 470, MUTED, C, w,
        "Leave passwords and private files out of your prompt.");
  }
  box(x, cy, w, 80, 30, 0xf0f3f9, 1);
  const char *s = composing ? input : draft;
  if (*s || composing) {
    char *value = g_strconcat(s, composing ? "|" : "", NULL);
    paragraph(x + 23, cy + 14, w - 248, 52, value, 18);
    g_free(value);
  } else
    txt(x + 24, cy + 40, 19, 480, MUTED, L, w - 226, "Ask Codex");
  hit(WRITE_CHAT, x, cy, w - 212, 80);
  if (chat.task)
    button(STOP_CHAT, x + w - 132, cy + 12, 118, 56, 0xca3350, WHITE, "Stop");
  else {
    button(RECORD_INFO, x + w - 211, cy + 12, 87, 56, WHITE, BLUE, "Voice");
    button(SEND_CHAT, x + w - 113, cy + 12, 100, 56, BLUE, WHITE, "Send");
  }
  if (composing)
    keypad();
  else
    txt(W / 2, cy + 111, 15, 510, MUTED, C, w,
        *chat.state ? chat.state
        : logged_in ? "Projects  ·  Workspace access  ·  Online service"
                    : "Open Account to sign in. Messages are sent to OpenAI.");
}
static void chat_action(int id) {
  if (id == RESULT_UP || id == RESULT_DOWN) {
    chat.offset += id == RESULT_UP ? -82 : 82;
    return;
  }
  if (edit == CODEX && id != WRITE_CHAT)
    commit_edit();
  if (id == ALLOW_DEVICE) {
    device_allow();
    return;
  }
  if (id == DENY_DEVICE) {
    device_cancel();
    return;
  }
  if (id == MIC_TOGGLE) {
    mic_toggle();
    return;
  }
  if (id == SHOW_MY_APPS) {
    action(MY_APPS);
    return;
  }
  if (id == STOP_CHAT) {
    stop_turn();
    return;
  }
  if (id == DISCARD || id == SHOW_CHAT) {
    interrupt_audio();
    chat.view = 0;
    return;
  }
  if (chat.task) {
    message("Wait for the current task or tap Stop.");
    return;
  }
  if (id == NEW_CHAT) {
    interrupt_audio();
    chat.view = 0;
    chat.offset = 0;
    *chat.thread = *chat.question = *chat.reply = *chat.state = *draft = 0;
    return;
  }
  if (id == TEST_SHELL && chat.view == SHOW_SETUP) {
    begin_chat(SELF_CHECK);
    return;
  }
  if (id == SHOW_SETUP || id == SHOW_ACCOUNT) {
    prefs();
    chat.view = id;
    return;
  }
  if (id == DEVICE_URL) {
    open_browser("login");
    return;
  }
  if (id == PREVIEW) {
    open_browser("preview");
    return;
  }
  if (id == WRITE_CHAT || (id >= START_BUILD && id <= START_MAP)) {
    if (edit == CODEX)
      return;
    reset_keys();
    edit = CODEX;
    shift = symbol = false;
    const char *examples[] = {
        "Build a habit tracker for this iPad. Design its icon, test it, "
        "install it in My apps and open it.",
        "Explain the files in Projects and suggest one improvement. Do not "
        "change anything yet.",
        "Check battery, storage and lock settings on my iPad. Summarize what "
        "you find."};
    g_strlcpy(input, id == WRITE_CHAT ? draft : examples[id - START_BUILD],
              sizeof input);
    return;
  }
  if (id == RECORD_INFO) {
    chat.view = id;
    *chat.state = 0;
    return;
  }
  if (id == LIVE_START && chat.view == RECORD_INFO && !chat.wav) {
    tick();
    if (!logged_in && !offline) {
      chat.view = SHOW_ACCOUNT;
      message("Sign in to use live voice.");
      return;
    }
    begin_chat(LIVE_VOICE);
    return;
  }
  if (id == RECORD) {
    begin_chat(CAPTURE);
    return;
  }
  if (id == UPLOAD && chat.wav) {
    begin_chat(TRANSCRIBE);
    return;
  }
  if (id == SHOW_RECENT) {
    chat.view = id;
    chat.count = 0;
    begin_chat(HISTORY);
    return;
  }
  if (id >= PICK_CHAT && id < PICK_CHAT + chat.count) {
    safe_text(chat.thread, sizeof chat.thread, chat.ids[id - PICK_CHAT]);
    chat.offset = 0;
    begin_chat(REOPEN);
    return;
  }
  if (id == SEND_CHAT) {
    if (!*g_strstrip(draft)) {
      message("Enter a message first.");
      return;
    }
    prefs();
    if (!logged_in && !offline) {
      chat.view = SHOW_ACCOUNT;
      message("Your draft is saved. Sign in to send.");
      return;
    }
    if (offline) {
      message("The preview cannot send messages.");
      return;
    }
    safe_text(chat.question, sizeof chat.question, draft);
    chat.offset = 0;
    *chat.reply = 0;
    begin_chat(ASK);
    if (chat.task)
      *draft = 0;
  }
}
