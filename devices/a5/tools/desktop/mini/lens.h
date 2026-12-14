// The H4 ISP boots at STREAMON and may take up to half a second to drain
// on STREAMOFF. Serialize both in one short-lived worker. The event loop
// remains free during start, lens changes, dismissal and automatic lock.
static struct {
  struct camera dev;
  GThread *thread;
  int lens;
  bool auto_rate;
  gint cancel, done;
} sensor = {.dev = {.fd = -1}};
static bool camera_indicator(void) { return cam.active || sensor.thread; }
static gpointer sensor_worker(gpointer unused) {
  if (sensor.lens >= 0 && !g_atomic_int_get(&sensor.cancel)) {
    if (!camera_open(&sensor.dev, sensor.lens, 640, 480, sensor.auto_rate,
                     &sensor.cancel) ||
        g_atomic_int_get(&sensor.cancel))
      camera_close(&sensor.dev);
  } else
    camera_close(&sensor.dev);
  g_atomic_int_set(&sensor.done, 1);
  return NULL;
}
static bool sensor_request(int lens) {
  sensor.lens = lens;
  sensor.auto_rate = cam.auto_rate || low_power;
  g_atomic_int_set(&sensor.done, 0);
  g_atomic_int_set(&sensor.cancel, 0);
  sensor.thread = g_thread_try_new("vela-lens", sensor_worker, NULL, NULL);
  if (!sensor.thread) {
    camera_close(&sensor.dev);
    return false;
  }
  return true;
}
static void camera_end(void) {
  if (recording_clip())
    finish_clip();
  if (cam.active)
    dirty = true;
  media_frame = false;
  if (sensor.thread)
    g_atomic_int_set(&sensor.cancel, 1);
  else if (cam.dev.fd >= 0) {
    sensor.dev = cam.dev;
    cam.dev = (struct camera){.fd = -1};
    sensor_request(-1);
  } else
    camera_close(&cam.dev);
  cam.active = cam.waiting = false;
  cam.snap = cam.at = cam.flash = 0;
}
static void camera_begin(void) {
  camera_end();
  if (offline || locked || covered || panel)
    return;
  if (num(pref("camera-disabled"), 0)) {
    message("Allow Camera in Privacy & Security.");
    return;
  }
  cam.at = ms();
  cam.stamp = -1;
  cam.active = true;
}
static bool sensor_poll(int64_t now) {
  if (cam.active &&
      (locked || covered || panel || (page != CAMERA && page != MAGNIFIER)))
    camera_end();
  if (sensor.thread && g_atomic_int_get(&sensor.done)) {
    g_thread_join(sensor.thread);
    sensor.thread = NULL;
    if (sensor.lens >= 0 && !g_atomic_int_get(&sensor.cancel) && cam.active) {
      if (sensor.dev.fd < 0) {
        cam.active = false;
        message("Camera unavailable. Close other camera apps.");
      } else {
        cam.dev = sensor.dev;
        sensor.dev = (struct camera){.fd = -1};
        cam.deadline = now + 6000;
        cam.at = now;
      }
    } else if (sensor.dev.fd >= 0) {
      // Cancellation can race with the last instruction of STREAMON.
      sensor_request(-1);
    }
  }
  if (!cam.active)
    return false;
  if (cam.dev.fd < 0) {
    if (!sensor.thread && !sensor_request(cam.lens)) {
      cam.active = false;
      message("Could not start Camera.");
    }
    return false;
  }
  return true;
}
static void sensor_shutdown(void) {
  camera_end();
  if (sensor.thread) {
    g_thread_join(sensor.thread);
    sensor.thread = NULL;
    camera_close(&sensor.dev);
  }
}
