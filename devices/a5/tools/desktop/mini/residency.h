// Home and the lock must be able to process input while a game is saving.
// Protect only mapped program and display-transport code on the P105.
// File-backed pages are shared. Do not prefault them, copy an image into
// tmpfs, or lock textures, app state, browser data or a parent's heap.
#include <link.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#if defined(__arm__) && defined(SYS_mlock2) && defined(MLOCK_ONFAULT)
static int retain_loads(struct dl_phdr_info *info, size_t size, void *data) {
  (void)size;
  size_t *remaining = data;
  const char *path = info->dlpi_name;
  if (path && *path && strcmp(path, "/proc/self/exe") &&
      !strstr(path, "/cascadia-mini") && !strstr(path, "/cascadia-lockscreen") &&
      !strstr(path, "/ld-musl-armhf.so") && !strstr(path, "/libc.musl-armhf.so") &&
      !strstr(path, "/libwayland-client.so"))
    return 0;
  for (int i = 0; i < info->dlpi_phnum; ++i) {
    const ElfW(Phdr) *p = info->dlpi_phdr + i;
    if (p->p_type != PT_LOAD || (p->p_flags & PF_W) || !p->p_filesz ||
        p->p_filesz > *remaining)
      continue;
    void *start = (void *)(info->dlpi_addr + p->p_vaddr);
    if (!syscall(SYS_mlock2, start, p->p_filesz, MLOCK_ONFAULT))
      *remaining -= p->p_filesz;
  }
  return 0;
}
static void retain_controls(void) {
  size_t remaining = 1408 * 1024;
  dl_iterate_phdr(retain_loads, &remaining);
}
#else
static void retain_controls(void) {}
#endif
