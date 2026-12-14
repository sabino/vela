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
static bool blue_discover(struct request *q) {
  char *addr = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
  if (!addr)
    return false;
  GDBusConnection *bus = g_dbus_connection_new_for_address_sync(
      addr,
      G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT |
          G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION,
      NULL, NULL, NULL);
  g_free(addr);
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
      for (int j = 0; j < 32 && (!q->cancel_on_lock || access(LOCK, F_OK) != 0);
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
