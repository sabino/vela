#include "arrangement.h"
#include "widgets.h"
#include "tiles.h"
static void gallery_view(void) {
  int w = MIN(W - 60, 768), x = (W - w) / 2, h = MIN(H - 48, 590),
      y = (H - h) / 2;
  bool adding = desk.gallery == ADD_WIDGET;
  nh = 0;
  box(0, 0, W, H, 0, 0x050518, .52);
  hit(CLOSE_GALLERY, 0, 0, W, y);
  hit(CLOSE_GALLERY, 0, y + h, W, H - y - h);
  box(x, y, w, h, 36, dark ? 0x1c1c1e : 0xf3f5fa, opaque_glass ? 1 : .99);
  txt(x + 32, y + 45, 29, 710, INK, L, w - 182,
      adding                           ? "Widgets"
      : desk.gallery == CUSTOMIZE_HOME ? "Customize"
                                       : widget_names[desk.gallery - WIDGET]);
  button(CLOSE_GALLERY, x + w - 122, y + 22, 99, 46, WHITE, BLUE, "Done");
  if (adding) {
    int dx = (w - 36) / 4;
    for (int j = 0; j < WIDGET_COUNT; j++) {
      int id = WIDGET + j;
      double u = x + 18 + (j % 4 + .5) * dx, v = y + 100 + (j / 4) * 235;
      double a = MIN(144, dx - 15);
      if (!available(id)) {
        icon(widget_dest[j], u, v + 63, 58);
        txt(u, v + 151, 16, 600, INK, C, dx - 6, widget_names[j]);
        txt(u, v + 195, 14, 510, MUTED, C, dx - 6, "Get in App Store");
        continue;
      }
      widget_face(id, u - a / 2, v, a, a * .89, false);
      txt(u, v + 151, 16, 600, INK, C, dx - 6, widget_names[j]);
      bool on = find_slot(id) >= 0;
      button(on ? WIDGET_EDIT + j : WIDGET_ADD + j, u - 61, v + 174, 122, 43,
             on ? WHITE : BLUE, on ? BLUE : WHITE, on ? "Edit" : "+ Add");
      hit(on ? WIDGET_EDIT + j : WIDGET_ADD + j, u - dx * .5 + 2, v - 6, dx - 4,
          177);
    }
  } else if (desk.gallery == CUSTOMIZE_HOME) {
    int cw = (w - 64) / 5;
    const char *styles[] = {"Automatic", "Light", "Dark", "Clear", "Tinted"};
    int current = icon_mode;
    for (int i = 0; i < 5; i++) {
      double u = x + 32 + (i + .5) * cw;
      icon_mode = i;
      if (i == current)
        box(u - cw * .5 + 4, y + 110, cw - 8, 148, 24, BLUE, .15);
      icon(STORE, u, y + 168, 72);
      txt(u, y + 228, 16, i == current ? 660 : 500, i == current ? BLUE : INK,
          C, cw - 4, styles[i]);
      hit(ICON_AUTO + i, u - cw * .5 + 3, y + 110, cw - 6, 148);
    }
    icon_mode = current;
    txt(x + 34, y + 312, 19, 640, INK, L, w - 66, "Tint color");
    for (int i = 0; i < 8; i++) {
      int u = x + 32 + (i + .5) * (w - 64) / 8.;
      dot(u, y + 367, 22, tint_palette[i], 1);
      if (tint_index == i)
        ring(u, y + 367, 26, 3, 1, lettering(BLUE), 1);
      hit(CHOOSE_TINT + i, u - 29, y + 337, 58, 60);
    }
    txt(x + 35, y + 436, 19, 640, INK, L, w - 68, "Icon size");
    for (int i = 0; i < 2; i++) {
      int u = x + 32 + i * (w - 56) / 2;
      button(i == big_icons ? CLOSE_GALLERY : ICON_SIZE, u, y + 461,
             (w - 79) / 2, 55, i == big_icons ? BLUE : WHITE,
             i == big_icons ? WHITE : BLUE,
             i ? "Large, no labels" : "Small, with labels");
    }
    txt(x + 32, y + 551, 15, 490, MUTED, L, w - 65,
        "Automatic follows Display & Brightness. Color and size apply to every "
        "Home page.");
  } else {
    int id = desk.gallery, i = find_slot(id);
    if (i < 0) {
      desk.gallery = ADD_WIDGET;
      return;
    }
    bool small = slots[i].small;
    widget_face(id, W * .5 - 125, y + 113, 250, 206, false);
    txt(W * .5, y + 355, 17, 530, MUTED, C, w - 66,
        "Tap the widget on Home to open its app. Hold and drag to move it.");
    button(WIDGET_SIZE + id - WIDGET, W * .5 - 157, y + 393, 314, 54, BLUE,
           WHITE, small ? "Use full size" : "Use compact size");
    button(WIDGET_REMOVE + id - WIDGET, W * .5 - 157, y + 465, 314, 54, WHITE,
           0xcd2d40, "Remove Widget");
  }
}
static void library(void) {
  refresh_catalog();
  paint_home_wall();
  box(0, 0, W, H, 0, 0x080820, .47);
  txt(41, 53, 34, 730, WHITE, L, W - 270, "App Library");
  glass(38, 95, W - 235, 54, 27, .4);
  ring(67, 119, 8, 2, 1, WHITE, 1);
  line(73, 125, 79, 131, 2, WHITE, 1);
  txt(91, 122, 18, 500, WHITE, L, W - 312, "Search apps");
  hit(SEARCH, 38, 95, W - 235, 54);
  button(MY_APPS, W - 183, 95, 145, 54, WHITE, BLUE, "My apps");
  int list[MAX_SLOTS], n = 0;
  for (int i = 0; i < COUNT(defaults); i++)
    if (defaults[i] != LIBRARY && available(defaults[i]))
      list[n++] = defaults[i];
  for (int i = 0; i < catalog_count; i++)
    if (available(EXTERNAL + i))
      list[n++] = EXTERNAL + i;
  int cols = H > W ? 5 : 6, rows = H > W ? 6 : 4, per = cols * rows;
  library_page = CLAMP(library_page, 0, (n - 1) / per);
  for (int i = 0; i < per && i + per * library_page < n; i++) {
    int id = list[i + per * library_page];
    tile(id, 28 + (i % cols + .5) * (W - 56) / cols,
         164 + (i / cols + .5) * (H - 246) / rows - 8, 64);
  }
  if (library_page > 0)
    button(LIB_BACK, 35, H - 69, 131, 47, WHITE, BLUE, "Previous");
  if ((library_page + 1) * per < n)
    button(LIB_MORE, W - 166, H - 69, 131, 47, WHITE, BLUE, "Next");
  txt(W * .5, H - 46, 16, 560, WHITE, C, W - 340,
      fmt("%d apps    ·    %d of %d", n, library_page + 1,
          (n + per - 1) / per));
}
