#pragma once
#include <dlfcn.h>
#include <stdbool.h>
// Use libjpeg-turbo's native BGRX path on little-endian ARM. Resolve symbols
// on the first photo, so even the JPEG library stays out of an idle launcher.
#if __has_include(<jpeglib.h>) && G_BYTE_ORDER==G_LITTLE_ENDIAN
#include <setjmp.h>
#include <jpeglib.h>
#ifdef JCS_EXTENSIONS
#define FAST_PHOTOS
static struct {
  void *lib;
  __typeof__(&jpeg_std_error) errors;
  __typeof__(&jpeg_CreateCompress) encoder;
  __typeof__(&jpeg_destroy_compress) drop_encoder;
  __typeof__(&jpeg_mem_dest) output;
  __typeof__(&jpeg_set_defaults) setup;
  __typeof__(&jpeg_set_quality) quality;
  __typeof__(&jpeg_start_compress) start;
  __typeof__(&jpeg_write_scanlines) write;
  __typeof__(&jpeg_finish_compress) finish;
  __typeof__(&jpeg_CreateDecompress) decoder;
  __typeof__(&jpeg_destroy_decompress) drop_decoder;
  __typeof__(&jpeg_mem_src) input;
  __typeof__(&jpeg_read_header) header;
  __typeof__(&jpeg_start_decompress) read_start;
  __typeof__(&jpeg_read_scanlines) read;
  __typeof__(&jpeg_finish_decompress) read_finish;
} jpeg;
struct safe_jpeg {
  struct jpeg_error_mgr error;
  jmp_buf failed;
};
static void jpeg_failure(j_common_ptr p) {
  struct safe_jpeg *j = (struct safe_jpeg *)p->err;
  longjmp(j->failed, 1);
}
static bool photo_codec(void) {
  if (jpeg.lib)
    return true;
  void *lib = dlopen(JPEG_LIB_VERSION == 80 ? "libjpeg.so.8" : "libjpeg.so.62",
                     RTLD_LOCAL | RTLD_NOW);
  if (!lib)
    return false;
#define RESOLVE_JPEG(member, symbol)                                           \
  if (!(jpeg.member = dlsym(lib, "jpeg_" #symbol))) {                          \
    dlclose(lib);                                                              \
    return false;                                                              \
  }
  RESOLVE_JPEG(errors, std_error)
  RESOLVE_JPEG(encoder, CreateCompress)
  RESOLVE_JPEG(drop_encoder, destroy_compress)
  RESOLVE_JPEG(output, mem_dest)
  RESOLVE_JPEG(setup, set_defaults)
  RESOLVE_JPEG(quality, set_quality)
  RESOLVE_JPEG(start, start_compress)
  RESOLVE_JPEG(write, write_scanlines)
  RESOLVE_JPEG(finish, finish_compress)
  RESOLVE_JPEG(decoder, CreateDecompress)
  RESOLVE_JPEG(drop_decoder, destroy_decompress)
  RESOLVE_JPEG(input, mem_src)
  RESOLVE_JPEG(header, read_header)
  RESOLVE_JPEG(read_start, start_decompress)
  RESOLVE_JPEG(read, read_scanlines)
  RESOLVE_JPEG(read_finish, finish_decompress)
#undef RESOLVE_JPEG
  jpeg.lib = lib;
  return true;
}
static inline bool encode_photo(cairo_surface_t *s, char **jpg, gsize *len,
                                const char *quality) {
  if (!s || cairo_surface_status(s) || !photo_codec())
    return false;
  struct jpeg_compress_struct *c = g_new0(struct jpeg_compress_struct, 1);
  struct safe_jpeg j;
  unsigned long n = 0;
  c->err = jpeg.errors(&j.error);
  j.error.error_exit = jpeg_failure;
  if (setjmp(j.failed)) {
    jpeg.drop_encoder(c);
    g_free(c);
    g_free(*jpg);
    *jpg = NULL;
    return false;
  }
  jpeg.encoder(c, JPEG_LIB_VERSION, sizeof *c);
  jpeg.output(c, (unsigned char **)jpg, &n);
  c->image_width = cairo_image_surface_get_width(s);
  c->image_height = cairo_image_surface_get_height(s);
  c->in_color_space = JCS_EXT_BGRX;
  c->input_components = 4;
  jpeg.setup(c);
  jpeg.quality(c, atoi(quality), TRUE);
  jpeg.start(c, TRUE);
  cairo_surface_flush(s);
  while (c->next_scanline < c->image_height) {
    JSAMPROW row = cairo_image_surface_get_data(s) +
                   c->next_scanline * cairo_image_surface_get_stride(s);
    jpeg.write(c, &row, 1);
  }
  jpeg.finish(c);
  jpeg.drop_encoder(c);
  g_free(c);
  *len = n;
  return n > 0;
}
static cairo_surface_t *load_jpeg(const void *data, gsize len, int edge) {
  if (!photo_codec() || len < 5 || len > 32 * 1024 * 1024)
    return NULL;
  struct jpeg_decompress_struct *c = g_new0(struct jpeg_decompress_struct, 1);
  struct safe_jpeg j;
  cairo_surface_t *volatile image = NULL;
  c->err = jpeg.errors(&j.error);
  j.error.error_exit = jpeg_failure;
  if (setjmp(j.failed)) {
    jpeg.drop_decoder(c);
    g_free(c);
    if (image)
      cairo_surface_destroy(image);
    return NULL;
  }
  jpeg.decoder(c, JPEG_LIB_VERSION, sizeof *c);
  jpeg.input(c, data, len);
  if (jpeg.header(c, TRUE) != JPEG_HEADER_OK || !c->image_height ||
      c->image_width > 12000 || c->image_height > 12000 ||
      c->image_height * c->image_width > 32000000 || c->progressive_mode)
    longjmp(j.failed, 1);
  c->scale_num = 1;
  c->scale_denom = 1;
  while (MAX(c->image_width, c->image_height) / c->scale_denom >
             (unsigned)edge * 1.6 &&
         c->scale_denom < 8)
    c->scale_denom *= 2;
  c->out_color_space = JCS_EXT_BGRX;
  c->do_fancy_upsampling = FALSE;
  jpeg.read_start(c);
  image = cairo_image_surface_create(CAIRO_FORMAT_RGB24, c->output_width,
                                     c->output_height);
  if (cairo_surface_status(image))
    longjmp(j.failed, 1);
  while (c->output_scanline < c->output_height) {
    JSAMPROW row = cairo_image_surface_get_data(image) +
                   c->output_scanline * cairo_image_surface_get_stride(image);
    if (!jpeg.read(c, &row, 1))
      longjmp(j.failed, 1);
  }
  jpeg.read_finish(c);
  jpeg.drop_decoder(c);
  g_free(c);
  cairo_surface_mark_dirty(image);
  return image;
}
#endif
#endif
