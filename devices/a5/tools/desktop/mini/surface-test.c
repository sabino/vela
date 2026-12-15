// Renderer, gestures, catalog, migrations and model protocol, in an empty
// profile. No network access, hardware control or account is required.
#define main mini_entry
#include "mini.c"
#undef main
#include <assert.h>
static cairo_surface_t *canvas;
static void verify_screen(void) {
  draw(canvas);
  for (int i = 0; i < nh; i++) {
    struct Hit a = hits[i];
    int actual = at(a.x + a.w / 2, a.y + a.h / 2);
    if (a.x < 0 || a.y < 0 || a.w <= 0 || a.h <= 0 || a.x + a.w > W + .5 ||
        a.y + a.h > H + .5 || actual != a.id) {
      fprintf(stderr,
              "size %d page %d section %d target %d at %.2f %.2f %.2f %.2f "
              "maps to %d\n",
              W, page, section, a.id, a.x, a.y, a.w, a.h, actual);
      abort();
    }
  }
  assert(nh > 0 && nh < COUNT(hits));
}
static void tap(int id) {
  for (int i = 0; i < nh; i++)
    if (hits[i].id == id) {
      struct Hit a = hits[i];
      begin(a.x + a.w / 2, a.y + a.h / 2);
      end(press_x, press_y, false);
      return;
    }
  fprintf(stderr, "Missing target %d on page %d, section %d\n", id, page,
          section);
  abort();
}
static void write_entry(const char *root, const char *name,
                        const char *content) {
  char *dir = g_build_filename(root, "usr/share/applications", NULL);
  assert(!g_mkdir_with_parents(dir, 0700));
  char *file = g_build_filename(dir, name, NULL);
  assert(g_file_set_contents(file, content, -1, NULL));
  g_free(dir);
  g_free(file);
}
static void verify_catalog(void) {
  setenv("VELA_DEMO_ROOT", config, 1);
  setenv("VELA_DEMO_PROJECTS", config, 1);
  write_entry(config, "supertux2.desktop",
              "[Desktop Entry]\nType=Application\nName=SuperTux "
              "2\nIcon=supertux2\nExec=supertux2\n");
  write_entry(config, "supertux-screenpad.desktop",
              "[Desktop Entry]\nType=Application\nName=SuperTux "
              "touch\nExec=screenpad supertux -- supertux2\n");
  write_entry(
      config, "hidden.desktop",
      "[Desktop "
      "Entry]\nType=Application\nName=Hidden\nHidden=true\nExec=ignore\n");
  write_entry(
      config, "excluded.desktop",
      "[Desktop "
      "Entry]\nType=Application\nName=Other\nNotShowIn=labwc;\nExec=ignore\n");
  write_entry(config, "dup.desktop",
              "[Desktop Entry]\nType=Application\nName=Hidden\nExec=foot\n");
  for (int j = 0; j < 42; j++) {
    char name[64];
    snprintf(name, sizeof name, "test-%d.desktop", j);
    write_entry(
        config, name,
        fmt("[Desktop Entry]\nType=Application\nName=Test %d\nExec=test\n", j));
  }
  assert(!g_mkdir_with_parents(pref("VelaApps"), 0700));
  VelaTile t = {.magic = "VELA01", .title = "My first app"};
  int fd = open(pref("VelaApps/mine.vela"), O_CREAT | O_WRONLY, 0600);
  assert(fd >= 0 && write(fd, &t, sizeof t) == sizeof t &&
         write(fd, "x", 1) == 1);
  close(fd);
  assert(!symlink("mine.vela", pref("VelaApps/link.vela")));
  assert(store("home-order",
               "Files\nFiles\n../../oops\nTerminal\nCodex\nSettings\nApp "
               "Library\nNotes\n"));
  catalog_stale = true;
  go(HOME);
  verify_screen();
  assert(catalog_count == 45 && slots[DOCK].id == NOTES);
  assert(find_slot(catalog_id("desktop/supertux-screenpad.desktop")) >= DOCK);
  assert(find_slot(catalog_id("desktop/supertux2.desktop")) < 0);
  assert(find_slot(catalog_id("my/mine")) >= DOCK &&
         catalog_id("my/link") == -1);
  assert(page_count >= 3);
  action(SEARCH);
  add("super tux");
  verify_screen();
  assert(find_matches() > 0 &&
         !strcmp(displayed[0].address, "desktop/supertux-screenpad.desktop"));
  close_panel();
  go(HOME);
  for (int i = 0; i < page_count; i++) {
    turn_page(i, ms());
    home_advance(ms() + 1500);
    verify_screen();
    for (int j = 0; j < slot_count; j++)
      for (int k = j + 1; k < slot_count; k++) {
        assert(slots[j].id != slots[k].id && slots[j].cell != slots[k].cell);
        if (j < DOCK || k < DOCK)
          continue;
        if (wide_slot(slots + j) || wide_slot(slots + k))
          assert(slots[j].cell / 4 != slots[k].cell / 4);
      }
  }
  turn_page(0, ms());
  home_advance(ms() + 1500);
  verify_screen();
  int i = find_slot(W_CLOCK), j = find_slot(NOTES);
  struct slot a = slots[i], b = slots[j];
  begin(a.x, a.y);
  home_due(desk.hold);
  assert(desk.arranging && desk.held == i);
  motion(b.x, b.y);
  end(b.x, b.y, false);
  home_advance(ms() + 2000);
  verify_screen();
  assert(slots[i].cell / 4 == b.cell / 4 && slots[j].cell / 4 == a.cell / 4);
  tap(ADD_WIDGET);
  verify_screen();
  tap(WIDGET_ADD + W_CALENDAR - WIDGET);
  verify_screen();
  int k = find_slot(W_CALENDAR);
  assert(k >= DOCK && slots[k].sheet == desk.sheet);
  action(WIDGET_EDIT + W_CALENDAR - WIDGET);
  verify_screen();
  tap(WIDGET_SIZE + W_CALENDAR - WIDGET);
  verify_screen();
  assert(slots[k].small);
  action(FINISH_EDIT);
  apps_mask = -1;
  verify_screen();
  k = find_slot(W_CALENDAR);
  assert(k >= DOCK && slots[k].small &&
         slots[find_slot(W_CLOCK)].cell / 4 == b.cell / 4);
  action(ADD_WIDGET);
  verify_screen();
  tap(WIDGET_EDIT + W_CALENDAR - WIDGET);
  verify_screen();
  tap(WIDGET_REMOVE + W_CALENDAR - WIDGET);
  verify_screen();
  assert(find_slot(W_CALENDAR) < 0);
  action(CUSTOMIZE_HOME);
  verify_screen();
  tap(ICON_CLEAR);
  verify_screen();
  tap(CHOOSE_TINT + 3);
  verify_screen();
  assert(tint_index == 3 && icon_mode == 4);
  tap(CLOSE_GALLERY);
  action(FINISH_EDIT);
  action(ICON_AUTO);
  go(LIBRARY);
  verify_screen();
  begin(W / 2, H - 110);
  motion(W / 2, 190);
  end(W / 2, 190, false);
  assert(library_page > 0);
  verify_screen();
  puts("PASS catalog, desktop filters, local projects, multi-page Home, widget "
       "drag, resize, restore and removal");
}
static void verify_models(void) {
  // The cache uses a different schema than model/list. No model messages
  // or identity metadata should be copied into the visible selection.
  const char *sample =
      "{\"models\":[{\"slug\":\"unlisted\",\"visibility\":\"hide\"},"
      "{\"slug\":\"second\",\"priority\":2,\"visibility\":\"list\"},"
      "{\"slug\":\"second\",\"priority\":3,\"visibility\":\"list\"},"
      "{\"slug\":\"not a token\",\"visibility\":\"list\"},"
      "{\"slug\":\"first\",\"priority\":1,\"visibility\":\"list\","
      "\"display_name\":\"First model\",\"default_reasoning_level\":\"high\","
      "\"supported_reasoning_levels\":[{\"effort\":\"low\"},"
      "{\"effort\":\"high\",\"description\":\"Think longer\"}]}]}";
  assert(!read_model_catalog(NULL));
  int pipefd[2];
  assert(pipe2(pipefd, O_NONBLOCK | O_CLOEXEC) == 0);
  go(CODEX);
  logged_in = true;
  chat.view = MODEL_MENU;
  chat.task = MODEL_CATALOG;
  chat.rx = g_string_new(NULL);
  chat.out = pipefd[0];
  assert(write(pipefd[1], sample, strlen(sample)) == (ssize_t)strlen(sample));
  close(pipefd[1]);
  chat_io(POLLIN | POLLHUP, 0);
  assert(!chat.task && !chat.rx && models.saved_catalog && models.count == 2);
  assert(!strcmp(models.items[0].id, "first") && models.level == 1);
  assert(!strcmp(models.items[0].levels[1].hint, "Think longer"));
  assert(!models.confirmed);
  verify_screen();
  tap(MODEL_DONE);
  assert(!models.confirmed && !strcmp(models.id, "first"));
  assert(save_model(true));
  logged_in = false;
  J *list = json_tokener_parse(
      "{\"data\":[{\"model\":\"hidden\",\"hidden\":true},{\"model\":\"one\","
      "\"isDefault\":true,\"defaultReasoningEffort\":\"medium\","
      "\"supportedReasoningEfforts\":[{\"reasoningEffort\":\"low\"},{"
      "\"reasoningEffort\":\"medium\"}]},{\"model\":\"two\",\"displayName\":"
      "\"Second "
      "model\",\"supportedReasoningEfforts\":[{\"reasoningEffort\":\"high\"}]}]"
      "}");
  reset_models();
  assert(parse_models(list) && models.count == 2 && models.level == 1);
  go(CODEX);
  action(NEW_CHAT);
  action(WRITE_CHAT);
  add("A draft.");
  action(MODEL_MENU);
  assert(!edit && !strcmp(draft, "A draft."));
  verify_screen();
  tap(MODEL_SELECT + 1);
  verify_screen();
  assert(models.level == 0);
  tap(MODEL_DONE);
  assert(models.confirmed);
  load_model_choice();
  assert(!strcmp(models.id, "two") && !strcmp(models.effort, "high"));
  chat.tx = g_string_new(NULL);
  chat.task = ASK;
  ask_server();
  J *call = json_tokener_parse(chat.tx->str);
  assert(!strcmp(str(field(call, "params"), "model"), "two"));
  assert(!strcmp(str(field(call, "params"), "effort"), "high"));
  assert(!strcmp(str(field(field(call, "params"), "sandboxPolicy"), "type"),
                 "workspaceWrite"));
  json_object_put(call);
  strcpy(chat.thread, "resume-demo");
  for (int i = 1; i >= 0; --i) {
    chat.direct = i;
    g_string_truncate(chat.tx, 0);
    start_request();
    call = json_tokener_parse(chat.tx->str);
    assert(!strcmp(str(call, "method"), "thread/resume"));
    assert(!strcmp(str(field(call, "params"), "sandbox"),
                   i ? "danger-full-access" : "workspace-write"));
    assert(!strcmp(str(field(call, "params"), "approvalPolicy"), "on-request"));
    json_object_put(call);
    g_string_truncate(chat.tx, 0);
    ask_server();
    call = json_tokener_parse(chat.tx->str);
    assert(!strcmp(str(field(field(call, "params"), "sandboxPolicy"), "type"),
                   i ? "dangerFullAccess" : "workspaceWrite"));
    json_object_put(call);
  }
  *chat.thread = 0;
  disconnect_chat(NULL);
  reset_models();
  json_object_array_del_idx(field(list, "data"), 2, 1);
  assert(parse_models(list) && !models.confirmed && models.count == 1);
  action(MODEL_MENU);
  verify_screen();
  tap(MODEL_AUTO);
  assert(!*models.id && !*models.effort);
  J *history = json_tokener_parse(
      "{\"data\":[{\"items\":[{\"type\":\"agentMessage\",\"text\":\"Second\"}]}"
      ",{\"items\":[{\"type\":\"agentMessage\",\"text\":\"First\"}]}]}");
  restore_conversation(history);
  assert(exchange_count == 1 && !strcmp(chat.reply, "Second") &&
         !strcmp(exchanges[0].reply, "First"));
  json_object_put(history);
  json_object_put(list);
  verify_screen();
  action(NEW_CHAT);
  assert(!exchange_count);
  puts("PASS effort constraints, sticky choice, stale models, drafts and "
       "multiple turns");
}
static void verify_settings(void) {
  for (int j = 0; j < 2; j++) {
    W = j ? 768 : 1024;
    H = j ? 984 : 728;
    discard(&canvas);
    canvas = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
    go(SETTINGS);
    action(j ? MODE_DARK : MODE_LIGHT);
    scroll_settings(0);
    verify_screen();
    int old = section;
    begin(120, 456);
    motion(120, 220);
    end(120, 220, false);
    assert(settings_offset == 236 && section == old);
    advance_rail(ms() + 300);
    assert(settings_offset > 236);
    advance_rail(ms() + 3000);
    assert(!rail.physics.coast);
    retarget_rail();
    for (int k = 0; k < nh; k++)
      if (menu_choice(hits[k].id)) {
        int target = hits[k].id;
        tap(target);
        assert(section == target - OPTION);
        break;
      }
    verify_screen();
    for (int i = 0; i < COUNT(topics); i++) {
      action(OPTION + topics[i].id);
      assert(section == topics[i].id);
      verify_screen();
    }
    settings_section(GENERAL);
    verify_screen();
    tap(SET_SEARCH);
    add("transparency");
    verify_screen();
    tap(RESULT);
    assert(section == ACCESSIBILITY && !panel);
    verify_screen();
    tap(TRANSPARENCY);
    tap(BOLD_TYPE);
    tap(LARGE_TYPE);
    tap(CONTRAST);
    for (int i = 0; i < COUNT(topics); i++) {
      settings_section(topics[i].id);
      verify_screen();
    }
    settings_section(HOME_SETTINGS);
    verify_screen();
    tap(OPEN_WIDGETS);
    verify_screen();
    assert(page == HOME && desk.gallery == ADD_WIDGET);
    tap(CLOSE_GALLERY);
    action(FINISH_EDIT);
    go(SETTINGS);
    settings_section(TIME_DATE);
    verify_screen();
    tap(START_LATER);
    assert(dark_from == 20 + j);
    action(MODE_AUTO);
    tm.tm_hour = dark_from;
    update_colors();
    assert(dark && icon_dark());
    tm.tm_hour = dark_until;
    update_colors();
    assert(!dark && !icon_dark());
  }
  puts("PASS Settings sections, scoped search, accessibility, appearance "
       "schedule and Home editing in both orientations");
}
static void verify_durable(void) {
  // This path writes only the disposable directory created by main.
  assert(strcmp(config, CONFIG));
  offline = false;
  assert(store_layout("old") && store_layout("intermediate") &&
         store_layout("newest"));
  char result[64];
  load_layout(result, sizeof result);
  assert(g_str_has_prefix(result, "newest"));
  int64_t limit = ms() + 20000;
  while (home_write.data && ms() < limit) {
    poll_layout_write();
    g_usleep(1000);
  }
  assert(!home_write.data);
  load_layout(result, sizeof result);
  assert(!strcmp(result, "newest"));
  offline = true;
  puts("PASS ordered async Home writes and newest layout restored");
}
static void verify_stream(void) {
  go(CODEX);
  chat.task = ASK;
  strcpy(chat.thread, "demo");
  strcpy(chat.question, "Question");
  *chat.reply = 0;
  chat.last_paint = ms();
  chat.deadline = ms() + 5;
  dirty = false;
  consume_line("{\"method\":\"item/agentMessage/"
               "delta\",\"params\":{\"threadId\":\"demo\",\"delta\":\"One\"}}");
  assert(!strcmp(chat.reply, "One") && chat.redraw &&
         chat.deadline > ms() + 500000);
  consume_line("{\"method\":\"item/"
               "completed\",\"params\":{\"threadId\":\"demo\",\"item\":{"
               "\"type\":\"agentMessage\",\"text\":\"Ready\"}}}");
  assert(!strcmp(chat.reply, "Ready") && !chat.redraw && dirty);
  chat.task = REOPEN;
  strcpy(chat.pending_thread, "second");
  disconnect_chat("Cancelled");
  assert(!strcmp(chat.thread, "demo") && !*chat.pending_thread);
  action(NEW_CHAT);
  puts("PASS streaming coalescence, activity deadline and cancelled resume");
}
int main(void) {
  char dir[] = "./surface-XXXXXX";
  config = mkdtemp(dir);
  assert(config);
  offline = true;
  inter();
  prefs();
  tick();
  // Driver hints belong only to the desktop. Preserve an explicit user value.
  g_setenv("SGX_LINEAR_TEX", "1", TRUE);
  launcher_texture_mode = true;
  char **env = application_environment();
  assert(!g_environ_getenv(env, "SGX_LINEAR_TEX"));
  g_strfreev(env);
  launcher_texture_mode = false;
  env = application_environment();
  assert(!strcmp(g_environ_getenv(env, "SGX_LINEAR_TEX"), "1"));
  g_strfreev(env);
  g_unsetenv("SGX_LINEAR_TEX");
  W = 1024;
  H = 728;
  canvas = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  verify_catalog();
  verify_models();
  verify_settings();
  verify_durable();
  verify_stream();
  return 0;
}
