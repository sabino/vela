// Build-time artwork. A small number of elliptical lenses catch highlights
// and refract the blue, amber or teal gradient behind them.
#ifdef FAST_PHOTOS
struct rgb {
  double r, g, b;
};
static struct rgb rgb_lerp(struct rgb a, Color c, double t) {
  double s = CLAMP(t, 0., 1.);
  return (struct rgb){a.r + (((c >> 16) & 255) - a.r) * s,
                      a.g + (((c >> 8) & 255) - a.g) * s,
                      a.b + ((c & 255) - a.b) * s};
}
static double bell(double x) { return exp(-x * x); }
static uint32_t wall_pixel(double x, double y, const Color *p, bool night) {
  double u = x * .82 + y * .58, v = y * .82 - x * .58;
  struct rgb c = rgb_lerp((struct rgb){0}, p[0], 1);
  c = rgb_lerp(c, p[1], .16 + .84 * bell((v + .13) * 2.5));
  c = rgb_lerp(c, p[2],
               (.72 - .24 * y) * bell((u - .06) * 2) * bell((v - .05) * 3.7));
  c = rgb_lerp(c, p[3], .72 * bell((x - .42) * 1.8) * bell((y + .31) * 2.35));
  for (int i = 0; i < 4; i++) {
    double edge = .056 + i * .122 + .27 * sin((u + .1) * 4.0 - i * .16) -
                  .12 * u + .04 * i * u;
    double d = v - edge;
    if (d < 0) {
      c = rgb_lerp(c, p[5], .32 * exp(25 * d));
      c = rgb_lerp(c, p[4], .64 * exp(126 * d));
      c = rgb_lerp(c, WHITE, (night ? .22 : .42) * bell(590 * d));
      continue;
    }
    double phase = sin(i * 1.53 + u * 5 + .5) * .5 + .5;
    c = rgb_lerp(c, p[(int[]){3, 1, 5, 3}[i]], .63 + .23 * phase);
    c = rgb_lerp(c, p[i == 2 ? 4 : 2], (.1 + .69 * phase) * exp(-d * 14));
    c = rgb_lerp(c, p[0], .53 * (1. - exp(-d * 18.)));
    c = rgb_lerp(c, p[4], .48 * (1. - phase) * bell((d - .027) * 34));
    c = rgb_lerp(c, p[2], .62 * bell((d - .004) * 119));
    c = rgb_lerp(c, WHITE, (night ? .52 : .93) * bell(d * 540));
  }
  c = rgb_lerp(c, p[4], .28 * bell((x - .36) * 3.5) * bell((y - .33) * 4.));
  c = rgb_lerp(c, 0x030824,
               .25 * bell((y - .57) * 5) + .22 * bell((y + .51) * 9));
  return (uint32_t)c.r << 16 | (uint32_t)c.g << 8 | (uint32_t)c.b;
}
static void make_walls(void) {
  const Color palette[6][6] = {
      {0x022074, 0x1164e2, 0x77ecff, 0x583def, 0xf8a0fb, 0x18096d},
      {0x4c1749, 0xf02c40, 0xffc44d, 0xbf213a, 0xffb0a5, 0x501052},
      {0x04293e, 0x047e96, 0x6dfdca, 0x076bae, 0x91c1ff, 0x052a66},
      {0x010526, 0x003684, 0x298eff, 0x3408af, 0x9366ff, 0x01011d},
      {0x120427, 0x781033, 0xff773e, 0xa01e45, 0xfd4b95, 0x160628},
      {0x021825, 0x014458, 0x0acfb5, 0x023b76, 0x44a8ef, 0x061131}};
  for (int theme = 0; theme < 6; theme++) {
    cairo_surface_t *img =
        cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1024, 1024);
    uint32_t *px = (uint32_t *)cairo_image_surface_get_data(img);
    for (int y = 0; y < 1024; y++)
      for (int x = 0; x < 1024; x++)
        px[1024 * y + x] = wall_pixel((x - 512.) / 1024., (y - 512.) / 1024.,
                                      palette[theme], theme >= 3);
    cairo_surface_mark_dirty(img);
    char *output = NULL;
    gsize bytes = 0;
    if (!encode_photo(img, &output, &bytes, "96") ||
        !g_file_set_contents(fmt("%s/wall-%d.jpg", artdir(), theme), output,
                             bytes, NULL))
      exit(1);
    g_free(output);
    cairo_surface_destroy(img);
  }
}
#else
static void make_walls(void) {}
#endif
