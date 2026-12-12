// All executable modules must match the exact builds pinned with the shell.
// The worker owns the buffer until it publishes download_ready.
#include <curl/curl.h>
static const char *hashes[] = {
#include "hashes.inc"
};
static int download_ready;
static GByteArray *download;
static bool trusted(const char *p, gsize size, int i) {
  if (!p || size < 64 || size > 256 * 1024 || memcmp(p, "\177ELF", 4))
    return false;
  char *sum =
      g_compute_checksum_for_data(G_CHECKSUM_SHA256, (const guchar *)p, size);
  bool ok = sum && !strcmp(sum, hashes[i]);
  g_free(sum);
  return ok;
}
static bool trusted_path(const char *file, int i) {
  gchar *p = NULL;
  gsize n = 0;
  struct stat st;
  bool ok = !stat(file, &st) && S_ISREG(st.st_mode) &&
            st.st_size <= 256 * 1024 &&
            g_file_get_contents(file, &p, &n, NULL) && trusted(p, n, i);
  g_free(p);
  return ok;
}
static size_t collect(void *p, size_t size, size_t n, void *data) {
  GByteArray *buf = data;
  if (size && n > (256 * 1024 - buf->len) / size)
    return 0;
  g_byte_array_append(buf, p, size * n);
  return size * n;
}
static gpointer fetch_package(gpointer arg) {
  int i = GPOINTER_TO_INT(arg);
  char url[240];
  snprintf(url, sizeof url, "https://raw.githubusercontent.com/sabino/vela/main/docs/apps/%s.pkg",
           ids[CONVERT + i]);
  CURL *curl = curl_easy_init();
  if (curl) {
    GByteArray *buf = g_byte_array_new();
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 2L);
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "https");
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 4L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 9L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, buf);
    if (curl_easy_perform(curl) == CURLE_OK &&
        trusted((char *)buf->data, buf->len, i))
      download = buf;
    else
      g_byte_array_free(buf, TRUE);
    curl_easy_cleanup(curl);
  }
  g_atomic_int_set(&download_ready, 1);
  return NULL;
}
static void finish_get(void) {
  int i = transfer;
  char *bytes = NULL;
  gsize n = 0;
  bool online = download != NULL;
  if (online) {
    n = download->len;
    bytes = (char *)g_byte_array_free(download, FALSE);
    download = NULL;
  } else {
    gchar *source = g_strdup_printf("%s/%s.pkg", artdir(), ids[CONVERT + i]);
    g_file_get_contents(source, &bytes, &n, NULL);
    g_free(source);
  }
  bool ok = trusted(bytes, n, i) &&
            !g_mkdir_with_parents(pref("mini-apps"), 0700) &&
            g_file_set_contents_full(
                pref(fmt("mini-apps/%s", ids[CONVERT + i])), bytes, n,
                G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE,
                0700, NULL);
  g_free(bytes);
  if (ok) {
    const char *dst = pref(fmt("mini-apps/%s", ids[CONVERT + i]));
    void *handle = dlopen(dst, RTLD_LOCAL | RTLD_NOW);
    ok = handle && dlsym(handle, "run");
    if (handle)
      dlclose(handle);
    if (!ok)
      unlink(dst);
  }
  transfer = -1;
  g_atomic_int_set(&download_ready, 0);
  prefs();
  message(ok ? (online ? "Verified and installed from Vela Store."
                       : "Installed from the verified local copy.")
             : "Invalid or unavailable app package.");
}
