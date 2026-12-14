// Resolved once at the minute boundary or when preferences change.
enum {
  MODE_LIGHT = 1400,
  MODE_DARK,
  MODE_AUTO,
  KEYS_FOLLOW,
  KEYS_LIGHT,
  KEYS_DARK,
  K_UNDO = EDIT + 35,
  K_REDO,
  K_PASTE,
  K_TAB,
  K_GLOBE,
  K_VOICE,
  K_HIDE,
  K_CAPS,
  K_LAST,
  QUERY = 1450,
  PASSWORD,
  SYSTEM_KEYS
};
enum {
  ICON_AUTO = 2000,
  ICON_LIGHT,
  ICON_DARK,
  ICON_CLEAR,
  ICON_TINT,
  ICON_SIZE,
  TINT_COLOR,
  WALL_SILK,
  WALL_SURF,
  WALL_DUSK,
  WALL_MIST,
  BOLD_TYPE,
  CONTRAST,
  TRANSPARENCY,
  TIME_FORMAT,
  SHOW_PERCENT,
  SHOW_DATE,
  SEARCH_NOTES,
  SEARCH_APPS,
  SEARCH_GESTURE,
  EDGE_GESTURE,
  SHOW_SEARCH,
  HOLD_QUICK,
  HOLD_NORMAL,
  HOLD_LONG,
  FIRST_WEEKDAY,
  LARGE_TYPE,
  SAVER,
  KEY_HINTS,
  SWITCH_PT,
  RESET_LAYOUT,
  EDIT_LAYOUT,
  OPEN_WIDGETS,
  SET_SEARCH,
  VOL_SLIDER,
  MUTE_VOLUME,
  CTRL_STEPS,
  CTRL_STEPS_END = CTRL_STEPS + 5,
  START_DARK,
  END_DARK,
  START_LATER,
  END_LATER,
  STATUS_COMPACT,
  TOGGLE_TINT,
  CHOOSE_TINT,
  CHOOSE_TINT_END = CHOOSE_TINT + 7
};
static int appearance, key_theme, icon_mode, tint_index, wallpaper, hold_speed,
    dark_from = 19, dark_until = 7;
static bool big_icons, bold_type, contrast, opaque_glass, twelve_hour,
    show_percent = true, show_date = true, private_notes, hide_apps,
    no_search_gesture, no_edge_gesture, hide_search, monday_start, large_type,
    low_power, no_hints, compact_bar;
static Color tint_palette[] = {0x6ab9ff, 0x94eff2, 0x92eab0, 0xffdb72,
                               0xff9357, 0xfb84b0, 0xc4a0ff, 0xe8ecfa};
static bool layer_paint, dark, fixed_art, key_paint, portuguese;
static bool icon_dark(void) {
  return icon_mode == 2 || (icon_mode != 1 && dark);
}
static bool dark_keys(void) { return key_theme == 0 ? dark : key_theme == 2; }
static void update_colors(void) {
  dark = appearance == 1 ||
         (appearance == 2 &&
          (dark_from > dark_until
               ? tm.tm_hour >= dark_from || tm.tm_hour < dark_until
               : tm.tm_hour >= dark_from && tm.tm_hour < dark_until));
}
static Color paper(Color c) {
  if (!dark || fixed_art || key_paint || (page == CALC && !layer_paint))
    return c;
  switch (c) {
  case BG:
    return 0x000000;
  case WHITE:
    return 0x1c1c1e;
  case 0xe9ebf4:
  case 0xf0f3f9:
  case 0xf5f1e7:
    return 0x111113;
  case 0xfffcf4:
    return 0x14141a;
  case 0xe0e8ff:
  case 0xe1e6ff:
  case 0xe6f0fd:
  case 0xeaf2ff:
  case 0xeaf3ff:
  case 0xe9f1ff:
  case 0xdceaff:
  case 0xe7efff:
    return 0x1d365b;
  case 0xffeef2:
  case 0xffe5e9:
    return 0x522537;
  case 0xeff8f5:
    return 0x153f3a;
  case 0xf5f0ff:
    return 0x362950;
  case 0xffdd73:
  case 0xffdc74:
    return 0x734c0b;
  case 0xc9cdd6:
  case 0xdfdfeb:
    return 0x4b5060;
  case INK:
    return 0x3b4258;
  default:
    return c;
  }
}
static Color lettering(Color c) {
  if (contrast && !fixed_art && !key_paint && c == MUTED)
    return dark ? 0xd8d8df : 0x404048;
  if (!dark || fixed_art || key_paint || (page == CALC && !layer_paint))
    return c;
  switch (c) {
  case 0x151628:
  case 0x171730:
  case 0x293252:
  case 0x272853:
  case 0x354668:
  case 0x162550:
  case 0x1b2840:
  case 0x596174:
  case 0x565d72:
  case INK:
    return 0xf8f8fa;
  case MUTED:
    return 0xaeafb5;
  case 0x704dde:
  case 0x9850de:
  case 0x2141bd:
  case 0x293fcc:
  case 0x0968f0:
  case 0x2642ad:
  case BLUE:
  case 0x055ac9:
  case 0x105ac1:
  case 0x30436d:
    return 0x7db9ff;
  case GOLD:
    return 0xffd655;
  case 0xc32140:
  case 0xcd2d40:
  case 0xdf3950:
  case 0xb62d47:
    return 0xff91a0;
  case 0x007c6d:
    return 0x7fe5bc;
  case 0x7045c9:
    return 0xd5afff;
  default:
    return c;
  }
}
