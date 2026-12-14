#include "app-art.h"
// All icons use the same 80-unit coordinate space and a single bevel.
static void arrow(double x, double y, int d, Color c) {
  line(x - 18, y, x + 18, y, 5, c, 1);
  line(x + 18 * d, y, x + 9 * d, y - 9, 5, c, 1);
  line(x + 18 * d, y, x + 9 * d, y + 9, 5, c, 1);
}
static void icon_vector(int id, double x, double y, double size) {
  bool previous_art = fixed_art;
  fixed_art = true;
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, size / 80., size / 80.);
  bool night = icon_dark();
  Color col = id >= EXTERNAL ? 0x576373 : colors[id];
  Color glyph = night ? mix_color(col, WHITE, .28) : WHITE;
  if (night && (id == TERMINAL || id == SETTINGS || id == APPS || id == INFO))
    glyph = 0xeceef4;
  box(-39, -36, 78, 79, 19, 0x0c0e31, .13);
  grad(-40, -40, 80, 80, 19, night ? 0x343438 : mix_color(col, WHITE, .15),
       night ? 0x09090b : col);
  if (id >= EXTERNAL && id < EXTERNAL + catalog_count)
    entry_icon(id, night);
  else
    switch (id) {
    case OPALINE: {
      Color ink = night ? 0xff5064 : WHITE;
      grad(-40, -40, 80, 80, 19, night ? 0x351d24 : 0xff5a66,
           night ? 0x120b12 : 0xde052d);
      ring(0, 0, 26, 3.8, 1, ink, 1);
      cairo_move_to(g, -6.5, -13);
      cairo_line_to(g, 14, 0);
      cairo_line_to(g, -6.5, 13);
      cairo_close_path(g);
      src(ink, 1);
      cairo_fill_preserve(g);
      cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
      cairo_set_line_width(g, 4);
      cairo_stroke(g);
      break;
    }
    case TASKS: {
      grad(-40, -40, 80, 80, 19, night ? 0x213337 : 0x305762, 0x06161f);
      for (int j = -2; j <= 2; ++j) {
        line(j * 11, -25, j * 11, 25, 1, 0x9bdddc, .19);
        line(-26, j * 11, 26, j * 11, 1, 0x9bdddc, .19);
      }
      double plot[] = {-31, 5, -21, 5,  -13, -5, -7, 15, 3,
                       -22, 9, 0,   18, -3,  24, 5,  31, 5};
      for (int i = 2; i < COUNT(plot); i += 2)
        line(plot[i - 2], plot[i - 1], plot[i], plot[i + 1], 4, 0x42f5bb, 1);
      break;
    }
    case FREEFORM:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xfafcff, 0xe2e6ea);
      box(-27, -17, 36, 37, 5, 0xffca27, 1);
      dot(9, -5, 18, 0x55cfff, .86);
      cairo_move_to(g, -22, 12);
      cairo_curve_to(g, 8, -31, -16, 36, 26, -5);
      src(0x7948db, 1);
      cairo_set_line_width(g, 5);
      cairo_stroke(g);
      break;
    case GAMES:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xff7638, 0xf22660);
      box(-29, -19, 58, 37, 15, night ? 0xff6148 : WHITE, 1);
      dot(-18, 11, 11, night ? 0xff6148 : WHITE, 1);
      dot(18, 11, 11, night ? 0xff6148 : WHITE, 1);
      line(-20, -1, -6, -1, 4, night ? WHITE : col, 1);
      line(-13, -8, -13, 6, 4, night ? WHITE : col, 1);
      dot(10, 3, 3.5, night ? WHITE : col, 1);
      dot(17, -5, 3.5, night ? WHITE : col, 1);
      break;
    case TIPS:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xffdf26, 0xffa206);
      dot(0, -6, 17, night ? 0xffca29 : WHITE, 1);
      box(-8, 1, 16, 16, 5, night ? 0xffca29 : WHITE, 1);
      line(-6, 21, 6, 21, 3.4, night ? 0xffca29 : WHITE, 1);
      line(-3, 26, 3, 26, 3, night ? 0xffca29 : WHITE, 1);
      for (int i = 0; i < 5; i++) {
        double a = (i - 2) * .785;
        line(22 * sin(a), -6 - 22 * cos(a), 27 * sin(a), -6 - 27 * cos(a), 2.8,
             night ? 0xffca29 : WHITE, 1);
      }
      break;
    case SHORTCUTS:
      grad(-40, -40, 80, 80, 19, 0x23264a, 0x0d1527);
      for (int j = 1; j >= 0; j--) {
        cairo_save(g);
        cairo_translate(g, 0, j ? 9 : -9);
        cairo_scale(g, 1, .65);
        cairo_rotate(g, M_PI_4);
        grad(-21, -21, 42, 42, 7, j ? 0x1bdeee : 0xff4956,
             j ? 0x3155fc : 0x9d28c1);
        cairo_restore(g);
      }
      break;
    case MAPS:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x6ddd78, 0xc9ee99);
      cairo_save(g);
      path(-40, -40, 80, 80, 19);
      cairo_clip(g);
      line(-34, 45, 30, -46, 25, 0x66ccff, 1);
      line(-44, -25, 42, 24, 18, WHITE, 1);
      line(-10, -47, 15, 45, 11, 0xffd055, 1);
      dot(0, 0, 20, WHITE, 1);
      dot(0, 0, 17, BLUE, 1);
      cairo_move_to(g, 0, -13);
      cairo_line_to(g, 10, 10);
      cairo_line_to(g, 0, 5);
      cairo_line_to(g, -10, 10);
      cairo_close_path(g);
      src(WHITE, 1);
      cairo_fill(g);
      cairo_restore(g);
      break;
    case WEATHER:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x206cdb, 0x6ecaff);
      weather_glyph(0, 0, 60, 2, false);
      break;
    case BOOKS: {
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xffbc18, 0xff6403);
      for (int i = -1; i <= 1; i += 2) {
        cairo_move_to(g, 2 * i, -16);
        cairo_curve_to(g, 9 * i, -24, 18 * i, -24, 29 * i, -21);
        cairo_line_to(g, 29 * i, 19);
        cairo_curve_to(g, 21 * i, 17, 9 * i, 17, 2 * i, 24);
        cairo_close_path(g);
        src(night ? 0xff9f0a : WHITE, 1);
        cairo_fill(g);
      }
      break;
    }
    case MUSIC: {
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xff7480, 0xf71e44);
      Color note = night ? 0xff4358 : WHITE;
      for (int i = 0; i < 2; i++) {
        double x = -11 + 31 * i, y = 20 - 7 * i;
        line(x, y - 1, x, y - 37, 3.7, note, 1);
        cairo_save(g);
        cairo_translate(g, x - 7, y);
        cairo_rotate(g, -.44);
        cairo_scale(g, 1.34, 1);
        dot(0, 0, 7, note, 1);
        cairo_restore(g);
      }
      line(-9, -14, 18, -21, 10, note, 1);
      break;
    }
    case MEMOS:
      grad(-40, -40, 80, 80, 19, 0x1c1c1e, 0x030304);
      for (int i = -8; i <= 8; i++) {
        int h = (int[]){5,  12, 22, 27, 7,  18, 12, 8, 25,
                        14, 22, 11, 19, 13, 6,  12, 4}[i + 8];
        line(i * 4, -h, i * 4, h, 2.2, i < 2 ? 0xff3c45 : WHITE, 1);
      }
      break;
    case REMINDERS:
      if (!night)
        grad(-40, -40, 80, 80, 19, WHITE, 0xf7f7fb);
      for (int j = 0; j < 3; j++) {
        Color c = (Color[]){0x1688f8, 0xff9f0b, 0xff4138}[j];
        int y = 21 * j - 21;
        ring(-22, y, 7, 1.6, 1, c, 1);
        dot(-22, y, 4.5, c, 1);
        line(-7, y, 28, y, 1.8, night ? 0x545457 : 0xc9c9ce, 1);
      }
      break;
    case CONTACTS:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xe9e6de, 0xc9c5bc);
      dot(-2, 0, 29, night ? 0x525258 : 0x999899, 1);
      dot(-2, -8, 10, WHITE, 1);
      cairo_arc(g, -2, 18, 17, M_PI, 2 * M_PI);
      src(WHITE, 1);
      cairo_fill(g);
      for (int i = 0; i < 3; i++)
        box(32, -25 + i * 17, 8, 15, 2,
            (Color[]){0xff6755, 0x57c682, 0x128fff}[i], 1);
      break;
    case JOURNAL:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xb84fff, 0x6225a7);
      for (int i = 0; i < 3; i++) {
        cairo_save(g);
        cairo_rotate(g, i * .53 - .52);
        box(-9, -30, 18, 58, 9,
            i == 0   ? 0xffb2e0
            : i == 1 ? 0xffdc9d
                     : WHITE,
            .94);
        cairo_restore(g);
      }
      break;
    case CAMERA: {
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xf2f3f6, 0xb3b5bc);
      Color body = night ? 0xe1e1e4 : 0x19191c;
      box(-29, -17, 58, 39, 8, body, 1);
      box(-15, -24, 30, 16, 6, body, 1);
      dot(0, 2, 16, night ? 0x242426 : 0xd8d9df, 1);
      dot(0, 2, 13, 0x141621, 1);
      dot(0, 2, 9, 0x373d55, 1);
      dot(0, 2, 6, 0x11142a, 1);
      dot(-3, -2, 3, 0x94bdff, .72);
      dot(20, -10, 3, 0xffca09, 1);
      break;
    }
    case PHOTOS: {
      if (!night)
        grad(-40, -40, 80, 80, 19, WHITE, 0xf2f3f6);
      const Color petal[] = {0xffad00, 0xff5d1c, 0xff3361, 0xc343d8,
                             0x6564ed, 0x2ca5fc, 0x2ed4c4, 0x9cce2e};
      for (int j = 0; j < 8; j++) {
        box(-9, -34, 18, 32, 9, petal[j], .86);
        cairo_rotate(g, M_PI / 4);
      }
      dot(0, 0, 3, night ? 0x28282b : WHITE, 1);
      break;
    }
    case MAGNIFIER:
      grad(-40, -40, 80, 80, 19, 0x424451, 0x16161a);
      ring(-5, -6, 19, 5, 1, 0xffd43e, 1);
      line(10, 9, 25, 25, 7, 0xffd43e, 1);
      line(-13, -6, 3, -6, 3, WHITE, 1);
      line(-5, -14, -5, 2, 3, WHITE, 1);
      break;
    case CALENDAR: {
      if (!night)
        grad(-40, -40, 80, 80, 19, WHITE, 0xf4f5fa);
      char wd[12];
      strftime(wd, sizeof wd, "%a", &tm);
      txt(0, -23, 15, 680, night ? 0xff6365 : 0xf23046, C, 72, wd);
      txt(0, 8, 47, 440, night ? WHITE : INK, C, 78, fmt("%d", tm.tm_mday));
      break;
    }
    case CLOCK:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x252635, 0x030410);
      dot(0, 0, 33, night ? 0x111113 : WHITE, 1);
      for (int i = 0; i < 12; i++) {
        double a = i * M_PI / 6;
        line(sin(a) * 27, cos(a) * 27, sin(a) * 29, cos(a) * 29, 1.8,
             night ? WHITE : INK, 1);
      }
      for (int j = 0; j < 2; j++) {
        double a =
            (j ? tm.tm_min / 60. : (tm.tm_hour + tm.tm_min / 60.) / 12.) *
            M_PI * 2;
        line(0, 0, sin(a) * (j ? 23 : 15), -cos(a) * (j ? 23 : 15), j ? 2.6 : 4,
             night ? WHITE : INK, 1);
      }
      line(0, 5, 11, -25, 1.5, 0xff6523, 1);
      dot(0, 0, 2.6, 0xff6523, 1);
      break;
    case NOTES:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xffdf4e, 0xffb10a);
      cairo_save(g);
      path(-40, -40, 80, 80, 19);
      cairo_clip(g);
      box(-41, -15, 82, 57, 0, night ? 0x252528 : WHITE, 1);
      if (night)
        box(-40, -40, 80, 25, 0, 0xffd14c, 1);
      for (int k = 0; k < 3; k++)
        line(-40, k * 14 - 3, 40, k * 14 - 3, 1.5, night ? 0x515155 : 0xcbd2db,
             1);
      cairo_restore(g);
      break;
    case CALC:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x626674, 0x1c1c23);
      box(-29, -29, 58, 19, 6, night ? 0x4c4c52 : 0xf0f2fc, 1);
      for (int k = 0; k < 6; k++)
        dot((k % 3 - 1) * 20, 1 + (k / 3) * 20, 8.2,
            k % 3 == 2 ? 0xff9c16
            : night    ? 0x8c8c91
                       : 0xcbccd2,
            1);
      line(16, 21, 24, 21, 1.8, WHITE, 1);
      line(20, 17, 20, 25, 1.8, WHITE, 1);
      line(16, 1, 24, 1, 1.8, WHITE, 1);
      break;
    case STORE:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x46cfff, 0x0054ed);
      // shopping bag
      ring(0, -10, 12, 4.5, 1, glyph, 1);
      box(-23, -12, 46, 37, 7, glyph, 1);
      line(0, -3, 0, 15, 3.7, night ? 0x14141b : BLUE, 1);
      line(-7, 8, 0, 15, 3.7, night ? 0x14141b : BLUE, 1);
      line(7, 8, 0, 15, 3.7, night ? 0x14141b : BLUE, 1);
      break;
    case SETTINGS:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xe5edf7, 0x8a91a1);
      dot(0, 0, 32, night ? 0x151518 : 0x3c4656, 1);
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
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x6f63ff, 0x30158d);
      for (int i = -1; i <= 1; i += 2) {
        box(-26, 15 * i - 10, 52, 20, 10, glyph, .46);
        dot(i * 15, 15 * i, 9, glyph, 1);
      }
      break;
    case LIBRARY:
    case APPS: {
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x5854b6, 0x1b2369);
      Color pal[4] = {0xff6a6d, 0xffd646, 0x43dd9f, 0x52bbff};
      for (int i = 0; i < 4; i++)
        box(i % 2 * 29 - 27, i / 2 * 29 - 27, 25, 25, 7, pal[i], 1);
      break;
    }
    case FILES:
      if (!night)
        grad(-40, -40, 80, 80, 19, WHITE, 0xe4eafa);
      box(-29, -21, 28, 15, 5, 0x0054d2, 1);
      box(-29, -16, 58, 36, 5, 0x0865e1, 1);
      box(-26, -10, 52, 22, 4, WHITE, 1);
      grad(-29, -7, 58, 30, 5, 0x58cbff, 0x0872f4);
      break;
    case TERMINAL:
    case CODEX:
      if (id == CODEX) {
        if (!night)
          grad(-40, -40, 80, 80, 19, 0x4cafff, 0x1455ff);
        for (int k = 0; k < 6; k++) {
          cairo_rotate(g, M_PI / 3);
          cairo_arc(g, 0, -11.5, 16, M_PI * 1.02, M_PI * 2.38);
          src(night ? 0x83c7ff : WHITE, .96);
          cairo_set_line_width(g, 3.8);
          cairo_stroke(g);
        }
      } else if (!night)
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
        cairo_new_sub_path(g);
        cairo_arc(g, 0, 18, 15 + 12 * i, -M_PI * .75, -M_PI * .25);
        src(glyph, 1);
        cairo_set_line_width(g, 5.5);
        cairo_stroke(g);
      }
      dot(0, 18, 4, glyph, 1);
      break;
    case BT:
      line(0, -25, 0, 25, 5, glyph, 1);
      for (int i = -1; i <= 1; i += 2) {
        line(0, 25 * i, 15, 12 * i, 5, glyph, 1);
        line(15, 12 * i, -15, -12 * i, 5, glyph, 1);
      }
      break;
    case DISPLAY:
      dot(0, 0, 14, glyph, 1);
      for (int k = 0; k < 8; k++) {
        cairo_rotate(g, M_PI / 4);
        line(0, 21, 0, 27, 4, glyph, 1);
      }
      break;
    case PADLOCK:
      ring(0, -9, 13, 5, 1, glyph, 1);
      box(-19, -7, 38, 31, 6, glyph, 1);
      dot(0, 6, 4, night ? 0x202026 : col, 1);
      line(0, 7, 0, 14, 4, night ? 0x202026 : col, 1);
      break;
    case BATTERY:
      box(-26, -13, 48, 26, 6, glyph, 1);
      box(24, -6, 4, 12, 2, glyph, 1);
      box(-21, -8, 28, 16, 3, night ? 0x202026 : col, 1);
      break;
    case INFO:
      txt(0, 0, 50, 670, glyph, C, 56, "i");
      break;
    case CONVERT:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x42ddb4, 0x009d87);
      arrow(0, -10, 1, glyph);
      arrow(0, 10, -1, glyph);
      break;
    case SKETCH:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xff9879, 0xdb2275);
      cairo_save(g);
      cairo_rotate(g, .72);
      box(-6, -28, 12, 45, 3, glyph, 1);
      line(-4, 21, 0, 28, 3.6, glyph, 1);
      line(4, 21, 0, 28, 3.6, glyph, 1);
      cairo_restore(g);
      break;
    case PAIRS:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x8796ff, 0x3634c9);
      ring(-9, 0, 20, 6, 1, 0xa9eaff, 1);
      ring(9, 0, 20, 6, 1, WHITE, 1);
      break;
    case GLOW:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x0b6070, 0x09152a);
      for (int j = 0; j < 9; j++)
        box(-26 + j % 3 * 18, -26 + j / 3 * 18, 15, 15, 5,
            (j % 2 || j == 4) ? 0x78ffe0 : 0x378a91, 1);
      break;
    case TRIO:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xff8374, 0xb8249b);
      line(-25, -16, 1, 10, 6, WHITE, 1);
      line(1, -16, -25, 10, 6, WHITE, 1);
      ring(13, 12, 13, 5, 1, WHITE, 1);
      break;
    case WEB:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0x49d1ff, 0x2049cc);
      ring(0, 0, 27, 3, 1, glyph, 1);
      cairo_save(g);
      cairo_scale(g, .49, 1);
      ring(0, 0, 27, 4, 1, glyph, 1);
      cairo_restore(g);
      line(-25, 0, 25, 0, 3, glyph, 1);
      line(-22, -14, 22, -14, 2, glyph, 1);
      line(-22, 14, 22, 14, 2, glyph, 1);
      break;
    case FOCUS:
      if (!night)
        grad(-40, -40, 80, 80, 19, 0xffbc55, 0xfc4435);
      ring(0, 3, 21, 5, .85, glyph, 1);
      line(0, 3, 10, -7, 4, glyph, 1);
      line(-5, -27, 5, -27, 4.5, glyph, 1);
      break;
    default:
      break;
    }
  path(-39.4, -39.4, 78.8, 78.8, 18.8);
  cairo_set_line_width(g, 1.2);
  src(WHITE, night ? .20 : .4);
  cairo_stroke(g);
  cairo_restore(g);
  fixed_art = previous_art;
}
static void draw_icon(int id, double x, double y, double size) {
  if (icon_mode < 3) {
    icon_vector(id, x, y, size);
    return;
  }
  // Keep the silhouette and contrast, including on full-color personal tiles.
  cairo_surface_t *img =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 84, 84);
  cairo_t *dest = g;
  g = cairo_create(img);
  cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
  cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
  icon_vector(id, 42, 42, 80);
  cairo_destroy(g);
  g = dest;
  cairo_surface_flush(img);
  uint32_t *p = (uint32_t *)cairo_image_surface_get_data(img);
  Color accent = icon_mode == 3 ? 0xffffff : tint_palette[tint_index];
  Color low = dark ? mix_color(0x060609, accent, .10)
                   : mix_color(0x03030c, accent, .34);
  for (int i = 0; i < 84 * 84; i++) {
    uint32_t v = p[i], a = v >> 24;
    if (!a)
      continue;
    double l =
        (((v >> 16) & 255) * 54 + ((v >> 8) & 255) * 183 + (v & 255) * 19) /
        (a * 256.);
    if (icon_mode == 3 && !opaque_glass)
      a = (int)(a * (.43 + .49 * l));
    Color c = mix_color(low, dark ? accent : mix_color(accent, WHITE, .60),
                        CLAMP(l * 1.18 - .04, 0., 1.));
    p[i] = (a << 24) | mix_color(0, c, a / 255.);
  }
  cairo_surface_mark_dirty(img);
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, size / 80., size / 80.);
  cairo_set_source_surface(g, img, -42, -42);
  cairo_paint(g);
  cairo_restore(g);
  cairo_surface_destroy(img);
}
// Decode each installed icon once per catalog and appearance. A typical
// P105 catalog fits in this bounded cache, even during a Store gesture.
struct installed_icon {
  int id, style, generation;
  unsigned used;
  cairo_surface_t *image;
};
static struct installed_icon app_art[32];
static void clear_app_art(void) {
  for (int i = 0; i < COUNT(app_art); ++i) {
    if (app_art[i].image)
      cairo_surface_destroy(app_art[i].image);
    app_art[i] = (struct installed_icon){0};
  }
}
static void icon(int id, double x, double y, double size) {
  if (id < EXTERNAL || id >= EXTERNAL + catalog_count) {
    draw_icon(id, x, y, size);
    return;
  }
  static unsigned order;
  int style = icon_mode * 256 + tint_index * 4 + dark * 2 + opaque_glass;
  struct installed_icon *item = app_art;
  bool found = false;
  for (int i = 0; i < COUNT(app_art); ++i) {
    struct installed_icon *a = app_art + i;
    if (a->id == id && a->style == style &&
        a->generation == catalog_generation && a->image) {
      item = a;
      found = true;
      break;
    }
    if (a->used < item->used)
      item = a;
  }
  if (!found) {
    if (item->image)
      cairo_surface_destroy(item->image);
    *item = (struct installed_icon){
        .id = id,
        .style = style,
        .generation = catalog_generation,
        .image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 88, 88)};
    cairo_t *parent = g;
    g = cairo_create(item->image);
    cairo_set_line_cap(g, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(g, CAIRO_LINE_JOIN_ROUND);
    draw_icon(id, 44, 44, 80);
    cairo_destroy(g);
    g = parent;
  }
  item->used = ++order;
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, size / 80., size / 80.);
  cairo_set_source_surface(g, item->image, -44, -44);
  cairo_pattern_set_filter(cairo_get_source(g), CAIRO_FILTER_BILINEAR);
  cairo_paint(g);
  cairo_restore(g);
}
static void tile(int id, double x, double y, double a) {
  icon(id, x, y, a);
  for (int j = -1; j <= 1; j++)
    txt(x + j * .6, y + a / 2 + 20, 15, 600, 0x151332, C, 140, app_title(id));
  txt(x, y + a / 2 + 19, 15, 600, WHITE, C, 140, app_title(id));
  hit(id, x - a * .74, y - a / 2 - 8, a * 1.48, a + 40);
}
