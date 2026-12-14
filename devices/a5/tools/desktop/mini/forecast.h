// A user-initiated search is the only source of location data. Keep the
// latest forecast with its source timestamp and no background network job.
#include <curl/curl.h>
enum {
  REFRESH_FORECAST = 8501,
  CHANGE_UNITS,
  CHOOSE_PLACE,
  WEATHER_RESET,
  FORECAST_MAP,
  LOCATION_PICK = 8520
};
struct city {
  char name[96], region[111];
  double lat, lon;
};
struct forecast {
  struct city city;
  int temp, feels, humidity, wind, code;
  bool night;
  char observed[24], dates[7][16];
  int high[7], low[7], weather[7], rain[7];
};
static struct forecast weather;
static struct city cities[6];
static int city_count;
static bool imperial;
static struct weather_request {
  char url[640];
  bool forecast;
  GByteArray *data;
  int ready;
  struct city city;
} *weather_job;
static size_t collect(void *, size_t, size_t, void *);
static J *at_index(J *a, int i) {
  return i >= 0 && i < arrlen(a) ? json_object_array_get_idx(a, i) : NULL;
}
static bool numeric(J *n) {
  return n &&
         (json_object_is_type(n, json_type_double) ||
          json_object_is_type(n, json_type_int)) &&
         isfinite(json_object_get_double(n)) &&
         fabs(json_object_get_double(n)) <= 9999;
}
static bool parse_forecast(J *o, struct city city) {
  J *c = field(o, "current"), *d = field(o, "daily");
  struct forecast f = {.city = city};
  if (!*city.name || strlen(str(c, "time")) < 16 ||
      !numeric(field(c, "temperature_2m")) ||
      !numeric(field(c, "weather_code")) || arrlen(field(d, "time")) < 7)
    return false;
  safe_text(f.observed, sizeof f.observed, str(c, "time"));
  f.observed[10] = ' ';
  f.temp = round(json_object_get_double(field(c, "temperature_2m")));
  f.feels = round(json_object_get_double(field(c, "apparent_temperature")));
  f.wind = round(json_object_get_double(field(c, "wind_speed_10m")));
  f.humidity = json_object_get_int(field(c, "relative_humidity_2m"));
  f.code = json_object_get_int(field(c, "weather_code"));
  f.night = !json_object_get_int(field(c, "is_day"));
  for (int i = 0; i < 7; i++) {
    J *date = at_index(field(d, "time"), i),
      *high = at_index(field(d, "temperature_2m_max"), i),
      *low = at_index(field(d, "temperature_2m_min"), i),
      *code = at_index(field(d, "weather_code"), i);
    if (!date || !json_object_is_type(date, json_type_string) ||
        !numeric(high) || !numeric(low) || !numeric(code))
      return false;
    safe_text(f.dates[i], sizeof f.dates[i], json_object_get_string(date));
    f.high[i] = round(json_object_get_double(high));
    f.low[i] = round(json_object_get_double(low));
    f.weather[i] = json_object_get_int(code);
    J *rain = at_index(field(d, "precipitation_probability_max"), i);
    f.rain[i] = numeric(rain) ? json_object_get_int(rain) : -1;
  }
  weather = f;
  return true;
}
static void load_weather(void) {
  imperial = num(pref("weather-imperial"), 0) != 0;
  char buf[12288];
  load(pref("forecast"), buf, sizeof buf, "");
  if (!*buf)
    return;
  J *o = json_tokener_parse(buf);
  if (!o)
    return;
  struct city c = {.lat = json_object_get_double(field(o, "latitude")),
                   .lon = json_object_get_double(field(o, "longitude"))};
  safe_text(c.name, sizeof c.name, str(o, "cityName"));
  safe_text(c.region, sizeof c.region, str(o, "region"));
  parse_forecast(o, c);
  json_object_put(o);
}
static gpointer request_forecast(gpointer data) {
  struct weather_request *r = data;
  CURL *curl = curl_easy_init();
  if (curl) {
    GByteArray *buf = g_byte_array_new();
    curl_easy_setopt(curl, CURLOPT_URL, r->url);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 12L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, collect);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, buf);
    curl_easy_setopt(curl, CURLOPT_USERAGENT,
                     "Vela/1.2 (https://github.com/sabino/vela)");
    if (curl_easy_perform(curl) == CURLE_OK && buf->len < 10000) {
      g_byte_array_append(buf, (const guint8 *)"", 1);
      r->data = buf;
    } else
      g_byte_array_free(buf, true);
    curl_easy_cleanup(curl);
  }
  g_atomic_int_set(&r->ready, 1);
  return NULL;
}
static bool weather_search(const char *name, const struct city *city) {
  if (weather_job) {
    message("Wait for the current search.");
    return false;
  }
  if (offline) {
    message("Weather needs an internet connection.");
    return false;
  }
  if (!city && (!name || strlen(name) > 100 || g_utf8_strlen(name, -1) < 2)) {
    message("Enter a city name of at least two letters.");
    return false;
  }
  struct weather_request *r = g_new0(struct weather_request, 1);
  if (city) {
    char lat[48], lon[48];
    g_ascii_formatd(lat, sizeof lat, "%.5f", city->lat);
    g_ascii_formatd(lon, sizeof lon, "%.5f", city->lon);
    snprintf(r->url, sizeof r->url,
             "https://api.open-meteo.com/v1/"
             "forecast?latitude=%s&longitude=%s&current=temperature_2m,"
             "relative_humidity_2m,apparent_temperature,is_day,weather_code,"
             "wind_speed_10m&daily=temperature_2m_max,temperature_2m_min,"
             "weather_code,precipitation_probability_max&timezone=auto",
             lat, lon);
    r->forecast = true;
    r->city = *city;
  } else {
    char *escape = g_uri_escape_string(name, NULL, false);
    snprintf(r->url, sizeof r->url,
             "https://geocoding-api.open-meteo.com/v1/"
             "search?name=%s&count=6&language=en",
             escape);
    g_free(escape);
  }
  city_count = 0;
  weather_job = r;
  g_thread_unref(g_thread_new("forecast", request_forecast, r));
  return true;
}
static void finish_weather(void) {
  struct weather_request *r = weather_job;
  if (!r || !g_atomic_int_get(&r->ready))
    return;
  J *o = r->data ? json_tokener_parse((char *)r->data->data) : NULL;
  if (!o) {
    if (page == WEATHER)
      message("Weather unavailable. Check the connection.");
  } else if (r->forecast) {
    if (parse_forecast(o, r->city)) {
      put_s(o, "cityName", r->city.name);
      put_s(o, "region", r->city.region);
      store("forecast",
            json_object_to_json_string_ext(o, JSON_C_TO_STRING_PLAIN));
      ++widget_generation;
    } else
      message("Incomplete forecast. Try again later.");
  } else {
    J *a = field(o, "results");
    city_count = 0;
    for (int i = 0; i < arrlen(a) && city_count < COUNT(cities); i++) {
      J *m = at_index(a, i);
      if (!*str(m, "name") || !numeric(field(m, "latitude")) ||
          !numeric(field(m, "longitude")))
        continue;
      struct city *c = cities + city_count++;
      safe_text(c->name, sizeof c->name, str(m, "name"));
      safe_text(c->region, sizeof c->region,
                fmt("%s%s%s", str(m, "admin1"), *str(m, "admin1") ? ", " : "",
                    str(m, "country")));
      c->lat = json_object_get_double(field(m, "latitude"));
      c->lon = json_object_get_double(field(m, "longitude"));
    }
    if (!city_count)
      message("No cities found. Try a different spelling.");
  }
  if (o)
    json_object_put(o);
  if (r->data)
    g_byte_array_free(r->data, true);
  g_free(r);
  weather_job = NULL;
  dirty = true;
}
static int degrees(int c) { return imperial ? (int)round(c * 1.8 + 32) : c; }
static const char *sky_name(int code) {
  if (code == 0)
    return "Clear";
  if (code <= 2)
    return "Partly cloudy";
  if (code == 3)
    return "Overcast";
  if (code <= 48)
    return "Fog";
  if (code <= 57)
    return "Drizzle";
  if (code <= 67)
    return "Rain";
  if (code <= 77)
    return "Snow";
  if (code <= 82)
    return "Showers";
  if (code <= 86)
    return "Snow showers";
  return "Thunderstorms";
}
static void weather_glyph(double x, double y, double size, int code,
                          bool night) {
  cairo_save(g);
  cairo_translate(g, x, y);
  cairo_scale(g, size / 50., size / 50.);
  if (code <= 2) {
    dot(code ? -9 : 0, code ? -9 : 0, code ? 13 : 16,
        night ? 0xfff1c9 : 0xffd13c, 1);
    if (!night && !code)
      for (int i = 0; i < 10; i++) {
        cairo_rotate(g, M_PI / 5);
        line(0, 20, 0, 23, 2.6, 0xffd65a, 1);
      }
  }
  if (code) {
    dot(-12, 4, 10, 0xf0f3f7, 1);
    dot(1, -1, 14, 0xf0f3f7, 1);
    dot(14, 5, 9, 0xf0f3f7, 1);
    box(-12, 4, 26, 10, 3, 0xf0f3f7, 1);
    if (code >= 51)
      for (int j = -1; j <= 1; j++)
        line(8 * j, 18, 8 * j - 2, 23, 2.6, 0x99e3ff, 1);
  }
  cairo_restore(g);
}
