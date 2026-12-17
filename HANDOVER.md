# Yuanyuan — Project Handover

**Last Updated:** 2026-12-17  
**Project Phase:** Phase 1 — Core Software Platform  
**Status:** Initial Hardware Functional Validation

## 1. Project Overview

Yuanyuan is an ESP32-S3-based embedded application platform integrating ESP-IDF, FreeRTOS, and MicroPython.

Phase 1 focuses on establishing a reusable software foundation for Python applications, hardware control, system management, and remote development.

The core software platform has completed initial hardware functional validation. Extended reliability testing and peripheral integration remain pending.

## 2. Technical Baseline

### Hardware

| Component | Configuration |
|---|---|
| Development Board | ESP32-S3-DevKitC-1-N32R16V |
| SoC | ESP32-S3 |
| CPU | Dual-Core |
| Flash | 32 MB Octal Flash |
| PSRAM | 16 MB Octal PSRAM |
| System Console | UART0, 115200 baud |
| File System | LittleFS |
| Network | Wi-Fi |
| Remote File Service | HTTP, TCP 8080 |

Flash and PSRAM configurations represent the intended hardware baseline. Detailed capacity, timing, and read/write qualification remain pending.

### Software

| Component | Version |
|---|---|
| ESP-IDF | v5.5.2 |
| MicroPython | v1.29.0 |
| RTOS | FreeRTOS |
| Windows mpy-cross | 1.29.0.post2 |

Pinned source revisions:

| Repository | Commit |
|---|---|
| ESP-IDF | `30aaf64524299d3bde422ca9a2848090d1bc5d0f` |
| MicroPython | `0fd6c573ea815774668bbb16b8e197c8822368b2` |
| micropython-lib | `ee4bb8ff139e24c42b739935fbd8ec7c4d061e02` |

Dependency versions and package integrity information are maintained in `manifest.json`.

The project uses an external board configuration without modifying upstream ESP-IDF or MicroPython source code.

## 3. Development Status

### Core Software

| Feature | Status |
|---|---|
| ESP-IDF development environment | Verified |
| Firmware compilation | Verified |
| Firmware flashing and boot | Verified |
| BIOS information | Implemented |
| ESP Console | Verified |
| MicroPython runtime | Verified |
| Python application management | Verified |
| Wi-Fi DHCP | Verified |
| Wi-Fi static IP | Verified |
| HTTP file management | Verified |
| Windows build environment | Implemented; validation pending |
| Windows graphical file manager | Implemented; full validation pending |

### Hardware Integration

| Feature | Status |
|---|---|
| Flash and PSRAM qualification | Pending |
| LCD display driver | Planned |
| Motor control | Planned |
| Sensor integration | Planned |
| Mobile remote control | Planned |

### Reliability and Recovery

| Feature | Status |
|---|---|
| Long-duration runtime testing | Pending |
| Maximum application load testing | Pending |
| Memory exhaustion testing | Pending |
| Repeated application lifecycle testing | Pending |
| Soft reset validation | Pending |
| File system power-loss testing | Pending |
| Hardware resource arbitration | Pending |
| Safe boot mode | Not implemented |
| Local recovery mechanism | Not implemented |
| Firmware A/B partitions | Not implemented |
| Firmware OTA | Not implemented |
| Remote authentication | Not implemented |

Verified features have completed initial functional testing only. Production-level reliability has not been established.

## 4. Repository Structure

```text
esp-yy/
├── manifest.json
├── README.md
├── HANDOVER.md
├── setup.sh
├── setup.bat
├── build.sh
├── build.bat
├── flash.sh
├── flash.bat
├── env.sh
├── archieve.sh
├── archieve.bat
├── esp-idf-v5.5.2/
├── micropython/
├── tools/
├── projects/
│   └── yuanyuan/
│       ├── board/
│       ├── examples/
│       └── RUNTIME_ARCHITECTURE.md
├── flash_package/
└── archives/
```

| Path | Purpose |
|---|---|
| `manifest.json` | Dependency versions, source revisions, and package integrity |
| `projects/yuanyuan/board/` | Board configuration and platform implementation |
| `projects/yuanyuan/examples/` | Python application examples |
| `micropython/` | Upstream MicroPython source |
| `esp-idf-v5.5.2/` | Upstream ESP-IDF SDK |
| `tools/` | Platform-specific toolchains and Python environments |
| `flash_package/` | Generated Linux firmware package |
| `archives/` | Generated source archives |

SDKs, toolchains, build directories, and generated firmware are excluded from version control.

## 5. Build and Flash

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

Activate the ESP-IDF environment in the current shell:

```bash
source ./env.sh
```

A successful Linux build updates `flash_package/`.

The generated package contains the application firmware, bootloader, partition table, flashing parameters, and flashing script.

### Windows

Use Windows x64 Command Prompt with Git and 64-bit Python installed.

```bat
setup.bat
build.bat
flash.bat COM3
```

Clean build:

```bat
build.bat clean
build.bat
```

Windows uses a separate toolchain environment and build directory.

The Windows build depends on a pinned third-party `mpy-cross` wheel. Its version, download URL, and SHA-256 are recorded in `manifest.json`.

Windows builds do not generate or consume the Linux `flash_package/`.

### Build Notes

- Linux and Windows build environments are independent.
- Do not reuse build caches across operating systems.
- Clean the build directory after moving source trees or changing SDK versions.
- Flash only firmware generated from a successful build.
- Verify the firmware package before distributing or flashing it.
- Back up important device data before flashing.

The flashing scripts do not explicitly erase the entire Flash device. However, runtime file system initialization may format an uninitialized file system.

## 6. Architecture Baseline

```text
UART0 ESP Console
        |
   Command Queue
        |
MicroPython Command Service
        |
        +-- Application Manager
        |      +-- Startup Application
        |      +-- User Applications
        |
        +-- Wi-Fi Configuration
        |
        +-- HTTP File Service

Shared MicroPython VM / GIL / Heap
                 |
        ESP-IDF / FreeRTOS
                 |
             ESP32-S3
```

### Confirmed Design Decisions

- ESP-IDF owns the UART0 system console.
- MicroPython provides the user application runtime.
- System commands are dispatched through a single-slot queue.
- User applications execute in managed MicroPython threads.
- The application manager supports up to four active applications.
- Applications share a single VM, Python heap, and hardware resources.
- Application termination is cooperative.
- Wi-Fi configuration is persisted in LittleFS.
- HTTP file management executes in a dedicated MicroPython thread.
- File uploads use temporary-file replacement.
- Application script loading uses a synchronized file snapshot.
- The upstream SDK and MicroPython source trees remain unmodified.

Detailed implementation and runtime limitations are documented in [Runtime Architecture](projects/yuanyuan/RUNTIME_ARCHITECTURE.md).

## 7. Development and Validation History

### Build History

| Milestone | Result |
|---|---|
| ESP-IDF official hello_world | Build passed |
| MicroPython ESP32_GENERIC_S3 | Build passed |
| Yuanyuan external board configuration | Build passed |
| MicroPython source relocation | Build passed; 10 tests passed |
| BIOS information integration | Build passed; 17 tests passed |
| Wi-Fi configuration integration | Build passed |
| HTTP file service integration | Build passed; 33 tests passed |
| File service synchronization improvements | Build passed; 35 tests passed |
| Multi-application runtime | Build passed; 38 tests passed |

### Recorded Firmware Build

The following measurements were recorded during the isolated multi-application firmware build.

| Parameter | Value |
|---|---|
| Application image size | `0x1a8170` |
| Minimum application partition size | `0x1f0000` |
| Remaining partition space | `0x47e90` |
| Remaining capacity | 14% |

These are historical build measurements and should be updated when the firmware configuration changes.

### Host Runtime Validation

The MicroPython Unix runtime was used to validate:

- Concurrent Python application execution
- HTTP file operations during busy Python loops
- Application exception handling
- Cooperative application termination
- File upload and application startup synchronization
- LittleFS same-directory file replacement
- Repeated application startup and termination

Two groups of 40 application lifecycle cycles were completed.

| Measurement | Group 1 | Group 2 |
|---|---:|---:|
| Application cycles | 40 | 40 |
| Allocated heap after GC | 165376 bytes | 165376 bytes |
| Linux thread count | 2 | 2 |

Host-side results do not establish equivalent ESP32-S3 resource consumption or long-term reliability.

### Target Validation

Initial target functional testing has been completed for:

- Firmware flashing and startup
- ESP Console
- MicroPython execution
- Python multi-application management
- Wi-Fi DHCP and static IP configuration
- HTTP file management

Detailed test conditions, firmware revisions, logs, and resource measurements should be recorded in future validation reports.

## 8. Technical Issues and Lessons Learned

### 8.1 MicroPython Build Directory Conflict

**Issue**

Passing `BUILD` directly to `make` caused the variable to propagate into the `mpy-cross` sub-build, mixing host and target build artifacts.

**Resolution**

Use isolated ESP-IDF build directories through `idf.py -B`.

### 8.2 SDK Compatibility

The project uses ESP-IDF v5.5.2 as the selected baseline for MicroPython v1.29.0.

SDK upgrades must be evaluated against upstream MicroPython compatibility before changing the dependency manifest.

### 8.3 MicroPython Source Relocation

Moving MicroPython into the repository root invalidated existing build caches containing absolute source paths.

A clean build is required after source relocation.

### 8.4 Console and REPL Ownership

The native ESP Console owns UART0.

Python output is redirected through `dupterm`, but Python standard input is not connected to the ESP Console.

The current firmware does not expose a conventional MicroPython REPL.

WebREPL integration must account for the existing `dupterm` configuration and runtime service architecture.

### 8.5 File System Ownership

MicroPython currently manages the LittleFS instance.

ESP-IDF VFS and MicroPython VFS must not be assumed to share the same mounted file system object.

Future native file access requires a validated architecture.

Candidate approaches:

- MicroPython owns LittleFS, with native services accessing it through a synchronized VM request interface.
- ESP-IDF owns LittleFS, with a VFS bridge exposed to MicroPython.

Neither approach has been finalized or validated.

Independent mounting of the same file system by both environments must be avoided.

### 8.6 Application Termination

Forcibly deleting an active Python task is not considered a safe application termination mechanism.

Applications must implement cooperative termination and release their owned resources before exiting.

## 9. Known Limitations

### Runtime

- Applications share one MicroPython VM.
- Python execution is constrained by the GIL.
- Native operations retaining the GIL may block Python services.
- No enforced application memory quotas.
- No independent process isolation.
- No enforced hardware resource ownership.
- Application-created threads are not managed by the application manager.
- Blocking or failing user `/boot.py` may prevent runtime services from starting.

### File System

- User application file access is not automatically synchronized with HTTP operations.
- Imported modules and resources are not included in application script snapshots.
- HTTP file management does not support directory creation or deletion.
- Physical Flash power-loss consistency remains unverified.
- Automatic file system initialization requires additional data protection and recovery design.

### Security

- HTTP file access is unauthenticated and unencrypted.
- Wi-Fi credentials are stored in plaintext.
- Remote clients can access and modify startup scripts and configuration files.
- User applications have unrestricted access to shared hardware and runtime resources.

The platform must be used only within trusted, isolated development networks.

## 10. Next Development Tasks

### P0 — Core Platform Stabilization

- [ ] Confirm board identification, Flash capacity, and PSRAM capacity.
- [ ] Validate Flash and PSRAM read/write behavior.
- [ ] Capture and review complete startup logs.
- [ ] Record the exact firmware revision used for target validation.
- [ ] Validate Windows setup, build, and flashing workflows.
- [ ] Complete Windows file manager validation.
- [ ] Verify repeated application startup and termination.
- [ ] Measure Python heap, internal RAM, PSRAM, and task count under load.
- [ ] Validate maximum application capacity.
- [ ] Validate Wi-Fi reconnection and configuration persistence.
- [ ] Validate interrupted HTTP transfers and concurrent file operations.

### P1 — Hardware Integration

- [ ] Integrate LCD display support.
- [ ] Define display application interfaces.
- [ ] Confirm motor driver hardware and electrical interfaces.
- [ ] Define motor control interfaces.
- [ ] Establish hardware resource ownership rules.
- [ ] Evaluate mobile remote control architecture.
- [ ] Develop initial hardware demonstration applications.

### P2 — Reliability and Recovery

- [ ] Validate MicroPython soft reset behavior.
- [ ] Test memory exhaustion and application failure handling.
- [ ] Design safe boot mode.
- [ ] Design a local recovery interface.
- [ ] Protect existing file system data from unintended formatting.
- [ ] Validate file system behavior during power loss.
- [ ] Evaluate authenticated remote file management.
- [ ] Resolve native and MicroPython file system access requirements.
- [ ] Evaluate firmware partition sizing and A/B layout.
- [ ] Reserve an appropriate architecture for future firmware OTA.

Task priorities are proposed for planning purposes and may be adjusted according to project requirements.

## 11. Source Archiving

Linux:

```bash
./archieve.sh
```

Windows:

```bat
archieve.bat
```

Source archives are generated under `archives/` using project `.gitignore` rules.

SDKs, toolchains, generated firmware, build directories, and ignored local test directories are excluded.

The dependency manifest and setup scripts provide the basis for reconstructing the development environment.

Preserve firmware packages and local test assets separately when required.

## 12. Engineering Principles

- Prefer upstream functionality and established interfaces.
- Maintain reproducible dependency versions.
- Avoid unnecessary modifications to upstream SDKs.
- Keep platform services independent of user applications where practical.
- Do not assign unconfirmed hardware pins or peripheral resources.
- Preserve existing user data during firmware development.
- Distinguish compilation, host testing, target functional testing, and reliability qualification.
- Record actual test results rather than assuming functionality from successful builds.
- Document technical decisions and unresolved design questions.

## 13. References

- [Project README](README.md)
- [Runtime Architecture](projects/yuanyuan/RUNTIME_ARCHITECTURE.md)
- [Dependency Manifest](manifest.json)
- [ESP32-S3-DevKitC-1 User Guide](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html)

---

**Yuanyuan Project — Engineering Handover**
