// SPDX-License-Identifier: GPL-3.0-only
#include "jobs.h"
#include <SDL.h>
#include <glib.h>
#include <jpeglib.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct jpeg_task {
  struct jpeg_error_mgr error;
  struct jpeg_decompress_struct image;
  jmp_buf escape;
  cairo_surface_t *surface;
};
static void broken_jpeg(j_common_ptr c) {
  struct jpeg_task *t = (struct jpeg_task *)c->err;
  longjmp(t->escape, 1);
}
static void quiet_jpeg(j_common_ptr c) { (void)c; }
static cairo_surface_t *decode(unsigned char *bytes, size_t n) {
  if (!bytes || !n)
    return NULL;
  struct jpeg_task *t = g_new0(struct jpeg_task, 1);
  struct jpeg_decompress_struct *d = &t->image;
  d->err = jpeg_std_error(&t->error);
  t->error.error_exit = broken_jpeg;
  t->error.output_message = quiet_jpeg;
  if (setjmp(t->escape)) {
    jpeg_destroy_decompress(d);
    if (t->surface)
      cairo_surface_destroy(t->surface);
    g_free(t);
    return NULL;
  }
  jpeg_create_decompress(d);
  jpeg_mem_src(d, bytes, n);
  if (jpeg_read_header(d, TRUE) != JPEG_HEADER_OK || !d->image_width ||
      !d->image_height || d->image_width > 640 || d->image_height > 480 ||
      d->num_components > 3)
    broken_jpeg((j_common_ptr)d);
  d->out_color_space = JCS_EXT_BGRX;
  d->do_fancy_upsampling = FALSE;
  d->dct_method = JDCT_IFAST;
  if (d->image_width > 320)
    d->scale_denom = 2;
  jpeg_start_decompress(d);
  t->surface = cairo_image_surface_create(CAIRO_FORMAT_RGB24, d->output_width,
                                          d->output_height);
  if (cairo_surface_status(t->surface))
    broken_jpeg((j_common_ptr)d);
  unsigned char *p = cairo_image_surface_get_data(t->surface);
  size_t stride = cairo_image_surface_get_stride(t->surface);
  while (d->output_scanline < d->output_height) {
    JSAMPROW line = p + stride * d->output_scanline;
    if (jpeg_read_scanlines(d, &line, 1) != 1)
      broken_jpeg((j_common_ptr)d);
  }
  jpeg_finish_decompress(d);
  jpeg_destroy_decompress(d);
  cairo_surface_mark_dirty(t->surface);
  cairo_surface_t *s = t->surface;
  g_free(t);
  return s;
}

struct pending {
  int serial, request;
  char value[513], cursor[OP_TOKEN];
};
static struct {
  GThread *thread;
  GMutex lock;
  GCond wait;
  int generation;
  bool stop, busy, queued;
  struct pending next;
  OpResult *result;
} queue;
void op_result_free(OpResult *r) {
  if (!r)
    return;
  if (r->thumb)
    cairo_surface_destroy(r->thumb);
  g_free(r->stream);
  g_free(r->page);
  g_free(r);
}
static bool interrupted(void *token) {
  return g_atomic_int_get(&queue.generation) != *(int *)token;
}
static gpointer worker(gpointer unused) {
  (void)unused;
  OpHttp h = {0};
  op_http_init(&h);
  g_mutex_lock(&queue.lock);
  while (!queue.stop) {
    if (!queue.queued || queue.result) {
      g_cond_wait(&queue.wait, &queue.lock);
      continue;
    }
    struct pending item = queue.next;
    queue.queued = false;
    queue.busy = true;
    g_mutex_unlock(&queue.lock);
    h.token = &item.serial;
    h.cancelled = interrupted;
    OpResult *r = g_new0(OpResult, 1);
    r->request = item.request;
    g_strlcpy(r->query, item.value, sizeof r->query);
    if (item.request == OP_PHOTO) {
      size_t size = 0;
      unsigned char *data = op_picture(&h, item.value, &size);
      if (!interrupted(&item.serial))
        r->thumb = decode(data, size);
      free(data);
    } else {
      if (item.request == OP_STREAM)
        r->stream = g_new0(OpStream, 1);
      r->page = g_new0(OpPage, 1);
      if (!op_request(&h, item.request, item.value, item.cursor, r->page,
                      r->stream)) {
        g_strlcpy(r->error,
                  h.message[0] ? h.message : "Couldn’t load this item.",
                  sizeof r->error);
      }
    }
    g_mutex_lock(&queue.lock);
    queue.busy = false;
    if (interrupted(&item.serial) || queue.stop)
      op_result_free(r);
    else {
      queue.result = r;
      SDL_Event event = {.type = SDL_USEREVENT};
      SDL_PushEvent(&event);
    }
  }
  g_mutex_unlock(&queue.lock);
  op_http_clear(&h);
  return NULL;
}
bool op_jobs_start(void) {
  queue.thread = g_thread_try_new("opaline-fetch", worker, NULL, NULL);
  return queue.thread != NULL;
}
static void cancel_locked(void) {
  g_atomic_int_inc(&queue.generation);
  g_clear_pointer(&queue.result, op_result_free);
  queue.queued = false;
}
void op_jobs_cancel(void) {
  g_mutex_lock(&queue.lock);
  cancel_locked();
  g_mutex_unlock(&queue.lock);
}
void op_jobs_stop(void) {
  g_mutex_lock(&queue.lock);
  cancel_locked();
  queue.stop = true;
  g_cond_signal(&queue.wait);
  g_mutex_unlock(&queue.lock);
  if (queue.thread)
    g_thread_join(queue.thread);
  queue.thread = NULL;
  g_cond_clear(&queue.wait);
  g_mutex_clear(&queue.lock);
}
static void schedule(int request, const char *value, const char *cursor) {
  queue.next.request = request;
  queue.next.serial = g_atomic_int_get(&queue.generation);
  g_strlcpy(queue.next.value, value, sizeof queue.next.value);
  g_strlcpy(queue.next.cursor, cursor ? cursor : "", sizeof queue.next.cursor);
  queue.queued = true;
  g_cond_signal(&queue.wait);
}
void op_load(int request, const char *value, const char *cursor) {
  g_mutex_lock(&queue.lock);
  cancel_locked();
  schedule(request, value, cursor);
  g_mutex_unlock(&queue.lock);
}
bool op_thumbnail(const char *id) {
  bool ok = false;
  g_mutex_lock(&queue.lock);
  if (!queue.queued && !queue.busy && !queue.result) {
    schedule(OP_PHOTO, id, NULL);
    ok = true;
  }
  g_mutex_unlock(&queue.lock);
  return ok;
}
OpResult *op_result(void) {
  g_mutex_lock(&queue.lock);
  OpResult *r = queue.result;
  if (r) {
    queue.result = NULL;
    g_cond_signal(&queue.wait);
  }
  g_mutex_unlock(&queue.lock);
  return r;
}
