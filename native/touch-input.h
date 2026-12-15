// The same contact number is used from begin through end or cancel. Reuse a
// vacated slot immediately, independent of the compositor's sequence pointer.
enum { VELA_FINGERS = 10 };
struct app_contact {
  GdkEventSequence *sequence;
  double x, y;
};
static struct {
  struct app_contact point[VELA_FINGERS];
  int count;
  bool multiple, mouse;
  double mx, my;
} fingers;

static void send_touch(const char *phase, int slot, double x, double y, int w,
                       int h) {
  lua_getglobal(vm, "touch");
  lua_pushstring(vm, phase);
  lua_pushinteger(vm, slot);
  lua_pushnumber(vm, x);
  lua_pushnumber(vm, y);
  lua_pushinteger(vm, w);
  lua_pushinteger(vm, h);
  in_tap = !strcmp(phase, "end");
  call(6);
  in_tap = false;
}
static void send_tap(double x, double y, int w, int h) {
  lua_getglobal(vm, "tap");
  lua_pushnumber(vm, x);
  lua_pushnumber(vm, y);
  lua_pushinteger(vm, w);
  lua_pushinteger(vm, h);
  in_tap = true;
  call(4);
  in_tap = false;
}
static void clear_contacts(int w, int h) {
  if (accepts_touch) {
    for (int i = 0; i < VELA_FINGERS; i++) {
      struct app_contact *p = fingers.point + i;
      if (p->sequence && !controls.owner[i + 1])
        send_touch("cancel", i + 1, p->x, p->y, w, h);
    }
    if (fingers.mouse && !controls.owner[0])
      send_touch("cancel", 0, fingers.mx, fingers.my, w, h);
  }
  controls_cancel();
  memset(&fingers, 0, sizeof fingers);
}
static gboolean dispatch_touch(GdkEventTouch *event, int w, int h) {
  if (event->type == GDK_TOUCH_CANCEL) {
    clear_contacts(w, h);
    return TRUE;
  }
  if (!event->sequence)
    return FALSE;
  int slot = -1;
  for (int i = 0; i < VELA_FINGERS; i++) {
    if (fingers.point[i].sequence == event->sequence) {
      if (event->type == GDK_TOUCH_BEGIN)
        return TRUE;
      slot = i;
      break;
    }
    if (slot < 0 && !fingers.point[i].sequence &&
        event->type == GDK_TOUCH_BEGIN)
      slot = i;
  }
  if (slot < 0)
    return TRUE;
  struct app_contact *p = fingers.point + slot;
  *p = (struct app_contact){event->sequence, event->x, event->y};
  bool begin = event->type == GDK_TOUCH_BEGIN,
       end = event->type == GDK_TOUCH_END;
  if (begin)
    fingers.multiple = ++fingers.count > 1;
  bool consumed = control_input(slot + 1, begin, end, p->x, p->y, control_ms());
  if (!consumed && accepts_touch)
    send_touch(begin ? "begin"
               : end ? "end"
                     : "move",
               slot + 1, p->x, p->y, w, h);
  else if (!consumed && end && !fingers.multiple)
    send_tap(p->x, p->y, w, h);
  if (end) {
    p->sequence = NULL;
    if (!--fingers.count)
      fingers.multiple = false;
  }
  return TRUE;
}
static gboolean finger_event(GtkWidget *canvas, GdkEventTouch *event,
                             gpointer unused) {
  gboolean handled =
      dispatch_touch(event, gtk_widget_get_allocated_width(canvas),
                     gtk_widget_get_allocated_height(canvas));
  if ((accepts_touch && !control_at(event->x, event->y)) ||
      event->type == GDK_TOUCH_END || event->type == GDK_TOUCH_CANCEL)
    gtk_widget_queue_draw(canvas);
  return handled;
}
static gboolean pointer_event(GtkWidget *canvas, GdkEvent *event,
                              gpointer unused) {
  if (gdk_event_get_pointer_emulated(event) || fingers.count)
    return TRUE;
  int w = gtk_widget_get_allocated_width(canvas),
      h = gtk_widget_get_allocated_height(canvas);
  bool start = event->type == GDK_BUTTON_PRESS,
       end = event->type == GDK_BUTTON_RELEASE;
  if (event->type == GDK_MOTION_NOTIFY) {
    if (!fingers.mouse || (!accepts_touch && !controls.owner[0]))
      return FALSE;
  } else if ((!start && !end) || event->button.button != 1)
    return FALSE;
  if (!gdk_event_get_coords(event, &fingers.mx, &fingers.my))
    return FALSE;
  if (start)
    fingers.mouse = true;
  if (!fingers.mouse)
    return FALSE;
  bool consumed =
      control_input(0, start, end, fingers.mx, fingers.my, control_ms());
  if (!consumed && accepts_touch)
    send_touch(start ? "begin"
               : end ? "end"
                     : "move",
               0, fingers.mx, fingers.my, w, h);
  else if (!consumed && end)
    send_tap(fingers.mx, fingers.my, w, h);
  if (end)
    fingers.mouse = false;
  if (!consumed)
    gtk_widget_queue_draw(canvas);
  return TRUE;
}
static void map_canvas(GtkWidget *canvas, gpointer unused) {
  // GTK may otherwise drop updates from one contact when two fingers
  // move within one display interval. Drawing is still frame-coalesced.
  GdkWindow *surface = gtk_widget_get_window(canvas);
  GdkWindow *top = gtk_widget_get_window(gtk_widget_get_toplevel(canvas));
  if (top && accepts_touch)
    gdk_window_set_event_compression(top, FALSE);
  if (surface && accepts_touch)
    gdk_window_set_event_compression(surface, FALSE);
}
static void hide_canvas(GtkWidget *canvas, gpointer unused) {
  clear_contacts(gtk_widget_get_allocated_width(canvas),
                 gtk_widget_get_allocated_height(canvas));
}
