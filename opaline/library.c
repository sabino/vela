// SPDX-License-Identifier: GPL-3.0-only
// One bounded user file. Only stable video IDs and display labels survive
// an exit. Streaming URLs, search queries and media bytes never go to disk.
#include "library.h"
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
typedef json_object J;
#define FILE_NAME "library-v1.json"
static J *get(J *j, const char *field) {
  J *out = NULL;
  if (j && json_object_is_type(j, json_type_object))
    json_object_object_get_ex(j, field, &out);
  return out;
}
static void read_str(J *j, const char *field, char *s, size_t size) {
  J *f = get(j, field);
  *s = 0;
  if (!f || !json_object_is_type(f, json_type_string))
    return;
  const char *v = json_object_get_string(f);
  if (strlen(v) >= size || !g_utf8_validate(v, -1, NULL))
    return;
  g_strlcpy(s, v, size);
}
#define TEXT(j, d, k) read_str((j), #k, (d)->k, sizeof(d)->k)
static bool item(J *j, OpVideo *v) {
  TEXT(j, v, id);
  TEXT(j, v, title);
  TEXT(j, v, by);
  TEXT(j, v, channel);
  TEXT(j, v, duration);
  TEXT(j, v, detail);
  if (!op_valid_channel(v->channel))
    v->channel[0] = 0;
  return op_valid_id(v->id) && *v->title;
}
#define ADD(j, v, k)                                                           \
  json_object_object_add((j), #k, json_object_new_string((v)->k))
static J *video(const OpVideo *v) {
  J *j = json_object_new_object();
  ADD(j, v, id);
  ADD(j, v, title);
  ADD(j, v, by);
  ADD(j, v, channel);
  ADD(j, v, duration);
  ADD(j, v, detail);
  return j;
}
static void add_num(J *j, const char *k, int64_t value) {
  json_object_object_add(j, k, json_object_new_int64(value));
}
bool op_restore(OpLibrary *l) {
  *l = (OpLibrary){0};
  int fd = open(FILE_NAME, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
  if (fd < 0)
    return errno == ENOENT;
  struct stat st;
  if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_uid != getuid() ||
      st.st_size < 2 || st.st_size > 256 * 1024) {
    close(fd);
    return false;
  }
  char *data = g_malloc((size_t)st.st_size + 1);
  ssize_t got = 0;
  while (got < st.st_size) {
    ssize_t n = read(fd, data + got, st.st_size - got);
    if (n < 0 && errno == EINTR)
      continue;
    if (n <= 0)
      break;
    got += n;
  }
  close(fd);
  data[got] = 0;
  J *j = got == st.st_size ? json_tokener_parse(data) : NULL;
  g_free(data);
  if (!j || json_object_get_int(get(j, "version")) != 1) {
    if (j)
      json_object_put(j);
    return false;
  }
  int q = json_object_get_int(get(j, "quality"));
  l->quality =
      (q == 144 || q == 240 || q == 360 || q == 480 || q == 720 || q == 1080)
          ? q
          : 0;
  l->private_mode = json_object_get_boolean(get(j, "private"));
  l->autoplay = json_object_get_boolean(get(j, "autoplay"));
  l->locked = json_object_get_boolean(get(j, "locked"));
  TEXT(j, l, salt);
  TEXT(j, l, pin_hash);
  if (l->locked && (strlen(l->salt) != 32 || strlen(l->pin_hash) != 64)) {
    json_object_put(j);
    return false;
  }
  l->failures = CLAMP(json_object_get_int(get(j, "failures")), 0, 20);
  l->next_try = json_object_get_int64(get(j, "next_try"));
  const char *names[] = {"saved", "channels", "watched"};
  for (int list = 0; list < 3; list++) {
    J *array = get(j, names[list]);
    if (!array || !json_object_is_type(array, json_type_array))
      continue;
    int max = list == 1 ? OP_FOLLOW : OP_KEEP;
    for (int i = 0; i < max && i < (int)json_object_array_length(array); i++) {
      J *row = json_object_array_get_idx(array, i);
      OpVideo v = {0};
      if (!item(row, &v))
        continue;
      if (list == 0)
        l->saved[l->nsaved++] = v;
      else if (list == 1) {
        if (*v.channel)
          l->channels[l->nchannels++] = v;
      } else {
        int64_t tm = json_object_get_int64(get(row, "ms"));
        l->watched[l->nwatched++] = (OpResume){v, CLAMP(tm, 0, 86400000)};
      }
    }
  }
  json_object_put(j);
  return true;
}
bool op_store(const OpLibrary *l) {
  J *j = json_object_new_object();
  add_num(j, "version", 1);
  add_num(j, "quality", l->quality);
  add_num(j, "private", l->private_mode);
  add_num(j, "autoplay", l->autoplay);
  add_num(j, "locked", l->locked);
  add_num(j, "failures", l->failures);
  add_num(j, "next_try", l->next_try);
  ADD(j, l, salt);
  ADD(j, l, pin_hash);
  J *saved = json_object_new_array(), *follow = json_object_new_array(),
    *history = json_object_new_array();
  for (int i = 0; i < l->nsaved; i++)
    json_object_array_add(saved, video(&l->saved[i]));
  for (int i = 0; i < l->nchannels; i++)
    json_object_array_add(follow, video(&l->channels[i]));
  for (int i = 0; i < l->nwatched; i++) {
    J *v = video(&l->watched[i].video);
    add_num(v, "ms", l->watched[i].position_ms);
    json_object_array_add(history, v);
  }
  json_object_object_add(j, "saved", saved);
  json_object_object_add(j, "channels", follow);
  json_object_object_add(j, "watched", history);
  const char *data = json_object_to_json_string_ext(j, JSON_C_TO_STRING_PLAIN);
  size_t size = strlen(data);
  char name[] = ".saving-XXXXXX";
  int fd = g_mkstemp_full(name, O_WRONLY | O_CLOEXEC, 0600);
  bool ok = false;
  if (fd >= 0) {
    size_t off = 0;
    while (off < size) {
      ssize_t k = write(fd, data + off, size - off);
      if (k < 0 && errno == EINTR)
        continue;
      if (k <= 0)
        break;
      off += k;
    }
    ok = !close(fd) && off == size && size < 256 * 1024 &&
         !rename(name, FILE_NAME);
    if (!ok)
      unlink(name);
  }
  json_object_put(j);
  return ok;
}
static int lookup(const OpVideo *a, int count, const char *key, bool follow) {
  if (!key || !*key)
    return -1;
  for (int i = 0; i < count; i++)
    if (!strcmp(follow ? a[i].channel : a[i].id, key))
      return i;
  return -1;
}
int op_saved(const OpLibrary *l, const char *id) {
  return lookup(l->saved, l->nsaved, id, false);
}
int op_followed(const OpLibrary *l, const char *channel) {
  return lookup(l->channels, l->nchannels, channel, true);
}
static void toggle(OpVideo *list, int *n, int max, OpVideo v, int i) {
  if (i >= 0) {
    --*n;
    memmove(list + i, list + i + 1, (*n - i) * sizeof v);
    return;
  }
  if (*n >= max)
    return;
  memmove(list + 1, list, *n * sizeof v);
  *list = v;
  (*n)++;
}
void op_toggle_saved(OpLibrary *l, const OpVideo *v) {
  if (op_valid_id(v->id))
    toggle(l->saved, &l->nsaved, OP_KEEP, *v, op_saved(l, v->id));
}
void op_toggle_channel(OpLibrary *l, const OpVideo *v) {
  if (op_valid_channel(v->channel))
    toggle(l->channels, &l->nchannels, OP_FOLLOW, *v,
           op_followed(l, v->channel));
}
int64_t op_resume(const OpLibrary *l, const char *id) {
  if (l->private_mode)
    return 0;
  for (int i = 0; i < l->nwatched; i++)
    if (!strcmp(l->watched[i].video.id, id))
      return l->watched[i].position_ms;
  return 0;
}
void op_forget(OpLibrary *l, const char *id) {
  for (int i = 0; i < l->nwatched; i++)
    if (!strcmp(l->watched[i].video.id, id)) {
      --l->nwatched;
      memmove(l->watched + i, l->watched + i + 1,
              (l->nwatched - i) * sizeof *l->watched);
      return;
    }
}
void op_remember(OpLibrary *l, const OpVideo *video, int64_t pos,
                 int64_t duration) {
  if (l->private_mode || !op_valid_id(video->id) || pos < 1000)
    return;
  OpVideo copy = *video;
  op_forget(l, copy.id);
  if (l->nwatched == OP_KEEP)
    --l->nwatched;
  memmove(l->watched + 1, l->watched, l->nwatched * sizeof *l->watched);
  l->nwatched++;
  l->watched[0] = (OpResume){
      copy, pos > 3500 && (!duration || pos < duration - 3500) ? pos : 0};
}
static void hex(char *out, unsigned char *data, size_t n) {
  for (size_t i = 0; i < n; i++)
    snprintf(out + i * 2, 3, "%02x", data[i]);
  OPENSSL_cleanse(data, n);
}
static bool derive(const char *pin, const char *salt, char out[65]) {
  unsigned char hash[32];
  if (strlen(pin) != 6 || strspn(pin, "0123456789") != 6)
    return false;
  if (!PKCS5_PBKDF2_HMAC(pin, 6, (const unsigned char *)salt, 32, 100000,
                         EVP_sha256(), sizeof hash, hash))
    return false;
  hex(out, hash, sizeof hash);
  return true;
}
bool op_set_pin(OpLibrary *l, const char *pin) {
  if (!pin) {
    l->locked = false;
    memset(l->salt, 0, sizeof l->salt);
    memset(l->pin_hash, 0, sizeof l->pin_hash);
  } else {
    unsigned char bytes[16];
    char salt[33];
    if (!RAND_bytes(bytes, sizeof bytes))
      return false;
    hex(salt, bytes, sizeof bytes);
    if (!derive(pin, salt, l->pin_hash))
      return false;
    memcpy(l->salt, salt, sizeof salt);
    l->locked = true;
  }
  l->failures = 0;
  l->next_try = 0;
  return true;
}
bool op_check_pin(OpLibrary *l, const char *pin, time_t now) {
  char hash[65] = {0};
  if (!l->locked || l->next_try > now)
    return false;
  bool ok = derive(pin, l->salt, hash) &&
            !CRYPTO_memcmp(hash, l->pin_hash, sizeof hash);
  OPENSSL_cleanse(hash, sizeof hash);
  if (ok) {
    l->failures = 0;
    l->next_try = 0;
  } else if (++l->failures >= 3)
    l->next_try = now + (5 << MIN(6, l->failures - 3));
  return ok;
}
