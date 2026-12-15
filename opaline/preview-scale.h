// SPDX-License-Identifier: GPL-3.0-only
// Box-filter 2:1 in the decoder's YUV space. Use only when the actual
// fitted video is at most half the source width and height. In particular
// this avoids uploading a 3 MiB frame to display a 768 x 432 picture.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

static bool half_fits(int w, int h, int view_w, int view_h) {
  if (w < 4 || h < 4 || (w & 3) || (h & 3) || view_w <= 0 || view_h <= 0)
    return false;
  return (int64_t)w * h > 960 * 540 && (view_w <= w / 2 || view_h <= h / 2);
}
static void half_plane(uint8_t *out, const uint8_t *src, int pitch, int w,
                       int h) {
  for (int y = 0; y < h; y += 2) {
    const uint8_t *first = src + (ptrdiff_t)y * pitch, *second = first + pitch;
    int x = 0;
#ifdef __ARM_NEON
    for (; x + 16 <= w; x += 16) {
      uint16x8_t a = vpaddlq_u8(vld1q_u8(first + x));
      uint16x8_t b = vpaddlq_u8(vld1q_u8(second + x));
      vst1_u8(out + x / 2, vrshrn_n_u16(vaddq_u16(a, b), 2));
    }
#endif
    for (; x < w; x += 2)
      out[x / 2] =
          (first[x] + first[x + 1] + second[x] + second[x + 1] + 2) >> 2;
    out += w / 2;
  }
}
static void half_uv(uint8_t *u, uint8_t *v, const uint8_t *src, int pitch,
                    int w, int h) {
  for (int y = 0; y < h; y += 2) {
    const uint8_t *a = src + (ptrdiff_t)y * pitch, *b = a + pitch;
    int x = 0;
#ifdef __ARM_NEON
    for (; x + 32 <= w; x += 32) {
      uint8x16x2_t top = vld2q_u8(a + x), bottom = vld2q_u8(b + x);
      for (int i = 0; i < 2; i++) {
        uint16x8_t sum =
            vaddq_u16(vpaddlq_u8(top.val[i]), vpaddlq_u8(bottom.val[i]));
        vst1_u8((i ? v : u) + x / 4, vrshrn_n_u16(sum, 2));
      }
    }
#endif
    for (; x < w; x += 4) {
      u[x / 4] = (a[x] + b[x] + a[x + 2] + b[x + 2] + 2) >> 2;
      v[x / 4] = (a[x + 1] + b[x + 1] + a[x + 3] + b[x + 3] + 2) >> 2;
    }
    u += w / 4;
    v += w / 4;
  }
}
static void half_picture(OpFrame *f, uint8_t *out) {
  int w = f->width, h = f->height;
  for (int i = 0; i < 3; i++) {
    if (i == 1 && f->nv12) {
      uint8_t *v = out + (size_t)(w / 4) * (h / 4);
      half_uv(out, v, f->data[1], f->linesize[1], w, h / 2);
      f->data[1] = out;
      f->data[2] = v;
      f->linesize[1] = f->linesize[2] = w / 4;
      f->nv12 = false;
      break;
    }
    int pw = i ? w / 2 : w, ph = i ? h / 2 : h;
    half_plane(out, f->data[i], f->linesize[i], pw, ph);
    f->data[i] = out;
    f->linesize[i] = pw / 2;
    out += (size_t)(pw / 2) * (ph / 2);
  }
  f->width = w / 2;
  f->height = h / 2;
}
