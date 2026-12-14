#pragma once
#include <glib.h>
#include <stdio.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define VELA_CODE_MAX 262144
#define VELA_TILE 80
#define VELA_PROJECTS "/home/mini/Projects"
#define VELA_APPS "VelaApps"
typedef struct {
  char magic[8], title[64];
  uint32_t pixels[VELA_TILE * VELA_TILE];
} VelaTile;
static bool vela_id(const char *s) {
  if (!s || !*s || !g_ascii_islower(*s) || strlen(s) > 32)
    return false;
  for (; *s; s++)
    if (!g_ascii_islower(*s) && !g_ascii_isdigit(*s) && *s != '-')
      return false;
  return true;
}
static bool vela_title(const char *s) {
  if (!*s || !memchr(s, 0, 64) || !g_utf8_validate(s, -1, NULL) ||
      g_utf8_strlen(s, -1) > 24)
    return false;
  for (; *s; s = g_utf8_next_char(s))
    if (!g_unichar_isprint(g_utf8_get_char(s)))
      return false;
  return true;
}
// The desktop reads only a fixed-size header and raw pixels. Never follow
// user-created links or ask an image decoder to parse a project file as root.
static int vela_read(int dir, const char *id, VelaTile *header, char *code) {
  if (dir < 0 || !vela_id(id))
    return -1;
  char file[40];
  snprintf(file, sizeof file, "%s.vela", id);
  int fd = openat(dir, file, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0)
    return -1;
  struct stat st;
  int len = -1;
  if (!fstat(fd, &st) && S_ISREG(st.st_mode) &&
      st.st_size > (off_t)sizeof *header &&
      st.st_size <= (off_t)(sizeof *header + VELA_CODE_MAX) &&
      read(fd, header, sizeof *header) == sizeof *header &&
      !memcmp(header->magic, "VELA01\0", 8) && vela_title(header->title)) {
    len = st.st_size - sizeof *header;
    if (code && read(fd, code, len) != len)
      len = -1;
  }
  close(fd);
  return len;
}

// Optional alternate artwork. A fixed-size sidecar leaves VELA01 packages
// usable by older shells. It must correspond to the installed light tile.
typedef struct {
  uint32_t light[VELA_TILE * VELA_TILE], dark[VELA_TILE * VELA_TILE];
} VelaArtwork;
static inline bool vela_read_dark(int dir, const char *id, VelaTile *header) {
  if (dir < 0 || !vela_id(id))
    return false;
  char name[48];
  snprintf(name, sizeof name, "%s.night", id);
  int fd = openat(dir, name, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0)
    return false;
  struct stat st;
  VelaArtwork *art = g_new(VelaArtwork, 1);
  bool ok = !fstat(fd, &st) && S_ISREG(st.st_mode) &&
            st.st_size == sizeof *art &&
            read(fd, art, sizeof *art) == sizeof *art &&
            !memcmp(art->light, header->pixels, sizeof art->light);
  close(fd);
  if (ok)
    memcpy(header->pixels, art->dark, sizeof art->dark);
  g_free(art);
  return ok;
}
