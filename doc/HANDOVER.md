# Yuanyuan — AI and Engineering Handover

**Updated:** 2026-12-18  
**Phase:** 1 — Core Software Platform  
**Validation:** Initial Windows and Linux build, flash, and target boot  
**Unverified:** Reliability qualification and peripheral integration

## Purpose

Yuanyuan is an ESP32-S3 firmware platform combining ESP-IDF, FreeRTOS, and MicroPython for Python applications, network services, and hardware experiments.

Use this file to understand project state before making changes.

## Hardware Baseline

| Item | Baseline |
|---|---|
| Board | ESP32-S3-DevKitC-1-N32R16V |
| Flash | 32 MB Octal |
| PSRAM | 16 MB Octal |
| Console | UART0, 115200 baud |
| File system | LittleFS |
| Network | Wi-Fi |
| HTTP service | TCP 8080 |

Do not assign peripheral pins or claim hardware support without a schematic and measurements.

## Software Baseline

| Component | Version |
|---|---|
| ESP-IDF | v5.5.2 |
| MicroPython | v1.29.0 |
| RTOS | FreeRTOS |
| Windows mpy-cross | 1.29.0.post2 |

Pinned revisions:

- ESP-IDF: `30aaf64524299d3bde422ca9a2848090d1bc5d0f`
- MicroPython: `0fd6c573ea815774668bbb16b8e197c8822368b2`
- micropython-lib: `ee4bb8ff139e24c42b739935fbd8ec7c4d061e02`

Dependency URLs, revisions, and the Windows wheel checksum are in [manifest.json](../manifest.json).

## Implementation Status

### Implemented and Initially Validated

The following features were preliminarily validated on Windows on 2026-12-17:

- Firmware setup/build workflow
- Firmware flashing and boot
- Windows graphical file manager
- ESP-IDF and MicroPython integration
- ESP console
- MicroPython execution
- Wi-Fi DHCP and static IP
- HTTP file operations
- Multi-application lifecycle

“Validated” means initial functional testing, not production reliability or a complete test suite.

### Linux Validation

On 2026-12-18, Linux `build.sh` generated a flash package. A copy was run on a
separate debug server using the USB-to-UART port:

- The packaged `flash.sh` automatically entered download mode, wrote the
  bootloader, application, and partition table, and verified their hashes.
- Minicom opened and captured the boot log; `status` eventually reported
  `MicroPython: ready`. The startup application `/main.py` had finished.
- BIOS reported ESP32-S3 revision 0.2, 32 MiB flash, and 16 MiB PSRAM.
- The application image was `0x1a8360` bytes; the smallest application partition
  had `0x47ca0` bytes (14%) free.
- Wi-Fi was disconnected; Linux Wi-Fi and HTTP behavior were not retested.

The firmware was built from the working tree; no exact project commit was
recorded. Local build, flash, and boot logs are under `logs/` and are Git-ignored.
These are initial functional tests, not reliability or memory qualification.

### Pending or Not Implemented

- Flash/PSRAM qualification
- LCD drivers
- Motor control
- Sensors
- Mobile remote control
- Safe boot and local recovery
- Firmware OTA or A/B partitions
- Authenticated or encrypted remote file management
- Long-duration and memory-exhaustion testing
- Power-loss file-system testing

## Repository Map

```text
README.md                 Top-level overview
doc/HANDOVER.md           AI and engineering handover
doc/RUNTIME_DESIGN.md
manifest.json             Pinned dependencies
setup.sh / setup.bat      Prepare SDK and toolchain
build.sh / build.bat      Build firmware
flash.sh / flash.bat      Flash target
projects/yuanyuan/board/  External board configuration
projects/yuanyuan/examples/
micropython/              Upstream MicroPython checkout
esp-idf-v5.5.2/           Upstream ESP-IDF checkout
tools/                    Local SDK/toolchain cache
flash_package/            Generated Linux flash package
```

Generated SDK/toolchain/build directories and firmware packages are excluded from Git.

## Build Workflow

### Linux

```bash
./setup.sh
./build.sh
./flash.sh /dev/ttyUSB0
```

Clean build:

```bash
./build.sh clean
./build.sh
```

Activate ESP-IDF for extra commands:

```bash
source ./env.sh
```

`build.sh` produces `flash_package/`. For flashing on a different Linux machine,
copy the complete directory and run `./flash.sh <serial-port>` inside it. The
flashing machine needs Python 3 with `esptool`, minicom, and serial-port access,
not the full ESP-IDF toolchain. Flash logs are written beside the invoked script;
serial logs are under the repository root or copied package's `logs/`.
Minicom uses 115200 baud and exits with `Ctrl-A`, then `X`.

The USB serial port number may change on reconnect; prefer `/dev/serial/by-id/`
when available. Do not assume a server's port 8080 is the board's file service.

### Windows

```bat
setup.bat
build.bat
flash.bat COM3
```

Windows and Linux use separate build caches and toolchains.

## Architecture for AI Changes

- ESP-IDF owns UART0 and the native system console.
- MicroPython owns the application VM and HTTP file service.
- Native console commands enter Python through a single-slot command queue.
- The application manager supports 4 active applications and 16 retained records.
- Applications share one VM, heap, imported modules, file system, and hardware resources.
- Applications are not isolated processes or security sandboxes.
- Application termination is cooperative.
- LittleFS stores startup scripts, applications, configuration, and resources.
- HTTP file operations and application startup use shared synchronization.
- Do not modify upstream ESP-IDF or MicroPython source trees.
- Add Yuanyuan-specific code under `projects/yuanyuan/board/` or repository scripts.

See [RUNTIME_DESIGN.md](RUNTIME_DESIGN.md).

## Security and Safety

- HTTP file access has no authentication or encryption.
- Wi-Fi credentials are stored in plaintext.
- Python applications have unrestricted shared-resource access.
- Use HTTP and the console only on isolated development networks.
- Preserve user data before flashing or formatting LittleFS.
- Flash scripts do not explicitly erase the entire Flash device.
- Blocking or failing `/boot.py` can prevent platform services from starting.

## Known Technical Constraints

### Runtime

- The GIL allows scheduling but not parallel Python bytecode execution.
- Native code retaining the GIL can block applications and services.
- No memory quota or hardware ownership is enforced.
- Threads created directly by applications are not tracked by the application manager.
- A shared-VM failure can affect every application.

### Files

- HTTP operations and application imports are not universally synchronized.
- The HTTP service has no directory creation or deletion.
- Flash power-loss consistency is not qualified.
- `/main.py` and `/boot.py` can affect overall startup behavior.

### Recovery

- No safe boot mode
- No local recovery interface
- No protected configuration partition
- No verified recovery from interrupted updates
- No OTA/A/B mechanism

## Validation Guidance

Before claiming success:

1. Separate compile success from target functional success.
2. Record board, firmware revision, SDK commit, and test conditions.
3. Test both successful and failure paths.
4. Use clean builds after SDK/source relocation or OS changes.
5. Verify HTTP operations during Python application activity.
6. Verify repeated application start/stop and memory behavior.

## Priority Work

### P0

- Qualify board Flash/PSRAM read/write behavior
- Record a project revision for repeatable target validation
- Verify repeated application lifecycle
- Measure heap and task usage under load
- Test Wi-Fi reconnect and HTTP interruptions

### P1

- LCD display
- Motor control
- Sensor integration
- Hardware resource ownership
- Mobile remote control

### P2

- Safe boot/recovery
- Soft-reset validation
- Power-loss file-system testing
- Authenticated remote file management
- OTA/A/B partitions

## Engineering Rules

- Prefer upstream APIs and minimal board-level patches.
- Keep dependency versions pinned in `manifest.json`.
- Preserve existing file-system data during firmware work.
- Use isolated build directories for Windows and Linux.
- Do not describe planned or untested hardware as verified.
- Record failures, exact revisions, logs, and reproducing steps.

## References

- [Project README](../README.md)
- [Runtime Design](RUNTIME_DESIGN.md)
- [Dependency Manifest](../manifest.json)


