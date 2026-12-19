# Yuanyuan — AI and Engineering Handover

**Updated:** 2026-12-18  
**Phase:** 1 — Core Software Platform  
**Validation:** Initial Windows and Linux build, flash, and target boot  
**Unverified:** OTA rollback and power loss, reliability qualification, and peripheral integration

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

### OTA Status

On 2026-12-18, the Linux OTA package and new partition table were flashed on
the debug target. Before migration, all 32 MiB were backed up and verified
against the device; the original LittleFS files were copied into a new VFS
image and verified before writing. The full backup is private on the debug
server at `~/yuanyuan-ota-test-20261218-0qhBkS/flash-backup.bin`; it may
contain credentials and must be protected.

The earlier URL-based firmware booted, the file service started, and the console reported
`MicroPython: ready`. Its original Wi-Fi configuration timed out; after the
user provided a new network, DHCP assigned `192.168.1.102`. The debug server
could not reach that subnet, and NTP synchronization timed out.

The browser-upload firmware was subsequently flashed on 2026-12-18; flash
hashes verified and the target booted with Wi-Fi `192.168.1.102`, file service
listening and `MicroPython: ready`. Before reflashing, a fresh full-flash
backup was verified and stored privately at
`~/yuanyuan-upload-test-20261218-jrnloW/flash-backup-current.bin` on the debug
server. It contains device data and must be protected.

The user uploaded the supplied OTA BIN on 2026-12-18. The device selected
`ota_1` (B), confirmed it as `VALID`, and restarted with Wi-Fi and runtime
services ready. Both OTA records passed CRC checks; the B-slot image matched
the supplied BIN using esptool verification. This was an A-to-B update using
the same firmware, not a test of a different version. B-to-A updates, rollback,
bad images, interruption and power loss remain unverified on hardware. The
earlier factory build also built; local OTA Web host tests passed.
The new unified Windows build, package, and flash scripts have not been tested
on Windows or a Windows-connected target. The unified firmware has not yet been
flashed to the target.

The unified Linux build succeeded from a new cache on 2026-12-18. Its binary
partition table matches the A/B layout below; the two packaged application BINs
match the build image. Host checks covered package preservation, rejection of
the old layout, HTTP file/OTA routing, and the flash confirmation guard.
The copied Linux package's confirmed flash and monitor flow was also exercised
with simulated tools, not hardware.
The original factory `flash_package/` was preserved under
`archives/packages-20261218-170717-vz1l5vr0/flash_package/`.

### Pending or Not Implemented

- Flash/PSRAM qualification
- LCD color, orientation, DMA and lifecycle validation on hardware. See [Display integration](DISPLAY.md).
- Motor control
- Sensors
- Mobile remote control
- Safe boot and local recovery
- Hardware validation of B-to-A OTA, failures and rollback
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
scripts/flash.sh / .bat   Flash + monitor scripts, copied into flash_package
projects/yuanyuan/board/  External board configuration
projects/yuanyuan/examples/
micropython/              Upstream MicroPython checkout
esp-idf-v5.5.2/           Upstream ESP-IDF checkout
tools/                    Local SDK/toolchain cache
flash_package/            Generated cross-platform serial flash package
ota_package/              Generated OTA application image
```

Generated SDK/toolchain/build directories and firmware packages are excluded from Git.

## Build Workflow

### Linux

```bash
./setup.sh
./build.sh
cd flash_package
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

`build.sh` produces `flash_package/` and `ota_package/`. Flashing always runs
from inside `flash_package/`: on another Linux machine, copy that whole
directory and run `./flash.sh <serial-port>` inside it. The flashing machine
needs Python 3 with `esptool`, minicom, and serial-port access, not the full
ESP-IDF toolchain. Flash and serial logs are written to `flash_package/logs/`.
Minicom uses 115200 baud and exits with `Ctrl-A`, then `X`.

The USB serial port number may change on reconnect; prefer `/dev/serial/by-id/`
when available. Do not assume a server's port 8080 is the board's file service.

### Windows

```bat
setup.bat
build.bat
cd flash_package
flash.bat COM3
```

Windows and Linux use separate new build caches (`build-yuanyuan-windows-unified/`
and `build-yuanyuan-linux-unified/`) and toolchains. Both builds create the
same two package types; their `yuanyuan.bin` files are identical within one build.
The build removes both previous packages before compilation and publishes new
packages after a successful build. Existing legacy caches are not reused or
removed. A copied flash
package supports either platform; Windows requires Python with esptool and can
optionally open PuTTY. When transferring a Windows-generated package to Linux,
restore executable permissions on the shell scripts if needed. The new Windows
commands are not yet validated.

### OTA Migration and Validation

The default build uses this A/B layout. One build supplies both serial-flash
files and an application BIN for browser upload. Its 32 MiB flash layout is:

| Partition | Offset | Size |
|---|---:|---:|
| nvs | `0x009000` | `0x006000` |
| phy_init | `0x00f000` | `0x001000` |
| otadata | `0x010000` | `0x002000` |
| ota_0 | `0x020000` | `0x300000` |
| ota_1 | `0x320000` | `0x300000` |
| vfs | `0x620000` | `0x19e0000` |

`vfs` is labeled as a data/FAT partition for discovery but is formatted as
LittleFS by MicroPython. The old LittleFS started at `0x200000`; neither
partition migration nor the flash script migrates or restores its files.

1. Back up the entire existing LittleFS, including `/yuanyuan_wifi.json`,
   `/boot.py`, `/main.py`, applications and resources. Verify the backup.
2. With explicit authorization to destroy the old layout, erase the **new**
   VFS region so MicroPython can create a fresh filesystem. This destroys old
   filesystem contents. Do not erase it when merely reflashing an already
   migrated device. On Linux, with Python 3 and esptool installed:
   `python3 -m esptool --chip esp32s3 --port <port> --after no_reset erase_region 0x620000 0x19e0000`.
   On Windows, after `setup.bat`, run from the repository root in Command Prompt:
   ```bat
   set "IDF_TOOLS_PATH=%CD%\tools\windows"
   call "esp-idf-v5.5.2\export.bat"
   python -m esptool --chip esp32s3 --port COM3 --after no_reset erase_region 0x620000 0x19e0000
   ```
3. Run the flash script from inside `flash_package/` (copy the complete
   directory first if flashing elsewhere): `./flash.sh <port>` on Linux or
   `flash.bat COM3` on Windows. Build output stays in the repository's `logs/`;
   flash and serial logs go to `flash_package/logs/`. Neither flash command
   backs up or erases VFS; the backup and erase in the steps above remain the
   operator's responsibility. Serial flashing resets OTA selection data.
4. Restore the files and Wi-Fi configuration as appropriate. Confirm boot and
   network operation before attempting an OTA update.

For updates, open `http://<device-ip>:8080/ota`, choose
`ota_package/yuanyuan.bin` and
optionally enter its SHA-256. The browser uploads directly to the device; no
separate firmware server is needed. On success the device reboots and in-memory
status resets.
Use only a compatible A/B image for both slots, not a factory image. Only
the app image is updated, not the bootloader or partition table. The same OTA
BIN can be installed into either slot; it must target this board and layout.

If the Git-ignored local tests are present, run
`python3 -m unittest discover -s tests -p test_ota_web.py -v`.
Before any target testing, obtain permission and verify the backup. Test
successful A/B updates, bad hashes/images, interrupted uploads,
first-update rollback, and interrupted power separately.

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
- Built-in HTML sources are `board/frozen/web/index.html` and `ota.html`;
  CMake generates a frozen module in the build directory. The root redirects
  to device LittleFS `/web/index.html` if present, or shows the built-in home.
  `/web/...` serves device files; the file API cannot create directories.
- The new web-page and static-file changes have not been tested on hardware
  or built on Windows.
- Do not modify upstream ESP-IDF or MicroPython source trees.
- Add Yuanyuan-specific code under `projects/yuanyuan/board/` or repository scripts.

See [RUNTIME_DESIGN.md](RUNTIME_DESIGN.md).

## Security and Safety

- HTTP file access has no authentication or encryption.
- Wi-Fi credentials are stored in plaintext.
- Python applications have unrestricted shared-resource access.
- Use HTTP and the console only on isolated development networks.
- Preserve user data before flashing or formatting LittleFS.
- The OTA page has no authentication; HTTP uploads are not encrypted.
  SHA-256 is optional integrity checking, not signature verification.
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
- OTA/A/B recovery is implemented but not validated on hardware.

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

- Qualify the LCD display service and measure runtime memory on the target.
- Motor control
- Sensor integration
- Hardware resource ownership
- Mobile remote control

### P2

- Safe boot/recovery
- Soft-reset validation
- Power-loss file-system testing
- Authenticated remote file management
- OTA/A/B target validation and power-interruption testing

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



