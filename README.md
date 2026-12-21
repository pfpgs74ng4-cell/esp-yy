# Yuanyuan (园园) — ESP32-S3 Platform

Yuanyuan is a lightweight, programmable embedded platform based on ESP32-S3, ESP-IDF, and MicroPython. Originally developed for a robot dog project, it provides a reusable foundation for embedded applications, hardware control, and STEM education.

## Features

- ESP-IDF and FreeRTOS system foundation
- Integrated MicroPython runtime
- Independent UART command console
- Multi-application management
- Wi-Fi with DHCP and static IP configuration
- HTTP-based remote file management
- A/B firmware OTA by browser upload
- Windows graphical file manager
- Cross-platform development and build environment
- Version-controlled SDK and toolchain configuration

## Platform

| Component | Specification |
|---|---|
| Development Board | ESP32-S3 DevKitC-1-N32R16V |
| Processor | ESP32-S3, Dual-Core |
| Flash | 32 MB Octal Flash |
| PSRAM | 16 MB Octal PSRAM |
| SDK | ESP-IDF v5.5.2 |
| Python Runtime | MicroPython v1.29.0 |
| RTOS | FreeRTOS |
| Console | UART0, 115200 baud |
| File Service | HTTP, Port 8080 |

## Quick Start

All commands are executed from the repository root. Git, Python 3, and the required platform-specific build dependencies must be installed.

### Linux

```bash
./setup.sh
./build.sh
cd flash_package
./flash.sh /dev/ttyUSB0
```

Setup installs minicom with `apt-get` when available. If a source download is
interrupted, inspect any partial checkout before retrying setup.

### Windows

```bat
setup.bat
build.bat
cd flash_package
flash.bat COM3
```

Replace the serial port with the actual device port. Before rebuilding, leave
`flash_package/` in any open terminal and close programs using the generated
packages. If package cleanup fails, run `cd ..` from the package directory,
close the remaining users of the package, and retry `build.bat` from the root.

The setup scripts automatically download the required SDKs, initialize submodules, and install the development toolchain.

Build output is saved in the repository's `logs/`. Flashing always runs from
inside `flash_package/`, so flash and serial logs are written to
`flash_package/logs/`. After flashing, minicom opens at 115200 baud; press
`Ctrl-A`, then `X` to exit.

Each build creates `flash_package/` for serial flashing and `ota_package/`
for browser updates. Both contain the same application image. The build removes
both previous packages before compilation and creates new packages after a
successful build.

To flash from another machine, copy the complete `flash_package/` directory.
The machine needs Python 3 with `esptool` and access to the serial device; the
full ESP-IDF environment is not required. Linux also needs minicom:

```bash
cd flash_package
./flash.sh /dev/ttyACM0
```

On Windows, run `flash.bat COM3` inside the package.
PuTTY is optional for the serial monitor. If copying from Windows to Linux
loses executable permissions, run `chmod +x flash.sh serial-monitor.sh` first.

### Clean Build

Linux:

```bash
./build.sh clean
./build.sh
```

Windows:

```bat
build.bat clean
build.bat
```

### Firmware OTA

The default build creates `ota_package/yuanyuan.bin` for browser updates.
The new unified Windows build and package scripts have not yet been validated
on Windows.

The OTA layout has two 3 MiB app slots. Migrating to it **destroys access to
the existing LittleFS data**; back up and verify all files first. Follow the
[migration instructions](doc/HANDOVER.md#ota-migration-and-validation).
Serial flashing resets OTA selection data even on an already migrated device.

After migration, open `http://<device-ip>:8080/ota` and select the OTA
application BIN above, optionally providing its SHA-256 checksum. The device writes
the upload directly to the inactive slot, verifies the image, and
reboots; an unconfirmed boot can roll back. Only firmware built for this OTA
layout is suitable. OTA updates the application image, not the bootloader,
partition table, or entire flash contents.

The OTA page has no authentication or encryption; an optional checksum is not a
signature. Use only a trusted, isolated network. One A-to-B upload of the same
firmware was tested on the target; rollback and power-loss recovery remain
unverified.

## System Architecture

```text
          PC / Mobile Device
                  |
            Wi-Fi / HTTP
                  |
+-----------------------------------+
|           Yuanyuan Platform       |
|                                   |
|  ESP Console    HTTP File Service |
|       |                 |         |
|       +--------+--------+         |
|                |                  |
|       Application Manager         |
|                |                  |
|        MicroPython Runtime        |
|                |                  |
|        ESP-IDF / FreeRTOS          |
|                |                  |
|           ESP32-S3 Hardware       |
+-----------------------------------+
```

## ESP Console

The ESP-IDF console operates independently of the MicroPython runtime and provides system monitoring, application management, and network configuration.

```text
yuanyuan> help
yuanyuan> status
yuanyuan> resources
```

### Application Management

```text
run /example.py
app start /apps/display.py
app list
app status 1
app stop 1
```

The application manager supports up to four concurrent Python applications, including the startup application `/main.py`.

Applications share the MicroPython runtime and hardware resources. Application termination is cooperative.

### Wi-Fi Configuration

DHCP:

```text
wifi set "My WiFi" "password123" dhcp
```

Static IP:

```text
wifi set "My WiFi" "password123" static 192.168.1.10 255.255.255.0 192.168.1.1 1.1.1.1
```

Network status:

```text
wifi status
```

Reboot the device after the configuration has been successfully saved.

## HTTP File Service

The integrated HTTP server provides remote access to the device file system through port `8080`.

Opening `http://<device-ip>:8080/` redirects to the device file
`/web/index.html` when it exists. Otherwise, a built-in home page provides
an OTA link. Static resources under the device's `/web/` are available at
`/web/...`. The file service does not create directories; create `/web/` and
any subdirectories on the device before uploading files.

| Method | Endpoint | Description |
|---|---|---|
| GET | `/files?path=/` | List directory contents |
| GET | `/file?path=/example.py` | Download a file |
| PUT | `/file?path=/example.py` | Upload or replace a file |
| DELETE | `/file?path=/example.py` | Delete a file |

Example:

```bash
curl http://192.168.1.100:8080/files?path=/
```

## Yuanyuan File Manager

A Windows desktop utility for managing files and configuring network settings.

- Remote file browsing
- Drag-and-drop file upload
- File download and deletion
- Python script editing
- Wi-Fi configuration command generation
- Automatic detection of PC network settings

Python applications and resources can be updated over Wi-Fi without rebuilding or reflashing the firmware.

## Project Structure

```text
esp-yy/
├── manifest.json
├── setup.sh / setup.bat
├── build.sh / build.bat
├── env.sh
├── scripts/
│   ├── flash.sh / flash.bat
│   ├── serial-monitor.sh / serial-monitor.bat
│   └── linux_log.py / windows_log.py
├── micropython/
├── tools/
├── projects/
│   └── yuanyuan/
│       ├── board/
│       └── examples/
├── flash_package/
├── ota_package/
└── doc/
    ├── HANDOVER.md
    └── RUNTIME_DESIGN.md
```

SDKs, toolchains, build caches, and generated firmware packages are excluded from version control.

## Development Status

**Phase 1 — Core Software Platform**

| Feature | Status |
|---|---|
| Firmware Build and Boot | Initially validated on Windows and Linux |
| Linux Copied Flash Package and Serial Monitor | Initially validated on target |
| BIOS Information | Implemented |
| ESP Console | Verified |
| MicroPython Runtime | Verified |
| Multi-Application Management | Verified |
| Wi-Fi DHCP / Static IP | Verified |
| HTTP File Service | Verified |
| A/B Firmware OTA | A-to-B upload initially validated; rollback unverified |
| Windows Setup, Build and Flash | Earlier workflow initially validated; current unified workflow not yet verified on Windows |
| Windows File Manager | Preliminary validation completed |
| LCD Display | Waveshare ST7789V2, native LVGL service and Python API. [Display API and diagnostic examples](doc/API/display.md). Initial on-board verification reported; detailed display validation is tracked in the handover. |
| Motor Control | Planned |
| Mobile Remote Control | Planned |

## Documentation

- [Runtime Design](doc/RUNTIME_DESIGN.md)
- [Project Handover](doc/HANDOVER.md)
- [Dependency Manifest](manifest.json)

## Security Notice

This project is currently intended for development and experimentation.

The HTTP file service and OTA page do not provide authentication or encryption. Use them only on trusted, isolated networks. Wi-Fi credentials are stored in plaintext.

Back up important device data before flashing or modifying the file system.

---

**Yuanyuan — Build, Learn, Explore.**

