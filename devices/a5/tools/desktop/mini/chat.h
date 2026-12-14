#include "chat-ui.h"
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
  txt(x, y + 421, 20, 650, INK, L, w,
      direct_access ? "Direct project access" : "Workspace sandbox");
  txt(x, y + 453, 16, 490, MUTED, L, w,
      running ? "Testing a private folder as the project user…"
      : direct_access
          ? (shell_check > 0 ? "Passed. Codex wrote a test file as codexmini."
             : shell_check < 0
                 ? "Direct shell failed. Check the CLI and Projects folder."
                 : "Runs as codexmini. Root actions still require approval.")
      : shell_check > 0 ? "Passed. Project writes worked and writes outside "
                          "the folder were blocked."
      : shell_check < 0 ? "Failed. Check bubblewrap and kernel namespaces. My "
                          "apps still works."
                        : "Test workspace access offline. This uses temporary "
                          "files and no microphone.");
  if (!running)
    button(TEST_SHELL, x, y + 482, w, 54, BLUE, WHITE,
           shell_check     ? "Test again"
           : direct_access ? "Test direct shell"
                           : "Test workspace");
  else
    txt(W / 2, y + 509, 18, 610, BLUE, C, w, "Checking…");
}
static void chat_view(void) {
  if (chat.view == SHOW_SETUP && !device.key) {
    setup_view();
    return;
  }
  if (chat.view == SHOW_ACCOUNT && !device.key) {
    codex_view();
    button(SHOW_CHAT, W - 149, 15, 124, 48, WHITE, BLUE, "Chat");
    return;
  }
  bool composing = edit == CODEX;
  if ((device.key && !device.project) || chat.view == RECORD_INFO)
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
  if (chat.view == MODEL_MENU) {
    model_view();
    return;
  }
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
    history_view(x, w);
    return;
  }
  conversation(composing);
}
static void copy_text(const char *text) {
  if (offline || !*text)
    return;
  GError *err = NULL;
  GSubprocess *p = g_subprocess_new(
      G_SUBPROCESS_FLAGS_STDIN_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE, &err,
      "/usr/bin/wl-copy", "--type", "text/plain;charset=utf-8", NULL);
  bool ok = p &&
            g_subprocess_communicate_utf8(p, text, NULL, NULL, NULL, &err) &&
            g_subprocess_get_successful(p);
  if (p)
    g_object_unref(p);
  g_clear_error(&err);
  message(ok ? "Copied" : "Clipboard unavailable.");
}
static void chat_action(int id) {
  if (id == CHAT_BOTTOM) {
    chat.follow = true;
    return;
  }
  if (id == RESULT_UP || id == RESULT_DOWN) {
    chat.follow = false;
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
  if (id == CHAT_COPY) {
    copy_text(chat.reply);
    return;
  }
  if (id == CHAT_EDIT) {
    safe_text(draft, sizeof draft, chat.question);
    id = WRITE_CHAT;
  }
  if (id == DISCARD || id == SHOW_CHAT) {
    if (chat.task == HISTORY || chat.task == MODEL_LIST)
      stop_turn();
    interrupt_audio();
    chat.view = 0;
    return;
  }
  if (chat.task && !(chat.task == ASK && id == WRITE_CHAT)) {
    message("Wait for the current task or tap Stop.");
    return;
  }
  if (model_action(id))
    return;
  if (id == CHAT_TOOLS) {
    chat.view = CHAT_TOOLS;
    return;
  }
  if (id == HISTORY_OLDER || id == HISTORY_NEWER) {
    int n = chat.history_page + (id == HISTORY_OLDER ? 1 : -1);
    if (n >= 0 && n < COUNT(chat.history_cursor) &&
        (!n || *chat.history_cursor[n])) {
      chat.history_page = n;
      chat.count = 0;
      begin_chat(HISTORY);
    }
    return;
  }
  if (id == NEW_CHAT) {
    clear_exchanges();
    clear_metrics();
    chat.max_offset = 0;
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
    if (!offline)
      refresh_account();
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
  if (id == DICTATE_NOW) {
    if (mic_disabled) {
      message("Allow voice input in Privacy & Security.");
      return;
    }
    chat.view = RECORD_INFO;
    begin_chat(CAPTURE);
    return;
  }
  if (id == RECORD_INFO) {
    chat.view = id;
    *chat.state = 0;
    return;
  }
  if (id == LIVE_START && chat.view == RECORD_INFO && !chat.wav) {
    if (!offline)
      refresh_account();
    if (!logged_in && !offline) {
      chat.view = SHOW_ACCOUNT;
      message("Sign in to use live voice.");
      return;
    }
    begin_chat(LIVE_VOICE);
    return;
  }
  if (id == RECORD && chat.view == RECORD_INFO) {
    begin_chat(CAPTURE);
    return;
  }
  if (id == UPLOAD && chat.wav) {
    begin_chat(TRANSCRIBE);
    return;
  }
  if (id == SHOW_RECENT) {
    chat.history_page = 0;
    chat.view = id;
    chat.count = 0;
    begin_chat(HISTORY);
    return;
  }
  if (id >= PICK_CHAT && id < PICK_CHAT + chat.count) {
    safe_text(chat.pending_thread, sizeof chat.pending_thread,
              chat.ids[id - PICK_CHAT]);
    chat.offset = 0;
    begin_chat(REOPEN);
    return;
  }
  if (id == SEND_CHAT) {
    if (!*g_strstrip(draft)) {
      message("Enter a message first.");
      return;
    }
    if (!offline)
      refresh_account();
    if (!logged_in && !offline) {
      chat.view = SHOW_ACCOUNT;
      message("Your draft is saved. Sign in to send.");
      return;
    }
    if (offline) {
      message("The preview cannot send messages.");
      return;
    }
    archive_exchange();
    chat.follow = true;
    safe_text(chat.question, sizeof chat.question, draft);
    chat.offset = 0;
    *chat.reply = 0;
    begin_chat(ASK);
    if (chat.task)
      *draft = 0;
  }
}
