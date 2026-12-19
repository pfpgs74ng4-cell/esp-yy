# Display API

The display Python API is a queued facade over the native `_display` module.
It drives the 240 × 280 RGB565 ST7789V2 panel through a background LVGL worker.
The frozen facade is `projects/yuanyuan/board/frozen/display.py`; the native
queue module is `projects/yuanyuan/board/display_module.c`.

This document covers the Python API only. For wiring, board pin assignment,
LVGL dependency, build details, resource limits, ownership rules, and the
hardware verification checklist, see [DISPLAY.md](../DISPLAY.md).

> Only `sync()` waits for the display worker. All other calls enqueue commands
> and return immediately.

## Quick start

```python
import time
import display

with display.batch():
    screen = display.Screen("weather")
    label = screen.text("23 C", x=20, y=30, color=0xffffff, font_size=24)
    screen.show()
display.sync(1000)
label.animate_x(90, duration_ms=800)
time.sleep(5)
```

Upload the example from `projects/yuanyuan/examples/`, then run it from the
serial console, e.g. `run /lcd_colorbar_test.py`. Use a separate filename for
initial testing so the startup application is preserved.

## Module functions

| Function | Description |
|---|---|
| `clear(color=0)` | Clear the shared home screen |
| `text(text, x=0, y=0, color=0xffffff, font_size=14)` | Add a label to the home screen; returns a `Label` |
| `rect(x, y, width, height, color)` | Add a filled rectangle to the home screen; returns a `Rect` |
| `circle(x, y, radius, color)` | Add a filled circle to the home screen; returns a `Circle` |
| `image(pixels, x=0, y=0, width=None, height=None)` | Add an RGB565 image; returns an `Image`. Pass decoded pixels, not a path (the first parameter is named `path` internally) |
| `set_brightness(percent)` | Set backlight brightness, 0–100 (PWM at 5 kHz) |
| `is_ready()` | `True` when the display service is ready |
| `get_info()` | Geometry, format, fonts, and limits (see below) |
| `get_stats()` | Counters and readiness (see below) |
| `get_last_error()` | Most recent asynchronous error string |
| `sync(timeout_ms=1000)` | Wait until previously admitted commands are processed |

`get_info()` returns:

```python
{"width": 240, "height": 280, "format": "RGB565",
 "fonts": (14, 24), "queue_depth": 8, "max_batch": 16, "max_objects": 96}
```

`get_stats()` returns:

```python
{"ready": bool, "submitted": int, "processed": int,
 "queue_full": int, "errors": int, "dma_errors": int}
```

`sync()` waits only for previously admitted command groups to be processed.
It does not wait for an animation to finish, for panel scanout, or for final
DMA completion. It raises `OSError(ENODEV)` if the device is not ready and
`OSError(ETIMEDOUT)` on timeout. Calling it inside an open `batch()` raises
`RuntimeError`.

## Object proxies

`Label`, `Rect`, `Circle`, and `Image` share these methods:

| Method | Description |
|---|---|
| `set_position(x, y)` | Move the object. For circles this is the bounding box's top-left |
| `set_size(width, height)` | Resize; an image is stretched |
| `set_radius(radius)` | Set corner/circle radius |
| `set_color(color)` | Set color; tints an image |
| `set_opacity(opacity)` | Set opacity, 0–255 |
| `hide()` / `show()` | Toggle visibility |
| `delete()` | Release the object and cancel its animations |
| `animate(prop, to, duration_ms=500, delay_ms=0, repeat=0, reverse=False, easing="linear", repeat_delay_ms=0)` | Animate a property |
| `cancel_animation(prop=None)` | Freeze one property, or all when `prop` is omitted |

`Label` additionally provides `set_text(text)`.

`Circle(x, y, radius, color)` takes the center coordinates; later
`set_position` calls use the bounding box's top-left. `Rect(x, y, width, height,
color)` uses the top-left point. Colors are 24-bit RGB. Built-in Montserrat
fonts are sizes 14 and 24; no CJK font is packaged. Text is limited to 95 UTF-8
bytes and may not contain NUL.

`Image` takes tightly packed little-endian RGB565 pixels up to 240 × 280. The
queue copies the data, so the caller's buffer may be reused after submission;
decode compressed images before submission.

### Animations

`animate()` supports the properties `x`, `y`, `width`, `height`, and `opacity`.
Duration is 1–32767 ms and initial delay is 0–32767 ms. `repeat` counts
additional cycles and `-1` loops indefinitely. `reverse` adds a return leg of
equal duration. Easing curves: `linear`, `ease_in`, `ease_out`, `ease_in_out`.

`animate_x(x, duration_ms=500)` is a shorthand for animating `x`.

The worker reads the current value and installs the LVGL animation. Object
destruction also cancels animations, including during screen deletion,
application exit, and VM reset.

## `Screen`

An independent LVGL root. Deleting a screen invalidates its children and
returns an active display to the home screen.

```python
screen = display.Screen("name")
label = screen.text("hi", x=10, y=10)
rect = screen.rect(0, 0, 240, 280, 0x000000)
circle = screen.circle(120, 140, 20, 0xff0000)
image = screen.image(pixels, width, height, x=0, y=0)
screen.show()
screen.clear(color=0)
screen.delete()
```

| Method | Returns | Description |
|---|---|---|
| `text(text, x=0, y=0, color=0xffffff, font_size=14)` | `Label` | Add a label to this screen |
| `rect(x, y, width, height, color)` | `Rect` | Add a filled rectangle |
| `circle(x, y, radius, color)` | `Circle` | Add a filled circle |
| `image(pixels, width, height, x=0, y=0)` | `Image` | Add an RGB565 image |
| `show()` | `None` | Make this screen active |
| `clear(color=0)` | `None` | Clear this screen |
| `delete()` | `None` | Delete this screen and its children |

## `batch()`

`with display.batch():` groups up to 16 commands from the calling thread into
one queue entry. The worker runs the group before its next refresh. Admission
is atomic: either the whole group is admitted or none of it is. Nested batches
are not allowed.

```python
with display.batch():
    display.clear(0)
    display.text("ready", x=20, y=30, font_size=24)
    display.rect(0, 0, 240, 40, 0x222222)
```

Instructions:

- A batch holds at most 16 commands and 134,400 additional pixel bytes.
- Execution errors are reported asynchronously through `get_last_error()` and
  the error counter; they do not roll back earlier operations.
- A full batch raises `ValueError`. Syncing inside an open batch raises
  `RuntimeError`.

## Errors and limits

Commands never wait for queue space. Submission failures raise `OSError` with
these errno values:

| errno | Cause |
|---|---|
| `EAGAIN` | Command queue full |
| `ENOMEM` | Allocation failure |
| `ENODEV` | Hardware or display service unavailable |
| `ETIMEDOUT` | `sync()` timed out |

There are 96 managed object slots and 8 queue entries, each with a 140-byte
header. A live image owns its pixel storage until deletion. Stale handles and
object-capacity failures appear in the error counter and last-error string.

Application ownership matters: a managed application's exit queues release of
its objects. Keep the application running while its scene should remain
visible. Child threads may use proxies passed by the owning application. New
top-level objects made by unmanaged threads belong to the shared runtime and
require explicit deletion or a soft reset. See
[DISPLAY.md § Ownership and memory](../DISPLAY.md#ownership-and-memory).

## See also

- [DISPLAY.md](../DISPLAY.md) — wiring, build, resource limits, ownership, hardware verification
- [Python API](python.md) — `_app_manager`, `_wifi_config`, and OTA modules
- [Web API](web.md) — HTTP file service and OTA endpoints
