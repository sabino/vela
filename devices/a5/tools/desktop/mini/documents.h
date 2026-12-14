// Files and Books share a small local browser. Work from a directory fd and
// refuse links when opening project content in the desktop process.
enum {
  DOC_PLACE = 7300,
  DOC_PARENT = 7310,
  DOC_MANAGER,
  DOC_PREV,
  DOC_NEXT,
  DOC_BACK,
  DOC_UP,
  DOC_DOWN,
  DOC_FONT,
  DOC_COPY,
  DOC_FOLDER,
  DOC_REFRESH,
  DOC_SHOW_PICTURES,
  DOC_CHOOSE = 7330
};
struct file_info {
  char *name;
  bool folder;
  off_t size;
};
static struct {
  int place, depth, start, count, selected, scroll, height, font;
  char names[16][256], base[512];
  struct file_info *items;
  char *text;
  int fd;
} files = {.fd = -1, .selected = -1, .font = 18};
static const char *shelves[] = {"Projects", "Documents", "Downloads",
                                "Pictures", "Music",     "Recordings",
                                "Books"};
static const int shelf_icons[] = {CODEX, FILES, WEB,  PHOTOS,
                                  MUSIC, MEMOS, BOOKS};
static int compare_files(const void *a, const void *b) {
  const struct file_info *x = a, *y = b;
  if (x->folder != y->folder)
    return x->folder ? -1 : 1;
  return g_ascii_strcasecmp(x->name, y->name);
}
static int file_rows(void) { return MAX(3, (H - 283) / 63); }
static void clear_files(void) {
  if (files.fd >= 0)
    close(files.fd);
  files.fd = -1;
  files.selected = -1;
  for (int i = 0; i < files.count; i++)
    g_free(files.items[i].name);
  g_clear_pointer(&files.items, g_free);
  files.count = 0;
  g_clear_pointer(&files.text, g_free);
  files.scroll = 0;
}
static bool readable_book(const char *name) {
  const char *ext = strrchr(name, '.');
  return ext &&
         (!g_ascii_strcasecmp(ext, ".txt") || !g_ascii_strcasecmp(ext, ".md") ||
          !g_ascii_strcasecmp(ext, ".markdown"));
}
static void browse_files(void) {
  clear_files();
  files.start = 0;
  const char *root = offline ? getenv("VELA_DEMO_FILES") : "/root";
  if (!root)
    return;
  if (!files.place && !offline)
    g_strlcpy(files.base, VELA_PROJECTS, sizeof files.base);
  else
    snprintf(files.base, sizeof files.base, "%s/%s", root,
             shelves[files.place]);
  int fd = open(files.base, O_DIRECTORY | O_CLOEXEC | O_RDONLY | O_NOFOLLOW);
  if (fd < 0)
    return;
  for (int j = 0; j < files.depth; j++) {
    int next = openat(fd, files.names[j],
                      O_DIRECTORY | O_CLOEXEC | O_RDONLY | O_NOFOLLOW);
    close(fd);
    if (next < 0)
      return;
    fd = next;
  }
  files.fd = fd;
  DIR *d = fdopendir(dup(fd));
  if (!d)
    return;
  struct dirent *de;
  GArray *list = g_array_new(false, false, sizeof(struct file_info));
  while (list->len < 1024 && (de = readdir(d))) {
    struct stat st;
    if (*de->d_name == '.' || !g_utf8_validate(de->d_name, -1, NULL) ||
        fstatat(fd, de->d_name, &st, AT_SYMLINK_NOFOLLOW) ||
        (!S_ISREG(st.st_mode) && !S_ISDIR(st.st_mode)))
      continue;
    if (page == BOOKS && !S_ISDIR(st.st_mode) && !readable_book(de->d_name))
      continue;
    struct file_info f = {g_strdup(de->d_name), S_ISDIR(st.st_mode),
                          st.st_size};
    g_array_append_val(list, f);
  }
  closedir(d);
  g_array_sort(list, compare_files);
  files.count = list->len;
  files.items = (struct file_info *)g_array_free(list, FALSE);
}
static void open_document(int i) {
  if (i < 0 || i >= files.count || files.fd < 0)
    return;
  struct file_info *file = files.items + i;
  if (file->folder) {
    if (files.depth == COUNT(files.names)) {
      message("Open this folder in the desktop file manager.");
      return;
    }
    g_strlcpy(files.names[files.depth++], file->name, sizeof files.names[0]);
    browse_files();
    return;
  }
  if (files.place == 3 && !files.depth) {
    char *name = g_strdup(file->name);
    action(PHOTOS);
    for (int j = 0; j < photos.count; j++)
      if (!strcmp(photos.files[j].name, name)) {
        open_picture(j);
        break;
      }
    g_free(name);
    return;
  }
  if ((files.place == 4 || files.place == 5) && !files.depth) {
    char *name = g_strdup(file->name);
    action(files.place == 4 ? MUSIC : MEMOS);
    for (int j = 0; j < audio.count; j++)
      if (!strcmp(name, audio.list[j].name)) {
        audio.selected = j;
        audio.start = j / audio_rows() * audio_rows();
        break;
      }
    g_free(name);
    return;
  }
  int fd = openat(files.fd, file->name,
                  O_NOFOLLOW | O_NONBLOCK | O_RDONLY | O_CLOEXEC);
  struct stat st;
  if (fd < 0 || fstat(fd, &st) || !S_ISREG(st.st_mode)) {
    if (fd >= 0)
      close(fd);
    message("File unavailable.");
    return;
  }
  files.selected = i;
  files.scroll = 0;
  size_t limit = MIN(st.st_size, 65536);
  char *raw = g_malloc0(limit + 1);
  ssize_t n = read(fd, raw, limit);
  close(fd);
  if (n >= 0 && !memchr(raw, 0, n)) {
    const char *end = NULL;
    if (!g_utf8_validate(raw, n, &end) && end - raw > n - 4)
      raw[end - raw] = 0;
    if (g_utf8_validate(raw, -1, NULL)) {
      files.text = raw;
      if (st.st_size > 65536)
        message("Previewing the first 64 KiB.");
      return;
    }
  }
  g_free(raw);
}
static void file_action(int id) {
  if (id >= DOC_PLACE && id < DOC_PLACE + COUNT(shelves)) {
    files.place = id - DOC_PLACE;
    files.depth = 0;
    browse_files();
  } else if (id == DOC_PARENT && files.depth) {
    files.depth--;
    browse_files();
  } else if (id == DOC_REFRESH)
    browse_files();
  else if (id == DOC_BACK) {
    files.selected = -1;
    g_clear_pointer(&files.text, g_free);
    files.scroll = 0;
  } else if (id == DOC_PREV || id == DOC_NEXT)
    files.start += (id == DOC_NEXT ? 1 : -1) * file_rows();
  else if (id == DOC_UP || id == DOC_DOWN)
    files.scroll += (id == DOC_DOWN ? 1 : -1) * (H - 230);
  else if (id == DOC_FONT)
    files.font = files.font == 24 ? 16 : files.font + 2;
  else if (id == DOC_COPY && files.text)
    copy_text(files.text);
  else if (id == DOC_MANAGER) {
    if (offline)
      return;
    if (files.fd < 0 && files.place > 0 && !files.depth)
      g_mkdir_with_parents(files.base, 0700);
    GString *path = g_string_new(files.base);
    for (int j = 0; j < files.depth; j++) {
      g_string_append_c(path, '/');
      g_string_append(path, files.names[j]);
    }
    launch("pcmanfm", path->str);
    g_string_free(path, true);
  } else if (id >= DOC_CHOOSE && id < DOC_CHOOSE + files.count)
    open_document(id - DOC_CHOOSE);
}
static void files_view(void) {
  bool reading = page == BOOKS;
  if (files.selected >= 0 && files.selected < files.count) {
    header(files.items[files.selected].name, reading ? 0xfffcf4 : WHITE, INK);
    button(DOC_BACK, 77, 16, 113, 46, BG, BLUE, "‹  Browse");
    if (!files.text) {
      icon(FILES, W / 2, H / 2 - 92, 90);
      txt(W / 2, H / 2, 22, 630, INK, C, W - 80, "Preview unavailable");
      button(DOC_MANAGER, W / 2 - 115, H / 2 + 41, 230, 53, BLUE, WHITE,
             "Show in file manager");
      return;
    }
    button(DOC_FONT, W - 101, 16, 76, 46, BG, BLUE, "Aa");
    int x = MAX(48, (W - 763) / 2), w = W - 2 * x, y = 93, h = H - 207;
    PangoLayout *p = message_layout(files.text, w, reading);
    PangoFontDescription *reader = pango_font_description_from_string(
        reading ? "DejaVu Serif" : "Monospace");
    pango_font_description_set_absolute_size(reader, files.font * PANGO_SCALE);
    pango_layout_set_font_description(p, reader);
    pango_font_description_free(reader);
    pango_layout_get_pixel_size(p, NULL, &files.height);
    files.scroll = CLAMP(files.scroll, 0, MAX(0, files.height - h));
    cairo_save(g);
    cairo_rectangle(g, x, y, w, h);
    cairo_clip(g);
    cairo_move_to(g, x, y - files.scroll);
    src(lettering(INK), 1);
    pango_cairo_show_layout(g, p);
    cairo_restore(g);
    g_object_unref(p);
    if (files.scroll)
      button(DOC_UP, 32, H - 85, 132, 50, BG, BLUE, "Previous");
    if (files.height > files.scroll + h)
      button(DOC_DOWN, W - 164, H - 85, 132, 50, BG, BLUE, "Next");
    button(DOC_COPY, W / 2 - 71, H - 85, 142, 50, BG, BLUE, "Copy text");
    return;
  }
  int side = MIN(300, W * .34), x = side + 28, w = W - x - 26;
  box(0, 0, W, H, 0, WHITE, 1);
  box(12, 10, side - 13, H - 24, 27, BG, 1);
  txt(35, 54, 31, 705, INK, L, side - 122, reading ? "Books" : "Files");
  button(HOME, side - 101, 30, 83, 45, WHITE, BLUE, "Done");
  txt(36, 126, 17, 610, MUTED, L, side - 47, "On My iPad");
  int count = reading ? 3 : COUNT(shelves);
  for (int j = 0; j < count; j++) {
    int i = reading ? (int[]){6, 1, 2}[j] : j;
    int y = 154 + 58 * j;
    if (files.place == i)
      box(22, y, side - 33, 54, 17, 0xdceaff, 1);
    icon(shelf_icons[i], 50, y + 27, 33);
    txt(81, y + 27, 17, 540, files.place == i ? BLUE : INK, L, side - 103,
        shelves[i]);
    hit(DOC_PLACE + i, 22, y, side - 33, 54);
  }
  button(DOC_MANAGER, 26, H - 96, side - 42, 54, WHITE, BLUE, "File manager");
  txt(x + 4, 56, 27, 680, INK, L, w - 107,
      files.depth ? files.names[files.depth - 1] : shelves[files.place]);
  button(DOC_REFRESH, W - 128, 31, 98, 46, BG, BLUE, "Refresh");
  if (files.depth)
    button(DOC_PARENT, x, 98, 103, 46, BG, BLUE, "‹  Back");
  txt(x + w - 8, 121, 16, 520, MUTED, R, w - 133, fmt("%d items", files.count));
  if (!files.count) {
    icon(page, x + w / 2, H * .42, 84);
    txt(x + w / 2, H * .42 + 81, 22, 640, INK, C, w - 24,
        reading ? "Start your library" : "This folder is empty");
    txt(x + w / 2, H * .42 + 121, 16, 470, MUTED, C, w - 8,
        reading ? "Add text or Markdown files to Books."
                : "Open File manager to add files.");
  }
  int rows = file_rows();
  files.start = CLAMP(files.start, 0, MAX(0, (files.count - 1) / rows * rows));
  for (int j = 0; j < rows && j + files.start < files.count; j++) {
    int n = files.start + j, y = 161 + 63 * j;
    struct file_info *item = files.items + n;
    if (item->folder)
      icon(FILES, x + 23, y + 30, 38);
    else {
      box(x + 8, y + 10, 31, 39, 5, reading ? 0xff9722 : 0xe0e8ff, 1);
      for (int k = 0; k < 3; k++)
        line(x + 15, y + 21 + 7 * k, x + 32, y + 21 + 7 * k, 2,
             reading ? WHITE : lettering(BLUE), 1);
    }
    txt(x + 57, y + 30, 17, 530, INK, L, w - 179, item->name);
    if (item->folder)
      chevron(x + w - 20, y + 30, 1, lettering(MUTED));
    else {
      char *size = g_format_size(item->size);
      txt(x + w - 6, y + 30, 15, 480, MUTED, R, 102, size);
      g_free(size);
    }
    line(x + 54, y + 61, x + w, y + 61, 1, lettering(MUTED), .16);
    hit(DOC_CHOOSE + n, x, y, w, 62);
  }
  if (files.start)
    button(DOC_PREV, x, H - 94, 115, 48, BG, BLUE, "Previous");
  if (files.start + rows < files.count)
    button(DOC_NEXT, W - 144, H - 94, 115, 48, BG, BLUE, "Next");
  box(W * .5 - 70, H - 14, 140, 5, 3, lettering(INK), .77);
  hit(HOME, W * .5 - 100, H - 30, 200, 30);
}
