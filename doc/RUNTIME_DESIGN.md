# Yuanyuan — Runtime Design

**Updated:** 2026-12-18

## Overview

The firmware has two execution environments:

- ESP-IDF/FreeRTOS: startup, UART0 console, and native system services.
- MicroPython: Python applications, application management, and HTTP file management.

Board integration is external to upstream sources:

```text
projects/yuanyuan/board/
```

## Software Stack

| Component | Value |
|---|---|
| ESP-IDF | v5.5.2 |
| MicroPython | v1.29.0 |
| Target | ESP32-S3 |
| File system | LittleFS |
| Console | UART0 at 115200 baud |
| HTTP | TCP port 8080 |

## Runtime Diagram

```text
Serial terminal                    PC / Mobile
      |                                |
     UART0                           Wi-Fi
      |                                |
ESP-IDF Console task         HTTP file service thread
      |                                |
  command queue                        |
      |                                |
      +----------> MicroPython runtime <+
                   shared VM / GIL / heap
                             |
                   application manager
                   /main.py + user apps
                             |
                   ESP-IDF / FreeRTOS
                             |
                          ESP32-S3
```

## Boot Sequence

1. ESP-IDF initializes hardware.
2. Native console information becomes available.
3. MicroPython initializes and mounts the file system.
4. Frozen `boot.py` initializes Wi-Fi and executes `/boot.py`.
5. Frozen `main.py` initializes runtime services.
6. The HTTP file service starts in a MicroPython thread.
7. `/main.py` starts as a managed application.
8. The command service waits for native console requests.

A blocking or failing `/boot.py` can prevent runtime services from starting.
Wi-Fi connection also starts asynchronous NTP synchronization
using `pool.ntp.org` when the clock is unset.

## ESP Console

UART0 is owned by ESP-IDF, not by a conventional MicroPython REPL.

| Command | Purpose |
|---|---|
| `help` | List commands |
| `status` | Show command-service status |
| `resources` | Show RAM and task information |
| `run /path.py` | Start an application asynchronously |
| `app start /path.py` | Start a managed application |
| `app list` | List application records |
| `app status <id>` | Query an application |
| `app stop <id>` | Request cooperative termination |
| `wifi status` | Show network status |
| `wifi set ...` | Save Wi-Fi configuration |

Native console commands enter Python through a single-slot queue. A successful queue submission does not guarantee successful application startup or Wi-Fi configuration.

## Application Manager

The `_app_manager` module manages application lifecycle.

```python
import _app_manager

app_id = _app_manager.start("/apps/display.py")
print(_app_manager.status(app_id))
print(_app_manager.list())
_app_manager.stop(app_id)
```

| Limit | Value |
|---|---|
| Active applications | 4 |
| Retained application records | 16 |
| Default startup application | `/main.py` |
| Duplicate active script paths | Rejected |
| Termination | Cooperative |

Applications share:

- One MicroPython VM
- One Python heap
- `sys.modules` and imported modules
- LittleFS
- Wi-Fi and network interfaces
- GPIO, SPI, I2C, PWM, UART, and peripherals

Applications are not isolated processes or security sandboxes.

### Lifecycle

```text
STARTING -> RUNNING -> STOPPING -> STOPPED
                    \-> FINISHED
STARTING/RUNNING -> FAILED
```

Applications must periodically call `_app_manager.stop_requested()` and release their own resources. The runtime does not delete a blocked application thread.

## Threading

- MicroPython `_thread` is enabled.
- Python threads are FreeRTOS tasks.
- MicroPython execution is pinned to CPU Core 1.
- The MicroPython GIL serializes Python bytecode execution.
- Native operations may yield or retain the GIL.
- Native code retaining the GIL can block every Python application and service.

Ordinary Python exceptions are captured by the application manager. VM corruption, memory exhaustion, native deadlocks, and hardware conflicts are not isolated per application.

## Memory

| Parameter | Value |
|---|---|
| Initial GC heap | 64 KiB |
| Split heap expansion | Enabled |
| Main Python task stack | 16 KiB |
| Default thread stack | 4 KiB |
| Thread stack checking margin | 1 KiB |
| Reserved internal RAM | 32 KiB |
| Internal allocation preference threshold | 8192 bytes |

The thread stack is not a per-application memory quota. All applications affect the shared garbage collector and heap.

## Hardware Resources

The runtime does not generally enforce peripheral ownership. For the built-in
LCD, Python applications use the `display` API rather than driving SPI directly:

```text
Python display -> native _display queue -> yy_display (LVGL worker) -> SPI / LCD
```

The native FreeRTOS worker owns LVGL and the panel service. It has an
8-entry queue, admits up to 128 commands per batch, and manages up to 96 object
slots. The application manager requests release of an exiting app's display
objects. `display.sync()` waits for admitted commands to be processed, not for
animations or the final DMA transfer. This is display resource management,
not general hardware isolation or a security sandbox.

See the [Display API](API/display.md) for diagnostics. Initial on-board
verification was reported; concurrent use, DMA and soft-reset cleanup still
need separate target validation. Motor and sensor services remain future work.

## File System

LittleFS stores startup scripts, applications, configuration, and resources.

| Method | Endpoint | Operation |
|---|---|---|
| `GET` | `/files?path=/` | List directory |
| `GET` | `/file?path=/example.py` | Download |
| `PUT` | `/file?path=/example.py` | Upload/replace |
| `DELETE` | `/file?path=/example.py` | Delete |

The HTTP service processes one client at a time. A shared lock coordinates HTTP operations, application script loading, and Wi-Fi configuration.

Uploads use temporary files and replacement rather than direct truncation. If the lock is unavailable, HTTP requests return `503`.

`GET /` and `/index.html` redirect to `/web/index.html` when the device's
LittleFS contains that file; otherwise they serve the built-in home page.
`GET /web/...` serves files under the device's `/web/`, including HTML, CSS
and JavaScript, with appropriate content types. These reads use the same file
lock. Create directories on the device before uploading: the file API cannot
create them.

The built-in home and OTA pages are maintained under `board/frozen/web/`.
CMake embeds their bytes in a generated frozen Python module in the build
directory, so OTA updates include them without depending on LittleFS. HTML
changes trigger CMake reconfiguration on the next build.

Current limitations:

- No directory creation or deletion
- No global synchronization for imports or arbitrary application file access
- No authentication or encryption
- Physical power-loss consistency not qualified

## Wi-Fi

```text
wifi set "SSID" "password" dhcp
wifi set "SSID" "password" static IP NETMASK GATEWAY DNS
wifi status
```

Credentials are stored in plaintext. Reboot after a successful configuration change.

## Firmware OTA

The firmware uses separate `ota_0` and `ota_1` application
slots and ESP-IDF bootloader rollback. The browser page `/ota` sends a BIN to
`POST /ota/upload` as `application/octet-stream`, with a positive
`Content-Length` no greater than the inactive slot and an optional
`X-OTA-SHA256` header. `GET /ota/status` reports `state`, `error`, `bytes`,
and `total`.

The HTTP service streams the request through native `esp_ota_begin/write/end`
to the inactive slot, aborting on interruption. It checks the optional SHA-256
and validates the ESP image before selecting it for boot. The single-client
HTTP service cannot answer status requests during an upload; the browser shows
its own send progress and waits for verification. Progress and errors are held
in RAM. NTP synchronization is independent of uploads and its failure does not
block them.

The bootloader marks the new image pending verification. If the new firmware
reaches board startup, its 90-second native watchdog reboots
when runtime services have not confirmed it; the bootloader can then roll back.
Firmware without this watchdog, or stuck earlier in startup, may not reboot
automatically. Confirmation occurs after the application manager is
initialized and the file service is listening, without requiring Wi-Fi or
waiting for `/main.py`. It does not validate application behavior or file data.
On the initial flash, the bootloader records the first bootable slot as valid.

The layout change requires backup and a fresh filesystem; see
[OTA migration](HANDOVER.md#ota-migration-and-validation). One A-to-B upload
of the same image was verified on hardware. B-to-A, rollback and power
interruption remain unverified.

## Security Boundary

The current platform is for trusted development networks only:

- No HTTP authentication
- No remote authorization
- No TLS on the device's HTTP server or firmware uploads
- No signed firmware verification; an optional SHA-256 is not authentication
- Plaintext Wi-Fi credentials
- Full Python access to the shared runtime
- Full HTTP access to user files

## Unresolved Areas

- Native and MicroPython ownership of LittleFS/VFS
- Safe boot and protected recovery
- Hardware validation of B-to-A OTA, rollback, and power interruptions
- Enforced memory and hardware isolation
- Conventional MicroPython REPL ownership
- Soft-reset application resource cleanup
- Flash/PSRAM qualification
- Power-loss consistency
