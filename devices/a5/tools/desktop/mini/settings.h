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
#include "preferences.h"
static struct {
  int64_t due;
  char kernel[68], swap[64], free[40];
  bool vxd;
} about;
static unsigned long long zram_kib(const char *swaps) {
  while (swaps && *swaps) {
    unsigned long long n;
    char node[64];
    if (sscanf(swaps, "%63s %*s %llu", node, &n) == 2 &&
        !strcmp(node, "/dev/zram0"))
      return n;
    swaps = strchr(swaps, '\n');
    if (swaps)
      swaps++;
  }
  return 0;
}
static void system_info(void) {
  // Only read system files on this page. A sidebar swipe can render many
  // frames without the devices or boot identity changing.
  int64_t now = ms();
  if (offline || now < about.due)
    return;
  about.due = now + 5000;
  load("/proc/sys/kernel/osrelease", about.kernel, sizeof about.kernel, "—");
  char tmp[512];
  about.vxd = false;
  for (int i = 0; i < 16; i++) {
    load(fmt("/sys/class/video4linux/video%d/name", i), tmp, sizeof tmp, "");
    if (!strcmp(tmp, "apple-vxd")) {
      about.vxd = true;
      break;
    }
  }
  load("/proc/swaps", tmp, sizeof tmp, "");
  unsigned long long n = zram_kib(tmp);
  g_strlcpy(about.swap, "Off", sizeof about.swap);
  if (n) {
    load("/sys/block/zram0/comp_algorithm", tmp, sizeof tmp, "");
    char *p = strchr(tmp, '['), *end = p ? strchr(p, ']') : NULL;
    if (p && end && end - p > 1 && end - p <= 14) {
      *end = 0;
      for (char *c = ++p; *c; ++c)
        *c = g_ascii_toupper(*c);
    } else
      p = "zram";
    g_snprintf(about.swap, sizeof about.swap, "%s · %.0f MiB limit", p,
               n / 1024.);
  }
  struct statvfs fs;
  g_strlcpy(about.free, "—", sizeof about.free);
  if (!statvfs("/", &fs))
    g_snprintf(about.free, sizeof about.free, "%.2f GiB",
               (double)fs.f_bavail * fs.f_frsize / (1024. * 1024 * 1024));
}
static void system_rows(int x, int w) {
  system_info();
  int y = H >= 780 ? 118 : 104, gap = H >= 780 ? 22 : 13;
  group_row(x, y, w, 0, "Model", "iPad mini · P105", 0, 4);
  group_row(x, y + 55, w, 0, "Desktop", "Vela " VELA_VERSION, 1, 4);
  group_row(x, y + 110, w, 0, "System", "Alpine Linux · ARMv7", 2, 4);
  group_row(x, y + 165, w, 0, "Kernel", *about.kernel ? about.kernel : "—", 3,
            4);
  y += 220 + gap;
  int n = H >= 710 ? 4 : 3;
  group_row(x, y, w, 0, "Graphics",
            *motion_renderer ? motion_renderer : "Software", 0, n);
  group_row(x, y + 55, w, 0, "H.264 hardware",
            about.vxd ? "VXD390" : "Unavailable", 1, n);
  group_row(x, y + 110, w, 0, "Compressed swap",
            *about.swap ? about.swap : "Off", 2, n);
  if (n == 4)
    group_row(x, y + 165, w, 0, "Display", fmt("%d × %d", W, H + 40), 3, n);
  y += n * 55 + gap;
  group_row(x, y, w, OPTION + STORAGE, "Free space",
            *about.free ? about.free : "—", 0, 2);
  group_row(x, y + 55, w, POWER_OFF, "Shut Down…", "", 1, 2);
}
static int settings_apps[MAX_SLOTS];
static void app_setting_cell(const VelaCell *cell) {
  int id = settings_apps[cell->index], x = cell->bounds.x, y = cell->bounds.y,
      w = cell->bounds.width - 9;
  box(x, y, w, 58, 16, WHITE, 1);
  icon(id, x + 33, y + 29, 38);
  txt(x + 68, y + 29, 17, 540, INK, L, w - 158, app_title(id));
  txt(x + w - 19, y + 29, 15, 610, BLUE, R, 70, "Open");
  hit(id, x, y, w, 58);
}
static void settings(void) {
  box(0, 0, W, H, 0, BG, 1);
  int left = side_width(), x = left + 27, w = W - x - 28;
  settings_sidebar();
  section_header(x, w);
  if (section == SERVICES) {
    services_view(x, w);
    return;
  }
  if (section == GENERAL) {
    group_row(x, 118, w, OPTION + INFO, "About", "iPad mini", 0, 3);
    group_row(x, 173, w, NAME, "Name", owner, 1, 3);
    group_row(x, 228, w, OPTION + STORAGE, "iPad Storage", "", 2, 3);
    group_row(x, 310, w, OPTION + TIME_DATE, "Date & Time", when, 0, 3);
    group_row(x, 365, w, OPTION + KEYBOARD, "Keyboard",
              portuguese ? "Portuguese" : "English", 1, 3);
    group_row(x, 420, w, OPTION + APPS, "Desktop",
              catacomb ? "Catacomb" : "Labwc", 2, 3);
    group_row(x, 502, w, OPTION + DEVELOPER, "Developer", "", 0, 2);
    group_row(x, 557, w, POWER_OFF, "Shut Down…", "", 1, 2);
  } else if (section == DISPLAY) {
    appearance_select(x, 109, w);
    brightness(x, 275, w);
    const char *keys[] = {"Match iPad", "Light", "Dark"};
    txt(x + 6, 413, 16, 580, INK, L, w - 8, "Keyboard appearance");
    for (int i = 0; i < 3; i++)
      segment(KEYS_FOLLOW + i, x + i * w / 3., 436, w / 3., keys[i],
              key_theme == i);
    sw(x, 495, w, "Rotation lock", ROTATE, rot);
    sw(x, 563, w, "Reduce motion", REDUCED, reduce);
    button(PREVIEW_MOTION, x, 637, w / 2 - 5, 47, BLUE, WHITE,
           "Preview motion");
    button(DARK, x + w / 2 + 5, 637, w / 2 - 5, 47, dim ? BLUE : WHITE,
           dim ? WHITE : BLUE, "Dim wallpaper");
    if (H > 825) {
      schedule_picker(x, 717, w, dark_from, "Dark from", START_DARK,
                      START_LATER);
      schedule_picker(x, 785, w, dark_until, "Light from", END_DARK, END_LATER);
      hint(x, 873, w, "The schedule applies when Automatic is selected.");
    }
  } else if (section == TIME_DATE) {
    row(x, 116, w, "Local time",
        twelve_hour ? fmt("%s %s", when, tm.tm_hour >= 12 ? "PM" : "AM") : when,
        0);
    sw(x, 185, w, "24-Hour Time", TIME_FORMAT, !twelve_hour);
    sw(x, 254, w, "Show date in status bar", SHOW_DATE, show_date);
    txt(x + 5, 364, 19, 640, INK, L, w - 10, "Automatic appearance");
    schedule_picker(x, 396, w, dark_from, "Dark from", START_DARK, START_LATER);
    schedule_picker(x, 464, w, dark_until, "Light from", END_DARK, END_LATER);
    hint(x, 556, w,
         "Uses local time. Choose Automatic in Display & Brightness.");
    row(x, 591, w, "Display & Brightness", dark ? "Dark" : "Light",
        OPTION + DISPLAY);
  } else if (section == HOME_SETTINGS) {
    txt(x + 4, 119, 16, 620, MUTED, L, w - 8, "App icons & widgets");
    box(x, 147, w, 141, 22, WHITE, 1);
    const char *styles[] = {"Auto", "Light", "Dark", "Clear", "Tinted"};
    int prev = icon_mode;
    for (int j = 0; j < 5; j++) {
      int cx = x + (j + .5) * w / 5;
      icon_mode = j;
      if (j == prev)
        box(cx - w / 10 + 5, 157, w / 5 - 10, 121, 17, 0xdceaff, 1);
      icon(STORE, cx, 202, MIN(62, w / 5 - 20));
      txt(cx, 254, 15, j == prev ? 640 : 500, j == prev ? BLUE : INK, C,
          w / 5 - 8, styles[j]);
      hit(ICON_AUTO + j, cx - w / 10 + 3, 152, w / 5 - 6, 132);
    }
    icon_mode = prev;
    for (int j = 0; j < 8; j++) {
      int u = x + 12 + (j + .5) * (w - 24) / 8.;
      dot(u, 331, 18, tint_palette[j], 1);
      if (j == tint_index && icon_mode == 4)
        ring(u, 331, 22, 2, 1, lettering(BLUE), 1);
      hit(CHOOSE_TINT + j, u - 23, 307, 46, 48);
    }
    sw(x, 378, w, "Large icons without labels", ICON_SIZE, big_icons);
    sw(x, 447, w, "Show Search on Home", SHOW_SEARCH, !hide_search);
    button(OPEN_WIDGETS, x, 526, w / 2 - 6, 52, BLUE, WHITE, "Add Widget");
    button(EDIT_LAYOUT, x + w / 2 + 6, 526, w / 2 - 6, 52, WHITE, BLUE,
           "Edit Home Screen");
    if (layout_confirm) {
      button(LAYOUT_CANCEL, x, 599, w / 2 - 6, 52, WHITE, INK, "Cancel");
      button(LAYOUT_CONFIRM, x + w / 2 + 6, 599, w / 2 - 6, 52, 0xc83644, WHITE,
             "Reset layout");
    } else
      button(RESET_LAYOUT, x, 599, w, 52, WHITE, 0xcd2d40,
             "Reset Home Screen Layout");
  } else if (section == WALLPAPER) {
    const char *themes[] = {"Silk", "Tide", "Sunset", "Lagoon"};
    for (int i = 0; i < 4; i++) {
      int u = x + i % 2 * (w + 12) / 2, y = 115 + i / 2 * 202,
          ww = (w - 12) / 2;
      wallpaper_thumb(u, y, ww, 145, i, dark);
      if (wallpaper == i) {
        path(u - 3, y - 3, ww + 6, 151, 20);
        src(lettering(BLUE), 1);
        cairo_set_line_width(g, 3);
        cairo_stroke(g);
      }
      txt(u + ww / 2, y + 171, 16, wallpaper == i ? 650 : 510,
          wallpaper == i ? BLUE : INK, C, ww - 12, themes[i]);
      hit(WALL_SILK + i, u, y, ww, 192);
    }
    sw(x, 531, w, "Dim wallpaper", DARK, dim);
    hint(x, 624, w, "Applies to Home and the glass Lock Screen.");
  } else if (section == ACCESSIBILITY) {
    const int actions[] = {BOLD_TYPE, LARGE_TYPE, CONTRAST, TRANSPARENCY,
                           REDUCED};
    bool enabled[] = {bold_type, large_type, contrast, opaque_glass, reduce};
    const char *keys[] = {"Bold text", "Larger text", "Increase contrast",
                          "Reduce transparency", "Reduce motion"};
    for (int i = 0; i < 5; i++)
      sw(x, 112 + 69 * i, w, keys[i], actions[i], enabled[i]);
    txt(x + 4, 493, 18, 620, INK, L, w - 8, "Touch & hold duration");
    for (int i = 0; i < 3; i++)
      segment(HOLD_QUICK + i, x + i * w / 3., 523, w / 3.,
              (const char *[]){"Fast", "Default", "Slow"}[i], hold_speed == i);
    row(x, 597, w, "Magnifier", "Open", MAGNIFIER);
  } else if (section == BAR_SETTINGS) {
    bar_settings_view(x, w);
  } else if (section == CONTROL_SETTINGS) {
    sw(x, 116, w, "Swipe down from the top edge", EDGE_GESTURE,
       !no_edge_gesture);
    sw(x, 185, w, "Pull down on Home to search", SEARCH_GESTURE,
       !no_search_gesture);
    row(x, 273, w, "Status Bar", "", OPTION + BAR_SETTINGS);
    row(x, 343, w, "Display & Brightness", "", OPTION + DISPLAY);
    row(x, 413, w, "Sounds", "", OPTION + SOUNDS);
    row(x, 483, w, "Search", "", OPTION + SEARCH_SETTINGS);
    button(CONTROL, x, 582, w, 55, BLUE, WHITE, "Open Control Center");
  } else if (section == SEARCH_SETTINGS) {
    sw(x, 116, w, "Show notes in Search and widgets", SEARCH_NOTES,
       !private_notes);
    sw(x, 186, w, "Search Linux and personal apps", SEARCH_APPS, !hide_apps);
    sw(x, 256, w, "Show Search on Home", SHOW_SEARCH, !hide_search);
    sw(x, 326, w, "Swipe down on Home", SEARCH_GESTURE, !no_search_gesture);
    hint(x, 420, w, "Search stays on this iPad. Closing it clears the query.");
    button(SEARCH, x, 474, w, 55, BLUE, WHITE, "Try Search");
  } else if (section == PRIVACY) {
    sw(x, 116, w, "Allow Camera & Magnifier", CAMERA_PERMISSION,
       !camera_prefs.disabled);
    sw(x, 186, w, "Allow Microphone", MIC_ACCESS, !mic_disabled);
    sw(x, 256, w, "Show notes in Search and widgets", SEARCH_NOTES,
       !private_notes);
    row(x, 339, w, "Lock Screen", "Gesture lock", OPTION + PADLOCK);
    row(x, 408, w, "Codex", "Account & access", OPTION + CODEX);
    hint(x, 508, w, "The slide lock does not authenticate the owner.");
    hint(x, 542, w, "Green indicates Camera. Orange indicates the mic.");
    hint(x, 576, w, "Codex sends prompts and tool results to OpenAI.");
  } else if (section == KEYBOARD) {
    const char *keys[] = {"Match iPad", "Light", "Dark"};
    txt(x + 4, 121, 17, 620, INK, L, w - 8, "Keyboard appearance");
    for (int i = 0; i < 3; i++)
      segment(KEYS_FOLLOW + i, x + i * w / 3., 147, w / 3., keys[i],
              key_theme == i);
    sw(x, 220, w, "Portuguese alternatives", SWITCH_PT, portuguese);
    sw(x, 290, w, "Show key flicks", KEY_HINTS, !no_hints);
    sw(x, 360, w, "Character preview", KEY_POPOUTS, key_popouts);
    sw(x, 430, w, "Allow voice input", MIC_ACCESS, !mic_disabled);
    hint(x, 523, w, "Flick down to type a key’s alternate character.");
    hint(x, 553, w,
         "Double-tap Shift for Caps Lock. The globe switches hints.");
    button(SEARCH, x, 592, w, 55, BLUE, WHITE, "Try the keyboard");
  } else if (section == CAMERA_SETTINGS) {
    sw(x, 116, w, "Allow Camera & Magnifier", CAMERA_PERMISSION,
       !camera_prefs.disabled);
    sw(x, 185, w, "Grid", GRID_LINES, camera_prefs.grid);
    sw(x, 254, w, "Mirror front camera", CAMERA_MIRROR, camera_prefs.mirror);
    sw(x, 323, w, "Allow Microphone", MIC_ACCESS, !mic_disabled);
    sw(x, 392, w, "Boost quiet recordings", CAMERA_BOOST, camera_prefs.boost);
    sw(x, 461, w, "Auto FPS in low light", CAMERA_AUTO_RATE,
       camera_prefs.auto_rate);
    hint(x, 551, w, "Auto FPS favors exposure over preview speed.");
    hint(x, 578, w, "JPEG photos  ·  Video with audio up to 60s or 28 MiB");
    button(CAMERA, x, 613, w / 2 - 5, 54, BLUE, WHITE, "Camera");
    button(PHOTOS, x + w / 2 + 5, 613, w / 2 - 5, 54, WHITE, BLUE, "Photos");
  } else if (section == SOUNDS) {
    box(x, 116, w, 140, 23, WHITE, 1);
    txt(x + 22, 149, 18, 620, INK, L, w - 128, "Speaker volume");
    txt(x + w - 23, 149, 17, 550, MUTED, R, 116,
        volume < 0 ? "Unavailable" : fmt("%d%%", volume));
    int a = x + 32 + (w - 64) * MAX(0, volume) / 100;
    box(x + 32, 198, w - 64, 8, 4, 0xdfdfeb, 1);
    box(x + 32, 198, a - x - 32, 8, 4, BLUE, 1);
    dot(a, 204, 17, 0x101019, .14);
    dot(a, 202, 16, WHITE, 1);
    if (volume >= 0) {
      hit(VOL_SLIDER, x + 32, 175, w - 64, 55);
      sw(x, 269, w, "Mute speakers", MUTE_VOLUME, volume == 0);
    }
    sw(x, 360, w, "Allow voice input", MIC_ACCESS, !mic_disabled);
    row(x, 448, w, "Bluetooth", "Audio devices", OPTION + BT);
  } else if (section == CALENDAR_SETTINGS) {
    row(x, 116, w, "Start week on", monday_start ? "Monday" : "Sunday",
        FIRST_WEEKDAY);
    row(x, 187, w, "Date & Time", when, OPTION + TIME_DATE);
    button(CALENDAR, x, 306, w, 55, BLUE, WHITE, "Open Calendar");
  } else if (section == APPLICATIONS) {
    refresh_catalog();
    int *list = settings_apps, n = 0;
    for (int i = 0; i < COUNT(defaults); i++)
      if (available(defaults[i]) && defaults[i] != SETTINGS)
        list[n++] = defaults[i];
    for (int i = 0; i < catalog_count; i++)
      if (available(EXTERNAL + i))
        list[n++] = EXTERNAL + i;
    app_list(&app_offset, (VelaRect){x, 114, w + 9, H - 164}, n, 1, 62,
             catalog_revision(list, n), app_setting_cell, false);
  } else if (section == DEVELOPER) {
    row(x, 116, w, "Touch SDK", "Lua 5.4", MY_APPS);
    row(x, 186, w, "Projects", "Files", PROJECT);
    row(x, 256, w, "Workspace & skills", "Setup", GO_SETUP);
    row(x, 326, w, "Terminal", "Open", TERMINAL);
    row(x, 396, w, "Codex", "Build an app", GO_SYSTEM);
    hint(x, 503, w, "Validated apps appear on Home and in App Library.");
    hint(x, 540, w, "Personal apps run under the project account.");
  } else if (section == STORAGE) {
    struct statvfs fs;
    if (!statvfs("/", &fs) && fs.f_blocks) {
      double total = fs.f_blocks * (double)fs.f_frsize / 1e9,
             free = fs.f_bavail * (double)fs.f_frsize / 1e9;
      box(x, 118, w, 131, 21, WHITE, 1);
      txt(x + 22, 157, 23, 650, INK, L, w - 44,
          fmt("%.2f GB of %.2f GB used", total - free, total));
      box(x + 22, 196, w - 44, 13, 7, 0xdfdfeb, 1);
      box(x + 22, 196, (w - 44) * (total - free) / total, 13, 7, 0xff6658, 1);
      row(x, 272, w, "Available", fmt("%.2f GB", free), 0);
    }
    row(x, 348, w, "Files", "Browse", FILES);
    row(x, 417, w, "Apps", "Manage", STORE);
    row(x, 486, w, "Photos", "Library", PHOTOS);
    hint(x, 592, w, "Capacity shows the Linux system partition.");
  } else if (section == BATTERY) {
    box(x, 113, w, 147, 24, WHITE, 1);
    int cx = x + 76, cy = 186;
    ring(cx, cy, 45, 9, 1, MUTED, .19);
    if (capacity > 0)
      ring(cx, cy, 45, 9, 1. * capacity / 100, low_power ? 0xffcc00 : GREEN, 1);
    icon(BATTERY, cx, cy, 42);
    txt(x + 154, 164, 42, 650, INK, L, w - 179, pct());
    txt(x + 155, 216, 17, 510, MUTED, L, w - 164, status);
    sw(x, 278, w, "Low Power Mode", SAVER, low_power);
    sw(x, 347, w, "Battery Percentage", SHOW_PERCENT, show_percent);
    int full = num(BAT "charge_full", 0),
        design = num(BAT "charge_full_design", 0),
        cycles = num(BAT "cycle_count", -1);
    group_row(x, 437, w, 0, "Full charge",
              full ? fmt("%d mAh", full / 1000) : "Unavailable", 0, 3);
    group_row(x, 492, w, 0, "Design capacity",
              design ? fmt("%d mAh", design / 1000) : "Unavailable", 1, 3);
    group_row(x, 547, w, 0, "Cycle count",
              cycles < 0 ? "Unavailable" : fmt("%d", cycles), 2, 3);
    hint(x, 644, w,
         "Low power dims Home and reduces motion and camera updates.");
    if (H > 826) {
      int a = num(BAT "current_now", INT_MIN), v = num(BAT "voltage_now", 0);
      group_row(x, 696, w, 0, "Battery current",
                a == INT_MIN ? "Unavailable" : fmt("%+d mA", a / 1000), 0, 2);
      group_row(x, 751, w, 0, "Voltage",
                v ? fmt("%.2f V", v / 1000000.) : "Unavailable", 1, 2);
    }
  } else if (section == CODEX) {
    icon(CODEX, x + 45, 168, 81);
    txt(x + 106, 151, 26, 685, INK, L, w - 120, "Codex");
    txt(x + 106, 188, 16, 500, MUTED, L, w - 120,
        !codex_ok   ? "CLI unavailable"
        : logged_in ? "Local sign-in found"
                    : "Ready for sign-in");
    group_row(x, 253, w, OPEN_MODEL, "Model",
              *models.title ? models.title : "Automatic", 0, 2);
    group_row(x, 308, w, OPEN_MODEL, "Reasoning effort",
              *models.effort ? level_title(models.effort) : "Default", 1, 2);
    if (confirm_direct) {
      box(x, 385, w, 220, 24, WHITE, 1);
      txt(x + 21, 418, 20, 650, INK, L, w - 42, "Allow direct shell access?");
      paragraph(
          x + 21, 449, w - 42, 122,
          "Commands will run as codexmini without the Codex sandbox. They can "
          "use the network and read or change files that account can access, "
          "including its sign-in data. Root actions still need your approval.",
          16);
      button(CANCEL_DIRECT, x, 625, w / 2 - 7, 51, WHITE, INK, "Cancel");
      button(ENABLE_DIRECT, x + w / 2 + 7, 625, w / 2 - 7, 51, BLUE, WHITE,
             "Allow");
    } else {
      group_row(x, 376, w, OPEN_ACCOUNT, "Account", "Sign-in & sessions", 0, 2);
      group_row(x, 431, w, GO_SETUP, "Setup", "Tools & audio", 1, 2);
      sw(x, 495, w, "Direct shell access", DIRECT_ACCESS, direct_access);
      sw(x, 562, w, "Allow voice input", MIC_ACCESS, !mic_disabled);
      button(CODEX, x, 638, w, 48, BLUE, WHITE, "Open Codex");
    }
  } else if (section == PADLOCK) {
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
  } else if (section == APPS) {
    row(x, 151, w, "Next boot", catacomb ? "Catacomb" : "Labwc", 0);
    txt(x + 3, 253, 18, 600, INK, L, w - 5, "Choose a session");
    segment(NORMAL, x, 278, w / 2, "Labwc", !catacomb);
    segment(DESKTOP, x + w / 2, 278, w / 2, "Catacomb", catacomb);
    txt(x + 3, 363, 16, 480, MUTED, L, w - 6,
        "Vela runs in Labwc. Changes apply at next boot.");
    if (pending_desktop >= 0)
      button(CHANGE, x, 403, w, 53, BLUE, WHITE,
             pending_desktop ? "Confirm Catacomb" : "Confirm Labwc");
  } else if (section == INFO) {
    system_rows(x, w);
  } else if (section == WIFI || section == BT) {
    network_rows(x, w);
  }
}
static void go(int id);
static void settings_section(int id) {
  confirm_direct = false;
  vela_scroll_stop(&rail.physics);
  rail.only = false;
  section = id;
  if (id == INFO)
    about.due = 0;
  reveal_section(id);
  layout_confirm = false;
  pending_desktop = -1;
  if (id == WIFI || id == BT)
    rf_open(id == BT);
  if (id == SOUNDS)
    volume = read_volume();
  if (id == APPLICATIONS) {
    app_offset = 0;
    if (catalog_watch < 0 && !offline)
      catalog_stale = true;
  }
  dirty = true;
}
static void flip_switch(const char *, bool);
static bool preference_action(int id) {
  if (id >= BAR_METRIC_CHOICE && id < BAR_METRIC_CHOICE + 4) {
    int next = bar_metrics ^ (1 << (id - BAR_METRIC_CHOICE));
    if (store("bar-metrics", fmt("%d", next)))
      bar_metrics = next;
    return true;
  }
  if (section == CODEX &&
      (id == DIRECT_ACCESS || id == ENABLE_DIRECT || id == CANCEL_DIRECT)) {
    if (id == CANCEL_DIRECT) {
      confirm_direct = false;
      return true;
    }
    if (chat.task) {
      message("Finish the current request first.");
      return true;
    }
    if (!direct_access && id == DIRECT_ACCESS) {
      confirm_direct = true;
      return true;
    }
    if (id == ENABLE_DIRECT && !confirm_direct)
      return true;
    if (store("codex-direct", id == ENABLE_DIRECT ? "1" : "0")) {
      direct_access = id == ENABLE_DIRECT;
      shell_check = 0;
      confirm_direct = false;
      message("Applies to new requests and sessions.");
    }
    return true;
  }
  if (id >= OPTION + GENERAL && id < OPTION + SETTINGS_END) {
    settings_section(id - OPTION);
    return true;
  }
  if (id == EDIT_LAYOUT || id == OPEN_WIDGETS) {
    go(HOME);
    home_cancel();
    desk.arranging = true;
    if (id == OPEN_WIDGETS)
      desk.gallery = ADD_WIDGET;
    return true;
  }
  if (id == RESET_LAYOUT || id == LAYOUT_CANCEL) {
    layout_confirm = id == RESET_LAYOUT;
    return true;
  }
  if (id == LAYOUT_CONFIRM && layout_confirm) {
    if (store_layout("")) {
      apps_mask = -1;
      desk.position = desk.sheet = 0;
      message("Home Screen Layout reset.");
    }
    layout_confirm = false;
    return true;
  }
  if (id == MUTE_VOLUME) {
    if (volume > 0) {
      previous_volume = volume;
      set_volume(0);
    } else
      set_volume(previous_volume);
    return true;
  }
  if (id >= HOLD_QUICK && id <= HOLD_LONG) {
    if (store("touch-duration", fmt("%d", id - HOLD_QUICK)))
      prefs();
    return true;
  }
  if (id >= WALL_SILK && id <= WALL_MIST) {
    if (store("wallpaper", fmt("%d", id - WALL_SILK)))
      prefs();
    return true;
  }
  if (id >= START_DARK && id <= END_LATER) {
    bool from = id == START_DARK || id == START_LATER;
    int value =
        ((from ? dark_from : dark_until) + (id >= START_LATER ? 1 : 23)) % 24;
    if (value == (from ? dark_until : dark_from)) {
      message("Choose two different hours.");
      return true;
    }
    if (store(from ? "dark-from" : "dark-until", fmt("%d", value)))
      prefs();
    return true;
  }
  const struct flag {
    int id;
    const char *key;
    bool value;
  } flags[] = {{BOLD_TYPE, "bold-text", bold_type},
               {LARGE_TYPE, "larger-text", large_type},
               {CONTRAST, "increase-contrast", contrast},
               {TRANSPARENCY, "reduce-transparency", opaque_glass},
               {TIME_FORMAT, "twelve-hour", twelve_hour},
               {SHOW_DATE, "bar-date", show_date},
               {SHOW_PERCENT, "battery-percent", show_percent},
               {STATUS_COMPACT, "compact-bar", compact_bar},
               {SAVER, "low-power", low_power},
               {FIRST_WEEKDAY, "monday-start", monday_start},
               {SEARCH_NOTES, "exclude-notes", private_notes},
               {SEARCH_APPS, "exclude-apps", hide_apps},
               {SEARCH_GESTURE, "disable-pull-search", no_search_gesture},
               {EDGE_GESTURE, "disable-pull-controls", no_edge_gesture},
               {SHOW_SEARCH, "hide-search", hide_search},
               {SWITCH_PT, "keyboard-pt", portuguese},
               {KEY_HINTS, "hide-key-hints", no_hints},
               {KEY_POPOUTS, "key-popouts", key_popouts},
               {MIC_ACCESS, "mic-disabled", mic_disabled}};
  for (int i = 0; i < COUNT(flags); i++)
    if (id == flags[i].id) {
      flip_switch(flags[i].key, flags[i].value);
      if (id == TIME_FORMAT)
        tick_time();
      if (id == KEY_HINTS)
        clear_keyboard();
      return true;
    }
  return false;
}
