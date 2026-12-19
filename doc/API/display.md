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

`get_info()` reports the logical geometry, RGB565 asset format and limits from the native display configuration. Use its width and height for portable layouts. Here is the result for the current board.

```python
{"width": 240, "height": 280, "format": "RGB565",
 "fonts": (14, 24), "queue_depth": 8, "max_batch": 128, "max_objects": 96}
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

`with display.batch():` groups up to 128 commands from the calling thread into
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

- A batch holds at most 128 commands and 134,400 additional payload bytes.
- Execution errors are reported asynchronously through `get_last_error()` and
  the error counter; they do not roll back earlier operations.
- A full batch raises `OverflowError`. Syncing inside an open batch raises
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

## Extended graphics and style

Object coordinates are pixels relative to the parent. New constructors accept
`parent=None` (shared home), an explicit Screen or a Container. Colors are RGB888
integers. Commands return `None` unless specified. A constructor returns a proxy
immediately. Use `display.sync()` before reading the first geometry snapshot.

| Constructor or method | Behavior |
|---|---|
| `Ellipse(x, y, width, height, color, parent=None)` | A filled native circle scaled on both axes |
| `Arc(x, y, size, start=0, end=90, color=0xffffff, thickness=4, parent=None)` | Native arc. Angles are 0?360 degrees, thickness 1?64 pixels |
| `arc.set_angles(start, end)`, `arc.set_sweep_rotation(degrees)` | Update the indicator sweep or rotate its origin |
| `Line(points, x=0, y=0, color=0xffffff, thickness=2, parent=None)` | 2?128 local point pairs, 0?2047 pixels, thickness 1?64 |
| `Path(points, **options)`, `Polygon(points, **options)` | Open straight segments and closed outlines. Polygon accepts 3?127 vertices |
| `line.set_points(points)` | Replace the copied point data on the existing object |
| `Canvas(width, height, x=0, y=0, color=0, parent=None)` | RGB565 framebuffer up to the logical display dimensions. Use `fill(color)` or `set_pixel(x,y,color)` |
| `Container(x, y, width, height, color=0, parent=None)` | Clipping parent with background. Includes `rect(...)` and `text(...)` |
| `get_position()`, `get_size()` | Return a pair from the last published Worker snapshot. Unknown, pending or deleted handles raise `ValueError` |
| `set_center(x,y)`, `set_visible(bool)` | Set center position or visibility |
| `set_rotation(degrees)`, `set_scale(x,y=None)`, `set_pivot(x,y)` | LVGL transforms. Scale accepts a factor between 0 (exclusive) and 16, and pivot is object-relative |
| `set_border(width,color,opacity=255)` | Set the object's border |
| `set_shadow(width,color=0,opacity=255,spread=0,x=0,y=0)`, `set_glow(width,color,opacity=128,spread=0)` | Shadow or centered glow |
| `set_gradient(start,end,vertical=True)` | Two-color background gradient. An opaque image or canvas can cover its background |
| `set_z_index(index)`, `move_foreground()`, `move_background()` | Reorder within the same parent. Negative indices count from the end |

Existing Rect, Circle, Label, Image and Screen constructors remain available.
Size changes on a Line or Canvas change the viewport. They keep the point
coordinates and canvas storage dimensions. Use a transform to scale the content.
Round clipping and other wrapper styles affect the object's bounding box rather
than the underlying point data. Polygon fill and B?zier/SVG path parsing are
outside this interface. Use Canvas for pre-rasterized artwork.

## Extended animation controls

In addition to the existing property names, `animate()` accepts
`center_x`, `center_y`, `centered_width`, `centered_height`, `rotation`
(degrees), `scale_x`, `scale_y` (factors), `color` (RGB888), `radius`,
`shadow_width`, `shadow_opacity`, `start_angle` and `end_angle`.
Angle animations require Arc and other objects raise `ValueError`.
Centered dimensions preserve the current center on their axis while resizing.
Avoid running overlapping setters on the same geometry (such as height and
centered_height together).

`pause_animation(prop=None)`, `resume_animation(prop=None)` and
`cancel_animation(prop=None)` submit controls for a property or all properties.
`get_animation_state(prop)` returns `"idle"`, `"running"` or `"paused"` as of
the last Worker snapshot. Pending delayed tracks count as running. Pausing
preserves the Worker-side clock for the active track. Group stages use their
declared time offsets, so pausing an individual track does not retime later
stages. A group or sequence is admitted in one batch.

```python
eye.set_radius(12)
blink = display.AnimationGroup().add(eye, "centered_height", 4, 120, reverse=True)
glow = display.AnimationGroup().add(eye, "shadow_opacity", 45, 500, reverse=True)
display.AnimationSequence(blink, glow).start()
```

`AnimationGroup.add(obj, prop, to, duration_ms=500, delay_ms=0, repeat=0,
reverse=False, easing="linear", repeat_delay_ms=0)` returns the group for
chaining. `start()` submits all tracks. `AnimationSequence(*groups).start()`
places each group after the longest declared track in the preceding group.
Only the final group may repeat indefinitely.

## Diagnostics and verification

`get_limits()` returns the batch, payload, queue, object and point limits.
`get_stats()` retains the existing counters and adds live objects and
animations, queue occupancy and peak, completed refreshes per second and
last partial flush latency in microseconds. `get_memory_info()` reports
system-wide free internal and PSRAM bytes, largest internal DMA block and
fixed display DMA buffer bytes. The memory figures include the rest of the
firmware. Large queue packets and image/canvas buffers prefer PSRAM, with an
internal-heap fallback. DMA draw buffers remain internal.

Run `graphics_demo.py`, `animation_demo.py`, `batch_stress_test.py`,
`memory_stress_test.py`, `multi_app_display_test.py` and
`living_core_demo.py` from the examples directory on a development board.
For app failure cleanup, upload a second copy of the multi-app example with
`fail` in the filename, then run both copies under App Manager and compare
object and animation counts after both exit.

## See also

- [DISPLAY.md](../DISPLAY.md) — wiring, build, resource limits, ownership, hardware verification
- [Python API](python.md) — `_app_manager`, `_wifi_config`, and OTA modules
- [Web API](web.md) — HTTP file service and OTA endpoints
