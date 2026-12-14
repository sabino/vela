#include "../../../../../sdk/touch/package.h"
#include <dirent.h>
enum { MY_APPS = 1200 };
static int shelf_page;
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
