// Vela dictation, following the Codex 0.106 voice client request formats.
// Private input and output pipes. Neither audio nor credentials enter argv or
// logs.
#define _GNU_SOURCE
#include <curl/curl.h>
#include <json-c/json.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>
static unsigned char audio[270000];
struct reply {
  char data[32769];
  size_t len;
};
static size_t receive(void *data, size_t size, size_t n, void *arg) {
  struct reply *r = arg;
  if (!size || n > (sizeof(r->data) - 1 - r->len) / size)
    return 0;
  memcpy(r->data + r->len, data, n * size);
  r->len += n * size;
  return size * n;
}
static const char *value(json_object *obj, const char *k) {
  json_object *v = obj ? json_object_object_get(obj, k) : NULL;
  if (!v || !json_object_is_type(v, json_type_string))
    return NULL;
  const char *s = json_object_get_string(v);
  return *s && !strpbrk(s, "\r\n") ? s : NULL;
}
static int decode(const char *data) {
  json_object *r = json_tokener_parse(data),
              *t = r ? json_object_object_get(r, "text") : NULL;
  int rc = 1;
  if (t && json_object_is_type(t, json_type_string) &&
      json_object_get_string_len(t) > 0 &&
      json_object_get_string_len(t) <= 4096) {
    json_object *result = json_object_new_object();
    json_object_object_add(result, "text", json_object_get(t));
    puts(json_object_to_json_string_ext(result, JSON_C_TO_STRING_PLAIN));
    json_object_put(result);
    rc = 0;
  }
  if (r)
    json_object_put(r);
  return rc;
}
int main(void) {
  setrlimit(RLIMIT_CORE, &(struct rlimit){0, 0});
  size_t n = fread(audio, 1, sizeof audio, stdin);
  if (!getuid() || n < 1024 || n >= sizeof audio || memcmp(audio, "RIFF", 4) ||
      memcmp(audio + 8, "WAVE", 4))
    return 1;
  json_object *auth = json_object_from_file("/home/mini/.codex/auth.json");
  if (!auth)
    return 2;
  json_object *tokens = json_object_object_get(auth, "tokens");
  const char *access = value(tokens, "access_token");
  const char *account = value(tokens, "account_id");
  const char *key = access ? access : value(auth, "OPENAI_API_KEY");
  if (!key)
    return 2;
  CURL *client = curl_easy_init();
  if (!client)
    return 3;
  struct curl_slist *headers = NULL;
  if (access && account) {
    char h[256];
    if (snprintf(h, sizeof h, "ChatGPT-Account-Id: %s", account) >=
        (int)sizeof h)
      return 2;
    headers = curl_slist_append(NULL, h);
  }
  struct reply out = {0};
  curl_mime *form = curl_mime_init(client);
  curl_mimepart *part = curl_mime_addpart(form);
  curl_mime_name(part, "file");
  curl_mime_filename(part, "audio.wav");
  curl_mime_type(part, "audio/wav");
  curl_mime_data(part, (char *)audio, n);
  if (!access) {
    part = curl_mime_addpart(form);
    curl_mime_name(part, "model");
    curl_mime_data(part, "gpt-4o-transcribe", CURL_ZERO_TERMINATED);
  }
  curl_easy_setopt(client, CURLOPT_URL,
                   access ? "https://chatgpt.com/backend-api/transcribe"
                          : "https://api.openai.com/v1/audio/transcriptions");
  curl_easy_setopt(client, CURLOPT_HTTPAUTH, (long)CURLAUTH_BEARER);
  curl_easy_setopt(client, CURLOPT_XOAUTH2_BEARER, key);
  curl_easy_setopt(client, CURLOPT_HTTPHEADER, headers);
  curl_easy_setopt(client, CURLOPT_TIMEOUT, 45L);
  curl_easy_setopt(client, CURLOPT_USERAGENT,
                   "codex_cli_rs/0.106.0 (Linux ARMv7; Vela)");
  curl_easy_setopt(client, CURLOPT_MIMEPOST, form);
  curl_easy_setopt(client, CURLOPT_WRITEFUNCTION, receive);
  curl_easy_setopt(client, CURLOPT_WRITEDATA, &out);
  curl_easy_setopt(client, CURLOPT_FAILONERROR, 1L);
  int rc = curl_easy_perform(client) == CURLE_OK ? decode(out.data) : 4;
  curl_mime_free(form);
  curl_slist_free_all(headers);
  curl_easy_cleanup(client);
  json_object_put(auth);
  return rc;
}
