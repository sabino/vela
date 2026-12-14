#include "../../../../../sdk/touch/package.h"
#include <dirent.h>
enum { MY_APPS = 1200, PREV_APPS, NEXT_APPS, LOCAL_APP };
static int shelf_page;
static char on_shelf[12][33];
static int app_dir(void) {
  const char *path = offline ? getenv("VELA_DEMO_PROJECTS") : VELA_PROJECTS;
  if (!path)
    return -1;
  int dir = open(path, O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (dir < 0)
    return -1;
  int fd =
      openat(dir, VELA_APPS, O_DIRECTORY | O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  close(dir);
  return fd;
}
static bool project_registered(const char *id);
static bool local_installed(const char *id) {
  if (!project_registered(id))
    return false;
  int fd = app_dir();
  if (fd < 0)
    return false;
  VelaTile *t = g_new(VelaTile, 1);
  bool valid = vela_read(fd, id, t, NULL) > 0;
  g_free(t);
  close(fd);
  return valid;
}
static int sort_ids(const void *a, const void *b) { return strcmp(a, b); }
static void shelf(void) {
  header("My apps", BG, INK);
  button(LIBRARY, W - 153, 15, 133, 48, WHITE, BLUE, "App Library");
  int fd = app_dir();
  DIR *d = fd < 0 ? NULL : fdopendir(fd);
  char apps[256][33];
  int count = 0;
  VelaTile *tile = g_new(VelaTile, 1);
  if (d) {
    struct dirent *e;
    while (count < COUNT(apps) && (e = readdir(d))) {
      size_t n = strlen(e->d_name);
      if (n < 6 || n > 37 || !g_str_has_suffix(e->d_name, ".vela"))
        continue;
      g_strlcpy(apps[count], e->d_name, n - 4);
      if (project_registered(apps[count]) &&
          vela_read(fd, apps[count], tile, NULL) > 0)
        count++;
    }
  }
  memset(on_shelf, 0, sizeof on_shelf);
  qsort(apps, count, sizeof apps[0], sort_ids);
  shelf_page = CLAMP(shelf_page, 0, MAX(0, (count - 1) / 12));
  if (!count) {
    txt(W / 2, H / 2 - 90, 30, 680, INK, C, W - 80, "Build your first app");
    txt(W / 2, H / 2 - 37, 18, 480, MUTED, C, W - 80,
        "Ask Codex to create and install an app for this iPad.");
    button(CODEX, W / 2 - 118, H / 2 + 18, 236, 56, BLUE, WHITE, "Open Codex");
  } else {
    int cols = H > W ? 3 : 4;
    for (int i = 0; i < 12 && i + 12 * shelf_page < count; i++) {
      const char *id = apps[i + 12 * shelf_page];
      if (vela_read(fd, id, tile, NULL) <= 0)
        continue;
      g_strlcpy(on_shelf[i], id, sizeof on_shelf[i]);
      if (icon_dark())
        vela_read_dark(fd, id, tile);
      double x = 42 + (i % cols + .5) * (W - 84.) / cols,
             y = 92 + (i / cols + .5) * (H - 194.) / (12 / cols) - 16;
      cairo_surface_t *image = cairo_image_surface_create_for_data(
          (unsigned char *)tile->pixels, CAIRO_FORMAT_RGB24, 80, 80, 320);
      cairo_save(g);
      path(x - 40, y - 40, 80, 80, 20);
      cairo_clip(g);
      cairo_set_source_surface(g, image, round(x - 40), round(y - 40));
      cairo_paint(g);
      cairo_restore(g);
      cairo_surface_destroy(image);
      txt(x, y + 65, 17, 570, INK, C, (W - 84.) / cols - 18, tile->title);
      hit(LOCAL_APP + i, x - 74, y - 46, 148, 127);
    }
    if (shelf_page)
      button(PREV_APPS, 42, H - 94, 116, 48, WHITE, BLUE, "Previous");
    if ((shelf_page + 1) * 12 < count)
      button(NEXT_APPS, W - 158, H - 94, 116, 48, WHITE, BLUE, "Next");
    button(CODEX, W / 2 - 109, H - 94, 218, 48, BLUE, WHITE,
           "Create with Codex");
  }
  if (d)
    closedir(d);
  else if (fd >= 0)
    close(fd);
  g_free(tile);
}
