// Vela touch apps run as the project user. Keep the desktop, icon renderer,
// installation checks and screenshots entirely out of network requests.
#include <curl/curl.h>
#include <json-c/json.h>
#include <sys/statvfs.h>

#define BODY_MAX 65536
static GtkWidget *app_canvas;
static bool in_tap, net_busy;
static char json_null;
static int new_array(lua_State *L) {
  lua_newtable(L);
  luaL_setmetatable(L, "vela.array");
  return 1;
}

static bool sample_value(const char *file, char *buf, size_t n) {
  int fd = open(file, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0)
    return false;
  ssize_t len = read(fd, buf, n - 1);
  close(fd);
  if (len <= 0)
    return false;
  buf[len] = 0;
  g_strchomp(buf);
  return *buf != 0;
}
static void device_field(lua_State *L, const char *key, lua_Number value) {
  lua_pushnumber(L, value);
  lua_setfield(L, -2, key);
}
static int device_status(lua_State *L) {
  lua_newtable(L);
  lua_pushboolean(L, running);
  lua_setfield(L, -2, "live");
  if (!running)
    return 1;
  char s[96];
  if (sample_value("/sys/class/power_supply/battery/capacity", s, sizeof s))
    device_field(L, "battery", CLAMP(atoi(s), 0, 100));
  if (sample_value("/sys/class/power_supply/battery/status", s, sizeof s)) {
    lua_pushstring(L, s);
    lua_setfield(L, -2, "power");
  }
  if (sample_value("/sys/class/backlight/apple-pmu-wled/max_brightness", s,
                   sizeof s)) {
    int max = atoi(s);
    if (max > 0 &&
        sample_value("/sys/class/backlight/apple-pmu-wled/brightness", s,
                     sizeof s))
      device_field(L, "brightness", CLAMP((100. * atoi(s)) / max, 0., 100.));
  }
  if (sample_value("/sys/class/net/wlan0/carrier", s, sizeof s)) {
    lua_pushboolean(L, atoi(s) == 1);
    lua_setfield(L, -2, "wifi");
  }
  if (sample_value("/sys/class/thermal/thermal_zone0/temp", s, sizeof s))
    device_field(L, "temperature", atoi(s) * .001);
  struct statvfs fs;
  if (!statvfs(".", &fs))
    device_field(L, "freeMiB", (double)fs.f_bavail * fs.f_frsize / 1048576.);
  return 1;
}

static int reject_input(lua_State *L, const char *reason) {
  lua_pushnil(L);
  lua_pushstring(L, reason);
  return 2;
}
// Bound nesting and visited elements as well as encoded bytes. A repeated
// reference or cyclic Lua table must never defeat the callback budget.
struct json_budget {
  int left, bytes;
};
static bool as_json(lua_State *L, int index, struct json_object **out,
                    int depth, struct json_budget *limit) {
  if (depth > 16 || --limit->left < 0 || !lua_checkstack(L, 5))
    return false;
  index = lua_absindex(L, index);
  switch (lua_type(L, index)) {
  case LUA_TNIL:
    *out = NULL;
    return true;
  case LUA_TLIGHTUSERDATA:
    *out = NULL;
    return lua_touserdata(L, index) == &json_null;
  case LUA_TBOOLEAN:
    *out = json_object_new_boolean(lua_toboolean(L, index));
    break;
  case LUA_TNUMBER:
    if (lua_isinteger(L, index))
      *out = json_object_new_int64(lua_tointeger(L, index));
    else if (isfinite(lua_tonumber(L, index)))
      *out = json_object_new_double(lua_tonumber(L, index));
    else
      return false;
    break;
  case LUA_TSTRING: {
    size_t n;
    const char *value = lua_tolstring(L, index, &n);
    if (n > (size_t)limit->bytes || !g_utf8_validate(value, n, NULL))
      return false;
    limit->bytes -= n;
    *out = json_object_new_string_len(value, n);
    break;
  }
  case LUA_TTABLE: {
    size_t n = lua_rawlen(L, index);
    if (n > 4096)
      return false;
    bool array = n != 0;
    if (!array && lua_getmetatable(L, index)) {
      luaL_getmetatable(L, "vela.array");
      array = lua_rawequal(L, -1, -2);
      lua_pop(L, 2);
    }
    struct json_object *j =
        array ? json_object_new_array_ext(n) : json_object_new_object();
    if (!j)
      return false;
    int top = lua_gettop(L);
    bool ok = true;
    size_t count = 0;
    lua_pushnil(L);
    while (lua_next(L, index)) {
      struct json_object *v = NULL;
      if (array) {
        lua_Integer k = lua_tointeger(L, -2);
        ok = lua_isinteger(L, -2) && k >= 1 && (size_t)k <= n &&
             as_json(L, -1, &v, depth + 1, limit) &&
             json_object_array_put_idx(j, k - 1, v) == 0;
      } else {
        if (lua_type(L, -2) != LUA_TSTRING) {
          ok = false;
          break;
        }
        size_t len;
        const char *key = lua_tolstring(L, -2, &len);
        if (len > (size_t)limit->bytes || !g_utf8_validate(key, len, NULL)) {
          ok = false;
          break;
        }
        limit->bytes -= len;
        ok = as_json(L, -1, &v, depth + 1, limit) &&
             json_object_object_add(j, key, v) == 0;
      }
      if (!ok) {
        json_object_put(v);
        break;
      }
      count++;
      lua_pop(L, 1);
    }
    lua_settop(L, top);
    if (!ok || (n && count != n)) {
      json_object_put(j);
      return false;
    }
    *out = j;
    break;
  }
  default:
    return false;
  }
  return *out != NULL;
}
static int encode_json(lua_State *L) {
  struct json_budget limit = {4096, BODY_MAX};
  struct json_object *data = NULL;
  if (!as_json(L, 1, &data, 0, &limit))
    return reject_input(L, "Expected bounded UTF-8 JSON data");
  const char *utf8 =
      data ? json_object_to_json_string_ext(data, JSON_C_TO_STRING_PLAIN)
           : "null";
  bool ok = utf8 && strlen(utf8) <= BODY_MAX;
  if (ok)
    lua_pushstring(L, utf8);
  json_object_put(data);
  if (!ok)
    return reject_input(L, "JSON exceeds 64 KiB");
  return 1;
}
static bool push_json(lua_State *L, struct json_object *data, int depth,
                      int *left) {
  if (depth > 16 || --*left < 0 || !lua_checkstack(L, 4))
    return false;
  switch (json_object_get_type(data)) {
  case json_type_null:
    lua_pushlightuserdata(L, &json_null);
    break;
  case json_type_boolean:
    lua_pushboolean(L, json_object_get_boolean(data));
    break;
  case json_type_int:
    lua_pushinteger(L, json_object_get_int64(data));
    break;
  case json_type_double:
    if (!isfinite(json_object_get_double(data)))
      return false;
    lua_pushnumber(L, json_object_get_double(data));
    break;
  case json_type_string:
    lua_pushlstring(L, json_object_get_string(data),
                    json_object_get_string_len(data));
    break;
  case json_type_array: {
    size_t n = json_object_array_length(data);
    if (n > 4096)
      return false;
    lua_createtable(L, n, 0);
    luaL_setmetatable(L, "vela.array");
    for (size_t i = 0; i < n; i++) {
      if (!push_json(L, json_object_array_get_idx(data, i), depth + 1, left))
        return false;
      lua_rawseti(L, -2, i + 1);
    }
    break;
  }
  case json_type_object: {
    lua_newtable(L);
    json_object_object_foreach(data, key, val) {
      if (!push_json(L, val, depth + 1, left))
        return false;
      lua_setfield(L, -2, key);
    }
    break;
  }
  }
  return true;
}
static int decode_json(lua_State *L) {
  size_t n;
  const char *s = luaL_checklstring(L, 1, &n);
  if (!n || n > BODY_MAX || !g_utf8_validate(s, n, NULL))
    return reject_input(L, "Expected UTF-8 JSON up to 64 KiB");
  struct json_tokener *t = json_tokener_new_ex(18);
  if (!t)
    return reject_input(L, "Memory");
  json_tokener_set_flags(t, JSON_TOKENER_STRICT | JSON_TOKENER_VALIDATE_UTF8);
  struct json_object *obj = json_tokener_parse_ex(t, s, n + 1);
  int left = 4096;
  bool ok = json_tokener_get_error(t) == json_tokener_success &&
            push_json(L, obj, 0, &left);
  json_object_put(obj);
  json_tokener_free(t);
  if (!ok)
    return reject_input(L, "Invalid or oversized JSON");
  return 1;
}

struct fetch {
  char *url, *body, *tag;
  long status;
  GString *reply;
  const char *error;
};
static void free_fetch(gpointer arg) {
  struct fetch *f = arg;
  g_free(f->url);
  g_free(f->body);
  g_free(f->tag);
  g_string_free(f->reply, TRUE);
  g_free(f);
}
static size_t collect_body(char *ptr, size_t size, size_t n, void *user) {
  struct fetch *f = user;
  if (n && size > (BODY_MAX - f->reply->len) / n) {
    f->error = "Response exceeds 64 KiB";
    return 0;
  }
  g_string_append_len(f->reply, ptr, size * n);
  return size * n;
}
static gboolean deliver(gpointer arg) {
  struct fetch *f = arg;
  net_busy = false;
  if (!running)
    return G_SOURCE_REMOVE;
  lua_getglobal(vm, "response");
  if (lua_isfunction(vm, -1)) {
    lua_pushstring(vm, f->tag);
    lua_pushinteger(vm, f->error ? 0 : f->status);
    lua_pushstring(vm, f->error ? "" : f->reply->str);
    if (f->error)
      lua_pushstring(vm, f->error);
    else
      lua_pushnil(vm);
    call(4);
    if (app_canvas)
      gtk_widget_queue_draw(app_canvas);
  } else
    lua_pop(vm, 1);
  return G_SOURCE_REMOVE;
}
static gpointer transfer(gpointer arg) {
  struct fetch *f = arg;
  CURL *curl = curl_easy_init();
  if (!curl)
    f->error = "Connection unavailable";
  else {
    struct curl_slist *headers = NULL;
    curl_easy_setopt(curl, CURLOPT_URL, f->url);
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "https,http");
    curl_easy_setopt(curl, CURLOPT_DISALLOW_USERNAME_IN_URL, 1L);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_NETRC, CURL_NETRC_IGNORED);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, 3000L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, 8000L);
    curl_easy_setopt(curl, CURLOPT_MAXFILESIZE_LARGE, (curl_off_t)BODY_MAX);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "Vela/1.3");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, f);
    if (f->body) {
      headers = curl_slist_append(headers, "Content-Type: application/json");
      curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS, f->body);
    }
    CURLcode code = curl_easy_perform(curl);
    if (code != CURLE_OK && !f->error)
      f->error = code == CURLE_FILESIZE_EXCEEDED ? "Response exceeds 64 KiB"
                                                 : curl_easy_strerror(code);
    else if (!g_utf8_validate(f->reply->str, f->reply->len, NULL))
      f->error = "Expected a UTF-8 reply";
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &f->status);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
  }
  g_idle_add_full(G_PRIORITY_DEFAULT, deliver, f, free_fetch);
  return NULL;
}
static int request_url(lua_State *L, bool post) {
  if (!running || !in_tap)
    return reject_input(L, "Start a request from a live tap");
  if (net_busy)
    return reject_input(L, "Request already in progress");
  size_t n, b = 0, t = 0;
  const char *url = luaL_checklstring(L, 1, &n);
  const char *body = post ? luaL_checklstring(L, 2, &b) : NULL;
  const char *tag = luaL_optlstring(L, post ? 3 : 2, "", &t);
  if (n > 2048 ||
      (!g_str_has_prefix(url, "https://") &&
       !g_str_has_prefix(url, "http://")) ||
      !g_utf8_validate(url, n, NULL) || strpbrk(url, " \t\r\n\\") || t > 64 ||
      !g_utf8_validate(tag, t, NULL) || b > BODY_MAX ||
      (body && !g_utf8_validate(body, b, NULL)))
    return reject_input(L, "Invalid HTTP URL, tag or body");
  lua_getglobal(L, "response");
  bool callback = lua_isfunction(L, -1);
  lua_pop(L, 1);
  if (!callback)
    return reject_input(L, "Define response(tag,status,body,error)");
  static bool ready;
  if (!ready)
    ready = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
  if (!ready)
    return reject_input(L, "Network unavailable");
  CURLU *parsed = curl_url();
  bool ok = parsed && curl_url_set(parsed, CURLUPART_URL, url,
                                   CURLU_DISALLOW_USER) == CURLUE_OK;
  curl_url_cleanup(parsed);
  if (!ok)
    return reject_input(L, "Invalid URL or embedded credentials");
  struct fetch *f = g_new0(struct fetch, 1);
  f->url = g_strdup(url);
  f->body = g_strdup(body);
  f->tag = g_strdup(tag);
  f->reply = g_string_sized_new(1024);
  GThread *thread = g_thread_try_new("vela-net", transfer, f, NULL);
  if (!thread) {
    free_fetch(f);
    return reject_input(L, "Network unavailable");
  }
  g_thread_unref(thread);
  net_busy = true;
  lua_pushboolean(L, 1);
  return 1;
}
static int http_get(lua_State *L) { return request_url(L, false); }
static int http_post(lua_State *L) { return request_url(L, true); }
static void register_connections(void) {
  static const luaL_Reg device[] = {{"status", device_status}, {NULL, NULL}};
  static const luaL_Reg net[] = {
      {"get", http_get}, {"post", http_post}, {NULL, NULL}};
  static const luaL_Reg json[] = {{"encode", encode_json},
                                  {"decode", decode_json},
                                  {"array", new_array},
                                  {NULL, NULL}};
  luaL_newlib(vm, device);
  lua_setglobal(vm, "device");
  luaL_newlib(vm, net);
  lua_setglobal(vm, "net");
  luaL_newmetatable(vm, "vela.array");
  lua_pushboolean(vm, 0);
  lua_setfield(vm, -2, "__metatable");
  lua_pop(vm, 1);
  luaL_newlib(vm, json);
  lua_pushlightuserdata(vm, &json_null);
  lua_setfield(vm, -2, "null");
  lua_setglobal(vm, "json");
}
