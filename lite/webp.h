// SPDX-License-Identifier: GPL-2.0-or-later
// The base Alpine image has GTK. The WebP runtime is present on some
// installations only. Resolve it only when the first WebP image arrives.
#include <dlfcn.h>
static struct {
  bool checked, ready;
  __typeof__(&WebPGetFeaturesInternal) features;
  __typeof__(&WebPGetInfo) info;
  __typeof__(&WebPDecodeRGBAInto) rgba;
  __typeof__(&WebPDecodeBGRAInto) bgra;
  __typeof__(&WebPDecodeARGBInto) argb;
} lite_webp;
static bool lite_webp_open(void) {
  if (lite_webp.checked)
    return lite_webp.ready;
  lite_webp.checked = true;
  void *library = dlopen("libwebp.so.7", RTLD_LOCAL | RTLD_NOW);
  if (!library)
    return false;
  lite_webp.features = dlsym(library, "WebPGetFeaturesInternal");
  lite_webp.info = dlsym(library, "WebPGetInfo");
  lite_webp.rgba = dlsym(library, "WebPDecodeRGBAInto");
  lite_webp.bgra = dlsym(library, "WebPDecodeBGRAInto");
  lite_webp.argb = dlsym(library, "WebPDecodeARGBInto");
  lite_webp.ready = lite_webp.features && lite_webp.info && lite_webp.rgba &&
                    lite_webp.bgra && lite_webp.argb;
  if (!lite_webp.ready)
    dlclose(library);
  return lite_webp.ready;
}
#define WebPGetInfo(data, sz, w, h)                                            \
  (lite_webp_open() && lite_webp.info(data, sz, w, h))
#define WebPGetFeatures(data, sz, info)                                        \
  (lite_webp_open()                                                            \
       ? lite_webp.features(data, sz, info, WEBP_DECODER_ABI_VERSION)          \
       : VP8_STATUS_UNSUPPORTED_FEATURE)
#define WebPDecodeRGBAInto lite_webp.rgba
#define WebPDecodeBGRAInto lite_webp.bgra
#define WebPDecodeARGBInto lite_webp.argb
