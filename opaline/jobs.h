// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "client.h"
#include <cairo.h>
enum { OP_PHOTO = 20 };
typedef struct OpResult {
  int request;
  char query[513], error[140];
  OpPage *page;
  OpStream *stream;
  cairo_surface_t *thumb;
} OpResult;
// The single network worker owns connections and JPEG decoding. UI controls
// never wait for a request or a thumbnail to finish.
bool op_jobs_start(void);
void op_jobs_stop(void);
void op_jobs_cancel(void);
void op_load(int request, const char *value, const char *more);
bool op_thumbnail(const char *video);
OpResult *op_result(void);
void op_result_free(OpResult *result);
