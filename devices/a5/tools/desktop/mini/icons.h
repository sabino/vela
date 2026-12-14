// All icons use the same 80-unit coordinate space and a single bevel.
static void arrow(double x, double y, int d, Color c) {
  line(x - 18, y, x + 18, y, 5, c, 1);
  line(x + 18 * d, y, x + 9 * d, y - 9, 5, c, 1);
  line(x + 18 * d, y, x + 9 * d, y + 9, 5, c, 1);
}
static void icon(int id, double x, double y, double size) {
  bool previous_art = fixed_art;
  fixed_art = true;
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, size / 80., size / 80.);
  Color col = colors[id];
  box(-39, -36, 78, 79, 19, 0x0c0e31, .13);
  grad(-40, -40, 80, 80, 19, col, col);
  switch (id) {
  case CALENDAR: {
    grad(-40, -40, 80, 80, 19, WHITE, 0xf4f5fa);
    char wd[12];
    strftime(wd, sizeof wd, "%a", &tm);
    txt(0, -23, 15, 680, 0xf23046, C, 72, wd);
    txt(0, 8, 47, 440, INK, C, 78, fmt("%d", tm.tm_mday));
    break;
  }
  case CLOCK:
    grad(-40, -40, 80, 80, 19, 0x252635, 0x030410);
    dot(0, 0, 33, WHITE, 1);
    for (int i = 0; i < 12; i++) {
      double a = i * M_PI / 6;
      line(sin(a) * 27, cos(a) * 27, sin(a) * 29, cos(a) * 29, 1.8, INK, 1);
    }
    for (int j = 0; j < 2; j++) {
      double a = (j ? tm.tm_min / 60. : (tm.tm_hour + tm.tm_min / 60.) / 12.) *
                 M_PI * 2;
      line(0, 0, sin(a) * (j ? 23 : 15), -cos(a) * (j ? 23 : 15), j ? 2.6 : 4,
           INK, 1);
    }
    line(0, 5, 11, -25, 1.5, 0xff6523, 1);
    dot(0, 0, 2.6, 0xff6523, 1);
    break;
  case NOTES:
    grad(-40, -40, 80, 80, 19, 0xffdf4e, 0xffb10a);
    cairo_save(g);
    path(-40, -40, 80, 80, 19);
    cairo_clip(g);
    box(-41, -15, 82, 57, 0, WHITE, 1);
    for (int k = 0; k < 3; k++)
      line(-40, k * 14 - 3, 40, k * 14 - 3, 1.5, 0xcbd2db, 1);
    cairo_restore(g);
    break;
  case CALC:
    grad(-40, -40, 80, 80, 19, 0x626674, 0x1c1c23);
    box(-29, -29, 58, 19, 6, 0xf0f2fc, 1);
    for (int k = 0; k < 6; k++)
      dot((k % 3 - 1) * 20, 1 + (k / 3) * 20, 8.2,
          k % 3 == 2 ? 0xff9c16 : 0xcbccd2, 1);
    line(16, 21, 24, 21, 1.8, WHITE, 1);
    line(20, 17, 20, 25, 1.8, WHITE, 1);
    line(16, 1, 24, 1, 1.8, WHITE, 1);
    break;
  case STORE:
    grad(-40, -40, 80, 80, 19, 0x46cfff, 0x0054ed);
    // shopping bag
    ring(0, -10, 12, 4.5, 1, WHITE, 1);
    box(-23, -12, 46, 37, 7, WHITE, 1);
    line(0, -3, 0, 15, 3.7, BLUE, 1);
    line(-7, 8, 0, 15, 3.7, BLUE, 1);
    line(7, 8, 0, 15, 3.7, BLUE, 1);
    break;
  case SETTINGS:
    grad(-40, -40, 80, 80, 19, 0xe5edf7, 0x8a91a1);
    dot(0, 0, 32, 0x3c4656, 1);
    for (int k = 0; k < 16; k++) {
      cairo_rotate(g, M_PI / 8);
      box(-2.7, -30, 5.4, 10, 1.4, 0xd7dfe9, 1);
    }
    ring(0, 0, 20, 5, 1, 0xe5e9ed, 1);
    ring(0, 0, 11, 4, 1, 0xe5e9ed, 1);
    for (int k = 0; k < 3; k++) {
      cairo_rotate(g, 2 * M_PI / 3);
      line(0, 11, 0, 19, 4, 0xe5e9ed, 1);
    }
    break;
  case CONTROL:
    grad(-40, -40, 80, 80, 19, 0x6f63ff, 0x30158d);
    for (int i = -1; i <= 1; i += 2) {
      box(-26, 15 * i - 10, 52, 20, 10, WHITE, .46);
      dot(i * 15, 15 * i, 9, WHITE, 1);
    }
    break;
  case LIBRARY:
  case APPS: {
    grad(-40, -40, 80, 80, 19, 0x5854b6, 0x1b2369);
    Color pal[4] = {0xff6a6d, 0xffd646, 0x43dd9f, 0x52bbff};
    for (int i = 0; i < 4; i++)
      box(i % 2 * 29 - 27, i / 2 * 29 - 27, 25, 25, 7, pal[i], 1);
    break;
  }
  case FILES:
    grad(-40, -40, 80, 80, 19, WHITE, 0xe4eafa);
    box(-29, -21, 28, 15, 5, 0x0054d2, 1);
    box(-29, -16, 58, 36, 5, 0x0865e1, 1);
    box(-26, -10, 52, 22, 4, WHITE, 1);
    grad(-29, -7, 58, 30, 5, 0x58cbff, 0x0872f4);
    break;
  case TERMINAL:
  case CODEX:
    if (id == CODEX) {
      grad(-40, -40, 80, 80, 19, 0x449cfe, 0x073ff0);
      for (int k = 0; k < 6; k++) {
        cairo_rotate(g, M_PI / 3);
        cairo_arc(g, 0, -11.5, 16, M_PI * 1.02, M_PI * 2.38);
        src(WHITE, .94);
        cairo_set_line_width(g, 3.8);
        cairo_stroke(g);
      }
    } else
      grad(-40, -40, 80, 80, 19, 0x323840, 0x0c101b);
    {
      cairo_save(g);
      double z = id == CODEX ? .52 : 1;
      cairo_scale(g, z, z);
      line(-21, -12, -8, 0, 4.4, WHITE, 1);
      line(-8, 0, -21, 12, 4.4, WHITE, 1);
      line(-1, 13, 19, 13, 4.4, id == CODEX ? WHITE : 0x63f4cd, 1);
      cairo_restore(g);
    }
    break;
  case WIFI:
    for (int i = 0; i < 3; i++) {
      cairo_arc(g, 0, 18, 15 + 12 * i, -M_PI * .75, -M_PI * .25);
      src(WHITE, 1);
      cairo_set_line_width(g, 5.5);
      cairo_stroke(g);
    }
    dot(0, 18, 4, WHITE, 1);
    break;
  case BT:
    line(0, -25, 0, 25, 5, WHITE, 1);
    for (int i = -1; i <= 1; i += 2) {
      line(0, 25 * i, 15, 12 * i, 5, WHITE, 1);
      line(15, 12 * i, -15, -12 * i, 5, WHITE, 1);
    }
    break;
  case DISPLAY:
    dot(0, 0, 14, WHITE, 1);
    for (int k = 0; k < 8; k++) {
      cairo_rotate(g, M_PI / 4);
      line(0, 21, 0, 27, 4, WHITE, 1);
    }
    break;
  case PADLOCK:
    ring(0, -9, 13, 5, 1, WHITE, 1);
    box(-19, -7, 38, 31, 6, WHITE, 1);
    dot(0, 6, 4, col, 1);
    line(0, 7, 0, 14, 4, col, 1);
    break;
  case BATTERY:
    box(-26, -13, 48, 26, 6, WHITE, 1);
    box(24, -6, 4, 12, 2, WHITE, 1);
    box(-21, -8, 28, 16, 3, col, 1);
    break;
  case INFO:
    txt(0, 0, 50, 670, WHITE, C, 56, "i");
    break;
  case CONVERT:
    grad(-40, -40, 80, 80, 19, 0x42ddb4, 0x009d87);
    arrow(0, -10, 1, WHITE);
    arrow(0, 10, -1, WHITE);
    break;
  case SKETCH:
    grad(-40, -40, 80, 80, 19, 0xff9879, 0xdb2275);
    cairo_save(g);
    cairo_rotate(g, .72);
    box(-6, -28, 12, 45, 3, WHITE, 1);
    line(-4, 21, 0, 28, 3.6, WHITE, 1);
    line(4, 21, 0, 28, 3.6, WHITE, 1);
    cairo_restore(g);
    break;
  case PAIRS:
    grad(-40, -40, 80, 80, 19, 0x8796ff, 0x3634c9);
    ring(-9, 0, 20, 6, 1, 0xa9eaff, 1);
    ring(9, 0, 20, 6, 1, WHITE, 1);
    break;
  case GLOW:
    grad(-40, -40, 80, 80, 19, 0x0b6070, 0x09152a);
    for (int j = 0; j < 9; j++)
      box(-26 + j % 3 * 18, -26 + j / 3 * 18, 15, 15, 5,
          (j % 2 || j == 4) ? 0x78ffe0 : 0x378a91, 1);
    break;
  case TRIO:
    grad(-40, -40, 80, 80, 19, 0xff8374, 0xb8249b);
    line(-25, -16, 1, 10, 6, WHITE, 1);
    line(1, -16, -25, 10, 6, WHITE, 1);
    ring(13, 12, 13, 5, 1, WHITE, 1);
    break;
  case WEB:
    grad(-40, -40, 80, 80, 19, 0x49d1ff, 0x2049cc);
    ring(0, 0, 27, 3, 1, WHITE, 1);
    cairo_save(g);
    cairo_scale(g, .49, 1);
    ring(0, 0, 27, 4, 1, WHITE, 1);
    cairo_restore(g);
    line(-25, 0, 25, 0, 3, WHITE, 1);
    line(-22, -14, 22, -14, 2, WHITE, 1);
    line(-22, 14, 22, 14, 2, WHITE, 1);
    break;
  case FOCUS:
    grad(-40, -40, 80, 80, 19, 0xffbc55, 0xfc4435);
    ring(0, 3, 21, 5, .85, WHITE, 1);
    line(0, 3, 10, -7, 4, WHITE, 1);
    line(-5, -27, 5, -27, 4.5, WHITE, 1);
    break;
  default:
    break;
  }
  path(-39.4, -39.4, 78.8, 78.8, 18.8);
  cairo_set_line_width(g, 1.2);
  src(WHITE, .26);
  cairo_stroke(g);
  cairo_restore(g);
  fixed_art = previous_art;
}
static void tile(int id, double x, double y, double a) {
  icon(id, x, y, a);
  for (int j = -1; j <= 1; j++)
    txt(x + j * .6, y + a / 2 + 20, 15, 600, 0x151332, C, 140, names[id]);
  txt(x, y + a / 2 + 19, 15, 600, WHITE, C, 140, names[id]);
  hit(id, x - a * .74, y - a / 2 - 8, a * 1.48, a + 40);
}
