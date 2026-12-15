// Render the voice activity in one small clipped area. Silence and mute
// produce no idle animation frames. The sound stream supplies the motion.
static void voice_orb(double x, double y, double r, bool muted, bool speaking) {
  double k = muted || !voice.active ? 0 : CLAMP(voice.level / 28., 0., 1.);
  if (reduce)
    k = 0;
  bool old = fixed_art;
  fixed_art = true;
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, r, r);
  cairo_arc(g, 0, 0, 1, 0, 2 * M_PI);
  cairo_clip(g);
  cairo_pattern_t *glow =
      cairo_pattern_create_radial(-.29, -.42, .03, -.12, -.06, 1.29);
  stop(glow, 0, 0xfdfdff, 1);
  stop(glow, .37, muted ? 0xe6e7e9 : 0xe1f8ff, 1);
  stop(glow, .78, muted ? 0xb1b6bc : 0x76caff, 1);
  stop(glow, 1, muted ? 0x838790 : 0x3984ee, 1);
  cairo_set_source(g, glow);
  cairo_paint(g);
  cairo_pattern_destroy(glow);
  for (int j = 0; j < 3; j++) {
    double d = .16 * j - .17 * k;
    cairo_move_to(g, -1.1, .08 + d);
    cairo_curve_to(g, -.5, -.59 + d + k * .4, -.36, .70 + d, .37,
                   .03 + d - k * .12);
    cairo_curve_to(g, .60, -.11 + d, .93, -.42 + d, 1.1, -.21 + d);
    cairo_line_to(g, 1.1, 1.2);
    cairo_line_to(g, -1.1, 1.2);
    cairo_close_path(g);
    glow = cairo_pattern_create_linear(-.5, -.39, .47, 1.24);
    stop(glow, 0, muted ? 0x87898e : speaking ? 0x9b8fff : 0x83defd, .50);
    stop(glow, .55, muted ? 0x758092 : speaking ? 0x6270ff : 0x1888ff, .79);
    stop(glow, 1, muted ? 0x555e72 : speaking ? 0x2f36a6 : 0x1b41c9, .94);
    cairo_set_source(g, glow);
    cairo_fill(g);
    cairo_pattern_destroy(glow);
  }
  glow = cairo_pattern_create_radial(-.36, -.8, .06, -.18, -.61, .85);
  stop(glow, 0, WHITE, .68);
  stop(glow, 1, WHITE, 0);
  cairo_set_source(g, glow);
  cairo_paint(g);
  cairo_pattern_destroy(glow);
  cairo_restore(g);
  ring(x, y, r - .6, 1.1, 1, dark ? WHITE : 0x274676, dark ? .18 : .09);
  fixed_art = old;
}
static void mic_button(int x, int y, int r, bool muted) {
  bool prev = fixed_art;
  fixed_art = true;
  dot(x, y, r, muted ? 0xff453a : chat_fill(), 1);
  Color c = muted ? WHITE : chat_ink();
  path(x - 5, y - 13, 10, 18, 5);
  src(c, 1);
  cairo_set_line_width(g, 2.2);
  cairo_stroke(g);
  cairo_arc(g, x, y - 1, 10, 0, M_PI);
  src(c, 1);
  cairo_set_line_width(g, 2.3);
  cairo_stroke(g);
  line(x, y + 9, x, y + 14, 2.3, c, 1);
  if (muted) {
    line(x - 13, y - 13, x + 11, y + 11, 5, 0xff453a, 1);
    line(x - 13, y - 13, x + 11, y + 11, 2.2, c, 1);
  }
  hit(MIC_TOGGLE, x - r - 3, y - r - 3, 2 * r + 6, 2 * r + 6);
  fixed_art = prev;
}
static void voice_screen(int w) {
  bool recording = chat.task == CAPTURE, working = chat.task == TRANSCRIBE;
  bool live = chat.task == LIVE_VOICE;
  bool setup = !chat.task && !chat.wav && voice_needs_setup;
  bool temporary = live ? chat.temporary_voice : !*chat.thread;
  bool previous = !live && !chat.task && !chat.wav && *chat.voice_note;
  bool speaking = reply_audible();
  int mid = W / 2, cy = H * .37, r = MIN(133, (H - 334) / 4);
  bool old = fixed_art;
  fixed_art = true;
  box(0, 0, W, H, 0, chat_bg(), 1);
  Color ink = chat_ink(), muted = dark ? 0xb7b8be : 0x65676c;
  txt(mid, 43, 20, 670, ink, C, 260, "Codex");
  dot(W - 48, 44, 23, chat_fill(), 1);
  line(W - 55, 37, W - 41, 51, 2.1, ink, 1);
  line(W - 55, 51, W - 41, 37, 2.1, ink, 1);
  hit(SHOW_CHAT, W - 74, 18, 52, 52);
  voice_orb(mid, cy, r, live && voice.muted, speaking);
  int title = cy + r + 49;
  txt(mid, title, 29, 662, ink, C, w,
      live    ? (!voice.active      ? "Connecting…"
                 : voice.recovering ? "Catching up…"
                 : speaking         ? "Codex is speaking"
                 : voice.muted      ? "Microphone off"
                                    : "Listening")
      : setup ? (voice_installer ? "Setting up voice…" : "Set up live voice")
      : recording ? "Listening"
      : working   ? "Transcribing…"
      : chat.wav  ? "Recording ready"
      : previous  ? "Voice transcript"
                  : "Talk with Codex");
  const char *caption =
      live ? (*voice.transcript ? voice.transcript
              : voice.active
                  ? "Ask Codex to help with this iPad."
                  : "The microphone stays off until the connection is ready.")
      : setup ? "Voice support uses 1.1 MB of verified Alpine downloads."
      : working || recording || chat.wav
          ? "Review the transcript before sending your message."
      : previous ? chat.voice_note
                 : "Live voice sends audio to OpenAI and plays spoken replies.";
  txt(mid, title + 49, 17, 480, muted, C, w, caption);
  const char *detail =
      live    ? "Voice ends when you switch apps or lock the screen."
      : setup ? "The microphone stays off during setup."
      : working || recording || chat.wav
          ? "Transcribe sends the clip to OpenAI."
      : temporary ? "Temporary voice sessions stay out of History."
                  : "Voice will continue this conversation.";
  txt(mid, title + 77, 15.5, 485, muted, C, w, detail);
  int y = H - 134;
  if (live) {
    int tx = mid + (voice.active ? 50 : 0);
    if (voice.active)
      mic_button(mid - 50, y, 34, voice.muted);
    dot(tx, y, 34, 0xed3842, 1);
    line(tx - 9, y - 9, tx + 9, y + 9, 3.1, WHITE, 1);
    line(tx - 9, y + 9, tx + 9, y - 9, 3.1, WHITE, 1);
    hit(STOP_CHAT, tx - 37, y - 37, 74, 74);
  } else if (!chat.task && !chat.wav) {
    if (!voice_installer)
      button(LIVE_START, mid - 216, y - 29, 222, 58, ink, chat_bg(),
             setup ? "Get voice support" : "Start live voice");
    else
      txt(mid - 105, y, 17, 580, muted, C, 212, "Installing…");
    button(RECORD, mid + 17, y - 29, 199, 58, chat_fill(), ink, "Dictate");
  } else {
    if (!chat.task)
      button(UPLOAD, mid - 202, y - 29, 197, 58, ink, chat_bg(), "Transcribe");
    button(DISCARD, chat.task ? mid - 98 : mid + 7, y - 29, 195, 58,
           chat_fill(), 0xf55054, "Discard");
  }
  txt(mid, H - 58, 15, 530, muted, C, w, chat.state);
  box(mid - 71, H - 13, 142, 5, 2.5, ink, .75);
  hit(HOME, mid - 120, H - 29, 240, 29);
  fixed_art = old;
}
