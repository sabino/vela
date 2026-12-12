#define main mini_main
#include "../devices/a5/tools/desktop/mini/mini.c"
#undef main
#include <assert.h>
int main(void) {
  curl_global_init(CURL_GLOBAL_DEFAULT);
  for (int i = 0; i < 6; i++) {
    fetch_package(GINT_TO_POINTER(i));
    if (!download) {
      fprintf(stderr, "No verified package for %s\n", ids[CONVERT + i]);
      return 2;
    }
    printf("%s %u bytes verified\n", ids[CONVERT + i], download->len);
    download->data[25] ^= 1;
    assert(!trusted((char *)download->data, download->len, i));
    g_byte_array_free(download, TRUE);
    download = NULL;
    download_ready = 0;
  }
}
