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
_LIMIT = 16
(CLEAR, TEXT, RECT, CIRCLE, BRIGHTNESS, SCREEN, SHOW_SCREEN, POSITION,
 SET_TEXT, HIDE, SHOW, DELETE, RELEASE, ANIMATE_X, IMAGE, SIZE, RADIUS, COLOR, OPACITY, ANIMATE, CANCEL) = range(21)
_PROPERTIES = ("x", "y", "width", "height", "opacity")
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
            if exc.args[0] != errno.EAGAIN:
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
    if op == IMAGE:
        if not (0 < width <= 240 and 0 < height <= 280 and len(pixels) == 2 * width * height):
            raise ValueError("expected tightly packed little-endian RGB565 pixels")
        packet += bytes(pixels)
    if current is None:
        _display.submit(packet)
    else:
        if current.count >= _LIMIT or len(current.data) + len(packet) > 140 * _LIMIT + 240 * 280 * 2:
            raise ValueError("display batch is full")
        current.data.extend(packet)
        current.count += 1
        current.failed = False


class batch:
    def __enter__(self):
        thread = _thread.get_ident()
        if thread in _batches:
            raise RuntimeError("nested display batch")
        self.data = bytearray()
        self.count = 0
        self.failed = False
        _batches[thread] = self
        return self

    def __exit__(self, kind, value, tb):
        del _batches[_thread.get_ident()]
        if kind is None and self.failed:
            raise ValueError("display batch discarded")
        if kind is None and self.data:
            _display.submit(self.data)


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
        _send(OPACITY, self._id, x=opacity, owner=self._owner)

    def animate(self, prop, to, duration_ms=500, delay_ms=0, repeat=0,
                reverse=False, easing="linear", repeat_delay_ms=0):
        _send(ANIMATE, self._id, int(bool(reverse)), x=to, y=_PROPERTIES.index(prop),
              width=duration_ms, height=delay_ms, color=repeat, font=_EASING.index(easing),
              repeat_delay=repeat_delay_ms, owner=self._owner)

    def cancel_animation(self, prop=None):
        _send(CANCEL, self._id, y=-1 if prop is None else _PROPERTIES.index(prop), owner=self._owner)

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
    def __init__(self, text, x=0, y=0, color=0xffffff, font_size=14, _parent=0, _owner=None):
        super().__init__(_owner)
        _send(TEXT, self._id, _parent, x, y, color=color, font=font_size, text=text, owner=self._owner)

    def set_text(self, text):
        _send(SET_TEXT, self._id, text=text, owner=self._owner)



class Rect(_Object):
    def __init__(self, x, y, width, height, color, _parent=0, _owner=None):
        super().__init__(_owner)
        _send(RECT, self._id, _parent, x, y, width, height, color, owner=self._owner)


class Circle(_Object):
    def __init__(self, x, y, radius, color, _parent=0, _owner=None):
        super().__init__(_owner)
        _send(CIRCLE, self._id, _parent, x-radius, y-radius, radius*2, radius*2, color, owner=self._owner)


class Image(_Object):
    def __init__(self, pixels, width, height, x=0, y=0, _parent=0, _owner=None):
        super().__init__(_owner)
        _send(IMAGE, self._id, _parent, x, y, width, height, pixels=pixels, owner=self._owner)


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
    return dict(width=240, height=280, format="RGB565", fonts=(14, 24),
                queue_depth=8, max_batch=_LIMIT, max_objects=96)


def get_stats():
    s = _display.state()
    return dict(ready=s[0], submitted=s[1], processed=s[2], queue_full=s[3],
                errors=s[4], dma_errors=s[5])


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

