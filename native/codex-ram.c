// SPDX-License-Identifier: GPL-2.0-only
// Avoid a create/chmod/remove cycle on flash every time the ARM CLI prepares
// its transient helper aliases. No profile, registry, history or account
// files move. Mount only on an existing empty directory under the right uid.
#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/magic.h>
#include <pwd.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

static int open_dir(int parent, const char *name, uid_t uid) {
  int dir =
      openat(parent, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  struct stat st;
  if (dir >= 0 && !fstat(dir, &st) && S_ISDIR(st.st_mode) && st.st_uid == uid &&
      !(st.st_mode & 0022))
    return dir;
  if (dir >= 0)
    close(dir);
  return -1;
}
static bool empty(int dir) {
  int copy = openat(dir, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (copy < 0)
    return false;
  DIR *d = fdopendir(copy);
  if (!d) {
    close(copy);
    return false;
  }
  errno = 0;
  struct dirent *entry;
  while ((entry = readdir(d))) {
    if (strcmp(entry->d_name, ".") && strcmp(entry->d_name, "..")) {
      closedir(d);
      return false;
    }
  }
  bool ok = errno == 0;
  closedir(d);
  return ok;
}
#ifdef VELA_RUNTIME_TEST
#include <assert.h>
int main(void) {
  uid_t uid = geteuid();
  assert(!mkdir("aliases", 0700));
  int fd = open_dir(AT_FDCWD, "aliases", uid);
  assert(fd >= 0 && empty(fd));
  assert(!symlink("aliases", "link"));
  assert(open_dir(AT_FDCWD, "link", uid) < 0);
  assert(open_dir(AT_FDCWD, "aliases", uid + 1) < 0);
  assert(!fchmod(fd, 0770));
  assert(open_dir(AT_FDCWD, "aliases", uid) < 0);
  assert(!fchmod(fd, 0700));
  assert(!mkdirat(fd, "active", 0700));
  assert(!empty(fd));
  close(fd);
  puts("PASS only empty, private, correctly owned real directories are "
       "eligible");
}
#else
int main(void) {
  if (getuid() != 0 || geteuid() != 0)
    return 2;
  const struct passwd *user = getpwnam("codexmini");
  if (!user || !user->pw_uid || !user->pw_gid ||
      strcmp(user->pw_dir, "/home/mini"))
    return 2;
  const uid_t uid = user->pw_uid;
  const gid_t gid = user->pw_gid;
  int dir = open_dir(AT_FDCWD, "/home", 0);
  if (dir < 0)
    return 2;
  const char *dirs[] = {"mini", ".codex", "tmp", "arg0-linux"};
  for (unsigned i = 0; i < sizeof dirs / sizeof *dirs; i++) {
    int next = open_dir(dir, dirs[i], uid);
    close(dir);
    if (next < 0)
      return 2;
    dir = next;
  }
  struct statfs fs;
  struct stat st;
  if (fstatfs(dir, &fs) || fstat(dir, &st) || (st.st_mode & 0777) != 0700)
    return 2;
  if ((unsigned long)fs.f_type == TMPFS_MAGIC)
    return 0;
  if ((unsigned long)fs.f_type != EXT4_SUPER_MAGIC || !empty(dir) ||
      fchdir(dir))
    return 2;
  // Use the pinned cwd, never a path resolved again through the user's home.
  char opts[112];
  snprintf(opts, sizeof opts, "mode=0700,uid=%u,gid=%u,size=256k,nr_inodes=192",
           (unsigned)uid, (unsigned)gid);
  int rc = mount("vela-cli-aliases", ".", "tmpfs",
                 MS_NOSUID | MS_NODEV | MS_NOEXEC | MS_NOATIME, opts);
  close(dir);
  return rc ? 1 : 0;
}
#endif
