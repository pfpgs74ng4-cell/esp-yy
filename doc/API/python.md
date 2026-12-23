# Python API

This document describes the MicroPython-facing modules on the device. The
runtime freezes several modules into the firmware from
`projects/yuanyuan/board/frozen/`; three Yuanyuan native modules are registered in C.
Applications run inside one shared MicroPython VM and are not isolated from
each other. See [Runtime Design](../RUNTIME_DESIGN.md) for the execution model.

> Serial console commands are documented in
> [Runtime Design § ESP Console](../RUNTIME_DESIGN.md#esp-console), not here.
> The display module has its own reference: [Display API](display.md).

## Module overview

| Module | Kind | Purpose |
|---|---|---|
| `_app_manager` | frozen Python | Start, inspect, and stop managed applications |
| `_wifi_config` | frozen Python | Save and apply Wi-Fi configuration |
| `_yuanyuan` | native C | Console command queue and Wi-Fi save completion |
| `_yuanyuan_ota` | native C | Firmware OTA write, status, and confirmation |
| `display` | frozen Python | Queued graphics, screens and animations; see [Display API](display.md) |
| `_display` | native C | Internal queue, status and resource bindings used by `display` |

Frozen modules are part of the firmware and available to every application via
`import`. They are not ordinary files on the device and cannot be edited over
HTTP.

## `_app_manager`

Manages cooperative application lifecycles. Up to four applications may be
active at once; up to 16 records are retained in history.

```python
import _app_manager

app_id = _app_manager.start("/apps/display.py")
print(_app_manager.status(app_id))
print(_app_manager.list())
_app_manager.stop(app_id)
```

### Functions

| Function | Returns | Description |
|---|---|---|
| `start(path)` | `int` | Start the script at absolute `path` in a new thread; returns the application id |
| `status(app_id)` | `dict` | Return one application record |
| `list()` | `list[dict]` | Return all retained application records |
| `stop(app_id)` | `None` | Request cooperative termination |
| `stop_requested()` | `bool` | `True` when the calling application thread has been asked to stop |

`start` validates that the path is absolute and contains no `..`. It rejects a
duplicate active path, raises `RuntimeError` when the active limit (4) is
reached, and returns immediately without waiting for the script to compile or
run. A failed start records the error in the application record.

`list()` and `status()` return records with these keys:

| Key | Type | Meaning |
|---|---|---|
| `id` | `int` | Application id |
| `name` | `str` | Final path component |
| `path` | `str` | Absolute script path |
| `thread_id` | `int` or `None` | Underlying thread id once started |
| `state` | `str` | Current lifecycle state |
| `error` | `str` or `None` | Truncated exception text on failure |

### Lifecycle

```text
STARTING -> RUNNING -> STOPPING -> STOPPED
                    \-> FINISHED
STARTING/RUNNING -> FAILED
```

`stop()` sets the state to `STOPPING`; it does not kill the thread. Applications
must poll `stop_requested()` and release their own resources. `stop_requested()`
raises `RuntimeError` when called outside an application thread. The runtime
does not delete a blocked thread.

## `_wifi_config`

Stores and applies the Wi-Fi configuration file `/yuanyuan_wifi.json`.
Credentials are stored in plaintext.

```python
import _wifi_config

_wifi_config.save("My WiFi", "password123", "dhcp", "", "", "", "")
_wifi_config.connect()   # applied at boot by frozen boot.py
```

### Functions

| Function | Description |
|---|---|
| `save(ssid, password, mode, ip, netmask, gateway, dns)` | Validate and atomically save the configuration |
| `connect()` | Load the configuration and connect the STA interface |

**`save` parameters:**

| Parameter | Rule |
|---|---|
| `ssid` | 1–32 bytes, no NUL |
| `password` | empty, 8–63 bytes, or 64 hexadecimal digits, no NUL |
| `mode` | `"dhcp"` or `"static"` |
| `ip`, `netmask`, `gateway`, `dns` | Valid dotted IPv4 addresses; required and validated only for `static` |

For `static` mode the netmask must be contiguous. `save` refuses to overwrite a
file that is not managed by Yuanyuan. The write uses a temporary file and
rename. A new configuration takes effect after reboot.

`connect()` waits up to 15 seconds for association, prints the IP on success,
and logs a timeout or configuration error rather than raising. It is called
automatically at boot by frozen `boot.py`, which also starts NTP time sync when
connected.

## `_yuanyuan`

Native bridge between the ESP-IDF console command queue and the Python
service. Used by the frozen `main.py` service loop; ordinary applications do
not normally call it.

| Function | Description |
|---|---|
| `next_script()` | Return the next queued request: a script path string, a `("wifi", ...)` tuple, an `("app", action, ...)` tuple, or block until one arrives |
| `wifi_save_finished(success)` | Signal completion of a Wi-Fi save request to the console |

A successful queue submission does not guarantee that a script started or that
Wi-Fi settings were saved; the console reports the outcome through
`wifi_save_finished`.

## `_yuanyuan_ota`

Native OTA module used by the HTTP upload handler and by boot-time
confirmation. It writes to the inactive A/B slot and verifies the image before
selecting it for boot.

```python
import _yuanyuan_ota as ota

state, error, written, total = ota.status()
```

### Functions

| Function | Returns | Description |
|---|---|---|
| `begin(length, hash)` | `bool` | Start a write of `length` bytes. `hash` is `""` or 64 hex characters. Returns `False` if an upload is already in progress |
| `write(data)` | `None` | Append a buffer to the open image; raises on size overrun or write failure |
| `finish()` | `None` | Verify size, optional SHA-256 and image validity, select boot slot, then reboot |
| `abort()` | `None` | Abort an open upload and mark it failed |
| `status()` | `(state, error, bytes, total)` | Report the current state |
| `confirm()` | `None` | Confirm a pending image on boot; cancels rollback |
| `start_time_sync()` | `None` | Start a background NTP synchronization task |

`begin` raises `ValueError` for an invalid size or hash and `OSError` when no
inactive partition or SHA-256 context is available. `finish` raises
`ValueError` on an incomplete image or SHA-256 mismatch and `OSError` on image
validation or boot-partition errors. State values are `idle`, `starting`,
`uploading`, `verifying`, `rebooting`, and `failed`.

This module is normally driven through the HTTP
[OTA endpoints](web.md#firmware-ota). Rollback and power-loss recovery remain
unverified; see [Runtime Design § Firmware OTA](../RUNTIME_DESIGN.md#firmware-ota).

## Frozen startup modules

Two frozen modules run at boot and are not application APIs:

| Module | Role |
|---|---|
| `boot.py` | Connects Wi-Fi, starts NTP sync, then executes the device's `/boot.py` if present |
| `main.py` | Initializes the application manager and HTTP file service, confirms OTA, starts `/main.py`, then services the console command queue |

A blocking or failing `/boot.py` can prevent runtime services from starting.

## See also

- [Web API](web.md) — HTTP file service and OTA endpoints
- [Display API](display.md) — display Python API
- [Runtime Design](../RUNTIME_DESIGN.md) — threading, memory, and lifecycle details
