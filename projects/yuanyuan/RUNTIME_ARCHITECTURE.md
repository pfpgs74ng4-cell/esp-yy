# Yuanyuan — MicroPython Runtime Architecture

## 1. Overview

The Yuanyuan runtime provides a lightweight multi-application environment on ESP32-S3, integrating ESP-IDF, FreeRTOS, and MicroPython.

The architecture separates system management from user application execution, allowing Python applications to run while maintaining access to the system console, network configuration, and remote file management.

### Design Objectives

- Independent system management console
- Concurrent Python application execution
- Persistent application and resource storage
- Remote file management over Wi-Fi
- Application lifecycle management
- Runtime resource monitoring
- Minimal modifications to upstream SDKs
- Separation of platform services and user applications

### Software Baseline

| Component | Version |
|---|---|
| ESP-IDF | v5.5.2 |
| MicroPython | v1.29.0 |
| RTOS | FreeRTOS |
| File System | LittleFS |
| Target | ESP32-S3 |
| Flash | 32 MB |
| PSRAM | 16 MB |

The platform implementation resides in `projects/yuanyuan/board/` without modifying the upstream ESP-IDF or MicroPython source trees.

## 2. System Architecture

```text
+---------------------------------------------------------+
|                   External Interfaces                   |
|                                                         |
|       Serial Terminal              PC / Mobile Device   |
+-------------+-----------------------------+-------------+
              |                             |
            UART0                        Wi-Fi
              |                             |
+-------------v-------------+   +-----------v-------------+
|       ESP Console         |   |    HTTP File Service    |
|       FreeRTOS Task       |   |    MicroPython Thread   |
+-------------+-------------+   +-----------+-------------+
              |                             |
       Command Queue                        |
              |                             |
+-------------v-----------------------------+-------------+
|                 MicroPython Runtime                     |
|                                                         |
|  +-------------------+    +--------------------------+  |
|  |  Command Service  |    |   Application Manager    |  |
|  +-------------------+    +--------------------------+  |
|                                      |                  |
|        +-------------+---------------+------------+     |
|        |             |               |            |     |
|     main.py        App 1           App 2        App 3   |
|     _thread        _thread         _thread      _thread |
|                                                         |
|         Shared VM / GIL / Heap / Python Modules         |
+---------------------------------------------------------+
|               ESP-IDF / FreeRTOS / LittleFS             |
+---------------------------------------------------------+
|                       ESP32-S3                          |
|                                                         |
|     CPU / Flash / PSRAM / Wi-Fi / SPI / I2C / GPIO       |
+---------------------------------------------------------+
```

The ESP Console runs as an independent native FreeRTOS task.

The command service executes within the main MicroPython task. User applications and the HTTP file service execute in separate MicroPython threads.

All Python threads share a single MicroPython virtual machine.

## 3. Boot Sequence

The platform follows the upstream MicroPython initialization process with additional frozen startup scripts.

```text
Power On / Reset
       |
       v
ESP-IDF Initialization
       |
       v
BIOS Information / ESP Console
       |
       v
MicroPython VM Initialization
       |
       v
Upstream _boot.py
       |
       v
File System Mount
       |
       v
Frozen boot.py
       |
       +-- Wi-Fi Initialization
       |
       +-- Execute Device /boot.py
       |
       v
Frozen main.py
       |
       +-- Initialize Application Manager
       |
       +-- Start HTTP File Service
       |
       +-- Start Device /main.py
       |
       v
Command Service Loop
```

### Startup Responsibilities

| Component | Responsibility |
|---|---|
| Upstream `_boot.py` | File system initialization and mounting |
| Frozen `boot.py` | Wi-Fi initialization and user boot script execution |
| Device `/boot.py` | User-defined startup configuration |
| Frozen `main.py` | Runtime service initialization |
| Device `/main.py` | Default user application |

The device `/main.py` is executed as a managed application in a separate thread.

A blocking or failing device `/boot.py` may prevent runtime services from starting.

## 4. ESP Console

The ESP Console provides a native system management interface through UART0 at 115200 baud.

Unlike a conventional MicroPython REPL, the console is owned by ESP-IDF and operates independently of Python application execution.

### System Commands

| Command | Description |
|---|---|
| `help` | Display available commands |
| `status` | Display Python command service status |
| `resources` | Display system resource information |

### Application Commands

| Command | Description |
|---|---|
| `run /path.py` | Start a Python application asynchronously |
| `app start /path.py` | Start a managed application |
| `app list` | List application records |
| `app status <id>` | Query application status |
| `app stop <id>` | Request application termination |

### Network Commands

| Command | Description |
|---|---|
| `wifi status` | Display Wi-Fi status |
| `wifi set` | Save Wi-Fi configuration |

### Command Dispatch

Commands requiring Python execution are transferred through a single-slot command queue.

```text
ESP Console
     |
     v
Command Queue
     |
     v
MicroPython Command Service
     |
     +-- Application Management
     |
     +-- Wi-Fi Configuration
```

The command service waits for requests through `_yuanyuan.next_script()`, releasing the GIL while waiting.

Requests are rejected when the queue cannot accept additional commands.

A queued command does not indicate successful execution. Application startup and configuration results are reported separately.

## 5. Application Management

The application manager provides a lightweight lifecycle management layer for Python applications.

### 5.1 Application Model

Each managed application has:

- A unique application ID
- An application name and absolute script path
- A dedicated MicroPython thread
- An independent global namespace
- An application lifecycle state
- Optional error information

Applications share:

- MicroPython VM
- Python heap
- Imported modules and `sys.modules`
- File system
- Network interfaces
- Hardware peripherals

Applications are not isolated processes or security sandboxes.

### 5.2 Application Limits

| Parameter | Configuration |
|---|---|
| Maximum active applications | 4 |
| Maximum application records | 16 |
| Default startup application | `/main.py` |
| Duplicate active script paths | Not permitted |
| Application termination | Cooperative |
| Application namespace | Independent |
| Virtual machine | Shared |

The application limit includes `/main.py` and applies only to applications created through the application manager.

Threads created directly by user applications are not covered by this limit.

The configured limits are not a guarantee of available hardware resources.

### 5.3 Application Lifecycle

```text
                  STARTING
                      |
             +--------+--------+
             |                 |
             v                 v
          RUNNING            FAILED
             |
      +------+------+ 
      |             |
      v             v
   FINISHED      STOPPING
                    |
                    v
                 STOPPED

Execution errors may transition an application
to FAILED during startup or execution.
```

| State | Description |
|---|---|
| `STARTING` | Application startup accepted |
| `RUNNING` | Application script loaded and executing |
| `STOPPING` | Cooperative stop requested |
| `STOPPED` | Application exited after a stop request |
| `FINISHED` | Application completed normally |
| `FAILED` | Application encountered an exception |

Completed application records are retained until the history limit is reached. The oldest completed records are removed when necessary.

Application IDs increase throughout the current VM lifecycle. Underlying thread identifiers may be reused after thread termination.

### 5.4 Python API

The application manager is available through the `_app_manager` module.

```python
import _app_manager

app_id = _app_manager.start("/apps/display.py")

print(_app_manager.list())
print(_app_manager.status(app_id))

_app_manager.stop(app_id)
```

| API | Description |
|---|---|
| `start(path)` | Start an application and return its ID |
| `list()` | Return application record snapshots |
| `status(id)` | Return an application status snapshot |
| `stop(id)` | Request cooperative termination |
| `stop_requested()` | Check whether the current application should exit |

### 5.5 Cooperative Termination

Applications must periodically check whether termination has been requested.

```python
import time
import _app_manager

try:
    while not _app_manager.stop_requested():
        # Application processing
        time.sleep_ms(100)

finally:
    # Release application-owned resources
    pass
```

The runtime does not forcibly delete active Python tasks.

An application that ignores the stop request or remains blocked may stay in the `STOPPING` state indefinitely.

Application-created child threads must be managed by the application itself.

## 6. Threading and Scheduling

### 6.1 Execution Model

MicroPython `_thread` is enabled on the ESP32-S3 port.

Each Python thread is implemented using a FreeRTOS task created through `xTaskCreatePinnedToCore()`.

The current configuration pins MicroPython execution to CPU Core 1 through `MP_TASK_COREID`.

| Execution Context | Implementation |
|---|---|
| ESP Console | Native FreeRTOS task |
| Python command service | Main MicroPython task |
| HTTP file service | MicroPython thread |
| User applications | MicroPython threads |

### 6.2 Global Interpreter Lock

The MicroPython runtime uses a Global Interpreter Lock (GIL).

Python threads execute concurrently through scheduling and GIL handover, but Python bytecode does not execute in parallel across multiple CPU cores.

The current VM implementation attempts to yield the GIL approximately every 32 branches.

Blocking native operations may release the GIL, depending on their implementation.

Native code that retains the GIL for extended periods may prevent other Python applications and services from executing.

### 6.3 Fault Boundaries

Ordinary Python application exceptions are captured by the application manager and recorded as application failures.

However, the runtime does not provide protection against:

- VM corruption
- System-wide memory exhaustion
- Native code deadlocks
- Hardware resource conflicts
- System-level faults

A failure affecting the shared VM may affect all Python applications and services.

### 6.4 Thread Cleanup

During normal thread termination, the ESP32 MicroPython port removes the thread from its internal thread table and deletes the corresponding FreeRTOS task.

During a MicroPython soft reset, the upstream runtime cleans up other Python tasks before resetting the garbage-collected heap.

This mechanism does not guarantee application-specific resource cleanup.

The Yuanyuan application manager does not directly use `vTaskDelete()` to terminate user applications.

## 7. Memory Management

### 7.1 Memory Architecture

```text
ESP32-S3 Memory
       |
       +-- Internal RAM
       |     |
       |     +-- FreeRTOS Task Stacks
       |     +-- Native Runtime Allocations
       |     +-- System and Driver Resources
       |
       +-- External PSRAM
       |     |
       |     +-- Eligible Dynamic Allocations
       |     +-- Python Heap Expansion
       |
       +-- Flash
             |
             +-- Firmware
             +-- Frozen Python Modules
             +-- LittleFS
                   |
                   +-- User Applications
                   +-- Configuration
                   +-- Application Resources
```

The exact placement of dynamic allocations depends on ESP-IDF memory allocation policies and available resources.

### 7.2 Current Configuration

| Parameter | Configuration |
|---|---|
| Initial MicroPython GC heap | 64 KiB |
| GC split heap expansion | Enabled |
| Main Python task stack | 16 KiB |
| Default Python thread stack | 4 KiB + 1 KiB checking margin |
| PSRAM allocation through malloc | Enabled |
| Internal allocation preference threshold | 8192 bytes |
| Reserved internal RAM | 32768 bytes |

FreeRTOS task stacks and the Python garbage-collected heap are separate memory resources.

The default Python thread stack size can be changed through `_thread.stack_size()`. It is not an enforced per-application memory quota.

### 7.3 Garbage Collection

The MicroPython garbage collector scans the shared Python heap and the relevant roots of active threads.

The ESP32 port uses `mp_thread_gc_others()` to scan other Python thread stacks and argument roots.

All applications share the same garbage collection environment. Memory pressure caused by one application may affect other applications and runtime services.

### 7.4 Resource Monitoring

The native console provides:

```text
resources
```

Reported information includes:

- Available internal RAM
- Largest available internal RAM block
- Minimum historical internal RAM availability
- Available PSRAM
- Largest available PSRAM block
- Minimum historical PSRAM availability
- FreeRTOS task count

Python heap information can be obtained using the provided `examples/resource_snapshot.py` script.

Per-task diagnostics requiring the FreeRTOS trace facility are not enabled in the current configuration.

## 8. Hardware Resource Ownership

Applications share physical hardware resources, including:

- GPIO
- SPI
- I2C
- PWM
- UART
- Network interfaces

The GIL does not guarantee exclusive access to hardware peripherals or protect multi-step hardware transactions.

The recommended ownership model assigns each peripheral to a single application.

```text
Display Application  ---> SPI / LCD
Motor Application    ---> PWM / GPIO
Sensor Application   ---> I2C / Sensors
```

These assignments are illustrative and do not represent implemented hardware drivers.

When hardware sharing is necessary, all participating applications must use a common synchronization mechanism covering initialization, transactions, and deinitialization.

The current runtime does not enforce peripheral ownership or provide hardware isolation.

## 9. File System and Remote Management

### 9.1 File System

LittleFS provides persistent storage for:

- Python applications
- Startup scripts
- Configuration files
- Application resources

User applications and resources can be updated independently of the firmware image.

### 9.2 HTTP File Service

The HTTP file service runs in a dedicated MicroPython thread and listens on TCP port `8080`.

| Method | Endpoint | Operation |
|---|---|---|
| GET | `/files?path=/` | List directory contents |
| GET | `/file?path=/example.py` | Download a file |
| PUT | `/file?path=/example.py` | Upload or replace a file |
| DELETE | `/file?path=/example.py` | Delete a file |

The service processes one client connection at a time.

### 9.3 File Synchronization

A shared `file_lock` coordinates:

- HTTP file operations
- Application script loading
- Wi-Fi configuration persistence

```text
HTTP File Service --------+
                          |
Application Loader -------+---- file_lock ---- LittleFS
                          |
Wi-Fi Configuration ------+
```

When the lock is unavailable, HTTP file requests return status `503`.

Application script loading waits for the lock to become available.

### 9.4 Upload Consistency

File uploads use a temporary file in the destination directory.

```text
Receive HTTP PUT
       |
       v
Create Temporary File
       |
       v
Receive Complete Content
       |
       v
Close Temporary File
       |
       v
LittleFS Rename
       |
       v
Return Result
```

The destination file is not overwritten during content reception.

Interrupted uploads attempt to remove the temporary file.

Same-directory replacement has been validated using an in-memory LittleFS environment. Physical Flash power-loss behavior remains subject to hardware validation.

### 9.5 Application Script Snapshot

Before starting an application, the runtime reads the complete script while holding `file_lock`.

The lock is released before compilation and execution.

```text
Acquire File Lock
       |
       v
Read Complete Script
       |
       v
Release File Lock
       |
       v
Compile and Execute Snapshot
```

Updating the application script after the snapshot has been loaded affects future application launches rather than the currently executing script.

This mechanism requires additional heap memory proportional to the script size.

Imported modules and application resources are not included in the script snapshot.

### 9.6 User File Access

Direct file operations performed by user applications are not automatically synchronized with the HTTP file service.

Applications must coordinate access to shared files, configuration data, and resources.

Temporary-file replacement does not provide a global file system transaction mechanism.

## 10. Network Configuration

The runtime supports Wi-Fi station configuration using DHCP or static IPv4 addressing.

Configuration is saved to:

```text
/yuanyuan_wifi.json
```

Example commands:

```text
wifi set "My WiFi" "password123" dhcp
```

```text
wifi set "My WiFi" "password123" static 192.168.1.10 255.255.255.0 192.168.1.1 1.1.1.1
```

Saved configuration is applied during the next startup.

The initial Wi-Fi connection attempt has a bounded waiting period of approximately 15 seconds. Connection failure does not prevent subsequent startup processing.

Wi-Fi configuration persistence uses the shared file synchronization mechanism.

## 11. Security and Design Limitations

The current runtime is intended for development, experimentation, and trusted local environments.

### Security Limitations

- HTTP communication is not encrypted.
- HTTP file access does not require authentication.
- Wi-Fi credentials are stored in plaintext.
- Applications have unrestricted access to shared runtime resources.
- User applications are not sandboxed.
- Remote file modification may affect subsequent system startup.

The HTTP file service must not be exposed directly to the Internet.

### Runtime Limitations

- Single shared MicroPython VM
- GIL-limited Python execution
- Cooperative application termination only
- No enforced per-application memory quotas
- No enforced peripheral ownership
- No independent application process isolation
- No application-level watchdog or automatic recovery mechanism
- No integrated asyncio scheduling architecture
- No guaranteed application cleanup during soft reset
- No safe mode or A/B firmware recovery mechanism

These limitations define the current design boundary and should be considered when developing user applications.

## 12. Validation Status

Validation is divided into host-side verification, target functional verification, and extended reliability testing.

### 12.1 Host Validation

| Test | Result |
|---|---|
| ESP32-S3 firmware compilation | Passed |
| Firmware application size | `0x1a8170` |
| Remaining application partition space | `0x47e90` (14%) |
| Python unit tests | 38 passed |
| MicroPython Unix runtime with GIL | Passed |
| Concurrent Python application execution | Passed on Unix |
| Concurrent HTTP file operations | Passed on Unix |
| Cooperative application termination | Passed on Unix |
| Application exception handling | Passed on Unix |
| Application startup and upload synchronization | Passed |
| LittleFS same-directory replacement | Passed in memory |

The unit tests cover application dispatch, missing startup scripts, independent namespaces, duplicate application prevention, application limits, cooperative termination, exception handling, file synchronization, and bounded application history.

### 12.2 Host Lifecycle Testing

Two groups of 40 application startup and termination cycles were performed using the MicroPython Unix runtime.

| Measurement | Group 1 | Group 2 |
|---|---:|---:|
| Application cycles | 40 | 40 |
| Allocated heap after GC | 165376 bytes | 165376 bytes |
| Linux thread count | 2 | 2 |

These results apply only to the tested Unix environment and do not establish ESP32 memory or task-stack reliability.

### 12.3 Target Functional Validation

Target: ESP32-S3 DevKitC-1-N32R16V.

| Feature | Status |
|---|---|
| Firmware build and boot | Verified |
| ESP Console | Verified |
| MicroPython runtime | Verified |
| Python multi-application management | Verified |
| Wi-Fi DHCP configuration | Verified |
| Wi-Fi static IP configuration | Verified |
| HTTP file management | Verified |

The above status represents initial hardware functional verification, not comprehensive reliability qualification.

### 12.4 Extended Target Validation

| Test | Status |
|---|---|
| Maximum application capacity | Pending |
| Repeated application startup and termination | Pending |
| Long-duration concurrent execution | Pending |
| Task stack utilization | Pending |
| Internal RAM and PSRAM utilization | Pending |
| Memory fragmentation | Pending |
| Memory exhaustion handling | Pending |
| Soft reset behavior | Pending |
| Power-loss file system consistency | Pending |
| Concurrent peripheral access | Pending |
| Application resource cleanup | Pending |
| System recovery and fault handling | Pending |

Resource measurements should be collected before application startup, during maximum configured application load, and after repeated application termination.

Host validation results must not be used as a substitute for target reliability testing.

## 13. Future Development

Potential extensions to the runtime include:

- Display and graphics support
- Motor control interfaces
- Sensor integration
- Mobile remote control
- Application configuration management
- Hardware resource management
- Application watchdog and recovery
- Runtime diagnostics
- Authenticated remote management
- Safe boot and firmware recovery

These items represent potential development directions rather than implemented functionality or finalized design decisions.

## 14. Design Summary

Yuanyuan provides a native ESP-IDF system foundation combined with a managed MicroPython application environment.

The architecture separates platform services from user application execution while maintaining a lightweight implementation suitable for ESP32-S3.

```text
ESP-IDF / FreeRTOS
        +
MicroPython Runtime
        +
Application Management
        +
Network and File Services
        =
Yuanyuan Embedded Application Platform
```

The runtime prioritizes development flexibility, accessibility, and maintainability over process isolation and production-grade fault containment.

---

**Yuanyuan Project — Runtime Architecture**
