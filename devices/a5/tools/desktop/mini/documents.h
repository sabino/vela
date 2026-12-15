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
static unsigned file_revision;
static void clear_files(void) {
  file_revision++;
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
        audio.start = MAX(0, j * 63 - (H - 200) / 2);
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
  file_revision++;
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
  } else if (id == DOC_FONT)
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
static void file_cell(const VelaCell *cell) {
  int n = cell->index, x = cell->bounds.x, y = cell->bounds.y,
      w = cell->bounds.width - 10;
  bool reading = page == BOOKS;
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
    struct text_target *field = selection.fields + FIELD_READER;
    PangoLayout *p = field->l.layout;
    unsigned revision = file_revision * 37 + files.font;
    if (p && field->layoutRevision == revision &&
        pango_layout_get_width(p) == w * PANGO_SCALE &&
        field->style == home_style())
      g_object_ref(p);
    else {
      p = message_layout(files.text, w, reading);
      PangoFontDescription *reader = pango_font_description_from_string(
          reading ? "DejaVu Serif" : "Monospace");
      pango_font_description_set_absolute_size(reader,
                                               files.font * PANGO_SCALE);
      pango_layout_set_font_description(p, reader);
      pango_font_description_free(reader);
      field->layoutRevision = revision;
    }
    pango_layout_get_pixel_size(p, NULL, &files.height);
    files.scroll = CLAMP(files.scroll, 0, MAX(0, files.height - h));
    text_bind(FIELD_READER, p, (VelaRect){x - 2, y, w + 6, h}, x,
              y - files.scroll, lettering(INK),
              reading && !dark ? 0xfffcf4 : lettering(WHITE), lettering(BLUE),
              &files.scroll, MAX(0, files.height - h), false);
    text_body(FIELD_READER, (VelaRect){x - 3, y, w + 18, h}, files.height);
    g_object_unref(p);
    button(DOC_COPY, W / 2 - 71, H - 85, 142, 50, BG, BLUE, "Copy text");
    return;
  }
  int side = MIN(300, W * .34), x = side + 28, w = W - x - 26;
  box(0, 0, W, H, 0, WHITE, 1);
  box(12, 10, side - 13, H - 24, 27, BG, 1);
  txt(35, 54, 31, 705, INK, L, side - 60, reading ? "Books" : "Files");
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
    button(DOC_PARENT, x, 98, 113, 46, BG, BLUE, "↑  Folder");
  txt(x + w - 8, 121, 16, 520, MUTED, R, w - 133, fmt("%d items", files.count));
  if (!files.count) {
    icon(page, x + w / 2, H * .42, 84);
    txt(x + w / 2, H * .42 + 81, 22, 640, INK, C, w - 24,
        reading ? "Start your library" : "This folder is empty");
    txt(x + w / 2, H * .42 + 121, 16, 470, MUTED, C, w - 8,
        reading ? "Add text or Markdown files to Books."
                : "Open File manager to add files.");
  }
  app_list(&files.start, (VelaRect){x, 161, w + 10, H - 210}, files.count, 1,
           63, file_revision, file_cell, false);
  box(W * .5 - 70, H - 14, 140, 5, 3, lettering(INK), .77);
  hit(HOME, W * .5 - 100, H - 30, 200, 30);
}
