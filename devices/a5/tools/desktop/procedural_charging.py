"""Procedural Cairo artwork for the Cascadia lockscreen."""

import math

import cairo
import gi

gi.require_version("Gtk", "3.0")
from gi.repository import GLib, Gtk


CYAN = (0.05, 0.82, 1.0)
MINT = (0.10, 1.0, 0.66)
GREEN = (0.015, 1.0, 0.33)
ICE = (0.72, 1.0, 1.0)


def _linear(x0, y0, x1, y1, stops):
    gradient = cairo.LinearGradient(x0, y0, x1, y1)
    for position, color, alpha in stops:
        gradient.add_color_stop_rgba(position, *color, alpha)
    return gradient


def _glow(cr, x, y, width, height, color, alpha):
    cr.save()
    cr.translate(x, y)
    cr.scale(width, height)
    gradient = cairo.RadialGradient(0, 0, 0, 0, 0, 1)
    for fraction, strength in ((0, 1), (0.18, 0.68), (0.42, 0.26), (0.71, 0.045), (1, 0)):
        gradient.add_color_stop_rgba(fraction, *color, alpha * strength)
    cr.set_source(gradient)
    cr.rectangle(-1, -1, 2, 2)
    cr.fill()
    cr.restore()


def _reflection(cr, x, y, width, height, color, alpha):
    _glow(cr, x, y, width, height, color, alpha)
    _glow(cr, x, y, width * 0.61, height * 0.14, ICE, alpha * 0.57)


def _rounded(cr, x, y, width, height, radius):
    cr.new_sub_path()
    cr.arc(x + width - radius, y + radius, radius, -math.pi / 2, 0)
    cr.arc(x + width - radius, y + height - radius, radius, 0, math.pi / 2)
    cr.arc(x + radius, y + height - radius, radius, math.pi / 2, math.pi)
    cr.arc(x + radius, y + radius, radius, math.pi, math.pi * 1.5)
    cr.close_path()


def _inset(shape, amount):
    x, y, width, height, radius = shape
    return x + amount, y + amount, width - 2 * amount, height - 2 * amount, radius - amount


def _line(cr, *points):
    cr.move_to(*points[0])
    for point in points[1:]:
        cr.line_to(*point)


def _stroke(cr, color, alpha, width):
    cr.set_source_rgba(*color, alpha)
    cr.set_line_width(width)
    cr.stroke()


class _Artwork:
    def __init__(self, width, height, level, charging, *, cell_level=None):
        self.width = width
        self.height = height
        self.x = width / 2
        self.y = height * 0.503
        self.unit = min(width, height) / 768
        depth = min(height * 0.43, width * 0.49)
        self.radius = min(depth * 0.427, width * 0.165)
        self.shell = (width * 0.075, self.y - depth / 2, width * 0.808, depth, depth * 0.218)
        cell_x, cell_y, cell_w, cell_h, cell_radius = _inset(self.shell, 20 * self.unit)
        self.cell = (cell_x, cell_y, cell_w - 25 * self.unit, cell_h, cell_radius)
        self.level = level or 0
        self.cell_level = self.level if cell_level is None else cell_level
        self.energy = 1.0 if charging else 0.65

        # Cache the detailed geometry so a pulse only composites small surface regions.
        self.plate = cairo.ImageSurface(cairo.FORMAT_RGB24, width, height)
        context = cairo.Context(self.plate)
        self._guides(context)
        self._glass(context)
        self._circuits(context)
        self._gauge(context)
        self._highlights(context, self.energy)

        self.lights = self._pulse_surfaces() if charging else []

    def paint(self, cr, pulse, cycle):
        cr.save()
        cr.set_source_surface(self.plate)
        cr.paint()
        cr.set_operator(cairo.OPERATOR_ADD)
        for left, top, surface in self.lights:
            cr.save()
            cr.rectangle(left, top, surface.get_width(), surface.get_height())
            cr.clip()
            cr.set_source_surface(surface, left, top)
            cr.paint_with_alpha(pulse)
            cr.restore()
        if cycle is not None:
            self._current(cr, cycle)
        cr.restore()

    def _current(self, cr, phase):
        # A charging packet leaves the top of the gauge, circles once, fades,
        # then pauses before the next packet. Only the gauge is repainted.
        active = 5.8
        if phase >= active:
            return
        fade = min(1.0, phase / 0.24, (active - phase) / 0.85)
        if fade <= 0:
            return
        angle = -math.pi / 2 + math.tau * phase / active
        radius = self.radius * 1.115
        u = self.unit
        cr.save()
        cr.set_operator(cairo.OPERATOR_ADD)
        cr.set_line_cap(cairo.LINE_CAP_ROUND)
        for i in range(15):
            a = angle - i * 0.043
            cr.new_sub_path()
            cr.arc(self.x, self.y, radius, a - 0.035, a + 0.025)
            _stroke(cr, ICE if i < 3 else MINT, fade * (1 - i / 16) * 0.42, (3.2 - i * 0.10) * u)
        tip_x = self.x + radius * math.cos(angle)
        tip_y = self.y + radius * math.sin(angle)
        _glow(cr, tip_x, tip_y, 24 * u, 24 * u, MINT, fade * 0.43)
        cr.arc(tip_x, tip_y, 2.5 * u, 0, math.tau)
        cr.set_source_rgba(*ICE, fade * 0.85)
        cr.fill()
        cr.restore()

    def _guides(self, cr):
        cr.save()
        # Round caps bypass the broken rectilinear stroke path on ARM Cairo 1.18.4.
        cr.set_line_cap(cairo.LINE_CAP_ROUND)
        w, h, u = self.width, self.height, self.unit
        x, y = self.x, self.y
        navy = (0.008, 0.019, 0.040)
        cr.set_source(_linear(0, 0, 0, h, ((0, navy, 1),
                                           (0.54, (0.010, 0.048, 0.077), 1), (1, navy, 1))))
        cr.paint()
        _glow(cr, x, y, w * 0.55, h * 0.51, (0.0, 0.24, 0.31), 0.50)

        edge = 13 * u
        grid = 60 * u
        for column in range(-math.floor(x / grid), math.floor(x / grid) + 1):
            at = x + column * grid
            _line(cr, (at, edge), (at, h - edge))
        for row in range(-math.floor(y / grid), math.floor((h - y) / grid) + 1):
            at = y + row * grid
            _line(cr, (edge, at), (w - edge, at))
        _stroke(cr, CYAN, 0.095, 0.8 * u)

        orbit = max(x * 0.83, h * 0.46)
        for multiplier, alpha in ((0.97, 0.31), (1.01, 0.11), (1.10, 0.21), (1.15, 0.12)):
            cr.new_sub_path()
            cr.arc(x, y, orbit * multiplier, 0, math.tau)
            _stroke(cr, CYAN, alpha, 0.83 * u)
        for step in range(168):
            angle = step * math.tau / 168
            length = (10 if step % 6 == 0 else 4) * u
            dx, dy = math.cos(angle), math.sin(angle)
            _line(cr, (x + orbit * dx, y + orbit * dy),
                  (x + (orbit + length) * dx, y + (orbit + length) * dy))
        _stroke(cr, CYAN, 0.40, 0.85 * u)

        for side_x in (-1, 1):
            for side_y in (-1, 1):
                corner_x = x + side_x * (x - edge)
                corner_y = h / 2 + side_y * (h / 2 - edge)
                _line(cr, (corner_x - side_x * 93 * u, corner_y), (corner_x, corner_y),
                      (corner_x, corner_y - side_y * 81 * u))
                _stroke(cr, CYAN, 0.72, 1.0 * u)
                corner_x -= side_x * 10 * u
                corner_y -= side_y * 10 * u
                _line(cr, (corner_x - side_x * 22 * u, corner_y), (corner_x, corner_y),
                      (corner_x, corner_y - side_y * 22 * u))
                _stroke(cr, MINT, 0.93, 1.55 * u)
                _glow(cr, corner_x, corner_y, 31 * u, 31 * u, MINT, 0.083)

                cross_x = x + side_x * w * 0.422
                cross_y = h / 2 + side_y * h * 0.382
                _line(cr, (cross_x - 6 * u, cross_y), (cross_x + 6 * u, cross_y))
                _line(cr, (cross_x, cross_y - 6 * u), (cross_x, cross_y + 6 * u))
                _stroke(cr, CYAN, 0.64, 1.0 * u)

        for tick in range(14, int((w - edge) / (9 * u)) - 11):
            at = tick * 9 * u
            length = (10 if tick % 10 == 0 else 4 if tick % 2 else 6) * u
            if abs(at - x) > w * 0.20:
                _line(cr, (at, edge), (at, edge + length))
            _line(cr, (at, h - edge), (at, h - edge - length))
        for tick in range(12, int(h / (8 * u)) - 11):
            at = tick * 8 * u
            length = (11 if tick % 10 == 0 else 5 if tick % 2 else 3) * u
            if abs(at - y) > self.shell[3] * 0.39:
                _line(cr, (edge, at), (edge + length, at))
                _line(cr, (w - edge, at), (w - edge - length, at))
        _stroke(cr, CYAN, 0.56, 0.80 * u)

        for position, span in ((self.y - self.shell[3] / 2 - 13 * u, w * 0.23),
                               (self.y + self.shell[3] / 2 + 15 * u, w * 0.18)):
            for tick in range(-int(span / (9 * u)), int(span / (9 * u)) + 1):
                at = x + tick * 9 * u
                length = (13 if tick % 12 == 0 else 5 if tick % 2 else 7) * u
                _line(cr, (at, position - length / 2), (at, position + length / 2))
            _stroke(cr, CYAN, 0.57, 0.85 * u)
        cr.restore()

    def _glass(self, cr):
        left, top, width, height, _ = self.shell
        right, bottom, y = left + width, top + height, self.y
        u = self.unit
        mint = self.energy
        _glow(cr, self.x, y, width * 0.68, height * 0.77, (0.0, 0.42, 0.48), 0.33)

        terminal = (right - 25 * u, y - height * 0.21, 71 * u, height * 0.42, 25 * u)
        _rounded(cr, *terminal)
        cr.set_source(_linear(0, terminal[1], 0, terminal[1] + terminal[3], (
            (0, (0.04, 0.63, 0.90), 1), (0.08, (0.01, 0.13, 0.26), 1),
            (0.62, (0.0, 0.05, 0.12), 1), (0.87, (0.02, 0.40, 0.44), 1),
            (1, (0.05, 0.72, 0.88), 1),
        )))
        cr.fill_preserve()
        _stroke(cr, CYAN, 0.91, 1.9 * u)
        _rounded(cr, *_inset(terminal, 11 * u))
        _stroke(cr, MINT, 0.71 * mint, 1.15 * u)

        shell_fill = _linear(0, top, 0, bottom, (
            (0, (0.02, 0.47, 0.54), 1), (0.035, (0.04, 0.16, 0.25), 1),
            (0.14, (0.01, 0.065, 0.12), 1), (0.70, (0.008, 0.035, 0.082), 1),
            (0.95, (0.01, 0.18, 0.24), 1), (1, (0.03, 0.43, 0.43), 1),
        ))
        _rounded(cr, *self.shell)
        cr.set_source(shell_fill)
        cr.fill()

        glass_rim = _linear(left, top, right, bottom, (
            (0, ICE, 0.98), (0.19, MINT, 0.85), (0.44, CYAN, 0.74),
            (0.77, MINT, 0.91), (1, ICE, 0.96),
        ))
        for stroke_width, strength in ((23, 0.026), (13, 0.055), (6, 0.16)):
            _rounded(cr, *self.shell)
            _stroke(cr, CYAN, strength, stroke_width * u)
        for inset, stroke_width in ((0, 1.85), (8, 0.88), (13, 0.73)):
            _rounded(cr, *_inset(self.shell, inset * u))
            cr.set_source(glass_rim)
            cr.set_line_width(stroke_width * u)
            cr.stroke()

        cell_x, cell_y, cell_w, cell_h, _ = self.cell
        _rounded(cr, *self.cell)
        cr.set_source(_linear(0, cell_y, 0, cell_y + cell_h, (
            (0, (0.04, 0.41 * mint, 0.42 * mint), 1),
            (0.10, (0.009, 0.17 * mint, 0.17 * mint), 1),
            (0.55, (0.004, 0.071, 0.079), 1),
            (0.87, (0.009, 0.19 * mint, 0.15 * mint), 1),
            (1, (0.03, 0.45 * mint, 0.34 * mint), 1),
        )))
        cr.fill_preserve()
        _stroke(cr, MINT, 0.87 * mint, 1.5 * u)

        cr.save()
        _rounded(cr, *self.cell)
        cr.clip()
        fill_width = cell_w * self.cell_level / 100
        if fill_width > 0:
            cr.set_source(_linear(0, cell_y, 0, cell_y + cell_h, (
                (0, CYAN, 0.14 * mint), (0.52, MINT, 0.21 * mint),
                (1, GREEN, 0.38 * mint))))
            cr.rectangle(cell_x, cell_y, fill_width, cell_h)
            cr.fill()
            fill_x = cell_x + fill_width
            _glow(cr, fill_x, y, 13 * u, cell_h * 0.48, MINT, 0.30 * mint)
            _line(cr, (fill_x, cell_y + 13 * u), (fill_x, cell_y + cell_h - 13 * u))
            _stroke(cr, MINT, 0.54 * mint, 1.1 * u)
        pitch = 16 * u
        for column in range(-int(width / (2 * pitch)), int(width / (2 * pitch)) + 1):
            x = self.x + column * pitch
            _line(cr, (x, top), (x, bottom))
        for row in range(-int(height / (2 * pitch)), int(height / (2 * pitch)) + 1):
            grid_y = y + row * pitch
            _line(cr, (left, grid_y), (right, grid_y))
        _stroke(cr, MINT, 0.22 * mint, 0.62 * u)
        _glow(cr, left + 62 * u, top + 32 * u, width * 0.53, 64 * u, MINT, 0.38 * mint)
        band_y = bottom - 52 * u
        cr.set_source(_linear(0, band_y, 0, bottom - 20 * u, (
            (0, GREEN, 0), (0.72, GREEN, 0.12 * mint), (1, GREEN, 0.51 * mint),
        )))
        cr.rectangle(cell_x, band_y, cell_w, 32 * u)
        cr.fill()
        _glow(cr, self.x, bottom - 27 * u, width * 0.64, 57 * u, GREEN, 0.70 * mint)
        cr.restore()

    def _circuits(self, cr):
        left, _, width, _, _ = self.cell
        x, y, r, u = self.x, self.y, self.radius, self.unit
        traces = ((-0.82, -0.48, 1.42, 0.27), (-0.68, -0.39, 1.66, 0.36),
                  (-0.47, -0.19, 1.27, 0.19), (-0.25, -0.012, 1.31, 0.30),
                  (0.38, 0.13, 1.28, 0.43), (0.60, 0.39, 1.35, 0.35),
                  (0.95, 0.64, 1.67, 0.46))
        cr.save()
        _rounded(cr, *self.cell)
        cr.clip()
        for side in (-1, 1):
            wall = left + width if side > 0 else left
            for index, (start, end, pad, branch) in enumerate(traces):
                if side > 0:
                    start, end = start + 0.06, end + 0.10
                tip = x + side * pad * r
                span = abs(wall - tip)
                branch_start = wall - side * span * branch
                diagonal = min(abs(end - start) * r, span * 0.46)
                branch_end = branch_start - side * diagonal
                color = CYAN if (index + side) % 3 == 0 else MINT
                _line(cr, (wall, y + start * r), (branch_start, y + start * r),
                      (branch_end, y + end * r), (tip, y + end * r))
                cr.set_source_rgba(*color, 0.09 * self.energy)
                cr.set_line_width(4.2 * u)
                cr.stroke_preserve()
                fade = _linear(wall, y, tip, y, ((0, color, 0.27 * self.energy),
                                                (1, color, 0.94 * self.energy)))
                cr.set_source(fade)
                cr.set_line_width(1.05 * u)
                cr.stroke()
                _glow(cr, tip, y + end * r, 10 * u, 10 * u, color, 0.28 * self.energy)
                cr.arc(tip, y + end * r, (3.4 if index % 3 else 2.35) * u, 0, math.tau)
                cr.set_source_rgba(*color, 0.95 * self.energy)
                cr.fill()

        for multiplier in (1.25, 1.45, 1.58, 1.78, 2.03):
            cr.new_sub_path()
            cr.arc(x, y, r * multiplier, 0, math.tau)
            _stroke(cr, CYAN, 0.21 * self.energy, 0.83 * u)
        cr.restore()

    def _gauge(self, cr):
        x, y, r, u = self.x, self.y, self.radius, self.unit
        lens = cairo.RadialGradient(x, y, r * 0.35, x, y, r * 1.21)
        lens.add_color_stop_rgba(0, 0.005, 0.034, 0.049, 0.95)
        lens.add_color_stop_rgba(0.74, 0.01, 0.079, 0.074, 0.95)
        lens.add_color_stop_rgba(1, 0.01, 0.085, 0.079, 0.32)
        cr.arc(x, y, r * 1.21, 0, math.tau)
        cr.set_source(lens)
        cr.fill()

        for multiplier, alpha, width in ((0.89, 0.43, 1.0), (1.04, 0.30, 1.0),
                                         (1.095, 0.78, 1.2), (1.18, 0.56, 0.83)):
            cr.new_sub_path()
            cr.arc(x, y, r * multiplier, 0, math.tau)
            if multiplier < 1:
                cr.set_dash((1.1 * u, 5.7 * u))
            _stroke(cr, MINT, alpha * self.energy, width * u)
            cr.set_dash(())

        for index in range(100):
            angle = math.tau * index / 100 - math.pi / 2
            start = angle + 0.009
            end = angle + math.tau / 100 - 0.009
            inner = r - (11 if index % 5 else 13) * u
            cr.new_sub_path()
            cr.arc(x, y, r, start, end)
            cr.arc_negative(x, y, inner, end, start)
            cr.close_path()
            color = MINT if index % 12 < 9 else CYAN
            strength = 0.70 + 0.28 * math.cos(angle + 1.85)
            alpha = strength * self.energy if index < self.level else 0.16
            cr.set_source_rgba(*color, alpha)
            cr.fill()

        bolt_y = y - r * 0.50
        _glow(cr, x, bolt_y, 48 * u, 48 * u, GREEN, 0.19 * self.energy)
        _line(cr, (x + 13 * u, bolt_y - 27 * u), (x - 18 * u, bolt_y + 4 * u),
              (x - 4 * u, bolt_y + 4 * u), (x - 11 * u, bolt_y + 26 * u),
              (x + 18 * u, bolt_y - 5 * u), (x + 3 * u, bolt_y - 5 * u))
        cr.close_path()
        cr.set_source(_linear(x, bolt_y - 27 * u, x, bolt_y + 26 * u, (
            (0, ICE, self.energy), (0.38, MINT, self.energy), (1, GREEN, self.energy),
        )))
        cr.fill()

    def _reflections(self):
        left, top, width, height, _ = self.shell
        right, bottom, u = left + width, top + height, self.unit
        return (
            (left + 49 * u, top + 23 * u, 112 * u, 36 * u, MINT, 0.47),
            (self.width * 0.732, top + 2 * u, 112 * u, 26 * u, CYAN, 0.74),
            (self.x, bottom - 1 * u, 125 * u, 32 * u, CYAN, 0.82),
            (left + 5 * u, self.y - 34 * u, 33 * u, 100 * u, MINT, 0.45),
            (right + 38 * u, self.y - 7 * u, 36 * u, 104 * u, CYAN, 0.47),
            (self.x, bottom - 26 * u, self.width * 0.36, 30 * u, GREEN, 0.46),
        )

    def _pulse_surfaces(self):
        u = self.unit
        bolt = (self.x, self.y - self.radius * 0.50, 47 * u, 47 * u, MINT, 0.15)
        surfaces = []
        for x, y, width, height, color, alpha in (*self._reflections(), bolt):
            left = max(0, math.floor(x - width))
            top = max(0, math.floor(y - height))
            right = min(self.width, math.ceil(x + width))
            bottom = min(self.height, math.ceil(y + height))
            surface = cairo.ImageSurface(cairo.FORMAT_ARGB32, right - left, bottom - top)
            _reflection(cairo.Context(surface), x - left, y - top, width, height, color, alpha * 0.72)
            surfaces.append((left, top, surface))
        return surfaces

    def _highlights(self, cr, strength):
        _, top, _, height, _ = self.shell
        bottom, u = top + height, self.unit
        cr.save()
        cr.set_operator(cairo.OPERATOR_ADD)
        for x, y, width, height, color, alpha in self._reflections():
            _reflection(cr, x, y, width, height, color, alpha * strength)

        for center_y, extent in ((top, top - 36 * u), (bottom, bottom + 64 * u)):
            _line(cr, (self.x, center_y), (self.x, extent))
            cr.set_source(_linear(0, center_y, 0, extent, ((0, CYAN, 0.72 * strength), (1, CYAN, 0))))
            cr.set_line_width(u)
            cr.stroke()
        cr.restore()


class ChargingBackground(Gtk.DrawingArea):
    """Draw the battery display behind an interactive GTK overlay."""

    def __init__(self):
        super().__init__()
        self._state = (None, False)
        self._display_on = True
        self._cache_key = None
        self._artwork = None
        self._timer = 0
        self._started = 0
        self._ticks = 0
        self._settings_handler = 0
        self.connect("draw", self._draw)
        self.connect("map", self._map)
        self.connect("unmap", self._unmap)

    def set_battery(self, level, status):
        """Accept the Linux battery capacity and status used by the lockscreen."""
        try:
            percentage = min(100, max(0, int(level)))
        except (ValueError, TypeError, OverflowError):
            percentage = None
        state = percentage, status == "Charging"
        if state != self._state:
            self._state = state
            self._sync_timer()
            self.queue_draw()

    def set_display_on(self, display_on):
        """Stop pulsing while the backlight is off, even if the widget is mapped."""
        display_on = bool(display_on)
        if display_on != self._display_on:
            self._display_on = display_on
            self._sync_timer()

    def _map(self, _widget):
        self._settings_handler = self.get_settings().connect(
            "notify::gtk-enable-animations", self._sync_timer)
        self._sync_timer()

    def _unmap(self, _widget):
        self.get_settings().disconnect(self._settings_handler)
        self._settings_handler = 0
        self._stop_timer()

    def _stop_timer(self):
        if self._timer:
            GLib.source_remove(self._timer)
            self._timer = 0

    def _sync_timer(self, *_args):
        animate = (
            self._state[1]
            and self._display_on
            and self.get_mapped()
            and self.get_settings().get_property("gtk-enable-animations")
        )
        if animate and not self._timer:
            self._started = GLib.get_monotonic_time()
            self._ticks = 0
            self._timer = GLib.timeout_add(80, self._tick)
            self._queue_glow()
        elif self._timer and not animate:
            self._stop_timer()
            self._queue_glow()

    def _queue_glow(self):
        if self._artwork is not None:
            for left, top, surface in self._artwork.lights:
                self.queue_draw_area(left, top, surface.get_width(), surface.get_height())

    def _tick(self):
        self._ticks += 1
        if self._artwork is not None:
            radius = self._artwork.radius * 1.38
            x, y = self._artwork.x, self._artwork.y
            self.queue_draw_area(int(x - radius), int(y - radius),
                                 int(radius * 2 + 2), int(radius * 2 + 2))
        if self._ticks % 6 == 0:
            self._queue_glow()
        return GLib.SOURCE_CONTINUE

    def _draw(self, _widget, cr):
        width = self.get_allocated_width()
        height = self.get_allocated_height()
        if width < 2 or height < 2:
            return False
        cache_key = (width, height, *self._state)
        if cache_key != self._cache_key:
            self._artwork = _Artwork(*cache_key)
            self._cache_key = cache_key
        pulse = 0.24
        if self._timer:
            elapsed = (GLib.get_monotonic_time() - self._started) / 1_000_000
            pulse = 0.52 - 0.38 * math.cos(elapsed * math.tau / 7.0)
        cycle = elapsed % 8.0 if self._timer else None
        self._artwork.paint(cr, pulse, cycle)
        return False
