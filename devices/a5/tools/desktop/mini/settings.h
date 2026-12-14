static void row(double x, double y, double w, const char *s, const char *value,
                int id) {
  box(x, y, w, 60, 16, WHITE, 1);
  txt(x + 18, y + 30, 17, 520, INK, L, *value ? w * .55 : w - 76, s);
  if (*value)
    txt(x + w - (id ? 48 : 19), y + 30, 16, 500, MUTED, R, w * .415, value);
  if (id) {
    chevron(x + w - 24, y + 30, 1, MUTED);
    hit(id, x, y, w, 60);
  }
}
static void sw(double x, double y, double w, const char *s, int id,
               bool active) {
  box(x, y, w, 61, 16, WHITE, 1);
  txt(x + 18, y + 30, 17, 520, INK, L, w - 102, s);
  toggle(id, x + w - 18, y + 30, active);
  hit(id, x, y, w - 93, 60);
}
static void segment(int id, double x, double y, double w, const char *s,
                    bool active) {
  box(x, y, w - 3, 46, 14, active ? BLUE : WHITE, 1);
  txt(x + (w - 3) / 2, y + 23, 16, active ? 650 : 510, active ? WHITE : BLUE, C,
      w - 7, s);
  hit(id, x, y, w - 2, 46);
}
static const int atimes[] = {15, 30, 60, 120, 300, 600};
static const int stimes[] = {5, 10, 15, 20, 30, 60};
static void duration(int id, double x, double y, double w, int current,
                     const int *times, const char *name) {
  txt(x + 3, y, 18, 630, INK, L, w - 95, name);
  txt(x + w - 23, y, 16, 580, BLUE, R, 96, fmt("%d sec", current));
  chevron(x + w - 9, y, 1, BLUE);
  hit(id == AUTO ? CUSTOM_AUTO : CUSTOM_SLEEP, x + w - 108, y - 23, 108, 42);
  for (int i = 0; i < 6; i++)
    segment(id + i, x + i * w / 6., y + 20, w / 6.,
            times[i] < 60 ? fmt("%ds", times[i]) : fmt("%dm", times[i] / 60),
            times[i] == current);
}
static void brightness(int x, int y, int w) {
  double val = (double)bright / blmax;
  box(x, y, w, 106, 19, WHITE, 1);
  txt(x + 22, y + 28, 17, 600, INK, L, w - 112, "Brightness");
  txt(x + w - 21, y + 28, 17, 570, BLUE, R, 90,
      fmt("%d%%", (int)round(val * 100)));
  box(x + 26, y + 68, w - 52, 7, 4, 0xdfdfeb, 1);
  box(x + 26, y + 68, (w - 52) * val, 7, 4, BLUE, 1);
  dot(x + 26 + (w - 52) * val, y + 72, 16, 0x111627, .16);
  dot(x + 26 + (w - 52) * val, y + 70, 14.5, WHITE, 1);
  hit(BRIGHT, x + 26, y + 46, w - 52, 52);
}
#include "radios.h"
static int pending_desktop = -1;
static void settings(void) {
  header("", BG, INK);
  int left = MIN(308, W * .33), x = left + 26, w = W - x - 28;
  txt(26, 103, 29, 730, INK, L, left - 35, "Settings");
  int items[] = {PADLOCK, DISPLAY, BATTERY, WIFI, BT, CODEX, APPS, INFO};
  const char *titles[] = {"Lock Screen", "Display", "Battery", "Wi-Fi",
                          "Bluetooth",   "Codex",   "Desktop", "About"};
  int gap = MIN((H - 170) / 8, 65);
  for (int i = 0; i < 8; i++) {
    int id = items[i], y = 168 + i * gap;
    bool sel = section == id;
    if (sel)
      box(14, y - gap / 2 + 2, left - 23, gap - 4, 17, 0xdceaff, 1);
    icon(id, 47, y, 33);
    txt(76, y, 17, sel ? 660 : 510, sel ? 0x055ac9 : INK, L, left - 87,
        titles[i]);
    hit(OPTION + id, 14, y - gap / 2, left - 23, gap);
  }
  box(left + 7, 78, W - left - 21, H - 112, 27, 0xe9ebf4, 1);
  txt(x + 4, 117, 27, 680, INK, L, w - 6,
      section == APPS ? "Desktop" : names[section]);
  if (section == PADLOCK) {
    box(x, 151, w, 60, 16, WHITE, 1);
    txt(x + 18, 181, 17, 540, INK, L, 85, "Name");
    txt(x + w - 45, 181, 17, 480, MUTED, R, w - 138, owner);
    chevron(x + w - 22, 181, 1, MUTED);
    hit(NAME, x, 151, w, 60);
    duration(AUTO, x, 246, w, auto_sec, atimes, "Auto-lock");
    duration(SLEEP, x, 349, w, sleep_sec, stimes, "Turn off after wake");
    sw(x, 438, w, "Double tap to wake", DOUBLETAP, dtw);
    txt(x + 4, 522, 14, 480, MUTED, L, w - 6,
        dtw ? "Touch stays powered when the display is off."
            : "Touch powers off. Wake with Home or Power.");
    txt(x + 4, 563, 18, 630, INK, L, w - 8, "Lock screen style");
    const char *styles[] = {"Automatic", "Glass", "Battery"};
    for (int i = 0; i < 3; i++)
      segment(STYLE + i, x + i * w / 3., 583, w / 3., styles[i], mode == i);
    txt(x + 4, 654, 14, 480, MUTED, L, w - 6,
        mode == 0   ? "Show the battery artwork while charging."
        : mode == 1 ? "Use the Home wallpaper at every wake."
                    : "Always show the battery artwork.");
  } else if (section == DISPLAY) {
    const char *modes[] = {"Light", "Dark", "Automatic"};
    const char *keys[] = {"Match iPad", "Light", "Dark"};
    txt(x + 4, 166, 16, 620, INK, L, w - 8, "Appearance");
    txt(x + 4, 254, 16, 620, INK, L, w - 8, "Keyboard");
    for (int i = 0; i < 3; i++) {
      segment(MODE_LIGHT + i, x + i * w / 3., 185, w / 3., modes[i],
              appearance == i);
      segment(KEYS_FOLLOW + i, x + i * w / 3., 272, w / 3., keys[i],
              key_theme == i);
    }
    brightness(x, 331, w);
    sw(x, 449, w, "Rotation lock", ROTATE, rot);
    sw(x, 517, w, "Reduce motion", REDUCED, reduce);
    button(PREVIEW_MOTION, x, 592, w / 2 - 6, 49, BLUE, WHITE,
           "Preview motion");
    button(DARK, x + w / 2 + 6, 592, w / 2 - 6, 49, dim ? BLUE : WHITE,
           dim ? WHITE : BLUE, "Dim wallpaper");
  } else if (section == BATTERY) {
    grad(x, 151, w, 177, 23, 0x113950, 0x134330);
    power_ring(x + 76, 239, 44);
    txt(x + 152, 218, 44, 610, WHITE, L, w - 166, pct());
    txt(x + 153, 269, 19, 510, 0xbaffda, L, w - 160, status);
    int a = num(BAT "current_now", INT_MIN), v = num(BAT "voltage_now", 0);
    row(x, 344, w, "Battery current",
        a == INT_MIN ? "Unavailable" : fmt("%+d mA", a / 1000), 0);
    row(x, 414, w, "Voltage", v ? fmt("%.2f V", v / 1000000.) : "Unavailable",
        0);
    row(x, 484, w, "Auto-lock", fmt("%ds", auto_sec), OPTION + PADLOCK);
    row(x, 554, w, "Brightness", fmt("%d%%", bright * 100 / blmax),
        OPTION + DISPLAY);
  } else if (section == APPS) {
    row(x, 151, w, "Next boot", catacomb ? "Catacomb" : "Labwc", 0);
    txt(x + 3, 253, 18, 600, INK, L, w - 5, "Choose a session");
    segment(NORMAL, x, 278, w / 2, "Labwc", !catacomb);
    segment(DESKTOP, x + w / 2, 278, w / 2, "Catacomb", catacomb);
    txt(x + 3, 363, 16, 480, MUTED, L, w - 6,
        "Mini runs in Labwc. Changes apply at next boot.");
    if (pending_desktop >= 0)
      button(CHANGE, x, 403, w, 53, BLUE, WHITE,
             pending_desktop ? "Confirm Catacomb" : "Confirm Labwc");
  } else if (section == INFO) {
    struct statvfs fs;
    row(x, 151, w, "Device", "iPad mini · P105", 0);
    row(x, 220, w, "Desktop", "Vela 1.1.0", 0);
    row(x, 289, w, "System", "Alpine Linux", 0);
    row(x, 358, w, "Architecture", "ARMv7", 0);
    row(x, 427, w, "Display", fmt("%d × %d", W, H), 0);
    if (!statvfs("/", &fs))
      row(x, 496, w, "Free space",
          fmt("%.2f GiB",
              (double)fs.f_bavail * fs.f_frsize / (1024. * 1024 * 1024)),
          0);
    row(x, 565, w, "Power", "Shut Down…", POWER_OFF);
  } else if (section == WIFI || section == BT) {
    network_rows(x, w);
  } else {
    icon(CODEX, x + 46, 211, 76);
    txt(x + 105, 195, 23, 650, INK, L, w - 112, "Codex");
    txt(x + 105, 227, 16, 520, MUTED, L, w - 112,
        codex_ok ? "Installed" : "Not installed");
    button(CODEX, x, 300, w, 56, BLUE, WHITE, "Open Codex");
  }
}
