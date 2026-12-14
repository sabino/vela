static void weather_view(void) {
  bool night = dark || weather.night;
  grad(0, 0, W, H, 0, night ? 0x0a1530 : 0x1756af, night ? 0x284e71 : 0x539ee0);
  int w = MIN(W - 94, 754), x = (W - w) / 2;
  button(HOME, 23, 17, 97, 47, 0x264e82, WHITE, "Done");
  if (!weather_job) {
    button(LOCATION, W - 180, 17, 153, 47, 0x264e82, WHITE, "Change city");
    button(CHANGE_UNITS, W - 258, 17, 69, 47, 0x264e82, WHITE,
           imperial ? "°F" : "°C");
  }
  if (weather_job)
    txt(W / 2, 43, 16, 600, WHITE, C, 273, "Checking weather…");
  if (city_count) {
    txt(x, 111, 31, 660, WHITE, L, w, "Choose a location");
    for (int i = 0; i < city_count; i++) {
      int u = 163 + i * 73;
      glass(x, u, w, 64, 20, .26);
      txt(x + 23, u + 32, 18, 635, WHITE, L, w * .44, cities[i].name);
      txt(x + w - 48, u + 32, 16, 490, WHITE, R, w * .43, cities[i].region);
      chevron(x + w - 24, u + 32, 1, WHITE);
      hit(LOCATION_PICK + i, x, u, w, 64);
    }
  } else if (!*weather.city.name) {
    weather_glyph(W * .5, H * .34, 127, 2, false);
    txt(W * .5, H * .34 + 107, 33, 670, WHITE, C, w, "Weather");
    txt(W * .5, H * .34 + 153, 17, 490, WHITE, C, w,
        "Choose a city for a seven-day forecast.");
    if (!weather_job)
      button(LOCATION, W * .5 - 101, H * .34 + 211, 202, 51, 0xf7faff, 0x0f427d,
             "Find a city");
  } else {
    int top = MAX(88, (H - 735) / 2);
    txt(W / 2, top + 17, 31, 585, WHITE, C, w, weather.city.name);
    txt(W / 2, top + 94, 75, 320, WHITE, C, w,
        fmt("%d°", degrees(weather.temp)));
    txt(W / 2, top + 157, 20, 570, WHITE, C, w,
        fmt("%s    ·    Feels like %d°", sky_name(weather.code),
            degrees(weather.feels)));
    weather_glyph(x + w * .16, top + 95, 89, weather.code, night);
    if (!weather_job)
      button(REFRESH_FORECAST, x + w - 120, top + 68, 112, 47, 0x264e82, WHITE,
             "Refresh");
    int y = top + 199;
    glass(x, y, w, 296, 24, .22);
    for (int i = 0; i < 7; i++) {
      int u = y + 24 + i * 41;
      char date[48] = "";
      {
        int a = 0, b = 0, d = 0;
        if (sscanf(weather.dates[i], "%4d-%2d-%2d", &a, &b, &d) == 3) {
          struct tm day = {.tm_year = a - 1900,
                           .tm_mon = b - 1,
                           .tm_mday = d,
                           .tm_isdst = -1,
                           .tm_hour = 12};
          mktime(&day);
          strftime(date, sizeof date, "%a %e", &day);
        }
      }
      if (i)
        line(x + 21, u - 21, x + w - 21, u - 21, 1, WHITE, .23);
      txt(x + 21, u, 16, 600, WHITE, L, 103, date);
      weather_glyph(x + 144, u, 31, weather.weather[i], false);
      txt(x + 184, u, 16, 530, WHITE, L, 188, sky_name(weather.weather[i]));
      if (weather.rain[i] >= 0)
        txt(x + w - 195, u, 15, 610, 0xb8f5ff, R, 64,
            fmt("%d%%", weather.rain[i]));
      txt(x + w - 121, u, 16, 540, 0xd8eeff, R, 70,
          fmt("%d°", degrees(weather.low[i])));
      txt(x + w - 24, u, 16, 620, WHITE, R, 82,
          fmt("%d°", degrees(weather.high[i])));
    }
    txt(W / 2, y + 332, 16, 550, WHITE, C, w,
        fmt("Humidity %d%%     Wind %d %s     Updated %s local",
            weather.humidity,
            imperial ? (int)round(weather.wind * .621371) : weather.wind,
            imperial ? "mph" : "km/h", weather.observed));
    if (!weather_job)
      button(WEATHER_RESET, W / 2 - 102, y + 353, 204, 44, 0x264e82, WHITE,
             "Forget city");
  }
  txt(W / 2, H - 24, 13.5, 520, 0xedf5ff, C, W - 40,
      "Open-Meteo.com  ·  Locations by GeoNames  ·  City and coordinates are "
      "sent on request");
}
static void weather_action(int id) {
  if (weather_job)
    return;
  if (id == LOCATION) {
    edit = LOCATION;
    reset_keys();
    *input = 0;
  } else if (id == CHANGE_UNITS) {
    if (store("weather-imperial", imperial ? "0" : "1"))
      imperial = !imperial;
    ++widget_generation;
  } else if (id == WEATHER_RESET) {
    if (store("forecast", ""))
      weather = (struct forecast){0};
    ++widget_generation;
  } else if (id == REFRESH_FORECAST)
    weather_search(NULL, &weather.city);
  else if (id >= LOCATION_PICK && id < LOCATION_PICK + city_count)
    weather_search(NULL, cities + id - LOCATION_PICK);
}
