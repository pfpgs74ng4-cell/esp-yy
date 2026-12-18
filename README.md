# Yuanyuan (园园) — ESP32-S3 Platform

Yuanyuan is a lightweight, programmable embedded platform based on ESP32-S3, ESP-IDF, and MicroPython. Originally developed for a robot dog project, it provides a reusable foundation for embedded applications, hardware control, and STEM education.

## Features

- ESP-IDF and FreeRTOS system foundation
- Integrated MicroPython runtime
- Independent UART command console
- Multi-application management
- Wi-Fi with DHCP and static IP configuration
- HTTP-based remote file management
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
./flash.sh /dev/ttyUSB0
```

Setup installs minicom with `apt-get` when available. If a source download is
interrupted, inspect any partial checkout before retrying setup.

### Windows

```bat
setup.bat
build.bat
flash.bat COM3
```

Replace the serial port with the actual device port.

The setup scripts automatically download the required SDKs, initialize submodules, and install the development toolchain.

Linux build and flash output is saved in `logs/` beside the invoked script.
Serial logs are saved in the repository's `logs/`, or in `flash_package/logs/`
when the package is copied elsewhere. After flashing, minicom opens at 115200
baud; press `Ctrl-A`, then `X` to exit.

To flash from another Linux machine, copy the complete `flash_package/` directory
there. The machine needs Python 3 with `esptool`, minicom, and permission to access
the serial device; the full ESP-IDF environment is not required:

```bash
cd flash_package
./flash.sh /dev/ttyACM0
```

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
├── flash.sh / flash.bat
├── env.sh
├── micropython/
├── tools/
├── projects/
│   └── yuanyuan/
│       ├── board/
│       └── examples/
├── flash_package/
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
| Windows Setup, Build and Flash | Preliminary validation completed |
| Windows File Manager | Preliminary validation completed |
| LCD Display | Planned |
| Motor Control | Planned |
| Mobile Remote Control | Planned |

## Documentation

- [Runtime Design](doc/RUNTIME_DESIGN.md)
- [Project Handover](doc/HANDOVER.md)
- [Dependency Manifest](manifest.json)

## Security Notice

This project is currently intended for development and experimentation.

The HTTP file service does not provide authentication or encryption. Use it only on trusted networks. Wi-Fi credentials are stored in plaintext.

Back up important device data before flashing or modifying the file system.

---

**Yuanyuan — Build, Learn, Explore.**
