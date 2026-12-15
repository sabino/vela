// SPDX-License-Identifier: GPL-2.0-only
// Included by the device-specific Cascadia helper. Only two locally verified
// images, identified at build time, can trade places. No input paths, shell
// commands, partition writes, firmware downloads or new services.
#pragma once
#include <errno.h>
#include <sys/file.h>

#if defined(PROFILE_FIXTURE)
#if defined(__APPLE__)
#error "The fixture is only for the host test"
#endif
#include <openssl/sha.h>
#define CC_SHA256_CTX SHA256_CTX
#define CC_SHA256_Init SHA256_Init
#define CC_SHA256_Update SHA256_Update
#define CC_SHA256_Final SHA256_Final
#define PROFILE_OWNER getuid()
#else
#define PROFILE_OWNER 0
#endif

struct kernel_digest {
  long length;
  const char *sha256, *sha1;
};
#ifndef PROFILE_FIXTURE
#include "device-pair.h"
#endif
static const char *const slots[] = {KC, KC_PREV, KC ".vela-moving"};
enum { SLOT_INVALID = -2, SLOT_EMPTY = -1, ORIGINAL = 0, ACCELERATED = 1 };

static int profile_lock(void) {
  int fd = open(DIR_ "/vela.lock", O_CREAT | O_RDWR | O_NOFOLLOW | O_CLOEXEC, 0600);
  struct stat st;
  if (fd < 0)
    return -1;
  if (fstat(fd, &st) || st.st_uid != PROFILE_OWNER || !S_ISREG(st.st_mode) ||
      (st.st_mode & 077) || st.st_nlink != 1 || flock(fd, LOCK_EX)) {
    close(fd);
    return -1;
  }
  return fd;
}

static int image_slot(int index, int verify) {
  struct stat st;
  int fd = open(slots[index], O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0)
    return errno == ENOENT ? SLOT_EMPTY : SLOT_INVALID;
  int id = SLOT_INVALID;
  if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != PROFILE_OWNER ||
      st.st_nlink != 1 || (st.st_mode & 022))
    goto out;
  if (st.st_size == kernels[0].length) id = ORIGINAL;
  if (st.st_size == kernels[1].length) id = ACCELERATED;
  if (id >= 0 && verify) {
    static unsigned char data[128 * 1024];
    CC_SHA256_CTX ctx;
    unsigned char bytes[32];
    char hex[65];
    ssize_t len;
    CC_SHA256_Init(&ctx);
    while ((len = read(fd, data, sizeof data)) > 0)
      CC_SHA256_Update(&ctx, data, (unsigned)len);
    memset(data, 0, sizeof data);
    CC_SHA256_Final(bytes, &ctx);
    for (int i = 0; i < 32; ++i)
      snprintf(hex + i * 2, 3, "%02x", bytes[i]);
    if (len < 0 || strcmp(hex, kernels[id].sha256))
      id = SLOT_INVALID;
  }
out:
  close(fd);
  return id;
}
static int profile_layout(int where[3], int deep) {
  int seen[3] = {0};
  for (int i = 0; i < 3; i++) {
    int id = image_slot(i, deep);
    if (id < SLOT_EMPTY || seen[id + 1]++)
      return 0;
    where[i] = id;
  }
  return 1;
}
static const char *profile_name(int id) {
  return id == ACCELERATED ? "vela" : id == ORIGINAL ? "original" : "unknown";
}

// The existing helper's status and boot operations check the five-file
// manifest. Also require all four unchanged entries on every selection.
static int profile_manifest(void) {
  const char *const required[] = {KC, "/ramdisk", "/devicetree", KLOADER, IBEC};
  if (nfiles != 5) return 0;
  for (int j = 0; j < 5; ++j) {
    int found = 0;
    for (int i = 0; i < nfiles; ++i) {
      if (strcmp(files[i].path, required[j])) continue;
      if (j && !files[i].ok) return 0;
      if (!j && strcmp(files[i].want, kernels[0].sha1) &&
          strcmp(files[i].want, kernels[1].sha1)) return 0;
      found++;
    }
    if (found != 1) return 0;
  }
  return 1;
}

static int active_profile(void) {
  int id = image_slot(0, 0);
  if (id < 0) return SLOT_INVALID;
  for (int i = 0; i < nfiles; i++)
    if (!strcmp(files[i].path, KC) && !strcmp(files[i].have, kernels[id].sha1))
      return id;
  return SLOT_INVALID;
}

// Never replace an occupied slot. After any single interrupted rename two
// complete images remain, with exactly one empty slot. The next explicit
// selection can finish in either direction after rechecking both hashes.
static int profile_move(int where[3], int a, int b) {
  struct stat st;
  if (where[a] < 0 || where[b] != SLOT_EMPTY || !lstat(slots[b], &st) ||
      errno != ENOENT || rename(slots[a], slots[b])) return -1;
  where[b] = where[a];
  where[a] = SLOT_EMPTY;
#ifdef PROFILE_FIXTURE
  if (interrupt_move()) return -1;
#else
  sync();
#endif
  return 0;
}
static int store_profile(int selected) {
  char staging[] = MANIFEST ".vela-XXXXXX";
  int fd = mkstemp(staging);
  if (fd < 0) return -1;
  struct stat st;
  int failed = fstat(fd, &st) || !S_ISREG(st.st_mode) ||
               st.st_uid != PROFILE_OWNER || st.st_nlink != 1 ||
               fchmod(fd, 0644);
  for (int i = 0; !failed && i < nfiles; ++i) {
    char line[192];
    const char *sum = !strcmp(files[i].path, KC) ? kernels[selected].sha1 : files[i].want;
    int len = snprintf(line, sizeof line, "%s %s\n", sum, files[i].path);
    failed = len <= 0 || len >= (int)sizeof line || write(fd, line, len) != len;
  }
  if (!failed) failed = fsync(fd);
  if (close(fd)) failed = 1;
  if (failed || rename(staging, MANIFEST)) {
    unlink(staging);
    return -1;
  }
#ifndef PROFILE_FIXTURE
  sync();
#endif
  return 0;
}
static int select_local_profile(int selected) {
  int where[3];
  if (!profile_manifest() || !profile_layout(where, 1)) return 1;
  if (selected < 0)
    return where[2] != SLOT_EMPTY || !file_ok(KC) || active_profile() != where[0];
  if (selected > 1) return 1;
  if (where[0] == selected && where[2] == SLOT_EMPTY && file_ok(KC)) return 0;
  if (where[0] != selected) {
    int target = where[1] == selected ? 1 : 2;
    if (where[0] >= 0 && profile_move(where, 0, 3 - target)) return 1;
    if (profile_move(where, target, 0)) return 1;
  }
  if (where[1] == SLOT_EMPTY && profile_move(where, 2, 1)) return 1;
  if (where[0] != selected || where[1] != 1 - selected ||
      where[2] != SLOT_EMPTY || image_slot(0, 0) != selected) return 1;
  return store_profile(selected) ? 1 : 0;
}
