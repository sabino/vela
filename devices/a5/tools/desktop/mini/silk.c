// Host-side wallpaper generator. The client maps native XRGB directly.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
typedef struct {
  double r, g, b;
} Color;
static Color rgb(unsigned c) {
  return (Color){c >> 16, (c >> 8) & 255, c & 255};
}
static double sat(double v) { return fmin(1, fmax(0, v)); }
static Color mix(Color a, Color b, double t) {
  t = sat(t);
  return (Color){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t};
}
static double glow(double x) { return exp(-x * x); }
static Color fold(Color now, double d, unsigned near, unsigned far,
                  double light, double tint) {
  if (d < 0)
    return mix(now, rgb(0x100938), .34 * exp(18 * d));
  Color glass = mix(rgb(near), rgb(far), 1 - exp(-d * 6));
  glass = mix(glass, rgb(0xfbe5ff),
              light * (.30 * glow(d * 14) + .13 * glow((d - .013) * 69)));
  glass = mix(glass, rgb(0xfffbfc), .87 * glow(d * 515));
  return mix(now, glass, tint);
}
int main(void) {
  for (int j = 0; j < 1024; j++)
    for (int i = 0; i < 1024; i++) {
      double x = (i - 512) / 1024., y = (j - 512) / 1024.;
      double a = sin(4.6 * x + .8), b = cos(5 * x + 1);
      Color c = mix(rgb(0x130f4d), rgb(0x1f62d9), .4 + a * .34 + y * .7);
      c = mix(c, rgb(0x81dcff), .83 * glow((y + .17 + x * .39) * 5));
      c = fold(c, y + .24 + .18 * a, 0x6ebeff, 0x2820cc, .65 - .34 * x, .8);
      c = fold(c, y + .06 + .21 * a - .055 * b, 0x8970ff, 0x302ba1, .82, .82);
      c = fold(c, y + .017 + .185 * a - .08 * b, 0xee9afd, 0x831c9f, .68, .88);
      c = fold(c, y - .039 + .178 * a - .10 * b, 0xff3962, 0xd32a73, .75, .94);
      c = fold(c, y - .088 + .184 * a - .133 * b, 0xff8c4c, 0xe24c62, .9, .94);
      c = fold(c, y - .121 + .18 * a - .16 * b, 0x7242ff, 0x221c89, .95, .98);
      c = fold(c, y - .212 + .2 * a - .16 * b, 0x6a8bfd, 0x210947, .58, 1);
      c = mix(c, rgb(0x45cbfe),
              .58 * glow((x + .4) * 3.4) * glow((y - .2) * 4.1));
      c = mix(c, rgb(0x1b144c), .04 + .28 * sat((y - .11) * 3.2));
      uint32_t pix = (int)c.r << 16 | (int)c.g << 8 | (int)c.b;
      if (fwrite(&pix, 4, 1, stdout) != 1)
        return 1;
    }
  return fflush(stdout) != 0;
}
