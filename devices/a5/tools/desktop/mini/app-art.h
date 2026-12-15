static void icon_vector(int, double, double, double);
// Application artwork comes from the device's installed packages. The Lua
// runner has already rendered personal icons under the project account.
static bool system_art(const char *base, double side) {
  const char *root = catalog_root();
  if (!root || !base || !*base || strstr(base, "..") || strchr(base, '\\'))
    return false;
  bool file = *base == '/';
  if (file && !g_str_has_prefix(base, "/usr/share/") &&
      !g_str_has_prefix(base, "/usr/local/share/") &&
      !g_str_has_prefix(base, "/opt/cascadia-catacomb/share/"))
    return false;
  if (!file && strchr(base, '/'))
    return false;
  const char *patterns[] = {
      "%s/usr/share/icons/hicolor/128x128/apps/%s.png",
      "%s/usr/share/icons/hicolor/96x96/apps/%s.png",
      "%s/usr/share/icons/hicolor/256x256/apps/%s.png",
      "%s/usr/share/icons/hicolor/64x64/apps/%s.png",
      "%s/usr/share/icons/hicolor/48x48/apps/%s.png",
      "%s/usr/local/share/icons/hicolor/128x128/apps/%s.png",
      "%s/usr/share/pixmaps/%s.png",
      "%s/usr/local/share/pixmaps/%s.png",
      "%s/usr/share/icons/hicolor/scalable/apps/%s.svg",
      "%s/usr/local/share/icons/hicolor/scalable/apps/%s.svg",
      "%s/usr/share/icons/Adwaita/scalable/apps/%s.svg"};
  char path[PATH_MAX];
  for (int i = 0; i < (file ? 1 : COUNT(patterns)); i++) {
    snprintf(path, sizeof path, file ? "%s%s" : patterns[i], root, base);
    struct stat st;
    if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size > 2048 * 1024 ||
        (!offline && (st.st_uid != 0 || (st.st_mode & 0022))))
      continue;
    if (g_str_has_suffix(path, ".png")) {
      unsigned char info[24];
      int fd = open(path, O_RDONLY | O_CLOEXEC);
      if (fd < 0)
        continue;
      bool ok = read(fd, info, sizeof info) == sizeof info;
      close(fd);
      if (!ok || info[16] || info[17] || info[20] || info[21] || info[18] > 7 ||
          info[22] > 7)
        continue;
      cairo_surface_t *img = cairo_image_surface_create_from_png(path);
      int w = cairo_image_surface_get_width(img),
          h = cairo_image_surface_get_height(img);
      if (!cairo_surface_status(img) && w && h) {
        cairo_save(g);
        cairo_scale(g, side / MAX(w, h), side / MAX(w, h));
        cairo_set_source_surface(g, img, -w * .5, -h * .5);
        cairo_pattern_set_filter(cairo_get_source(g), CAIRO_FILTER_BEST);
        cairo_paint(g);
        cairo_restore(g);
        cairo_surface_destroy(img);
        return true;
      }
      cairo_surface_destroy(img);
    } else if (g_str_has_suffix(path, ".svg")) {
      // librsvg is optional on minimal installations.
      static void *rsvg;
      if (!rsvg)
        rsvg = dlopen("librsvg-2.so.2", RTLD_NOW | RTLD_LOCAL);
      if (!rsvg)
        continue;
      void *(*open_svg)(const char *, GError **) =
          dlsym(rsvg, "rsvg_handle_new_from_file");
      gboolean (*paint_svg)(void *, cairo_t *, const double *, GError **) =
          dlsym(rsvg, "rsvg_handle_render_document");
      if (!open_svg || !paint_svg)
        continue;
      void *handle = open_svg(path, NULL);
      if (handle) {
        double bounds[4] = {-side / 2, -side / 2, side, side};
        cairo_save(g);
        bool ok = paint_svg(handle, g, bounds, NULL);
        cairo_restore(g);
        g_object_unref(handle);
        if (ok)
          return true;
      }
    }
  }
  return false;
}
static Color mix_color(Color a, Color b, double t) {
  Color c = 0;
  for (int i = 0; i < 24; i += 8) {
    int x = (a >> i) & 255, y = (b >> i) & 255;
    c |= (Color)CLAMP((int)(x + (y - x) * t + .5), 0, 255) << i;
  }
  return c;
}
static void entry_icon(int id, bool night) {
  const struct entry *e = &catalog[id - EXTERNAL];
  cairo_save(g);
  path(-40, -40, 80, 80, 19);
  cairo_clip(g);
  Color accents[] = {0x148df7, 0x5250ce, 0x00a389,
                     0xe84f78, 0xd86722, 0x7d5af1};
  Color tint = accents[g_str_hash(e->key) % COUNT(accents)];
  bool tux = !strcmp(e->art, "supertux2");
  grad(-40, -40, 80, 80, 0,
       night ? 0x3a3b40
       : tux ? 0xbbe8ff
             : WHITE,
       night ? 0x0d0e12
       : tux ? 0x45acff
             : 0xe4e9f4);
  bool painted = false;
  if (e->project) {
    int dir = app_dir();
    VelaTile *t = g_new(VelaTile, 1);
    if (vela_read(dir, e->key + 3, t, NULL) > 0) {
      bool custom = night && vela_read_dark(dir, e->key + 3, t);
      cairo_surface_t *image = cairo_image_surface_create_for_data(
          (unsigned char *)t->pixels, CAIRO_FORMAT_RGB24, 80, 80, 320);
      cairo_set_source_surface(g, image, -40, -40);
      cairo_paint(g);
      cairo_set_source_rgb(g, 0, 0, 0);
      cairo_surface_destroy(image);
      if (night && !custom)
        box(-40, -40, 80, 80, 0, 0x080817, .24);
      painted = true;
    }
    if (dir >= 0)
      close(dir);
    g_free(t);
  } else if (!strcmp(e->key, "desktop/vela-lite.desktop")) {
    grad(-40, -40, 80, 80, 19, night ? 0x163638 : 0x33d2b2,
         night ? 0x091418 : 0x006f88);
    Color paper = night ? 0x65e9d4 : WHITE;
    ring(0, 0, 26, 3.1, 1, paper, .65);
    cairo_move_to(g, -26, 4);
    cairo_line_to(g, 24, -23);
    cairo_line_to(g, 6, 27);
    cairo_line_to(g, -4, 8);
    cairo_line_to(g, 13, -12);
    cairo_line_to(g, -9, 4);
    cairo_close_path(g);
    src(paper, 1);
    cairo_fill(g);
    painted = true;
  } else if (!strcmp(e->key, "desktop/catacomb.desktop")) {
    // This launcher ships a symbolic menu glyph. Draw a desktop switcher
    // locally instead of loading an SVG renderer just for this shortcut.
    grad(-40, -40, 80, 80, 18, night ? 0x343439 : 0x6b6cdb,
         night ? 0x101018 : 0x232954);
    for (int j = 0; j < 3; j++) {
      int x = -27 + j * 5, y = -26 + j * 9;
      box(x, y, 45, 33, 7, j == 0 ? 0x7ff0fc : j == 1 ? 0xa8adff : WHITE, 1);
      if (j == 2) {
        box(x + 4, y + 5, 37, 24, 4, 0x404caa, 1);
        line(x + 14, y + 7, x + 14, y + 27, 2, WHITE, 1);
      }
    }
    painted = true;
  } else if (!strcmp(e->key, "desktop/screenpad-editor.desktop")) {
    Color body = night ? 0xbec5cc : 0x384a59;
    box(-28, -16, 56, 29, 12, body, 1);
    for (int j = -1; j <= 1; j += 2)
      line(19 * j, -4, 22 * j, 13, 17, body, 1);
    line(-21, -2, -9, -2, 4.5, night ? 0x151820 : WHITE, 1);
    line(-15, -8, -15, 4, 4.5, night ? 0x151820 : WHITE, 1);
    dot(14, -9, 3.6, 0x208af8, 1);
    dot(21, -2, 3.6, 0xff4a46, 1);
    dot(7, -2, 3.6, 0x20ce6f, 1);
    dot(14, 5, 3.6, 0xffbd1e, 1);
    painted = true;
  } else if (tux && system_art("supertux", 68))
    painted = true;
  else
    painted = system_art(e->art, 67);
  if (!painted) {
    grad(-40, -40, 80, 80, 0, night ? 0x38383d : mix_color(tint, WHITE, .32),
         night ? 0x07070b : tint);
    char *initial = g_utf8_substring(e->title, 0, 1);
    txt(0, -1, 47, 690, night ? mix_color(tint, WHITE, .35) : WHITE, C, 74,
        initial);
    g_free(initial);
  }
  if (e->alternate) {
    box(3, 12, 32, 20, 5, 0x252934, .95);
    for (int i = 0; i < 10; i++)
      dot(9 + i % 5 * 5, 17 + i / 5 * 5, 1.4, WHITE, 1);
    line(13, 27, 25, 27, 2, WHITE, 1);
  }
  cairo_restore(g);
}
