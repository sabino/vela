static void power_ring(double cx, double cy, double r) {
  ring(cx, cy, r, 8, 1, WHITE, .25);
  if (capacity > 0)
    ring(cx, cy, r, 8, capacity * .01, capacity < 20 ? 0xff746e : 0x78ffb3, 1);
  box(cx - 15, cy - 9, 28, 18, 4, WHITE, 1);
  box(cx + 15, cy - 4, 3, 8, 1, WHITE, 1);
  box(cx - 12, cy - 6, 22, 12, 2, 0x3e486d, 1);
  box(cx - 11, cy - 5, MAX(0, capacity) * .20, 10, 1, 0x62ff99, 1);
}
static void home_screen(void) {
  silk(g, W, H, dim ? .45 : .06);
  bool portrait = H > W;
  double span = MIN(888, W - 72), x = (W - span) / 2, pad = 18,
         avail = span - 2 * pad;
  double top = H * (portrait ? .088 : .065), h = CLAMP(H * .217, 130, 181),
         w = avail * .398;
  glass(x, top, w, h, 31, .34);
  txt(x + 24, top + h * .397, w * .205, 520, WHITE, L, w - 44, when);
  txt(x + 26, top + h * .765, CLAMP(w * .062, 16, 20), 550, WHITE, L, w - 32,
      fmt("%s, %.3s %d", day, mon, tm.tm_mday));
  hit(CLOCK, x, top, w, h);
  double x2 = x + w + pad, w2 = avail * .242;
  glass(x2, top, w2, h, 31, .35);
  power_ring(x2 + w2 / 2, top + h * .39, h * .23);
  txt(x2 + w2 / 2, top + h * .798, 17, 610, WHITE, C, w2 - 16,
      capacity < 0 ? "Battery"
                   : fmt("%d%%  %s", capacity,
                         charging                  ? "charging"
                         : !strcmp(status, "Full") ? "full"
                                                   : "left"));
  hit(BATTERY, x2, top, w2, h);
  double x3 = x2 + w2 + pad, w3 = avail - w - w2;
  glass(x3, top, w3, h, 31, .3);
  icon(CODEX, x3 + 45, top + h * .306, 50);
  txt(x3 + 81, top + h * .304, 23, 680, WHITE, L, w3 - 92, "Codex");
  box(x3 + 16, top + h * .58, w3 - 32, h * .31, h * .16, WHITE, .94);
  txt(x3 + w3 / 2, top + h * .733, 16, 660, 0x2642ad, C, w3 - 50,
      "Open workspace");
  hit(CODEX, x3, top, w3, h);
  const int apps[] = {CALENDAR, CLOCK, NOTES, CALC, STORE, WEB};
  double dock_y = H - (portrait ? 146 : 128);
  double size = portrait ? 73 : 76;
  double ty = top + h + (.29 * (dock_y - top - h));
  int count = 0;
  for (int i = 0; i < 6; i++)
    count += installed[i];
  int cols = portrait ? 3 : 6;
  for (int i = 0; i < 6 + count; i++) {
    int id = i < 6 ? apps[i] : 0;
    if (i >= 6) {
      int k = 0;
      for (int z = 0; z < 6; z++)
        if (installed[z] && k++ == i - 6) {
          id = CONVERT + z;
          break;
        }
    }
    int total = MIN(cols, 6 + count - (i / cols) * cols);
    double center = W / 2. + (i % cols - (total - 1) * .5) * span / cols;
    double cy = portrait ? top + h +
                               (i / cols + .46) * (dock_y - top - h - 88) /
                                   (count > 3 ? 4. : 3.)
                : i < 6  ? ty
                         : top + h + .624 * (dock_y - top - h);
    tile(id, center, cy, portrait && count > 3 ? 65 : size);
  }
  double sy = dock_y - 49;
  glass(W / 2. - 64, sy - 19, 128, 38, 19, .39);
  ring(W / 2. - 32, sy - 1, 6, 2, 1, WHITE, 1);
  line(W / 2. - 28, sy + 3, W / 2. - 23, sy + 8, 2, WHITE, 1);
  txt(W / 2. + 11, sy, 16, 580, WHITE, C, 90, "Search");
  hit(SEARCH, W / 2. - 77, sy - 24, 154, 48);
  int icons[] = {FILES, TERMINAL, CODEX, SETTINGS, LIBRARY};
  double dw = MIN(W - 64, 558);
  glass((W - dw) * .5, dock_y, dw, 105, 34, .54);
  for (int i = 0; i < 5; i++) {
    double cx = W / 2. + (i - 2) * (dw - 34) / 5.;
    icon(icons[i], cx, dock_y + 52, 70);
    hit(icons[i], cx - 45, dock_y + 7, 90, 91);
  }
}
static void library(void) {
  silk(g, W, H, .44);
  txt(42, 54, 36, 720, WHITE, L, W - 310, "App Library");
  button(HOME, W - 127, 29, 98, 47, WHITE, INK, "Done");
  glass(38, 105, W - 235, 58, 24, .4);
  txt(68, 134, 19, 530, WHITE, L, W - 120, "Search all Linux apps");
  chevron(W - 228, 134, 1, WHITE);
  hit(SEARCH, 38, 105, W - 235, 58);
  button(MY_APPS,W-183,105,145,58,WHITE,BLUE,"My apps");
  int apps[] = {CALENDAR, CLOCK,    NOTES,   CALC, STORE, FILES,   TERMINAL,
                CODEX,    SETTINGS, CONTROL, WIFI, BT,    CONVERT, SKETCH,
                FOCUS,    PAIRS,    GLOW,    TRIO, WEB};
  int cols = H > W ? 4 : 5, n = 0;
  for (int i = 0; i < COUNT(apps); i++) {
    int id = apps[i];
    if (id >= CONVERT && id <= TRIO && !installed[id - CONVERT])
      continue;
    tile(id, 30 + (n % cols + .5) * (W - 60) / cols,
         228 + n / cols * MIN((H - 204) / (H > W ? 5 : 4), 165), 64);
    n++;
  }
}
