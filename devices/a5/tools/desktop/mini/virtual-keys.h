// The four requests of virtual-keyboard-unstable-v1. Bind optionally, so the
// recovery session and offline previews do not depend on a virtual seat.
static const struct wl_message vk_requests[] = {{"keymap", "uhu", NULL},
                                                {"key", "uuu", NULL},
                                                {"modifiers", "uuuu", NULL},
                                                {"destroy", "", NULL}};
static const struct wl_interface key_iface = {
    "zwp_virtual_keyboard_v1", 1, 4, vk_requests, 0, NULL};
static const struct wl_interface *manager_types[] = {&wl_seat_interface,
                                                     &key_iface};
static const struct wl_message manager_requests[] = {
    {"create_virtual_keyboard", "on", manager_types}};
static const struct wl_interface manager_iface = {
    "zwp_virtual_keyboard_manager_v1", 1, 1, manager_requests, 0, NULL};
static struct wl_proxy *vk_manager, *vk;
static struct xkb_keymap *keyboard_map;
static void stop_keys(void) {
  if (vk) {
    wl_proxy_marshal_flags(vk, 3, NULL, 1, WL_MARSHAL_FLAG_DESTROY);
    vk = NULL;
  }
  if (keyboard_map)
    xkb_keymap_unref(keyboard_map);
  keyboard_map = NULL;
}
static bool start_keys(void) {
  if (!vk_manager || !seat)
    return false;
  if (!xc)
    xc = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
  const struct xkb_rule_names rules = {.layout = "us", .options = ""};
  keyboard_map =
      xkb_keymap_new_from_names(xc, &rules, XKB_KEYMAP_COMPILE_NO_FLAGS);
  if (!keyboard_map)
    return false;
  char *original =
      xkb_keymap_get_as_string(keyboard_map, XKB_KEYMAP_FORMAT_TEXT_V1);
  if (!original) {
    stop_keys();
    return false;
  }
  // Preserve all ordinary US shortcuts. Add the secondary Unicode legends
  // to unused extended codes in this virtual keyboard's private keymap.
  char *syms = strstr(original, "xkb_symbols"),
       *tail = syms ? strstr(syms, "\n};") : NULL;
  if (tail) {
    GString *s = g_string_new_len(original, tail - original);
    int code = 256;
    for (const char *p = "ãéêíóúâõáçàÁÉÍÓÚÃÕÇ–€£¥•§°…¿¡«»÷×"; *p;
         p = g_utf8_next_char(p)) {
      const char *name = NULL;
      while (code < 700 && !name)
        name = xkb_keymap_key_get_name(keyboard_map, code++);
      if (name)
        g_string_append_printf(s, "\n replace key <%s> { [ U%04X ] };", name,
                               g_utf8_get_char(p));
    }
    g_string_append(s, tail);
    struct xkb_keymap *extended = xkb_keymap_new_from_string(
        xc, s->str, XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS);
    if (extended) {
      xkb_keymap_unref(keyboard_map);
      keyboard_map = extended;
    }
    g_string_free(s, true);
  }
  free(original);
  char *text =
      xkb_keymap_get_as_string(keyboard_map, XKB_KEYMAP_FORMAT_TEXT_V1);
  int fd = memfd_create("vela-keys", MFD_CLOEXEC);
  size_t n = text ? strlen(text) + 1 : 0;
  if (n && fd >= 0 && write(fd, text, n) == (ssize_t)n) {
    lseek(fd, 0, SEEK_SET);
    vk = wl_proxy_marshal_flags(vk_manager, 0, &key_iface, 1, 0, seat, NULL);
    if (vk)
      wl_proxy_marshal_flags(vk, 0, NULL, 1, 0, 1u, fd, (uint32_t)n);
  }
  free(text);
  if (fd >= 0)
    close(fd);
  if (!vk)
    stop_keys();
  return vk != NULL;
}
static void external_key(int id, bool alternate) {
  if (!vk || locked || session_lock())
    return;
  int code = id - EDIT;
  bool ctrl = id == K_UNDO || id == K_REDO || id == K_PASTE;
  xkb_keysym_t wanted = id == K_UNDO    ? XKB_KEY_z
                        : id == K_REDO  ? XKB_KEY_z
                        : id == K_PASTE ? XKB_KEY_v
                        : id == K_TAB   ? XKB_KEY_Tab
                        : code == 31    ? XKB_KEY_BackSpace
                        : code == 33    ? XKB_KEY_space
                        : code == 34    ? XKB_KEY_Return
                                        : XKB_KEY_NoSymbol;
  if (!wanted && code >= 0 && code < 30)
    wanted = xkb_utf32_to_keysym(g_utf8_get_char(legend(code, alternate)));
  if (!wanted)
    return;
  uint32_t mask =
      ctrl ? 1u << xkb_keymap_mod_get_index(keyboard_map, XKB_MOD_NAME_CTRL)
           : 0;
  for (xkb_keycode_t k = 9; k <= xkb_keymap_max_keycode(keyboard_map); k++) {
    for (unsigned int l = 0;
         l < MIN(2u, xkb_keymap_num_levels_for_key(keyboard_map, k, 0)); l++) {
      const xkb_keysym_t *syms;
      if (xkb_keymap_key_get_syms_by_level(keyboard_map, k, 0, l, &syms) != 1 ||
          *syms != wanted)
        continue;
      if (l || id == K_REDO)
        mask |=
            1u << xkb_keymap_mod_get_index(keyboard_map, XKB_MOD_NAME_SHIFT);
      if (mask)
        wl_proxy_marshal_flags(vk, 2, NULL, 1, 0, mask, 0u, 0u, 0u);
      uint32_t now = ms();
      wl_proxy_marshal_flags(vk, 1, NULL, 1, 0, now, k - 8, 1u);
      wl_proxy_marshal_flags(vk, 1, NULL, 1, 0, now, k - 8, 0u);
      if (mask)
        wl_proxy_marshal_flags(vk, 2, NULL, 1, 0, 0u, 0u, 0u, 0u);
      if (!symbol && !ctrl)
        shift = false;
      return;
    }
  }
}
