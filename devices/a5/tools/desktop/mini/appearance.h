// Keep original art and game colors. Only the surrounding interface follows
// the user's chosen palette. Automatic uses the local clock offline.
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
static int appearance, key_theme;
static bool layer_paint, dark, fixed_art, key_paint, portuguese;
static bool dark_keys(void) { return key_theme == 0 ? dark : key_theme == 2; }
static void update_colors(void) {
  dark = appearance == 1 ||
         (appearance == 2 && (tm.tm_hour >= 19 || tm.tm_hour < 7));
}
static Color paper(Color c) {
  if (!dark || fixed_art || key_paint || (page == CALC && !layer_paint))
    return c;
  switch (c) {
  case BG:
    return 0x10121b;
  case WHITE:
    return 0x222633;
  case 0xe9ebf4:
  case 0xf0f3f9:
  case 0xf5f1e7:
    return 0x181c29;
  case 0xfffcf4:
    return 0x14141a;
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
  if (!dark || fixed_art || key_paint || (page == CALC && !layer_paint))
    return c;
  switch (c) {
  case INK:
    return 0xf5f6fe;
  case MUTED:
    return 0xbbbfd3;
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
