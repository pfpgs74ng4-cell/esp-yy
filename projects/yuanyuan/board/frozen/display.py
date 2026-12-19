"""Queued display API. Only sync() waits for the display worker."""
import _app_manager
import _display
import _thread
import errno
import struct
import time

_lock = _thread.allocate_lock()
_next = 0
_batches = {}
(_WIDTH, _HEIGHT, _FORMAT, _ASSET_BYTES_PER_PIXEL, _LIMIT, _PAYLOAD_MAX,
 _QUEUE_DEPTH, _MAX_OBJECTS, _MAX_POINTS, _DMA_BUFFER_BYTES) = _display.capabilities()
(CLEAR, TEXT, RECT, CIRCLE, BRIGHTNESS, SCREEN, SHOW_SCREEN, POSITION,
 SET_TEXT, HIDE, SHOW, DELETE, RELEASE, ANIMATE_X, IMAGE, SIZE, RADIUS, COLOR, OPACITY, ANIMATE, CANCEL, ARC, LINE, CANVAS, CONTAINER, ELLIPSE, STYLE, PAUSE, RESUME, POINTS) = range(30)
_PROPERTIES = ("x", "y", "width", "height", "opacity", "center_x", "center_y",
               "rotation", "scale_x", "scale_y", "radius", "shadow_width",
               "start_angle", "end_angle", "shadow_opacity", "red", "green", "blue",
               "centered_width", "centered_height")
_COLOR_PARTS = _PROPERTIES[15:18]
_EASING = ("linear", "ease_in", "ease_out", "ease_in_out")


def _id():
    global _next
    with _lock:
        if _next >= 0x7fffffff:
            raise OverflowError("display handle space exhausted")
        _next += 1
        return _next


def _exit_app(owner):
    _batches.pop(_thread.get_ident(), None)
    if not is_ready():
        return
    while True:
        try:
            _send(RELEASE, owner=owner)
            return
        except OSError as exc:
            if exc.args[0] not in (errno.EAGAIN, errno.ENOMEM):
                return
            time.sleep_ms(5)


def _send(op, handle=0, parent=0, x=0, y=0, width=0, height=0, color=0,
          font=14, text="", owner=None, repeat_delay=0, pixels=b""):
    current = _batches.get(_thread.get_ident())
    if current is not None:
        if current.failed:
            raise ValueError("display batch already failed")
        current.failed = True
    data = text.encode("utf-8")
    if len(data) > 95 or b"\x00" in data:
        raise ValueError("display text exceeds 95 bytes or contains NUL")
    if (op == TEXT and font not in (14, 24)) or (op != ANIMATE and not 0 <= color <= 0xffffff):
        raise ValueError("invalid font or color")
    packet = struct.pack("<11i96s", op, _app_manager._current_app() if owner is None else owner,
                         handle, parent, x, y, width, height, color, font, repeat_delay, data)
    if op in (IMAGE, CANVAS):
        if not (0 < width <= _WIDTH and 0 < height <= _HEIGHT):
            raise ValueError("image or canvas dimensions exceed the display bounds")
        if op == IMAGE and len(pixels) != _ASSET_BYTES_PER_PIXEL * width * height:
            raise ValueError("expected tightly packed little-endian RGB565 pixels")
    packet += bytes(pixels)
    if current is None:
        _display.submit(packet)
    else:
        if current.count >= _LIMIT or current.payload + len(pixels) > _PAYLOAD_MAX:
            raise OverflowError("display batch exceeds command or byte capacity")
        current.data.extend(packet)
        current.count += 1
        current.payload += len(pixels)
        current.failed = False


class batch:
    def __enter__(self):
        thread = _thread.get_ident()
        if thread in _batches:
            raise RuntimeError("nested display batch")
        self.data = bytearray()
        self.count = 0
        self.payload = 0
        self.failed = False
        _batches[thread] = self
        return self

    def __exit__(self, kind, value, tb):
        del _batches[_thread.get_ident()]
        if kind is None and self.failed:
            raise ValueError("display batch discarded")
        if kind is None and self.data:
            _display.submit(self.data)


def _opacity(value):
    if not 0 <= value <= 255:
        raise ValueError("opacity must be 0..255")
    return value


def _scale(value):
    if not 0 < value <= 16:
        raise ValueError("scale must be in (0, 16]")
    return max(1, round(value * 256))


class _batch_if_needed(batch):
    def __enter__(self):
        self.nested = _thread.get_ident() in _batches
        if not self.nested:
            super().__enter__()

    def __exit__(self, kind, value, tb):
        if not self.nested:
            super().__exit__(kind, value, tb)
        elif kind is not None:
            _batches[_thread.get_ident()].failed = True


def _play(specs, offset=0):
    with _batch_if_needed():
        for obj, prop, to, duration, delay, repeat, reverse, easing, gap in specs:
            if not (1 <= duration <= 32767 and 0 <= delay <= 32767 and -1 <= repeat <= 65535
                    and 0 <= gap <= 0x3fffffff and 0 <= offset < 0x3fff8000):
                raise ValueError("animation timing out of range")
            if prop.startswith("scale_"):
                to = _scale(to)
            elif prop == "rotation":
                to = int(to * 10)
            elif prop in ("start_angle", "end_angle"):
                if not isinstance(obj, Arc) or not 0 <= to <= 360:
                    raise ValueError("angle animation requires an Arc and 0..360 degrees")
            elif prop in ("opacity", "shadow_opacity"):
                to = _opacity(to)
            elif prop in ("width", "height", "centered_width", "centered_height", "radius", "shadow_width"):
                if not 0 <= to <= 32767:
                    raise ValueError("dimension out of range")
            if not -32768 <= to <= 32767 and prop != "color":
                raise ValueError("animated value out of range")
            if prop == "color":
                if not 0 <= to <= 0xffffff:
                    raise ValueError("invalid RGB color")
                values = zip(_COLOR_PARTS, (to >> 16, (to >> 8) & 255, to & 255))
            else:
                values = ((prop, to),)
            for channel, target in values:
                _send(ANIMATE, obj._id, 2 * offset + int(bool(reverse)), x=target,
                      y=_PROPERTIES.index(channel), width=duration, height=delay,
                      color=repeat, font=_EASING.index(easing), repeat_delay=gap, owner=obj._owner)


class AnimationGroup:
    def __init__(self):
        self._specs = []

    def add(self, obj, prop, to, duration_ms=500, delay_ms=0, repeat=0,
            reverse=False, easing="linear", repeat_delay_ms=0):
        self._specs.append((obj, prop, to, duration_ms, delay_ms, repeat, reverse, easing, repeat_delay_ms))
        return self

    def start(self):
        _play(self._specs)


class AnimationSequence:
    def __init__(self, *groups):
        self._groups = groups

    def start(self):
        offset = 0
        with _batch_if_needed():
            for index, group in enumerate(self._groups):
                _play(group._specs, offset)
                if index + 1 == len(self._groups):
                    break
                duration = 0
                for _, _, _, ms, delay, repeat, reverse, _, gap in group._specs:
                    if repeat < 0:
                        raise ValueError("only the last stage can repeat indefinitely")
                    duration = max(duration, delay + ms * (1 + bool(reverse)) * (1 + repeat) + gap * repeat)
                offset += duration


class _Object:
    def __init__(self, owner=None):
        self._id = _id()
        self._owner = _app_manager._current_app() if owner is None else owner

    def set_size(self, width, height):
        _send(SIZE, self._id, width=width, height=height, owner=self._owner)

    def set_color(self, color):
        _send(COLOR, self._id, color=color, owner=self._owner)

    def set_radius(self, radius):
        _send(RADIUS, self._id, width=radius, owner=self._owner)

    def set_opacity(self, opacity):
        _send(OPACITY, self._id, x=_opacity(opacity), owner=self._owner)

    def _style(self, operation, **options):
        _send(STYLE, self._id, font=operation, owner=self._owner, **options)

    def _state(self):
        return _display.object_state(self._owner, self._id)

    def get_position(self):
        return self._state()[:2]

    def get_size(self):
        return self._state()[2:4]

    def set_center(self, x, y):
        self._style(0, x=x, y=y)

    def set_rotation(self, degrees):
        self._style(1, x=int(degrees * 10))

    def set_scale(self, x, y=None):
        self._style(2, x=_scale(x), y=_scale(x if y is None else y))

    def set_pivot(self, x, y):
        self._style(3, x=x, y=y)

    def set_border(self, width, color, opacity=255):
        self._style(4, width=width, color=color, x=_opacity(opacity))

    def set_shadow(self, width, color=0, opacity=255, spread=0, x=0, y=0):
        self._style(5, width=width, height=spread, color=color, x=x, y=y,
                    repeat_delay=_opacity(opacity))

    def set_glow(self, width, color, opacity=128, spread=0):
        self.set_shadow(width, color, opacity, spread)

    def set_gradient(self, start, end, vertical=True):
        if not 0 <= start <= 0xffffff:
            raise ValueError("invalid gradient color")
        self._style(6, x=start, color=end, y=int(bool(vertical)))

    def set_visible(self, visible):
        if visible:
            self.show()
        else:
            self.hide()

    def set_z_index(self, index):
        self._style(7, y=index)

    def move_foreground(self):
        self.set_z_index(-1)

    def move_background(self):
        self.set_z_index(0)

    def animate(self, prop, to, duration_ms=500, delay_ms=0, repeat=0,
                reverse=False, easing="linear", repeat_delay_ms=0):
        spec = (self, prop, to, duration_ms, delay_ms, repeat, reverse, easing, repeat_delay_ms)
        _play((spec,))

    def _control(self, op, prop):
        if prop == "color":
            with _batch_if_needed():
                for part in _COLOR_PARTS:
                    self._control(op, part)
        else:
            _send(op, self._id, y=-1 if prop is None else _PROPERTIES.index(prop), owner=self._owner)

    def cancel_animation(self, prop=None):
        self._control(CANCEL, prop)

    def pause_animation(self, prop=None):
        self._control(PAUSE, prop)

    def resume_animation(self, prop=None):
        self._control(RESUME, prop)

    def get_animation_state(self, prop):
        _, _, _, _, running, paused = self._state()
        mask = sum(1 << _PROPERTIES.index(p) for p in (_COLOR_PARTS if prop == "color" else (prop,)))
        return "paused" if paused & mask else "running" if running & mask else "idle"

    def set_position(self, x, y):
        _send(POSITION, self._id, x=x, y=y, owner=self._owner)

    def animate_x(self, x, duration_ms=500):
        _send(ANIMATE_X, self._id, x=x, width=duration_ms, owner=self._owner)

    def hide(self):
        _send(HIDE, self._id, owner=self._owner)

    def show(self):
        _send(SHOW, self._id, owner=self._owner)

    def delete(self):
        _send(DELETE, self._id, owner=self._owner)


class Label(_Object):
    def __init__(self, text, x=0, y=0, color=0xffffff, font_size=14, _parent=0, _owner=None, *, parent=None):
        if parent is not None:
            _parent, _owner = parent._id, parent._owner
        super().__init__(_owner)
        _send(TEXT, self._id, _parent, x, y, color=color, font=font_size, text=text, owner=self._owner)

    def set_text(self, text):
        _send(SET_TEXT, self._id, text=text, owner=self._owner)



class Rect(_Object):
    def __init__(self, x, y, width, height, color, _parent=0, _owner=None, *, parent=None):
        if parent is not None:
            _parent, _owner = parent._id, parent._owner
        super().__init__(_owner)
        _send(RECT, self._id, _parent, x, y, width, height, color, owner=self._owner)


class Circle(_Object):
    def __init__(self, x, y, radius, color, _parent=0, _owner=None, *, parent=None):
        if parent is not None:
            _parent, _owner = parent._id, parent._owner
        super().__init__(_owner)
        _send(CIRCLE, self._id, _parent, x-radius, y-radius, radius*2, radius*2, color, owner=self._owner)


class Image(_Object):
    def __init__(self, pixels, width, height, x=0, y=0, _parent=0, _owner=None, *, parent=None):
        if parent is not None:
            _parent, _owner = parent._id, parent._owner
        super().__init__(_owner)
        _send(IMAGE, self._id, _parent, x, y, width, height, pixels=pixels, owner=self._owner)


class Arc(_Object):
    def __init__(self, x, y, size, start=0, end=90, color=0xffffff, thickness=4, parent=None):
        super().__init__(None if parent is None else parent._owner)
        with _batch_if_needed():
            _send(ARC, self._id, 0 if parent is None else parent._id, x, y, size, size,
                  color=color, font=thickness, owner=self._owner)
            self.set_angles(start, end)

    def set_angles(self, start, end):
        if not (0 <= start <= 360 and 0 <= end <= 360):
            raise ValueError("arc angles must be 0..360")
        self._style(8, x=start, y=end)

    def set_sweep_rotation(self, degrees):
        self._style(10, x=int(degrees) % 360)


class Line(_Object):
    def __init__(self, points, x=0, y=0, color=0xffffff, thickness=2, parent=None):
        super().__init__(None if parent is None else parent._owner)
        if not 1 <= thickness <= 64:
            raise ValueError("thickness must be 1..64")
        self._points(LINE, points, x, y, 0 if parent is None else parent._id, color, thickness)

    def _points(self, op, points, x=0, y=0, parent=0, color=0, thickness=0):
        points = tuple(points)
        if not 2 <= len(points) <= _MAX_POINTS:
            raise ValueError("expected 2..%d points" % _MAX_POINTS)
        if any(not (0 <= a <= 2047 and 0 <= b <= 2047) for a, b in points):
            raise ValueError("point coordinates must be 0..2047")
        data = b"".join(struct.pack("<hh", a, b) for a, b in points)
        _send(op, self._id, parent, x, y, max(a for a, b in points) + 1, max(b for a, b in points) + 1,
              color, font=len(points), repeat_delay=thickness, pixels=data, owner=self._owner)

    def set_points(self, points):
        self._points(POINTS, points)


class Path(Line):
    """Open path of straight segments."""


class Polygon(Line):
    """Closed outline of straight segments."""
    def __init__(self, points, **options):
        super().__init__(self._closed(points), **options)

    def set_points(self, points):
        super().set_points(self._closed(points))

    @staticmethod
    def _closed(points):
        points = tuple(points)
        if len(points) < 3:
            raise ValueError("polygon needs at least three vertices")
        return points + (points[0],)


class Canvas(_Object):
    def __init__(self, width, height, x=0, y=0, color=0, parent=None):
        super().__init__(None if parent is None else parent._owner)
        _send(CANVAS, self._id, 0 if parent is None else parent._id, x, y, width, height,
              color=color, owner=self._owner)

    def fill(self, color):
        self._style(9, color=color)

    def set_pixel(self, x, y, color):
        self._style(11, x=x, y=y, color=color)


class Ellipse(_Object):
    def __init__(self, x, y, width, height, color, parent=None):
        super().__init__(None if parent is None else parent._owner)
        if not width or not height:
            raise ValueError("ellipse requires nonzero dimensions")
        _send(ELLIPSE, self._id, 0 if parent is None else parent._id, x, y, width, height,
              color=color, owner=self._owner)


class Container(_Object):
    def __init__(self, x, y, width, height, color=0, parent=None):
        super().__init__(None if parent is None else parent._owner)
        _send(CONTAINER, self._id, 0 if parent is None else parent._id, x, y, width, height,
              color=color, owner=self._owner)

    def rect(self, x, y, width, height, color):
        return Rect(x, y, width, height, color, self._id, self._owner)

    def text(self, text, x=0, y=0, color=0xffffff, font_size=14):
        return Label(text, x, y, color, font_size, self._id, self._owner)


class Screen:
    def __init__(self, name):
        self._id = _id()
        self._owner = _app_manager._current_app()
        _send(SCREEN, self._id, text=name, owner=self._owner)

    def text(self, text, x=0, y=0, color=0xffffff, font_size=14):
        return Label(text, x, y, color, font_size, self._id, self._owner)

    def rect(self, x, y, width, height, color):
        return Rect(x, y, width, height, color, self._id, self._owner)

    def circle(self, x, y, radius, color):
        return Circle(x, y, radius, color, self._id, self._owner)

    def image(self, pixels, width, height, x=0, y=0):
        return Image(pixels, width, height, x, y, self._id, self._owner)

    def show(self):
        _send(SHOW_SCREEN, self._id, owner=self._owner)

    def clear(self, color=0):
        _send(CLEAR, parent=self._id, color=color, owner=self._owner)

    def delete(self):
        _send(DELETE, self._id, owner=self._owner)


def clear(color=0):
    _send(CLEAR, color=color)


def text(text, x=0, y=0, color=0xffffff, font_size=14):
    return Label(text, x, y, color, font_size)


def rect(x, y, width, height, color):
    return Rect(x, y, width, height, color)


def circle(x, y, radius, color):
    return Circle(x, y, radius, color)


def set_brightness(percent):
    if not 0 <= percent <= 100:
        raise ValueError("brightness must be 0..100")
    _send(BRIGHTNESS, width=percent)


def image(path, x=0, y=0, width=None, height=None):
    if isinstance(path, str):
        raise NotImplementedError("pass decoded RGB565 pixels and dimensions")
    return Image(path, width, height, x, y)


def is_ready():
    return _display.state()[0]


def get_info():
    return dict(width=_WIDTH, height=_HEIGHT, format=_FORMAT, fonts=(14, 24),
                queue_depth=_QUEUE_DEPTH, max_batch=_LIMIT, max_objects=_MAX_OBJECTS)


def get_limits():
    return dict(max_batch=_LIMIT, max_payload=_PAYLOAD_MAX, queue_depth=_QUEUE_DEPTH,
                max_objects=_MAX_OBJECTS, max_points=_MAX_POINTS)


def get_stats():
    s = _display.state()
    return dict(ready=s[0], submitted=s[1], processed=s[2], queue_full=s[3],
                errors=s[4], dma_errors=s[5], objects=s[7], animations=s[8],
                queue_used=s[9], queue_peak=s[10], fps=s[11], flush_us=s[12])


def get_memory_info():
    internal, psram, dma_largest = _display.memory()
    return dict(internal_free=internal, psram_free=psram, dma_largest=dma_largest,
                display_dma_buffers=_DMA_BUFFER_BYTES)


def get_last_error():
    return _display.state()[6]


def sync(timeout_ms=1000):
    if _thread.get_ident() in _batches:
        raise RuntimeError("cannot sync an open batch")
    target = _display.state()[1]
    deadline = time.ticks_add(time.ticks_ms(), timeout_ms)
    while True:
        ready, _, processed, *_rest = _display.state()
        if not ready:
            raise OSError(errno.ENODEV)
        if ((processed - target) & 0xffffffff) < 0x80000000:
            return
        if time.ticks_diff(deadline, time.ticks_ms()) <= 0:
            raise OSError(errno.ETIMEDOUT)
        time.sleep_ms(1)

