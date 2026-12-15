// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <stdbool.h>
#include <stdint.h>

// Keep selection and decoding in agreement, including portrait video. The
// coded H.264 buffer can be padded beyond the visible 1080-line picture.
enum { OP_MAX_CODED_PIXELS = 1920 * 1088 };
static inline bool op_dimensions(int w, int h) {
  return w > 0 && h > 0 && w <= 1920 && h <= 1920 && (w <= 1080 || h <= 1080);
}
