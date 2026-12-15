// Disposable previews and gesture tests. The optional on-device check only
// requests current status and discovery, never a change of connection.
#define main mini_main
#include "mini.c"
#undef main
#include <assert.h>
static void read_radios(void) {
  for (int i = 0; i < 2; i++) {
    struct request q = {.which = i, .scan = true};
    int64_t start = ms();
    wireless_worker(&q);
    printf("discovery time %lld ms\n", (long long)(ms() - start));
    struct radios *r = &q.result;
    int saved = 0, active = 0, signal = 0;
    for (int j = 0; j < r->count; j++) {
      saved += r->list[j].known;
      active += r->list[j].connected;
      signal += r->list[j].mhz > 0;
    }
    printf("%s on=%d entries=%d saved=%d connected=%d measured=%d IPv4=%d "
           "failed=%d\n",
           i ? "Bluetooth" : "Wi-Fi", r->online, r->count, saved, active,
           signal, !!*r->ip, q.failed);
    assert(!q.failed);
    if (!i && num("/sys/class/net/wlan0/carrier", 0))
      assert(active == 1 && *r->ip && signal);
  }
}
static void preview(const char *name) {
  cairo_surface_t *image =
      cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H);
  draw(image);
  assert(nh > 0 && nh < COUNT(hits));
  for (int i = 0; i < nh; i++) {
    struct Hit a = hits[i];
    if (a.x < 0 || a.y < 0 || a.x + a.w > W + .5 || a.y + a.h > H + .5 ||
        at(a.x + a.w / 2, a.y + a.h / 2) != a.id) {
      fprintf(stderr, "invalid hit %d / %d at %dx%d %s\n", a.id,
              at(a.x + a.w / 2, a.y + a.h / 2), W, H, name);
      abort();
    }
  }
  const char *dir = getenv("TOUCH_PREVIEW");
  if (dir && *name) {
    char *p = g_strdup_printf("%s/%s-%d.png", dir, name, W);
    assert(cairo_surface_write_to_png(image, p) == CAIRO_STATUS_SUCCESS);
    g_free(p);
  }
  cairo_surface_destroy(image);
}
static void preview_test(int id, const char *expected, const char *alternate) {
  for (int i = 0; i < nh; ++i)
    if (hits[i].id == id) {
      double x = hits[i].x + hits[i].w / 2, y = hits[i].y + hits[i].h / 2;
      begin(x, y);
      if (expected) {
        assert(preview_visible() && !strcmp(bubble.glyph, expected));
        assert(bubble.x >= 0 && bubble.x + bubble.w <= W);
        if (id == EDIT + 3)
          preview("key-preview");
        motion(x, y + 25);
        assert(bubble.alternate && preview_visible() &&
               !strcmp(bubble.flick, alternate));
        if (id == EDIT)
          preview("key-alternate");
        motion(x + 75, y + 10);
        assert(!preview_visible());
      } else
        assert(!preview_visible());
      end(x, y, true);
      assert(!preview_visible());
      return;
    }
  assert(false);
}
static void press_key(int id, int dy) {
  for (int i = 0; i < nh; i++)
    if (hits[i].id == id) {
      double x = hits[i].x + hits[i].w / 2, y = hits[i].y + hits[i].h / 2;
      begin(x, y);
      end(x, y + dy, false);
      return;
    }
  fprintf(stderr, "missing target %d\n", id);
  abort();
}
static void fixture(void) {
  memset(wireless, 0, sizeof wireless);
  struct radios *r = &wireless[0];
  r->automatic = true;
  strcpy(r->ip, "192.0.2.8");
  connected = true;
  char line[] = "Connected to 02:00:00:00:00:10 (on wlan0)\n SSID: Atelier\n "
                "freq: 2412\n signal: -43 dBm";
  wifi_link(r, line);
  char scan[] = " -43 dBm 2412 MHz WPA2 Atelier\n -83 dBm 2412 MHz WPA2 "
                "Atelier\n -74 dBm 2462 MHz WPA2 Guest Wi-Fi\n -70 dBm 2437 "
                "MHz open Reading Room\n -39 dBm 2412 MHz WPA2 (hidden)";
  wifi_list(r, scan);
  assert(r->count == 3 && r->list[0].signal == -43 && r->list[0].connected);
  assert(!strcmp(r->list[1].name, "Guest Wi-Fi"));
  r->list[0].known = true;
  peer_entry(r, "Studio", NULL)->known = true;
  r = &wireless[1];
  r->online = true;
  const char *names[] = {"Studio Headphones", "Keyboard", "Living Room"};
  for (int i = 0; i < 3; i++) {
    GVariantBuilder properties;
    g_variant_builder_init(&properties, G_VARIANT_TYPE_VARDICT);
    g_variant_builder_add(
        &properties, "{sv}", "Address",
        g_variant_new_string(fmt("02:00:00:00:00:%02d", i + 12)));
    g_variant_builder_add(&properties, "{sv}", "Alias",
                          g_variant_new_string(names[i]));
    g_variant_builder_add(&properties, "{sv}", "Connected",
                          g_variant_new_boolean(!i));
    g_variant_builder_add(&properties, "{sv}", "Paired",
                          g_variant_new_boolean(i < 2));
    g_variant_builder_add(&properties, "{sv}", "RSSI",
                          g_variant_new_int16(-42));
    GVariantBuilder ifaces;
    g_variant_builder_init(&ifaces, G_VARIANT_TYPE("a{sa{sv}}"));
    g_variant_builder_add(&ifaces, "{sa{sv}}", "org.bluez.Device1",
                          &properties);
    GVariant *interfaces = g_variant_ref_sink(g_variant_builder_end(&ifaces));
    blue_object(r, "/org/bluez/hci0/dev_TEST", interfaces, true);
    g_variant_unref(interfaces);
  }
  assert(r->count == 3 && r->list[0].connected && r->list[0].known &&
         !r->list[2].known);
  assert(!valid_address("../../example") && !valid_label("a\nb"));
  bright = 1360;
  blmax = 2047;
  capacity = 83;
  volume = 42;
}
static void check_size(int w, int h) {
  W = w;
  H = h;
  *notice = 0;
  char path[] = "./touch-XXXXXX";
  config = mkdtemp(path);
  assert(config);
  prefs();
  tick();
  fixture();
  go(HOME);
  preview("");
  begin(W / 2, 350);
  motion(W / 2, 379);
  assert(panel == SEARCH && !desk.tracking);
  end(W / 2, 379, true);
  assert(!panel && !edit);
  begin(200, 282);
  motion(206, 491);
  end(206, 491, false);
  assert(panel == SEARCH && edit == QUERY);
  preview("suggestions");
  assert(key_popouts);
  // Keep the same touch targets but suppress the popout on a protected
  // field in the remote browser, even if previews are enabled globally.
  int before = panel;
  panel = SYSTEM_KEYS;
  private_web_entry = true;
  preview_test(EDIT, NULL, NULL);
  private_web_entry = false;
  panel = before;
  preview_test(EDIT + 3, "r", "4");
  preview_test(EDIT + 9, "p", "0");
  preview_test(EDIT + 31, NULL, NULL);
  press_key(EDIT, 21);
  assert(preview_visible() && bubble.alternate && bubble.until);
  sync_bubble(true);
  assert(!preview_visible());
  assert(!strcmp(input, "1"));
  press_key(K_UNDO, 0);
  assert(!*input);
  press_key(K_REDO, 0);
  assert(!strcmp(input, "1"));
  press_key(EDIT + 31, 0);
  press_key(K_CAPS, 0);
  preview_test(EDIT + 10, "A", "@");
  press_key(EDIT + 10, 0);
  assert(!strcmp(input, "A"));
  press_key(K_CAPS, 0);
  press_key(EDIT + 31, 0);
  press_key(K_GLOBE, 0);
  preview_test(EDIT, "q", "ã");
  press_key(EDIT, 24);
  assert(!strcmp(input, "ã"));
  press_key(K_GLOBE, 0);
  press_key(EDIT + 31, 0);
  add("24 * 8");
  preview("");
  press_key(EDIT + 34, 0);
  assert(page == CALC && !panel && !strcmp(calc.entry, "192"));
  go(HOME);
  action(SEARCH);
  add("keyboard");
  preview("");
  press_key(EDIT + 34, 0);
  assert(!panel && page == SETTINGS && section == KEYBOARD);
  action(KEY_POPOUTS);
  prefs();
  assert(!key_popouts);
  action(SEARCH);
  preview("");
  preview_test(EDIT, NULL, NULL);
  close_panel();
  action(KEY_POPOUTS);
  assert(key_popouts);
  action(OPTION + CODEX);
  assert(!direct_access);
  action(DIRECT_ACCESS);
  assert(confirm_direct && !direct_access);
  preview("codex-allow");
  action(CANCEL_DIRECT);
  action(ENABLE_DIRECT);
  assert(!direct_access);
  action(DIRECT_ACCESS);
  action(ENABLE_DIRECT);
  prefs();
  assert(!confirm_direct && direct_access);
  action(DIRECT_ACCESS);
  prefs();
  assert(!direct_access);
  action(OPTION + DISPLAY);
  action(MODE_DARK);
  action(KEYS_FOLLOW);
  assert(dark && dark_keys());
  preview("appearance");
  action(KEYS_LIGHT);
  assert(!dark_keys());
  action(SEARCH);
  add("ca");
  preview("results-light");
  action(K_HIDE);
  preview("");
  assert(hide_keys);
  press_key(QUERY_FOCUS, 0);
  assert(!hide_keys && !strcmp(input, "ca"));
  action(DISMISS);
  action(KEYS_DARK);
  action(SEARCH);
  add("ca");
  preview("results");
  press_key(K_HIDE, 0);
  assert(hide_keys);
  preview("");
  press_key(QUERY_FOCUS, 0);
  assert(!hide_keys && !strcmp(input, "ca"));
  preview("");
  keypress(XKB_KEY_Escape, "");
  assert(!panel && !*input);
  go(HOME);
  preview("");
  edge_begin(W - 14, 3);
  motion(W - 20, 161);
  assert(panel == CONTROL && pop.drag);
  end(W - 20, 161, false);
  preview("center");
  // Both the switch and the icon toggle power. The chevron alone
  // expands the list, including when the adapter is off.
  int rx = control_x() + 16, ry = control_top() + 79;
  for (int bt = 0; bt < 2; bt++) {
    int id = bt ? POWER_BT : POWER_WIFI;
    int row = ry + bt * 82;
    assert(at(rx + 41, row + 38) == id && at(rx + 280, row + 38) == id);
    assert(at(rx + 352, row + 38) == (bt ? EXPAND_BT : EXPAND_WIFI));
    assert(rf_display_on(bt));
    press_key(id, 0);
    assert(!rf_display_on(bt) && rf_display_on(!bt) && panel == CONTROL &&
           !expanded);
    preview("");
    press_key(bt ? EXPAND_BT : EXPAND_WIFI, 0);
    assert(expanded == (bt ? BT : WIFI));
    preview("");
    press_key(id, 0);
    assert(rf_display_on(bt));
    preview("");
    press_key(EXPAND_BACK, 0);
    assert(!expanded);
    fixture();
    preview("");
  }
  for (int i = 0; i < nh; i++)
    if (hits[i].id == VOL_SLIDER) {
      struct Hit v = hits[i];
      begin(v.x + 40, v.y + 190);
      motion(v.x + 40, v.y + 56);
      end(v.x + 40, v.y + 55, false);
      assert(volume == 80 && panel == CONTROL);
      break;
    }
  press_key(EXPAND_WIFI, 0);
  preview("nearby");
  // An in-flight scan must not disable the connected and saved entries.
  job = g_new0(struct request, 1);
  job->scan = true;
  rf_scan(0);
  assert(requested_scan == -1);
  preview("");
  press_key(QUICK_PEER, 0);
  assert(!panel && page == SETTINGS && section == WIFI && chosen == 0);
  struct radios reordered = wireless[0];
  reordered.list[0] = wireless[0].list[1];
  reordered.list[1] = wireless[0].list[0];
  rf_replace(0, &reordered);
  assert(chosen == 1 && !strcmp(wireless[0].list[chosen].name, "Atelier"));
  action(RF_BACK);
  preview("");
  press_key(RF_CHOOSE + 1, 0);
  assert(chosen == 1);
  job->result = reordered;
  job->result.list[1] = reordered.list[0];
  job->result.list[0] = reordered.list[1];
  g_atomic_int_set(&done_rf, 1);
  pressed = RF_BACK;
  rf_poll();
  assert(chosen == 1 && job);
  pressed = -1;
  rf_poll();
  assert(!job && chosen == 0 && wireless[0].list[chosen].connected);
  preview("network");
  press_key(RF_FORGET, 0);
  assert(confirm_rf == RF_FORGET && !job);
  preview("");
  action(RF_CANCEL);
  action(RF_BACK);
  preview("wifi");
  press_key(RF_SAVED, 0);
  preview("");
  assert(saved_only);
  action(RF_ALL);
  action(RF_CHOOSE + 1);
  action(RF_CONNECT);
  assert(edit == PASSWORD);
  preview("");
  preview_test(EDIT, NULL, NULL);
  add("test value");
  preview("join");
  action(K_UNDO);
  assert(!can_undo);
  lock_changed(true);
  assert(!edit && !*input && !panel);
  lock_changed(false);
  action(OPTION + BT);
  preview("bluetooth");
  action(RF_CHOOSE + 1);
  preview("");
  action(RF_BACK);
  action(OPTION + DISPLAY);
  action(MODE_LIGHT);
  assert(!dark);
  go(HOME);
  preview("");
  action(CONTROL);
  preview("center-light");
  int start = control_top() + 537, handle = control_x() + 204;
  // A vertical slider owns its drag. Pull the handle to dismiss.
  int slider = control_x() + 54;
  begin(slider, start - 52);
  motion(slider, start - 205);
  end(slider, start - 205, false);
  assert(panel == CONTROL && bright > blmax / 2);
  begin(handle, start);
  motion(handle + 3, start - 170);
  end(handle + 3, start - 170, false);
  assert(!panel);
  action(SEARCH);
  add("wiFi");
  preview("");
  press_key(RESULT, 0);
  assert(page == SETTINGS && section == WIFI);
  action(SEARCH);
  add("sample");
  lock_changed(true);
  assert(!panel && !edit && !*input && !index_items);
  lock_changed(false);
  assert(motion_timeout(60000, ms()) == 60000);
}
int main(int argc, char **argv) {
  setbuf(stdout, NULL);
  if (argc == 2 && !strcmp(argv[1], "--device-radios")) {
    read_radios();
    return 0;
  }
  offline = true;
  inter();
  check_size(768, 984);
  check_size(1024, 728);
  puts("PASS search, top edge, cancellation, local results, keyboard, themes, "
       "Wi-Fi, Bluetooth, lock and idle");
  return 0;
}
