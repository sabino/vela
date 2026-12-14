#define _GNU_SOURCE
#include <cairo.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pango/pangocairo.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/inotify.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

#include "layer-shell.h"
#include "../mini/paint.h"
#include "../mini/residency.h"

#define LOCKED "/run/cascadia-screen-locked"
#define READY "/run/cascadia-lock-ready"
#define BACKLIGHT "/sys/class/backlight/apple-pmu-wled/bl_power"
#define CAPACITY "/sys/class/power_supply/battery/capacity"
#define STATUS "/sys/class/power_supply/battery/status"
#define NAME "/etc/cascadia/lock-screen-name"
#define SCREEN_TIMEOUT "/etc/cascadia/lock-screen-timeout-seconds"
#define ART_DIR "/usr/local/share/cascadia-lockscreen"
#define DEFAULT_VISIBLE_MS 10000
#define FRAME_MS 80
#define REFRESH_MS 4000
#define UNUSED __attribute__((unused))

struct frame {
    struct wl_buffer *buffer;
    cairo_surface_t *image;
    void *memory;
    size_t length;
    bool busy, full, stale_slider;
};

struct screen {
    struct wl_display *display;
    struct wl_compositor *compositor;
    struct wl_shm *shm;
    struct wl_seat *seat;
    struct wl_touch *touch;
    struct wl_pointer *pointer;
    struct zwlr_layer_shell_v1 *shell;
    struct zwlr_layer_surface_v1 *layer;
    struct wl_surface *surface;
    struct wl_callback *ready_sync;
    struct frame buffers[2];
    cairo_surface_t *plate, *letters;
    int64_t glint_at;
    int width, height, capacity, touch_id, visible_ms;
    unsigned int seat_id;
    bool resident, preview, powered, live, dragging, tracking, touch_active;
    int wall;
    struct {
        bool watched, changed, twelve, dim, reduce, low;
        int design, appearance, night_from, night_until;
    } options;
    bool night;
    bool glass, dim, reduce, charging, dirty, slider_dirty, painted, reported;
    double first_x, first_y, x, y, travel, return_from;
    int64_t return_at;
    int64_t active_at, next_frame, next_refresh, deadline;
    char name[256], clock[16], date[80];
};

static int64_t milliseconds(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static void read_text(const char *path, char *out, size_t size)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    ssize_t n = fd < 0 ? -1 : read(fd, out, size - 1);
    if (fd >= 0)
        close(fd);
    size_t end = n > 0 ? (size_t)n : 0;
    while (end && (out[end - 1] == '\n' || out[end - 1] == '\r'))
        --end;
    out[end] = '\0';
}

static int read_visible_ms(void)
{
    char raw[24], *end;
    read_text(SCREEN_TIMEOUT, raw, sizeof(raw));
    long seconds = strtol(raw, &end, 10);
    return !*end && seconds >= 3 && seconds <= 300 ? (int)seconds * 1000 : DEFAULT_VISIBLE_MS;
}

static double clamp(double value, double low, double high)
{
    return fmax(low, fmin(high, value));
}

static void rounded(cairo_t *cr, double x, double y, double w, double h, double r)
{
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI_2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI_2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI_2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 3 * M_PI_2);
    cairo_close_path(cr);
}

static void label(cairo_t *cr, double x, double y, double px, const char *text,
                  double r, double g, double b, PangoWeight weight)
{
    PangoLayout *layout = pango_cairo_create_layout(cr);
    PangoFontDescription *font = pango_font_description_new();
    pango_font_description_set_family(font, "Inter");
    pango_font_description_set_absolute_size(font, px * PANGO_SCALE);
    pango_font_description_set_weight(font, weight);
    pango_layout_set_font_description(layout, font);
    char *valid = g_utf8_make_valid(text, -1);
    pango_layout_set_text(layout, valid, -1);
    g_free(valid);
    pango_layout_set_width(layout,700*PANGO_SCALE);
    pango_layout_set_ellipsize(layout,PANGO_ELLIPSIZE_END);
    int w, h;
    pango_layout_get_pixel_size(layout, &w, &h);
    cairo_move_to(cr, x - w / 2.0, y - h / 2.0);
    cairo_set_source_rgb(cr, r, g, b);
    pango_cairo_show_layout(cr, layout);
    pango_font_description_free(font);
    g_object_unref(layout);
}

static void paint_asset(cairo_t *cr, int w, int h, bool charging, bool full)
{
    int aw = w >= h ? 1024 : 768;
    int ah = w >= h ? 768 : 1024;
    size_t size = (size_t)aw * ah * 4;
    char path[120];
    snprintf(path, sizeof(path), "%s/%dx%d-%d-%d.rgb", ART_DIR, aw, ah, charging, full);
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return;
    struct stat info;
    if (fstat(fd, &info) || info.st_size != (off_t)size) {
        close(fd);
        return;
    }
    void *mem = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);
    if (mem == MAP_FAILED)
        return;
    cairo_surface_t *source = cairo_image_surface_create_for_data(mem, CAIRO_FORMAT_RGB24,
                                                                 aw, ah, aw * 4);
    cairo_save(cr);
    cairo_scale(cr, (double)w / aw, (double)h / ah);
    cairo_set_source_surface(cr, source, 0, 0);
    cairo_paint(cr);
    cairo_restore(cr);
    cairo_surface_destroy(source);
    munmap(mem, size);
}

static double gauge_radius(const struct screen *s)
{
    return fmin(fmin(s->height * .43, s->width * .49) * .427, s->width * .165);
}

static void release_plate(struct screen *s)
{
    if (s->plate)
        cairo_surface_destroy(s->plate);
    s->plate = NULL;
}

static double track_top(const struct screen *s);
#include "../mini/lock-art.h"

static void render_plate(struct screen *s)
{
    release_plate(s);
    int w = s->width, h = s->height;
    double cx = w / 2.0, cy = h * .503, u = fmin(w, h) / 768.0;
    double depth = fmin(h * .43, w * .49), radius = gauge_radius(s);
    s->plate = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
    cairo_t *cr = cairo_create(s->plate);
    cairo_set_source_rgb(cr, .02, .045, .075);
    cairo_paint(cr);
    if (!s->glass) {
    paint_asset(cr, w, h, s->charging, false);
    if (s->capacity > 0) {
        double left = w * .075 + 20 * u;
        double fill = (w * .808 - 65 * u) * s->capacity / 100.0;
        cairo_save(cr);
        cairo_rectangle(cr, left, cy - depth / 2, fill, depth);
        cairo_clip(cr);
        paint_asset(cr, w, h, s->charging, true);
        cairo_restore(cr);
    }
    for (int i = 0; i < s->capacity; ++i) {
        double angle = 2 * M_PI * i / 100 - M_PI_2;
        double start = angle + .009, end = angle + 2 * M_PI / 100 - .009;
        double inner = radius - (i % 5 ? 11 : 13) * u;
        double intensity = (.70 + .28 * cos(angle + 1.85)) * (s->charging ? 1 : .65);
        cairo_new_sub_path(cr);
        cairo_arc(cr, cx, cy, radius, start, end);
        cairo_arc_negative(cr, cx, cy, inner, end, start);
        cairo_close_path(cr);
        cairo_set_source_rgba(cr, .10, i % 12 < 9 ? 1 : .82, i % 12 < 9 ? .66 : 1,
                              intensity);
        cairo_fill(cr);
    }
    }
    char percentage[16];
    if (s->capacity < 0)
        strcpy(percentage, "?");
    else
        snprintf(percentage, sizeof(percentage), "%d%%", s->capacity);
    if (s->glass) {
        glass_plate(cr,s,percentage);
    } else {
    label(cr, cx, h * .053, 19, s->name, .85, .93, .94, PANGO_WEIGHT_NORMAL);
    label(cr, cx, h * .161, 86, s->clock, .96, .98, .99, PANGO_WEIGHT_LIGHT);
    label(cr, cx, h * .247, 21, s->date, .65, .71, .76, PANGO_WEIGHT_NORMAL);
    label(cr, cx, cy + 2, 73, percentage, .94, 1, 1, PANGO_WEIGHT_LIGHT);
    label(cr, cx, cy + 60, 22, s->charging ? "Charging" : "On battery",
          .47, .97, .73, PANGO_WEIGHT_NORMAL);
    }
    cairo_destroy(cr);
    for (size_t i = 0; i < 2; ++i)
        s->buffers[i].full = true;
}

// Read the local options when they change. Power button events and the clock
// tick should not have to wait for flash during a game or video save.
static int option(const char *path, int fallback)
{
    char raw[24];
    read_text(path, raw, sizeof(raw));
    return *raw ? atoi(raw) : fallback;
}

static void read_options(struct screen *s)
{
    read_text(NAME, s->name, sizeof(s->name));
    if (!s->name[0])
        strcpy(s->name, "Vela");
    s->wall = option("/etc/cascadia/wallpaper", 1);
    s->options.twelve = option("/etc/cascadia/twelve-hour", 0) == 1;
    s->options.design = option("/etc/cascadia/lock-design", 0);
    s->options.dim = option("/etc/cascadia/dim-wallpaper", 0) == 1;
    s->options.reduce = option("/etc/cascadia/reduce-motion", 0) == 1;
    s->options.low = option("/etc/cascadia/low-power", 0) == 1;
    s->options.appearance = option("/etc/cascadia/appearance", 0);
    s->options.night_from = option("/etc/cascadia/dark-from", 19);
    s->options.night_until = option("/etc/cascadia/dark-until", 7);
    s->visible_ms = read_visible_ms();
    s->options.changed = true;
}

static bool visual_option(const char *name)
{
    static const char *files[] = {
        "lock-screen-name", "lock-screen-timeout-seconds", "wallpaper",
        "twelve-hour", "lock-design", "dim-wallpaper", "reduce-motion",
        "low-power", "appearance", "dark-from", "dark-until",
    };
    for (size_t i = 0; i < sizeof(files) / sizeof(*files); ++i)
        if (!strcmp(files[i], name))
            return true;
    return false;
}

static int watch_options(struct screen *s, const char *directory)
{
    int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if (fd < 0)
        return -1;
    if (inotify_add_watch(fd, directory, IN_CLOSE_WRITE | IN_MOVED_TO |
                          IN_MOVED_FROM | IN_DELETE | IN_DELETE_SELF | IN_MOVE_SELF) < 0) {
        close(fd);
        return -1;
    }
    read_options(s);
    s->options.watched = true;
    return fd;
}

static void options_event(struct screen *s, struct pollfd *source)
{
    union {
        struct inotify_event aligned;
        char data[2048];
    } buffer;
    bool changed = false;
    ssize_t count;
    while ((count = read(source->fd, buffer.data, sizeof(buffer.data))) > 0) {
        for (size_t at = 0; at < (size_t)count;) {
            const struct inotify_event *event = (void *)(buffer.data + at);
            at += sizeof(*event) + event->len;
            if (event->mask & (IN_IGNORED | IN_MOVE_SELF | IN_DELETE_SELF))
                s->options.watched = false;
            if ((event->mask & IN_Q_OVERFLOW) || (event->len && visual_option(event->name)))
                changed = true;
        }
    }
    if (!s->options.watched || (source->revents & (POLLHUP | POLLERR | POLLNVAL)) ||
        (count < 0 && errno != EAGAIN && errno != EINTR)) {
        close(source->fd);
        source->fd = -1;
        s->options.watched = false;
    }
    if (changed && s->options.watched)
        read_options(s);
    if (changed || !s->options.watched)
        s->next_refresh = 0;
}

static void refresh(struct screen *s, int64_t now)
{
    char clock[16], date[80], raw[24];
    time_t wall = time(NULL);
    struct tm local;
    localtime_r(&wall, &local);
    if (!s->options.watched)
        read_options(s);
    strftime(clock, sizeof(clock), s->options.twelve ? "%I:%M" : "%H:%M", &local);
    if (s->options.twelve && *clock == '0')
        memmove(clock, clock + 1, strlen(clock));
    strftime(date, sizeof(date), "%A, %d %B", &local);
    read_text(CAPACITY, raw, sizeof(raw));
    int capacity = raw[0] ? (int)clamp(atoi(raw), 0, 100) : -1;
    read_text(STATUS, raw, sizeof(raw));
    bool charging = !strcmp(raw, "Charging");
    bool glass = s->options.design == 1 || (!s->options.design && !charging);
    bool reduce = s->options.reduce || s->options.low;
    bool dim = s->options.dim || s->options.low;
    int start = s->options.night_from, end = s->options.night_until;
    bool night = s->options.appearance == 1 || (s->options.appearance == 2 &&
        (start > end ? local.tm_hour >= start || local.tm_hour < end :
                       local.tm_hour >= start && local.tm_hour < end));
    if (!s->plate || s->options.changed || night != s->night || glass != s->glass ||
        dim != s->dim || reduce != s->reduce || capacity != s->capacity ||
        charging != s->charging || strcmp(clock, s->clock) || strcmp(date, s->date)) {
        s->options.changed = false;
        strcpy(s->clock, clock);
        strcpy(s->date, date);
        s->capacity = capacity;
        s->charging = charging;
        s->night = night;
        s->glass = glass;
        s->dim = dim;
        s->reduce = reduce;
        if (s->width && s->height)
            render_plate(s);
        s->dirty = true;
    }
    s->next_refresh = now + REFRESH_MS;
}

static double track_width(const struct screen *s)
{
    return fmin(380, s->width - 40);
}

static double track_top(const struct screen *s)
{
    return s->height - round(s->height * .045) - 64;
}

// Shape the legend once. A soft band sweeps the alpha mask without
// invalidating the clock, wallpaper, or fingerprint of the idle frame.
static void slider_legend(cairo_t *cr, struct screen *s, double cx, double cy, int64_t now)
{
    if (s->travel >= 150)
        return;
    if (!s->letters) {
        s->letters = cairo_image_surface_create(CAIRO_FORMAT_A8, 204, 36);
        cairo_t *mask = cairo_create(s->letters);
        label(mask, 102, 18, 21, "slide to unlock", 1, 1, 1, PANGO_WEIGHT_MEDIUM);
        cairo_destroy(mask);
    }
    double alpha = clamp(1. - s->travel / 150., 0, 1);
    double phase = fmod(fmax(0., now - s->active_at), 2560.) / 1850.;
    double lead = cx - 152 + 304 * clamp(phase,0,1);
    cairo_pattern_t *glow = cairo_pattern_create_linear(lead - 55, cy + 7, lead + 55, cy - 7);
    double base = s->reduce ? .9 : .64;
    cairo_pattern_add_color_stop_rgba(glow, 0, .84, .89, 1, base * alpha);
    cairo_pattern_add_color_stop_rgba(glow, .38, .96, .99, 1, .95 * alpha);
    cairo_pattern_add_color_stop_rgba(glow, .5, 1, 1, 1, alpha);
    cairo_pattern_add_color_stop_rgba(glow, .62, .96, .99, 1, .95 * alpha);
    cairo_pattern_add_color_stop_rgba(glow, 1, .84, .89, 1, base * alpha);
    if (s->reduce || !s->powered)
        cairo_set_source_rgba(cr,.94,.96,1,.90*alpha);
    else
        cairo_set_source(cr,glow);
    cairo_mask_surface(cr, s->letters, cx-102, cy-18);
    cairo_pattern_destroy(glow);
}

static void slider(cairo_t *cr, struct screen *s)
{
    double width = track_width(s), left = (s->width - width) / 2.0, top = track_top(s);
    rounded(cr, left + .5, top + .5, width - 1, 63, s->glass ? 31.5 : 15.5);
    cairo_set_source_rgba(cr, .064, .117, .153, s->glass ? .56 : 1);
    cairo_fill_preserve(cr);
    cairo_set_line_width(cr, 1);
    cairo_set_source_rgb(cr, .32, .39, .42);
    cairo_stroke(cr);
    if (s->travel > 0) {
        double fraction = s->travel / (width - 90);
        rounded(cr, left + 5, top + 5, 75 + s->travel, 54, s->glass ? 27 : 11);
        cairo_pattern_t *trail = cairo_pattern_create_linear(left, 0, left + 50 + s->travel, 0);
        cairo_pattern_add_color_stop_rgba(trail, 0, .14, .38, .95, .11);
        cairo_pattern_add_color_stop_rgba(trail, 1, .25, .95, .87, .34 + .38 * fraction);
        cairo_set_source(cr, trail);
        cairo_fill(cr);
        cairo_pattern_destroy(trail);
    }
    slider_legend(cr, s, left + (width + 80) / 2, top + 32, milliseconds());
    double thumb = left + 5 + s->travel;
    rounded(cr, thumb + .5, top + 5.5, 79, 53, s->glass ? 26 : 10.5);
    cairo_pattern_t *shade = cairo_pattern_create_linear(0, top + 5, 0, top + 59);
    cairo_pattern_add_color_stop_rgb(shade, 0, .95, .97, .97);
    cairo_pattern_add_color_stop_rgb(shade, 1, .65, .72, .74);
    cairo_set_source(cr, shade);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(shade);
    cairo_set_source_rgb(cr, .83, .86, .87);
    cairo_stroke(cr);
    cairo_set_source_rgb(cr, .25, .34, .36);
    cairo_set_line_width(cr, 4);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, thumb + 30, top + 32);
    cairo_line_to(cr, thumb + 49, top + 32);
    cairo_move_to(cr, thumb + 43, top + 26);
    cairo_line_to(cr, thumb + 49, top + 32);
    cairo_line_to(cr, thumb + 43, top + 38);
    cairo_stroke(cr);
}

static void draw_current(cairo_t *cr, const struct screen *s, int64_t now)
{
    double phase = fmod((now - s->active_at) / 1000.0, 8);
    double radius = gauge_radius(s) * 1.115;
    double x = s->width / 2.0, y = s->height * .503;
    double pulse = .13 + .13 * (1 + sin((now - s->active_at) * .002));
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_arc(cr, x, y, radius, 0, 2 * M_PI);
    cairo_set_line_width(cr, 2);
    cairo_set_source_rgba(cr, .12, 1, .73, pulse);
    cairo_stroke(cr);
    if (phase >= 5.8)
        return;
    double fade = clamp(fmin(phase / .24, (5.8 - phase) / .85), 0, 1);
    double angle = -M_PI_2 + 2 * M_PI * phase / 5.8;
    for (int i = 0; i < 15; ++i) {
        double a = angle - i * .043;
        cairo_new_sub_path(cr);
        cairo_arc(cr, x, y, radius, a - .035, a + .025);
        cairo_set_line_width(cr, 3.4 - i * .10);
        cairo_set_source_rgba(cr, i < 3 ? .86 : .10, 1, i < 3 ? 1 : .70,
                              fade * (1 - i / 16.0) * .75);
        cairo_stroke(cr);
    }
    double px = x + radius * cos(angle), py = y + radius * sin(angle);
    cairo_pattern_t *glow = cairo_pattern_create_radial(px, py, 0, px, py, 19);
    cairo_pattern_add_color_stop_rgba(glow, 0, .35, 1, .8, .65 * fade);
    cairo_pattern_add_color_stop_rgba(glow, 1, .05, .9, .7, 0);
    cairo_set_source(cr, glow);
    cairo_arc(cr, px, py, 19, 0, 2 * M_PI);
    cairo_fill(cr);
    cairo_pattern_destroy(glow);
    cairo_set_source_rgba(cr, .85, 1, .98, fade);
    cairo_arc(cr, px, py, 2.5, 0, 2 * M_PI);
    cairo_fill(cr);
}

static void buffer_released(void *data, struct wl_buffer *buffer UNUSED)
{
    ((struct frame *)data)->busy = false;
}

static const struct wl_buffer_listener buffer_listener = { .release = buffer_released };

static void free_frame(struct frame *frame)
{
    if (frame->buffer)
        wl_buffer_destroy(frame->buffer);
    if (frame->image)
        cairo_surface_destroy(frame->image);
    if (frame->memory)
        munmap(frame->memory, frame->length);
    memset(frame, 0, sizeof(*frame));
}

static bool make_frame(struct screen *s, struct frame *frame)
{
    int stride = s->width * 4;
    size_t size = (size_t)stride * s->height;
    int fd = memfd_create("cascadia-lock-frame", MFD_CLOEXEC);
    if (fd < 0)
        return false;
    void *memory = MAP_FAILED;
    if (!ftruncate(fd, (off_t)size))
        memory = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (memory == MAP_FAILED) {
        close(fd);
        return false;
    }
    struct wl_shm_pool *pool = wl_shm_create_pool(s->shm, fd, (int32_t)size);
    frame->buffer = wl_shm_pool_create_buffer(pool, 0, s->width, s->height,
                                              stride, WL_SHM_FORMAT_XRGB8888);
    wl_shm_pool_destroy(pool);
    close(fd);
    wl_buffer_add_listener(frame->buffer, &buffer_listener, frame);
    frame->image = cairo_image_surface_create_for_data(memory, CAIRO_FORMAT_RGB24,
                                                        s->width, s->height, stride);
    frame->memory = memory;
    frame->length = size;
    frame->full = true;
    return true;
}

static void ready_synced(void *data, struct wl_callback *callback, uint32_t serial UNUSED)
{
    struct screen *s = data;
    wl_callback_destroy(callback);
    s->ready_sync = NULL;
    int fd = open(READY, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd >= 0) {
        dprintf(fd, "%ld\n", (long)getpid());
        close(fd);
    }
}

static const struct wl_callback_listener ready_listener = { .done = ready_synced };

static void clear_ready(struct screen *s)
{
    if (s->ready_sync) {
        wl_callback_destroy(s->ready_sync);
        s->ready_sync = NULL;
    }
    if (!s->preview)
        unlink(READY);
    s->painted = false;
}

static void render(struct screen *s, int64_t now)
{
    struct frame *frame = NULL;
    for (size_t i = 0; i < 2; ++i) {
        if (!s->buffers[i].busy) {
            frame = &s->buffers[i];
            break;
        }
    }
    if (!frame)
        return;
    if (!frame->buffer && !make_frame(s, frame)) {
        s->live = false;
        return;
    }
    if (!s->plate)
        render_plate(s);
    cairo_t *cr = cairo_create(frame->image);
    int radius = ceil(gauge_radius(s) * 1.12 + 22);
    int gx = s->width / 2 - radius, gy = floor(s->height * .503) - radius;
    bool full = frame->full, draw_slider = full || s->slider_dirty || frame->stale_slider;
    bool current = !s->reduce && !s->glass && s->charging && s->powered;
    int sx = floor((s->width - track_width(s)) / 2) - 2;
    int sy = floor(track_top(s)) - 2;
    int sw = ceil(track_width(s)) + 4;
    if (!full) {
        if (current)
            cairo_rectangle(cr, gx, gy, 2 * radius, 2 * radius);
        if (draw_slider)
            cairo_rectangle(cr, sx, sy, sw, 68);
        cairo_clip(cr);
    }
    cairo_set_source_surface(cr, s->plate, 0, 0);
    cairo_paint(cr);
    if (current)
        draw_current(cr, s, now);
    if (draw_slider) {
        slider(cr, s);
        int phase = (int)(fmax(0,now - s->active_at)) % 2560;
        s->glint_at = now + (phase >= 1850 ? 2560-phase : 33);
    }
    cairo_destroy(cr);
    cairo_surface_flush(frame->image);
    wl_surface_attach(s->surface, frame->buffer, 0, 0);
    if (full)
        wl_surface_damage(s->surface, 0, 0, s->width, s->height);
    else {
        if (current)
            wl_surface_damage(s->surface, gx, gy, 2 * radius, 2 * radius);
        if (draw_slider)
            wl_surface_damage(s->surface, sx, sy, sw, 68);
    }
    wl_surface_commit(s->surface);
    frame->busy = true;
    frame->full = frame->stale_slider = false;
    if (s->slider_dirty)
        for (size_t i = 0; i < 2; ++i)
            if (&s->buffers[i] != frame)
                s->buffers[i].stale_slider = true;
    s->dirty = s->slider_dirty = false;
    s->next_frame = now + FRAME_MS;
    if (!s->painted && !s->preview) {
        s->ready_sync = wl_display_sync(s->display);
        wl_callback_add_listener(s->ready_sync, &ready_listener, s);
        s->deadline = now + s->visible_ms;
    }
    s->painted = true;
}

static void hide(struct screen *s)
{
    if (!s->surface)
        return;
    clear_ready(s);
    zwlr_layer_surface_v1_destroy(s->layer);
    wl_surface_destroy(s->surface);
    s->layer = NULL;
    s->surface = NULL;
    for (size_t i = 0; i < 2; ++i)
        free_frame(&s->buffers[i]);
    release_plate(s);
    // Retain the 7 KiB legend between locks. Large plates are released.
    s->width = s->height = 0;
    s->painted = s->tracking = s->dragging = s->touch_active = false;
    s->reported = false;
    s->return_at = 0;
    s->travel = 0;
}

static void drag_begin(struct screen *s, double x, double y)
{
    s->deadline = milliseconds() + s->visible_ms;
    double left = (s->width - track_width(s)) / 2, top = track_top(s);
    if (s->return_at) {
        s->return_at = 0;
        s->travel = 0;
        s->slider_dirty = s->dirty = true;
    }
    s->first_x = x;
    s->first_y = y;
    s->tracking = true;
    s->dragging = x >= left + 5 && x <= left + 85 &&
                  y >= top && y <= top + 64;
}

static void drag_motion(struct screen *s, double x, double y)
{
    s->x = x;
    s->y = y;
    if (!s->tracking)
        return;
    s->deadline = milliseconds() + s->visible_ms;
    if (s->dragging) {
        if (fabs(y - s->first_y) > 85)
            s->dragging = false;
        s->travel = s->dragging ? clamp(x - s->first_x, 0, track_width(s) - 90) : 0;
        s->slider_dirty = s->dirty = true;
    }
}

static void drag_end(struct screen *s, bool cancelled)
{
    if (!s->tracking)
        return;
    bool unlock = !cancelled && s->dragging && s->travel >= track_width(s) - 102;
    s->deadline = milliseconds() + s->visible_ms;
    s->tracking = s->dragging = false;
    if (!unlock && !cancelled && s->powered && !s->reduce && s->travel > 2) {
        s->return_from = s->travel;
        s->return_at = milliseconds();
    } else {
        s->return_at = 0;
        s->travel = 0;
    }
    s->slider_dirty = s->dirty = true;
    if (unlock) {
        if (!s->preview)
            unlink(LOCKED);
        hide(s);
        if (!s->resident)
            s->live = false;
    }
}

static void touch_down(void *data, struct wl_touch *touch UNUSED, uint32_t serial UNUSED,
                       uint32_t stamp UNUSED, struct wl_surface *surface, int32_t id,
                       wl_fixed_t x, wl_fixed_t y)
{
    struct screen *s = data;
    if (surface != s->surface || s->touch_active)
        return;
    s->touch_id = id;
    s->touch_active = true;
    drag_begin(s, wl_fixed_to_double(x), wl_fixed_to_double(y));
}

static void touch_up(void *data, struct wl_touch *touch UNUSED, uint32_t serial UNUSED,
                     uint32_t stamp UNUSED, int32_t id)
{
    struct screen *s = data;
    if (s->touch_active && s->touch_id == id) {
        s->touch_active = false;
        drag_end(s, false);
    }
}

static void touch_motion(void *data, struct wl_touch *touch UNUSED, uint32_t stamp UNUSED,
                         int32_t id, wl_fixed_t x, wl_fixed_t y)
{
    struct screen *s = data;
    if (s->touch_active && s->touch_id == id)
        drag_motion(s, wl_fixed_to_double(x), wl_fixed_to_double(y));
}

static void touch_cancel(void *data, struct wl_touch *touch UNUSED)
{
    struct screen *s = data;
    s->touch_active = false;
    drag_end(s, true);
}

static void touch_frame(void *data UNUSED, struct wl_touch *touch UNUSED) {}

static const struct wl_touch_listener touch_listener = {
    .down = touch_down, .up = touch_up, .motion = touch_motion,
    .frame = touch_frame, .cancel = touch_cancel,
};

static void pointer_enter(void *data, struct wl_pointer *pointer UNUSED, uint32_t serial UNUSED,
                          struct wl_surface *surface, wl_fixed_t x, wl_fixed_t y)
{
    struct screen *s = data;
    if (surface == s->surface)
        drag_motion(s, wl_fixed_to_double(x), wl_fixed_to_double(y));
}

static void pointer_leave(void *data, struct wl_pointer *pointer UNUSED, uint32_t serial UNUSED,
                          struct wl_surface *surface UNUSED)
{
    struct screen *s = data;
    if (!s->touch_active)
        drag_end(s, true);
}

static void pointer_motion(void *data, struct wl_pointer *pointer UNUSED, uint32_t stamp UNUSED,
                           wl_fixed_t x, wl_fixed_t y)
{
    struct screen *s = data;
    if (!s->touch_active)
        drag_motion(s, wl_fixed_to_double(x), wl_fixed_to_double(y));
}

static void pointer_button(void *data, struct wl_pointer *pointer UNUSED, uint32_t serial UNUSED,
                           uint32_t stamp UNUSED, uint32_t button, uint32_t state)
{
    struct screen *s = data;
    if (button == 0x110 && !s->touch_active && s->surface) {
        if (state == WL_POINTER_BUTTON_STATE_PRESSED)
            drag_begin(s, s->x, s->y);
        else
            drag_end(s, false);
    }
}

static void pointer_axis(void *data UNUSED, struct wl_pointer *pointer UNUSED,
                         uint32_t stamp UNUSED, uint32_t axis UNUSED, wl_fixed_t value UNUSED) {}

static const struct wl_pointer_listener pointer_listener = {
    .enter = pointer_enter, .leave = pointer_leave, .motion = pointer_motion,
    .button = pointer_button, .axis = pointer_axis,
};

static void bind_seat(void *data, struct wl_seat *seat, uint32_t caps)
{
    struct screen *s = data;
    if ((caps & WL_SEAT_CAPABILITY_TOUCH) && !s->touch) {
        s->touch = wl_seat_get_touch(seat);
        wl_touch_add_listener(s->touch, &touch_listener, s);
    } else if (!(caps & WL_SEAT_CAPABILITY_TOUCH) && s->touch) {
        wl_touch_release(s->touch);
        s->touch = NULL;
        touch_cancel(s, NULL);
    }
    if ((caps & WL_SEAT_CAPABILITY_POINTER) && !s->pointer) {
        s->pointer = wl_seat_get_pointer(seat);
        wl_pointer_add_listener(s->pointer, &pointer_listener, s);
    } else if (!(caps & WL_SEAT_CAPABILITY_POINTER) && s->pointer) {
        wl_pointer_release(s->pointer);
        s->pointer = NULL;
        pointer_leave(s, NULL, 0, NULL);
    }
}

static void seat_name(void *data UNUSED, struct wl_seat *seat UNUSED, const char *name UNUSED) {}
static const struct wl_seat_listener seat_listener = { .capabilities = bind_seat, .name = seat_name };

static void global(void *data, struct wl_registry *registry, uint32_t name,
                   const char *interface, uint32_t version)
{
    struct screen *s = data;
    if (!strcmp(interface, wl_compositor_interface.name))
        s->compositor = wl_registry_bind(registry, name, &wl_compositor_interface, 1);
    else if (!strcmp(interface, wl_shm_interface.name))
        s->shm = wl_registry_bind(registry, name, &wl_shm_interface, 1);
    else if (!strcmp(interface, zwlr_layer_shell_v1_interface.name))
        s->shell = wl_registry_bind(registry, name, &zwlr_layer_shell_v1_interface, 1);
    else if (!strcmp(interface, wl_seat_interface.name) && !s->seat && version >= 3) {
        s->seat = wl_registry_bind(registry, name, &wl_seat_interface, 3);
        s->seat_id = name;
        wl_seat_add_listener(s->seat, &seat_listener, s);
    }
}

static void global_removed(void *data, struct wl_registry *registry UNUSED, uint32_t name)
{
    struct screen *s = data;
    if (s->seat && s->seat_id == name) {
        bind_seat(s, s->seat, 0);
        wl_seat_destroy(s->seat);
        s->seat = NULL;
    }
}

static const struct wl_registry_listener registry_listener = {
    .global = global, .global_remove = global_removed,
};

static void configure(void *data, struct zwlr_layer_surface_v1 *layer,
                      uint32_t serial, uint32_t width, uint32_t height)
{
    struct screen *s = data;
    zwlr_layer_surface_v1_ack_configure(layer, serial);
    if (width < 130 || height < 160 || width > 4096 || height > 4096) {
        s->live = false;
        return;
    }
    if (s->width != (int)width || s->height != (int)height) {
        clear_ready(s);
        for (size_t i = 0; i < 2; ++i)
            free_frame(&s->buffers[i]);
        release_plate(s);
        s->width = (int)width;
        s->height = (int)height;
        s->dirty = true;
    }
}

static void surface_closed(void *data, struct zwlr_layer_surface_v1 *layer UNUSED)
{
    ((struct screen *)data)->live = false;
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {
    .configure = configure, .closed = surface_closed,
};

static void show(struct screen *s)
{
    s->surface = wl_compositor_create_surface(s->compositor);
    s->layer = zwlr_layer_shell_v1_get_layer_surface(s->shell, s->surface, NULL,
                                                     ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY,
                                                     "cascadia-lock");
    zwlr_layer_surface_v1_add_listener(s->layer, &layer_listener, s);
    zwlr_layer_surface_v1_set_anchor(s->layer, ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
                                    ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
                                    ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT |
                                    ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_exclusive_zone(s->layer, -1);
    zwlr_layer_surface_v1_set_keyboard_interactivity(s->layer,
                                        ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE);
    wl_surface_commit(s->surface);
}

static void sync_state(struct screen *s, bool prepare_wake)
{
    if (!s->preview && access(LOCKED, F_OK) != 0) {
        hide(s);
        return;
    }
    char raw[12];
    read_text(BACKLIGHT, raw, sizeof(raw));
    bool powered = s->preview || !raw[0] || !strcmp(raw, "0");
    // Keep the opaque lock surface mapped while the panel is dark. Wake
    // can reveal the exact last committed frame even if the flash is busy.
    if (!s->surface) {
        refresh(s,milliseconds());
        show(s);
    }
    if (prepare_wake && s->painted && !s->ready_sync && access(READY,F_OK)) {
        s->ready_sync=wl_display_sync(s->display);
        wl_callback_add_listener(s->ready_sync,&ready_listener,s);
    }
    if (powered && (!s->powered || !s->painted)) {
        int64_t now = milliseconds();
        if (!s->options.watched)
            s->visible_ms = read_visible_ms();
        s->active_at = s->next_frame = s->glint_at = now;
        s->deadline = now + s->visible_ms;
        s->reported = false;
        s->next_refresh = now + 100;
        s->dirty = true;
    }
    if (!powered) {
        bool reset = s->travel > 0 || s->dragging;
        s->tracking = s->dragging = s->touch_active = false;
        s->travel = 0;
        s->return_at = 0;
        s->slider_dirty = true;
        s->powered=false;
        if (reset && s->painted && s->width) render(s,milliseconds());
    }
    s->powered = powered;
}

static int schedule(struct screen *s)
{
    if (!s->surface || !s->width)
        return -1;
    int64_t now = milliseconds();
    if (now >= s->next_refresh) {
        if (!s->resident && !s->preview) {
            sync_state(s, false);
            if (!s->surface)
                return -1;
            s->next_refresh = now + REFRESH_MS;
        }
        if (s->powered)
            refresh(s, now);
    }
    if (s->powered && !s->preview && s->painted && !s->reported && now >= s->deadline) {
        if (s->resident) {
            pid_t parent = getppid();
            s->reported = parent > 1 && kill(parent, SIGUSR2) == 0;
        } else {
            s->reported = system("/usr/local/sbin/cascadia-idle-lock --blank") == 0;
        }
        s->next_refresh = now + REFRESH_MS;
        if (!s->reported)
            s->deadline = s->next_refresh;
    }
    if (!s->powered)
        s->reported = false;
    if (s->powered && s->return_at) {
        double k = s->reduce ? 0 : clamp(1 - (now - s->return_at) / 175., 0, 1);
        s->travel = s->return_from * k * k * k;
        if (!k)
            s->return_at = 0;
        s->dirty = s->slider_dirty = true;
    }
    bool shine = s->powered && !s->reduce && !s->dragging && !s->return_at && s->letters;
    if (shine && now >= s->glint_at)
        s->dirty = s->slider_dirty = true;
    if (!s->painted || (s->powered && (s->dirty || (!s->reduce && !s->glass && s->charging && now >= s->next_frame))))
        render(s, now);
    if (!s->powered)
        return s->resident ? -1 : REFRESH_MS;
    int64_t next = s->next_refresh;
    if (shine && s->glint_at<next) next=s->glint_at;
    if (s->return_at && now + 16 < next)
        next = now + 16;
    if (!s->preview && s->painted && !s->reported && s->deadline < next)
        next = s->deadline;
    if (!s->reduce && !s->glass && s->charging && s->next_frame < next)
        next = s->next_frame;
    return (int)clamp(next - milliseconds(), 5, REFRESH_MS);
}

int main(int argc, char **argv)
{
    struct screen s = {
        .resident = argc == 2 && !strcmp(argv[1], "--service"),
        .preview = argc == 2 && !strcmp(argv[1], "--preview"),
        .live = true,
        .visible_ms = DEFAULT_VISIBLE_MS,
    };
    if (argc != 1 && !s.resident && !s.preview) {
        fprintf(stderr, "usage: cascadia-lockscreen [--preview|--service]\n");
        return 2;
    }
    if (!s.resident && !s.preview && access(LOCKED, F_OK))
        return 0;
    if (s.resident)
        retain_controls();
    inter();
    if (s.preview && getenv("MINI_ART")) {
        s.width=getenv("MINI_PORTRAIT")?768:1024;
        s.height=getenv("MINI_PORTRAIT")?1024:768;
        refresh(&s,milliseconds());
        cairo_t *cr=cairo_create(s.plate);
        if (s.charging && !s.glass && !s.reduce)
            draw_current(cr, &s, 1400);
        s.powered=true; s.active_at=milliseconds()-885;
        slider(cr, &s);
        cairo_destroy(cr);
        int ret=cairo_surface_write_to_png(s.plate,"lock-preview.png");
        release_plate(&s);
        if(s.letters)cairo_surface_destroy(s.letters);
        return ret;
    }
    int lock = open("/run/cascadia-lockscreen.lock", O_CREAT | O_RDONLY | O_CLOEXEC, 0600);
    if (lock < 0 || flock(lock, LOCK_EX | LOCK_NB))
        return 1;
    setenv("XDG_RUNTIME_DIR", "/tmp/xdg-0", 0);
    setenv("WAYLAND_DISPLAY", "wayland-0", 0);
    s.display = wl_display_connect(NULL);
    if (!s.display)
        return 1;
    struct wl_registry *registry = wl_display_get_registry(s.display);
    wl_registry_add_listener(registry, &registry_listener, &s);
    if (wl_display_roundtrip(s.display) < 0 || !s.compositor || !s.shm || !s.shell)
        return 1;
    int changes = s.resident ? watch_options(&s, "/etc/cascadia") : -1;
    sync_state(&s, false);
    struct pollfd fds[] = {
        { .fd = wl_display_get_fd(s.display), .events = POLLIN },
        { .fd = s.resident ? STDIN_FILENO : -1, .events = POLLIN },
        { .fd = changes, .events = POLLIN },
    };
    while (s.live) {
        if (wl_display_dispatch_pending(s.display) < 0)
            break;
        int timeout = schedule(&s);
        fds[0].events = POLLIN;
        if (wl_display_flush(s.display) < 0) {
            if (errno != EAGAIN)
                break;
            fds[0].events |= POLLOUT;
        }
        int n = poll(fds, 3, timeout);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        if (fds[1].revents & (POLLHUP | POLLERR | POLLNVAL))
            break;
        if (fds[2].revents)
            options_event(&s, &fds[2]);
        if (fds[1].revents & POLLIN) {
            char events[64];
            ssize_t count = read(STDIN_FILENO, events, sizeof(events));
            if (count <= 0)
                break;
            sync_state(&s, events[count - 1] == 'W');
        }
        if (fds[0].revents & (POLLIN | POLLERR | POLLHUP))
            if (wl_display_dispatch(s.display) < 0)
                break;
    }
    if (fds[2].fd >= 0)
        close(fds[2].fd);
    hide(&s);
    if(s.letters)cairo_surface_destroy(s.letters);
    if (!s.preview)
        unlink(READY);
    wl_display_disconnect(s.display);
    close(lock);
    return 0;
}
