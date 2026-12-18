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

The runtime does not enforce peripheral ownership. A physical resource should be owned by one application or arbitrated through shared synchronization.

```text
Display app -> SPI / LCD
Motor app   -> PWM / GPIO
Sensor app  -> I2C
```

Future native drivers must define initialization, transaction, and cleanup rules.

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

## Security Boundary

The current platform is for trusted development networks only:

- No HTTP authentication
- No remote authorization
- No TLS
- Plaintext Wi-Fi credentials
- Full Python access to the shared runtime
- Full HTTP access to user files

## Unresolved Areas

- Native and MicroPython ownership of LittleFS/VFS
- Safe boot and protected recovery
- Firmware OTA and A/B partitions
- Enforced memory and hardware isolation
- Conventional MicroPython REPL ownership
- Soft-reset application resource cleanup
- Flash/PSRAM qualification
- Power-loss consistency
