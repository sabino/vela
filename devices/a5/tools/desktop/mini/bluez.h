// A private connection owns just this discovery session. Closing it releases
// discovery even on error. Never activate a powered-off adapter to get status.
#include <gio/gio.h>
static GVariant *blue_call(GDBusConnection *bus, const char *path,
                           const char *iface, const char *method,
                           GVariant *args) {
  return g_dbus_connection_call_sync(
      bus, "org.bluez", path, iface, method, args, NULL,
      G_DBUS_CALL_FLAGS_NO_AUTO_START, 2300, NULL, NULL);
}
static void blue_object(struct radios *r, const char *path,
                        GVariant *interfaces, bool nearby) {
  if (!strcmp(path, "/org/bluez/hci0")) {
    GVariant *a = g_variant_lookup_value(interfaces, "org.bluez.Adapter1",
                                         G_VARIANT_TYPE_VARDICT);
    if (!a)
      return;
    const char *name = NULL;
    gboolean powered = FALSE;
    g_variant_lookup(a, "Powered", "b", &powered);
    r->online = powered;
    if (g_variant_lookup(a, "Alias", "&s", &name))
      g_strlcpy(r->adapter, name, sizeof r->adapter);
    g_variant_unref(a);
    return;
  }
  if (!g_str_has_prefix(path, "/org/bluez/hci0/dev_"))
    return;
  GVariant *d = g_variant_lookup_value(interfaces, "org.bluez.Device1",
                                       G_VARIANT_TYPE_VARDICT);
  if (!d)
    return;
  const char *a = NULL, *name = NULL;
  gboolean paired = FALSE, connected = FALSE;
  gint16 db = 0;
  g_variant_lookup(d, "Paired", "b", &paired);
  g_variant_lookup(d, "Connected", "b", &connected);
  g_variant_lookup(d, "RSSI", "n", &db);
  if ((paired || connected || (nearby && db)) &&
      g_variant_lookup(d, "Address", "&s", &a) && valid_address(a)) {
    g_variant_lookup(d, "Alias", "&s", &name);
    struct peer *p = peer_entry(r, name && valid_label(name) ? name : a, a);
    if (p) {
      p->known = paired;
      p->connected = connected;
      p->signal = db;
      if (connected && !*r->linked)
        g_strlcpy(r->linked, p->name, sizeof r->linked);
    }
  }
  g_variant_unref(d);
}
static bool blue_snapshot(GDBusConnection *bus, struct radios *r, bool nearby) {
  GVariant *data = blue_call(bus, "/", "org.freedesktop.DBus.ObjectManager",
                             "GetManagedObjects", NULL);
  if (!data)
    return false;
  GVariantIter *iter;
  g_variant_get(data, "(a{oa{sa{sv}}})", &iter);
  const char *path;
  GVariant *interfaces;
  while (g_variant_iter_next(iter, "{&o@a{sa{sv}}}", &path, &interfaces)) {
    blue_object(r, path, interfaces, nearby);
    g_variant_unref(interfaces);
  }
  g_variant_iter_free(iter);
  g_variant_unref(data);
  return true;
}
static GDBusConnection *blue_bus(void) {
  char *addr = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
  if (!addr)
    return NULL;
  GDBusConnection *bus = g_dbus_connection_new_for_address_sync(
      addr,
      G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
          G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
      NULL, NULL, NULL);
  g_free(addr);
  return bus;
}
static bool pm_trusted_file(const char *path);
static void stop_blue_owner(guint32 pid);
static void blue_session(gpointer data) {
  (void)data;
  if (setsid() < 0)
    _exit(126);
}
static int blue_power_state(GDBusConnection *bus) {
  GVariant *v =
      blue_call(bus, "/org/bluez/hci0", "org.freedesktop.DBus.Properties",
                "Get", g_variant_new("(ss)", "org.bluez.Adapter1", "Powered"));
  if (!v)
    return -1;
  GVariant *flag = NULL;
  g_variant_get(v, "(v)", &flag);
  int state = flag && g_variant_is_of_type(flag, G_VARIANT_TYPE_BOOLEAN)
                  ? (int)g_variant_get_boolean(flag)
                  : -1;
  if (flag)
    g_variant_unref(flag);
  g_variant_unref(v);
  return state;
}
// Use BlueZ's actual Powered property. A bluetoothctl invocation can
// continue waiting for its timeout even after the controller is ready.
static bool blue_power(bool on) {
  bool running = tool_call(NULL, NULL, "pidof", "bluetoothd", NULL, NULL);
  if (!running && !on)
    return true;
  if (!running) {
    char *argv[] = {"/usr/lib/bluetooth/bluetoothd", NULL};
    const char *start_bus = "/usr/local/bin/cascadia-system-bus";
    if (!pm_trusted_file(argv[0]) || access("/sys/class/bluetooth/hci0", F_OK))
      return false;
    if (access("/run/dbus/system_bus_socket", F_OK) &&
        (!pm_trusted_file(start_bus) ||
         !tool_call(NULL, NULL, start_bus, NULL, NULL, NULL)))
      return false;
    if (!access(LOCK, F_OK) ||
        !g_spawn_async("/", argv, NULL,
                       G_SPAWN_STDOUT_TO_DEV_NULL | G_SPAWN_STDERR_TO_DEV_NULL,
                       blue_session, NULL, NULL, NULL))
      return false;
  }
  GDBusConnection *bus = blue_bus();
  if (!bus)
    return false;
  int state = -1;
  for (int n = 0; n < 60 && state < 0; n++) {
    state = blue_power_state(bus);
    if (state < 0)
      g_usleep(50000);
  }
  if (state >= 0 && state != on) {
    GVariant *response = blue_call(
        bus, "/org/bluez/hci0", "org.freedesktop.DBus.Properties", "Set",
        g_variant_new("(ssv)", "org.bluez.Adapter1", "Powered",
                      g_variant_new_boolean(on)));
    if (response)
      g_variant_unref(response);
    for (int i = 0; i < 20 && state != on; ++i) {
      g_usleep(50000);
      state = blue_power_state(bus);
    }
  }
  if (state == 0 && !on) {
    GVariant *owner = g_dbus_connection_call_sync(
        bus, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "GetConnectionUnixProcessID",
        g_variant_new("(s)", "org.bluez"), G_VARIANT_TYPE("(u)"),
        G_DBUS_CALL_FLAGS_NO_AUTO_START, 1000, NULL, NULL);
    if (owner) {
      guint32 pid = 0;
      g_variant_get(owner, "(u)", &pid);
      g_variant_unref(owner);
      stop_blue_owner(pid);
    }
  }
  g_dbus_connection_close_sync(bus, NULL, NULL);
  g_object_unref(bus);
  return state == on;
}
static bool blue_discover(struct request *q) {
  GDBusConnection *bus = blue_bus();
  if (!bus)
    return false;
  bool ok = blue_snapshot(bus, &q->result, false);
  if (ok)
    publish_status(q);
  if (ok && q->scan && q->result.online) {
    GVariant *start = blue_call(bus, "/org/bluez/hci0", "org.bluez.Adapter1",
                                "StartDiscovery", NULL);
    if (start) {
      g_variant_unref(start);
      for (int j = 0; j < 32 && !g_atomic_int_get(&q->cancel_scan) &&
                      (!q->cancel_on_lock || access(LOCK, F_OK) != 0);
           j++)
        g_usleep(100000);
      ok = blue_snapshot(bus, &q->result, true);
      GVariant *stop = blue_call(bus, "/org/bluez/hci0", "org.bluez.Adapter1",
                                 "StopDiscovery", NULL);
      if (stop)
        g_variant_unref(stop);
    } else
      ok = false;
  }
  g_dbus_connection_close_sync(bus, NULL, NULL);
  g_object_unref(bus);
  return ok;
}
